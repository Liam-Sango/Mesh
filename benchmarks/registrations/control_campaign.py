"""Physical control acquisition and replay under the registration host guard."""
from collections import Counter
import signal
from statistics import median

from inventory.catalogue import read_json, require
from reporting.evidence import fingerprint, native_environment, publish
from . import isolation, physical
from .checkpoint import remaining
from .isolation import read_timed_windows, run_guarded, timed_interference

BINARY = "mesh_benchmark_paired_control"


def design(plan):
    return dict(workloads=list(physical.WORKLOADS), factors=list(physical.FACTORS),
                first=physical.PROFILES[plan], looks=physical.LOOKS,
                order=list(physical.LOOKS), family_alpha=physical.FAMILY_ALPHA, threshold=physical.THRESHOLD,
                batches_per_arm=physical.BATCHES, warmup_batches=physical.WARMUP_BATCHES,
                expected={str(f): physical.expected_status(f) for f in physical.FACTORS},
                aa_required_ratio=1, boundary_bounds_exclusive=list(physical.BOUNDARY_BOUNDS),
                design_probability=physical.DESIGN_PROBABILITY, target_power=physical.POWER_TARGET,
                local_ceiling=isolation.LOCAL_CEILING, sample_interval=isolation.SAMPLE_INTERVAL)


def environment(record):
    """Frequency readings describe conditions. Never divide timings by them."""
    timed = [s for s in record.get("telemetry", []) if s.get("timed_overlap_ns", 0)]

    def readings(field):
        values = [s[field] for s in timed if s.get(field) is not None]
        return [min(values), median(values), max(values)] if values else None

    return dict(cpu=record.get("cpu"), siblings=record.get("siblings"),
                timed_intervals=len(timed), sibling_interference=record.get("sibling_interference"),
                host_busy_pct=readings("host_busy_pct"), cpu_busy_pct=readings("cpu_busy_pct"),
                frequency_readings=sum(s.get("frequency_khz") is not None for s in timed),
                frequency_khz=readings("frequency_khz"))


def check_host(args, record):
    """Recompute eligibility before using any native ratios, including on replay."""
    reasons = record["reasons"]
    require(isinstance(reasons, list) and record["valid"] is (not reasons),
            "inconsistent control host verdict")
    if reasons == ["interrupted"] and record["returncode"] is None:
        return
    limits = dict(cpu_ceiling=args.cpu_ceiling, idle_wait=isolation.IDLE_WAIT,
                  sample_interval=isolation.SAMPLE_INTERVAL, local_ceiling=isolation.LOCAL_CEILING,
                  timeout=args.timeout)
    require(record["limits"] == limits, "control host limits changed")
    siblings = record["siblings"]
    require(isinstance(siblings, list) and all(type(s) is int and s >= 0 for s in siblings)
            and siblings == sorted(set(siblings)) and args.cpu not in siblings, "invalid control siblings")
    for phase, reason in (("idle", "idle_wait_expired"), ("prelaunch", "prelaunch_load")):
        samples = record[phase]
        require(samples, "missing control preflight")
        last = samples[-1]
        require(set(last["sibling_busy_pct"]) == set(map(str, siblings)), "control preflight siblings changed")
        if isolation.idle_violations(last, args.cpu_ceiling, isolation.LOCAL_CEILING):
            require(reasons == [reason] and record["started"] is False and record["returncode"] is None,
                    "inconsistent control preflight rejection")
            return

    require(record["started"] is True and type(record["returncode"]) is int and record["telemetry"],
            "missing control process or telemetry")
    expected = set()
    for sample in record["telemetry"]:
        require(set(sample["sibling_busy_pct"]) == set(map(str, siblings)), "control telemetry siblings changed")
        expected.update(isolation.load_reasons(sample, (), args.cpu_ceiling, isolation.LOCAL_CEILING))
    isolation.telemetry_median(record, "frequency_khz", positive=True)
    if record["elapsed_seconds"] >= args.timeout:
        expected.add("capture_timeout")
    if record["returncode"] != 0:
        # The monitor can kill an unfinished series on a host violation.
        # Such a process need not have flushed the window sidecar yet.
        require(record["returncode"] == -signal.SIGKILL and expected and expected <= set(reasons),
                "unexplained control interruption")
        return
    drift = isolation.control_drift(record["controls"]["before"], record["controls"]["after"])
    require(not any(reason.endswith("_missing") for reason in drift), "missing control drift samples")
    expected.update(drift)
    overlaps, summary, interference = timed_interference(record, isolation.LOCAL_CEILING)
    require(summary["covered_ns"] == summary["timed_ns"] and summary == record["sibling_interference"]
            and overlaps == [s["timed_overlap_ns"] for s in record["telemetry"]],
            "control interference mismatch")
    expected.update(interference)
    require(expected == set(reasons), "control rejection reasons disagree with telemetry")


def attempt(args, folder, state, workload, factor, look):
    """Decide host eligibility before inspecting any timing ratios."""
    binary = args.candidate.with_name(BINARY)
    raw_path = folder / "native.json"
    host_path = folder / "host.json"
    windows = folder / "native.windows"
    command = physical.command(binary, workload, factor, look)
    require(fingerprint(binary) == args.control_sha256, "control executable changed")
    if state == "new":
        env = native_environment(MESH_BENCH_WINDOWS=str(windows.resolve()))
        record = run_guarded(command, env, args.cpu, raw_path, cpu_ceiling=args.cpu_ceiling,
                             timeout=args.timeout)
        require(fingerprint(binary) == args.control_sha256, "control executable changed during capture")
        record.update(command=command, binary_sha256=args.control_sha256,
                      output_sha256=fingerprint(raw_path) if raw_path.exists() else None)
        publish(host_path, record)
    elif state == "interrupted" and not host_path.exists():
        require(all(not p.exists() or not p.stat().st_size for p in (raw_path, windows)),
                "orphaned native control evidence")
        record = dict(valid=False, reasons=["interrupted"], returncode=None, command=command,
                      binary_sha256=args.control_sha256, cpu=args.cpu,
                      output_sha256=fingerprint(raw_path) if raw_path.exists() else None)
        publish(host_path, record)
    else:
        record = read_json(host_path)

    require(record["command"] == command and record["binary_sha256"] == args.control_sha256
            and record["cpu"] == args.cpu, "native control identity mismatch")
    require(record["output_sha256"] == (fingerprint(raw_path) if raw_path.exists() else None),
            "native evidence changed")
    fatal = {"capture_exit", "capture_left_descendants", "isolation_error"}
    require(fatal.isdisjoint(record["reasons"]),
            f"native process failed in {folder}: {record['reasons']} {record.get('error', '')}")
    check_host(args, record)
    result = dict(directory=folder.name, look=look, reasons=record["reasons"],
                  environment=environment(record), status="rejected")
    if record["returncode"] != 0:
        if record["returncode"] is None:
            require(not raw_path.exists() or not raw_path.stat().st_size, "unexpected native evidence")
        return result

    # Validate even an environmentally rejected process. A broken workload
    # or a corrupt receipt cannot be retried as timing noise.
    raw = read_json(raw_path)
    physical.validate_capture(raw, workload, factor, look)
    intervals = {}
    read_timed_windows(windows, intervals)
    require(intervals.get("timed_windows") == physical.timed_windows(raw)
            and all(record.get(k) == v for k, v in intervals.items()), "control windows mismatch")
    require(raw["calibration_batches"][0]["start_ns"] >= record["telemetry"][0]["start_ns"],
            "control calibration predates the monitored process")
    if not record["valid"]:
        return result
    inferred = physical.assess_capture(raw)
    result.update(inference=inferred, status=physical.verdict(factor, inferred, look))
    if result["status"] == "failed":
        result["failure"] = "aa_interval_excludes_unity" if factor == 100 else "unexpected_decision"
    return result


def measure(args, workload, factor):
    """Only eligible, inconclusive measurements can trigger a fresh look."""
    result = dict(workload=workload, factor=factor, expected_status=physical.expected_status(factor),
                  attempts=[], status="pending")
    look = physical.PROFILES[args.plan]
    while look is not None:
        for index in range(args.retries + 1):
            if not remaining(args):
                return result
            folder = args.output / f"control-{workload}-{factor}-{look}-{index:03d}"
            state = args.journal.begin(folder)
            try:
                row = attempt(args, folder, state, workload, factor, look)
            except (OSError, ValueError, KeyError, TypeError, ArithmeticError) as error:
                raise ValueError(f"{folder.name}: {error}") from error
            receipt = folder / "decision.json"
            if state == "sealed" or receipt.exists():
                require(read_json(receipt) == row, "control decision changed on replay")
            else:
                publish(receipt, row)
            args.journal.finish(folder)
            result["attempts"].append(row)
            if row["status"] != "rejected":
                break
        if row["status"] != "escalate":
            result["status"] = row["status"]
            return result
        look = physical.next_look(look)
    raise ValueError("invalid escalation beyond final control look")


def native_check(args):
    cells = []
    # Rotate the factor order so that no factor always runs last.
    for offset, workload in enumerate(physical.WORKLOADS):
        factors = physical.FACTORS[offset:] + physical.FACTORS[:offset]
        for factor in factors:
            cells.append(measure(args, workload, factor))
    counts = Counter(row["status"] for row in cells)
    return dict(cells=cells, counts=dict(counts), passed=counts["passed"] == len(cells))
