"""Run the exact implementation probes and retain their independent oracle receipts."""
from collections import defaultdict
from datetime import datetime
import json
import math
import os
from pathlib import Path
import platform
import re
from statistics import median
import subprocess
import sys
import tempfile

from inventory.catalogue import registrations, require, unique_object
from reporting.evidence import REGISTRATION_TIMING_PROFILES, fingerprint, native_environment, provenance, publish
from .sources import check_sources
from .contracts import catalogue, check_reference
from .analysis import show, summary as analyze

SCHEMA = "mesh.registration-benchmark.v2"
BASE_TRIALS = ("success", "fixed", "work_admission", "work_refusal", "byte_admission", "byte_refusal")
# Total live limits, including the resident fixture. Default mirrors mesh_config_default().
TOTAL_PROFILES = {"default_budget": (100_000_000, 256 << 20, 16 << 20),
                  "high_capacity": (1_000_000_000, 512 << 20, 64 << 20)}
REPLAY_COUNTERS = ("work_units", "reserved_units", "inner_units", "live_bytes", "peak_bytes",
                   "output_bytes", "alloc_calls")
V2_COUNTERS = ("direct_units", "released_units", "peak_reserved", "largest_reservation", "largest_phase", "opaque_units")
V2_FIELDS = {*V2_COUNTERS, "debit_fingerprint", "resource", "saturated", "requested", "remaining", "phase", "node", "broken_proof"}
# MeshResourceKind for the three limits varied by the prepared-call probe.
RESOURCES = {1: "work", 2: "live_memory", 3: "output"}
ISOLATED = {"work_refusal": 1, "work_only": 1, "byte_refusal": 2, "output_only": 3}
# A fixture executable can share a generator and conventional routines across
# related families. Every registration in a family must emit all three points.
GRID_OWNERS = {
    "counts": [8], "fields": [49], "tensor_grid": [15, 18], "linear_grid": [0, 20, 21],
    "spectral_grid": [23, 24], "discrete_grid": [32, 33],
    "graph_grid": [14, 31, 35, 36], "probability_grid": [2, 5, 37, 38, 39, 62, 65, 91, 100],
    "signal_grid": [41, 80], "spatial_grid": [44, 47, 48, 99], "models_grid": [27, 28, 29, 34, 50],
    "dsc_legacy_grid": [1, 4, 6], "dsc_maps_grid": [9, 10, 11, 12, 13],
    "dsc_inference_grid": [51, 52, 53, 54, 55], "dsc_diagrams_grid": [56, 57, 58, 59, 60],
    "dsc_combinatorial_grid": [61, 63, 94, 95], "dsc_parsing_grid": [92, 93],
    "linx_tensor_grid": [3, 16, 17, 19], "linx_direct_grid": [22, 64, 71, 72, 73, 75],
    "linx_sparse_grid": [66, 67, 68, 69, 70, 74], "linx_models_grid": [81, 82, 83, 85, 88, 89, 90],
    "mathx_poly_grid": [25, 26, 40, 42], "mathx_diff_grid": [7, 45, 46, 86, 87],
    "mathx_formal_grid": [30, 76, 77, 78, 79], "mathx_cert_grid": [43, 84, 96, 97, 98],
}
GRIDS = {f"S{i:02d}" if i else "core": name for name, ids in GRID_OWNERS.items() for i in ids}
SCALES = ("small", "medium", "large")
REFERENCE_FIELDS = {"pin", "scale", "axis", "size", "method", "scope", "reference_bytes",
                    "elapsed_ns", "iterations", "statistics", "memory_trial"}
REFERENCE_DIMENSIONS = {
    "counts": {"dense_words", "terms_left", "terms_right", "numerator_limbs"},
    "tensor_grid": {"coefficients", "grid_points", "rank"},
    "linear_grid": {"rank", "left_nnz", "right_nnz", "checked_entries"},
    "spectral_grid": {"entries_checked"},
    "discrete_grid": {"axes", "assignments", "stored_entries"},
    "fields": {"axis_extent", "axis_label", "coefficients", "component_count", "query_entries",
               "rank", "shape", "tile_extents", "tile_starts"},
    **dict.fromkeys(("linx_tensor_grid", "linx_direct_grid", "linx_sparse_grid", "linx_models_grid"),
                    {"checked_entries"}),
}
BUDGET = "resource limit exceeded"
SIZE_T_BYTES = {2**32 - 1: 4, 2**64 - 1: 8}
SCALAR_OUTPUTS = {0: "scalar.bool@1", 1: "scalar.natural@1", 2: "scalar.gf2@1",
                  3: "scalar.bigint@1", 4: "scalar.rational@1", 6: "scalar.minplus@1",
                  7: "scalar.interval@1"}
RECEIPT = re.compile(r"registration_oracle (\S+) inputs=(\(none\)|[0-8](?:,[0-8])*) "
                     r"domain=([0-8]) case=([a-z0-9-]+) checks=([1-9]\d*)")


def select(owner=None, operation=None, pins=None):
    rows = registrations()
    if pins is not None:
        require(owner is None and operation is None, "pin lists cannot be combined with owner or operation")
        require(isinstance(pins, (list, tuple)) and pins and all(isinstance(pin, str) for pin in pins),
                "expected a nonempty list of exact registration pins")
        wanted = set(pins)
        require(len(wanted) == len(pins), "duplicate pin in registration selection")
        missing = wanted - {row["implementation"] for row in rows}
        require(not missing, f"unknown registration pins: {', '.join(sorted(missing))}")
        rows = [row for row in rows if row["implementation"] in wanted]
    if owner:
        rows = [row for row in rows if row["specialist"] == owner]
    if operation:
        rows = [row for row in rows if operation in (row["operation"], row["implementation"])]
    require(rows, "no matching implementation in the registry")
    return {row["implementation"]: row for row in rows}


def programs(selected):
    groups = defaultdict(list)
    for pin, entry in selected.items():
        owner = entry["specialist"]
        source = entry["contract_evidence"]["ctest"]
        groups["corpus" if source == "registry_examples" else source].append(pin)
        require(owner in GRIDS, f"{pin}: missing comparative grid")
        groups[GRIDS[owner]].append(pin)
    return groups


def oracle(line, source):
    match = RECEIPT.fullmatch(line)
    require(match, f"malformed oracle receipt in {source}")
    pin, domains, result, case, count = match.groups()
    return pin, dict(ctest="registry_examples" if source == "corpus" else source,
                     operand_domains=[] if domains == "(none)" else list(map(int, domains.split(","))),
                     result_domain=int(result), case=case, checks=int(count))


def series(item, clock):
    times, batches = item["elapsed_ns"], item["iterations"]
    require(len(times) == len(batches) == 7 and
            all(type(n) is int and 0 <= n < 2**64 for n in times) and
            all(type(n) is int and 0 < n <= clock["max_batch"] and not n & (n-1) for n in batches) and
            len(set(batches)) == 1, "invalid sample vector")
    samples = [t / n for t, n in zip(times, batches)]
    center = median(samples)
    floor = max(clock["resolution_ns"], clock["read_overhead_ns"])
    return dict(median_ns=center, mad_ns=median(abs(t - center) for t in samples),
                minimum_ns=min(samples), maximum_ns=max(samples), near_clock_floor=median(times) <= 10 * floor)


def decode(stdout, source, pins, clock):
    evidence = {pin: dict(observations=[], receipts=[], references=[]) for pin in pins}
    trials = {}
    for line in stdout.splitlines():
        if line.startswith("registration_oracle "):
            pin, receipt = oracle(line, source)
            if pin in evidence:
                evidence[pin]["receipts"].append(receipt)
        elif line.startswith("mesh_capacity "):
            trial = json.loads(line.split(" ", 1)[1], object_pairs_hook=unique_object)
            pin, label = trial.pop("pin"), trial.pop("scale")
            if pin in evidence:
                require((pin, label) not in trials, f"{pin}: duplicate capacity trial")
                trials[pin, label] = trial
        elif line.startswith(("mesh_pin ", "mesh_reference ")):
            tag, raw = line.split(" ", 1)
            record = json.loads(raw, object_pairs_hook=unique_object)
            pin = record["pin"]
            if tag == "mesh_reference" and pin not in evidence:
                continue
            require(pin in evidence, f"unexpected measurement {pin} from {source}")
            record["statistics"] = series(record, clock)
            evidence[pin]["references" if tag == "mesh_reference" else "observations"].append(record)
    for pin, group in evidence.items():
        for ref in group["references"]:
            key = (pin, ref["scale"])
            require(key in trials, f"{pin}: reference without a unique capacity trial for {ref['scale']}")
            ref["memory_trial"] = trials.pop(key)
    require(not trials, f"{source}: unpaired capacity trial")
    return evidence


def capture(directory, source, pins, limits, precise, temp, work_policy=None, timing_profile="quick", windows=None):
    executable = directory / ("mesh_pin_" + source + (".exe" if os.name == "nt" else ""))
    if not executable.is_file():
        raise ValueError(f"missing {executable}, build benchmark-pin-build or mesh_pin_benchmarks")
    sidecar = temp / (source + ".jsonl")
    env = native_environment(MESH_BENCH_PINS=",".join(pins), MESH_BENCH_SAMPLES=str(sidecar),
                             MESH_BENCH_PRECISE=str(int(precise)),
                             MESH_BENCH_TIMING_PROFILE=timing_profile,
                             MESH_BENCH_WORK_CAP=str(limits["work"]), MESH_BENCH_BYTE_CAP=str(limits["bytes"]),
                             MESH_BENCH_OUTPUT_CAP=str(limits["output"]))
    env["MESH_BENCH_WORK_POLICY"] = work_policy or ""
    if windows:
        env["MESH_BENCH_WINDOWS"] = windows
    digest = fingerprint(executable)
    process = subprocess.run([str(executable)], env=env, stdout=subprocess.PIPE, text=True)
    require(process.returncode == 0, f"{source} failed with exit code {process.returncode}")
    require(fingerprint(executable) == digest, f"{source}: executable changed during capture")
    require(sidecar.is_file(), f"no timed implementation calls in {source}")
    clock = json.loads(sidecar.read_text(encoding="utf-8"), object_pairs_hook=unique_object)
    validate_clock(source, clock, timing_profile)
    info = dict(sha256=digest, clock=clock)
    if source in GRID_OWNERS:
        phases = [line.split(" ", 1)[1] for line in process.stdout.splitlines() if line.startswith("mesh_phases ")]
        require(len(phases) == 1, f"{source}: missing or duplicate fixture phase report")
        info["phases"] = json.loads(phases[0], object_pairs_hook=unique_object)
    return info, decode(process.stdout, source, pins, clock)


def library_identity(directory, destination):
    """Static code is already fingerprinted in each fixture executable."""
    link = (directory / "mesh_pin_link.txt").read_text(encoding="utf-8").strip()
    if link == "static":
        return link
    library = Path(link)
    require(library.is_absolute() and library.is_file(), "missing CMake shared library")
    require(destination.resolve() != library.resolve(), "refusing to replace the shared library")
    return fingerprint(library)


def run(args, destination):
    check_sources()
    selection = dict(owner=args.specialist, operation=args.operation)
    if getattr(args, "pins", None) is not None:
        selection["pins"] = args.pins
    work_policy = getattr(args, "work_policy", None)
    timing_profile = getattr(args, "timing_profile", None) or "quick"
    windows = os.getenv("MESH_BENCH_WINDOWS")
    selected = select(**selection)
    directory = args.binary.resolve().parent
    limits = dict(work=args.work_cap or 1000000, bytes=args.byte_cap or 1048576,
                  output=args.output_cap or 1048576, time_ns=args.time_cap_ns or 1000000)
    require(destination.resolve() != args.binary.resolve() and not destination.name.startswith("mesh_pin_"),
            "refusing to replace a benchmark executable")
    if windows:
        # Native programs append to a shared sidecar within this arm. The
        # guard may already have created the empty file before launch.
        path = Path(windows)
        require(path.resolve() != destination.resolve() and not path.is_symlink() and
                (not path.exists() or (path.is_file() and path.stat().st_size == 0)),
                "MESH_BENCH_WINDOWS requires a separate new or empty file")
    library = library_identity(directory, destination)
    binaries, records = {}, {pin: dict(registration=r, sources={}) for pin, r in selected.items()}
    with tempfile.TemporaryDirectory() as folder:
        for source, pins in programs(selected).items():
            info, evidence = capture(directory, source, pins, limits, args.precise, Path(folder),
                                     work_policy=work_policy, timing_profile=timing_profile, windows=windows)
            binaries[source] = info
            for pin, receipt in evidence.items():
                records[pin]["sources"][source] = receipt
    identity = provenance(Path(__file__), sys.argv[1:])
    require(library == library_identity(directory, destination), "shared library changed during capture")
    identity["library"] = library
    identity["runner_sha256"] = identity.pop("binary_sha256")
    report = dict(schema=SCHEMA, selection=selection, work_model="mesh.work.v2" if work_policy else "mesh.work.v1",
                  budget=limits, precise=args.precise, timing_profile=timing_profile, platform=platform.platform(),
                  provenance=identity, binaries=binaries, registrations=records)
    if work_policy:
        report["work_policy"] = work_policy
    summary = validate(report, generating=True)
    show(report)
    publish(destination, report)
    print(f"{len(records)} registrations, {summary['observations']} timed fixtures, "
          f"{summary['references']} independent reference measurements")
    print("Fixed budget outcomes across measured fixtures", summary["fixed"])
    print(f"Saved {destination}")


def unsigned(value):
    return type(value) is int and 0 <= value < 2**64


def validate_identity(report):
    require(isinstance(report.get("platform"), str) and report["platform"], "missing platform identity")
    identity = report.get("provenance")
    fields = {"utc", "runner_sha256", "revision", "runner_revision", "dirty", "runner_dirty",
              "command", "build", "machine", "processor", "cpus", "affinity", "python"}
    require(isinstance(identity, dict) and fields <= identity.keys(), "incomplete capture provenance")
    require(isinstance(identity["utc"], str) and datetime.fromisoformat(identity["utc"]).utcoffset() is not None,
            "capture timestamp needs a timezone")
    require(isinstance(identity["runner_sha256"], str) and re.fullmatch("[0-9a-f]{64}", identity["runner_sha256"]),
            "invalid registration runner fingerprint")
    for field in ("revision", "runner_revision"):
        revision = identity[field]
        require(revision is None or isinstance(revision, str) and re.fullmatch("[0-9a-f]{40}|[0-9a-f]{64}", revision),
                f"invalid provenance field {field}")
    for field in ("dirty", "runner_dirty"):
        require(identity[field] is None or type(identity[field]) is bool, f"invalid provenance field {field}")


def validate_clock(source, clock, timing_profile=None):
    require(isinstance(clock, dict) and
            (clock.get("timing_profile") == timing_profile if timing_profile is not None
             else "timing_profile" not in clock), f"{source}: incorrect clock timing profile")
    target, batch_limit = REGISTRATION_TIMING_PROFILES[timing_profile or "quick"]
    require(clock.get("type") == "clock" and clock.get("clock") in ("CLOCK_MONOTONIC", "QueryPerformanceCounter", "clock")
            and clock.get("precise") is True and clock.get("max_batch") == batch_limit
            and all(unsigned(clock.get(k)) for k in ("resolution_ns", "read_overhead_ns", "target_batch_ns", "max_batch"))
            and clock["resolution_ns"] > 0
            and clock["target_batch_ns"] == max(target, 100 * max(clock["resolution_ns"], clock["read_overhead_ns"])),
            f"{source}: invalid clock information")


def validate_ledger(t, pin, label, maximum):
    require(V2_FIELDS <= t.keys() and re.fullmatch("[0-9a-f]{16}", t["debit_fingerprint"]) and all(unsigned(t.get(k)) and t[k] <= maximum for k in
            (*V2_COUNTERS, "inner_units", "reserved_units", "resource", "requested", "remaining", "node"))
            and t["node"] < 2**32 and (t["phase"] is None or isinstance(t["phase"], str))
            and t["broken_proof"] is False, f"{pin}: invalid {label} diagnostics")
    # Only top-level reservations are issued and released. Totals can
    # saturate independently of the exact charged and peak counters.
    issued = t["inner_units"] + t["released_units"]
    require(type(t["saturated"]) is bool and
            (issued > maximum or t["released_units"] == maximum if t["saturated"] else issued <= maximum)
            and t["reserved_units"] == min(issued, maximum)
            and t["inner_units"] + t["direct_units"] == t["work_units"]
            and t["largest_phase"] <= t["work_limit"]
            and t["largest_reservation"] <= t["peak_reserved"] <= min(t["work_limit"], t["reserved_units"])
            and bool(t["largest_reservation"]) == bool(t["reserved_units"])
            and t["opaque_units"] <= t["work_units"], f"{pin}: broken v2 ledger")
    if t["status_code"]:
        require(t["resource"] in RESOURCES and t["resource"] == ISOLATED.get(label, t["resource"])
                and t["requested"] > t["remaining"], f"{pin}: incorrect {label} refusal")
    else:
        require(t["resource"] == t["requested"] == t["remaining"] == 0,
                f"{pin}: failure diagnostic on successful {label}")


def validate_trial(t, floor, pin, label, maximum):
    require(unsigned(t["status_code"]) and t["status_code"] in (0, 4) and
            t["status"] == ("ok" if t["status_code"] == 0 else BUDGET),
            f"{pin}: unexpected status")
    require(all(unsigned(t[k]) for k in ("work_units", "live_bytes", "peak_bytes", "output_bytes",
                                         "alloc_calls", "work_limit", "live_limit", "output_limit")),
            f"{pin}: invalid resource counter")
    if maximum is not None:
        validate_ledger(t, pin, label, maximum)
    else:
        require(V2_FIELDS.isdisjoint(t), f"{pin}: mixed work accounting")
    if maximum is None and ("reserved_units" in t or "inner_units" in t):
        require(unsigned(t.get("reserved_units")) and unsigned(t.get("inner_units")) and
                t["inner_units"] <= t["reserved_units"] <= t["work_units"],
                f"{pin}: invalid reservation counters")
    require(floor <= t["live_bytes"] <= t["peak_bytes"] <= t["live_limit"] and
            t["work_units"] <= t["work_limit"] and t["output_bytes"] <= t["output_limit"],
            f"{pin}: observed resource limit violation")
    if t["status_code"]:
        require(t["live_bytes"] == floor and t["output_bytes"] == 0, f"{pin}: non-atomic refusal")
    else:
        require(t["work_units"] > 0, f"{pin}: missing work charge")


def validate_capacity(row):
    """Check the root event that forces the measured starting allowance."""
    peak = row.get("capacity_witness")
    success, admit = row["success"], row["work_admission"]
    refusal = row["work_refusal"]
    require(isinstance(peak, dict) and
            refusal["resource"] == 1 and refusal["remaining"] + 1 == refusal["requested"] and
            all(peak.get(field) == refusal[name] for field, name in
                (("node", "node"), ("phase", "phase"), ("committed", "work_units"), ("required", "requested"))) and
            set(peak) == {"gate", "phase", "node", "gate_count", "committed", "required"} and
            peak["gate"] in ("debit", "reserve", "admit") and
            (peak["phase"] is None or isinstance(peak["phase"], str)) and
            all(unsigned(peak[k]) for k in ("gate_count", "committed", "required", "node")) and
            peak["node"] < 2**32 and peak["gate_count"] > 0 and peak["required"] > 0 and
            peak["committed"] <= success["work_units"] and
            peak["committed"] + peak["required"] == admit["work_limit"] and
            (peak["gate"] != "debit" or admit["work_limit"] == success["work_units"]) and
            (peak["gate"] != "reserve" or peak["required"] <= success["peak_reserved"]),
            f"{row['pin']}: inconsistent root capacity witness")


def check_result_format(pin, output, actual, domain):
    # The registry's nominal scalar can specialize to the fixture's arithmetic domain.
    require(actual == output or
            (output.startswith("scalar.") and actual == SCALAR_OUTPUTS.get(domain)) or
            (pin == "S27.extrema.v1" and actual == "tuple@1" and domain in (4, 7)) or
            (pin == "S30.recurrence.advance.v1" and actual == "vector.u64@1" and domain == 1),
            f"{pin}: incorrect result format")


def validate_measurement(row, registration, limits, clock):
    pin = registration["implementation"]
    require(row["pin"] == pin and row["operation"] == registration["operation"] and
            row["work_model"] in ("mesh.work.v1", "mesh.work.v2"), f"{pin}: wrong operation or model")
    require(row["statistics"] == series(row, clock),
            f"{pin}: incorrect sample summary or calibration")
    require(re.fullmatch("[0-9a-f]{16}", row["shape"]) and
            re.fullmatch("[0-9a-f]{16}", row["attribute_shape"]), f"{pin}: invalid shape identity")
    if "timing_profile" in clock or "payload" in row:
        payload = row.get("payload")
        require(isinstance(payload, dict) and payload.get("scheme") == "mesh.bench.payload.v1"
                and isinstance(payload.get("inputs"), list)
                and len(payload["inputs"]) == len(row["inputs"])
                and all(isinstance(h, str) and re.fullmatch("[0-9a-f]{16}", h)
                        for h in [payload.get("result"), *payload["inputs"]])
                and (row["work_model"] != "mesh.work.v2" or
                     payload["inputs"] == row.get("operand_exports")), f"{pin}: invalid payload fingerprints")
    for value in [*row["inputs"], row["result"]]:
        require(value["format"] and unsigned(value["domain"]) and value["domain"] < 9
                and unsigned(value["guarantee"]) and value["guarantee"] < 3
                and unsigned(value["stored_bytes"]) and all(map(unsigned, value["layout"])),
                f"{pin}: invalid descriptor")
    if row["work_model"] == "mesh.work.v2":
        # Older captures contain canonical exports only. Never compare those
        # digests with the typed traversal as if the encodings were identical.
        require((("payload" not in row and "operand_fingerprint_scheme" not in row) or
                 row.get("operand_fingerprint_scheme") == "mesh.bench.operand.v1") and
                isinstance(row["operand_exports"], list) and
                len(row["operand_exports"]) == len(row["inputs"]) and
                all(h is None or isinstance(h, str) and re.fullmatch("[0-9a-f]{16}", h)
                    for h in row["operand_exports"]),
                f"{pin}: invalid operand export evidence")
    require([v["format"] for v in row["inputs"]] == registration["inputs"].split(","),
            f"{pin}: incorrect operand formats")
    result = row["result"]
    check_result_format(pin, registration["output"], result["format"], result["domain"])
    if row["variant"] and result["guarantee"] == 1:
        bounds = row.get("enclosures")
        require(bounds and all(len(pair) == 2 and
                all(type(x) in (int, float) and math.isfinite(x) for x in pair)
                and pair[0] <= pair[1] and math.isfinite(pair[1] - pair[0]) for pair in bounds),
                f"{pin}: invalid enclosure data")
    else:
        require("enclosures" not in row, f"{pin}: unexpected enclosure data")
    comparison = row["comparison"]
    counters = {"canonical", "dense_i64", "identity", "metadata_only", "numeric_vector", "unsigned_vector"}
    if "operand_fingerprint_scheme" in row:
        require(row["work_model"] == "mesh.work.v2" and None not in row["operand_exports"],
                f"{pin}: incomplete typed operands")
    if "payload" in row or "operand_fingerprint_scheme" in row:
        require(comparison.get("metadata_only") == 0, f"{pin}: incomplete typed replay")
        counters.add("native_payload")
    require(set(comparison) == counters and
            all(map(unsigned, comparison.values())) and sum(comparison.values()), f"{pin}: missing replay check")
    trial = row["memory_trial"]
    require(type(trial["executed"]) is bool and unsigned(trial["duration_ns"]) and
            unsigned(trial["limit"]) and trial["limit"] == limits["bytes"], f"{pin}: invalid memory trial")
    throughput = row["throughput"]
    require(throughput, f"{pin}: missing throughput")
    require([v["iterations"] for v in throughput] == ([1] if throughput[0]["elapsed_ns"] >= 1000000 else [1, 4, 16])
            and all(unsigned(v["elapsed_ns"]) for v in throughput), f"{pin}: incomplete throughput probes")
    floor = row["baseline_live_bytes"]
    require(unsigned(floor), f"{pin}: invalid initial residency")
    success = row["success"]
    v2 = row["work_model"] == "mesh.work.v2"
    unlimited = success["work_limit"]
    require(unlimited in SIZE_T_BYTES and unlimited == success["live_limit"] == success["output_limit"],
            f"{pin}: restricted calibration")
    maximum = unlimited if v2 else None
    if v2 and ("capacity_witness" in row or "operand_fingerprint_scheme" in row):
        validate_capacity(row)
    for key in BASE_TRIALS:
        require(key in row, f"{pin}: missing {key} trial")
        validate_trial(row[key], floor, pin, key, maximum)
    require(trial["executed"] == (row["byte_admission"]["live_limit"] <= row["fixed"]["live_limit"]),
            f"{pin}: memory trial differs from observed admission threshold")
    if trial["executed"]:
        require(success["peak_bytes"] - floor <= limits["bytes"], f"{pin}: peak exceeds memory trial")
    elif row["fixed"]["status"] == "ok":
        raise ValueError(f"{pin}: inconsistent memory-only refusal")
    require(success["status"] == "ok", f"{pin}: failed calibration")
    fixed = row["fixed"]
    # Earlier v2 captures contain only the two single-resource boundaries.
    profiles = {"work_only": (limits["work"], success["live_limit"], success["output_limit"]), **TOTAL_PROFILES}
    if v2:
        profiles["output_only"] = (maximum, maximum, limits["output"])
    else:
        require("output_only" not in row, f"{pin}: unexpected output trial")
    if ("payload" in row or any("reserved_units" in row[k] for k in BASE_TRIALS)
            or any(k in row for k in profiles)):
        for key in BASE_TRIALS:
            require("reserved_units" in row[key], f"{pin}: incomplete accounting diagnostics")
        for key, caps in profiles.items():
            if floor > caps[1]:
                require(key not in row, f"{pin}: impossible starting residency")
                continue
            require(key in row, f"{pin}: missing {key} trial")
            measured = row[key]
            validate_trial(measured, floor, pin, key, maximum)
            require("reserved_units" in measured and
                    tuple(measured[k] for k in ("work_limit", "live_limit", "output_limit")) == caps,
                    f"{pin}: invalid {key} trial")
        require((row["work_only"]["status"] == "ok") ==
                (row["work_admission"]["work_limit"] <= limits["work"]), f"{pin}: work threshold drift")
    # A successful pinned replay must reproduce the calibrated resource path.
    for key in (*BASE_TRIALS, *profiles):
        if key in row and row[key]["status"] == "ok":
            require(all(row[key].get(k) == success.get(k) for k in (*REPLAY_COUNTERS, *V2_COUNTERS, "saturated", "debit_fingerprint")),
                    f"{pin}: {key} replay changed resource usage")
    require(fixed["live_limit"] == min(success["live_limit"], floor + limits["bytes"]) and
            fixed["work_limit"] == limits["work"] and fixed["output_limit"] == limits["output"],
            f"{pin}: incorrect fixed limits")
    for resource, field in (("work", "work_limit"), ("byte", "live_limit")):
        admit, refuse = row[resource + "_admission"], row[resource + "_refusal"]
        require(admit["status"] == "ok" and refuse["status"] == BUDGET and
                admit[field] == refuse[field] + 1 and all(admit[k] == refuse[k] == success[k]
                for k in ("work_limit", "live_limit", "output_limit") if k != field),
                f"{pin}: invalid {resource} boundary")


def validate_reference_dimensions(ref, row, source, pin):
    vectors = {"shape", "tile_extents", "tile_starts"}
    dimensions = REFERENCE_DIMENSIONS.get(source, set())
    require(ref.keys() == REFERENCE_FIELDS | dimensions and
            all(unsigned(ref[k]) for k in dimensions - vectors) and
            all(isinstance(ref[k], list) and len(ref[k]) == 3 and all(map(unsigned, ref[k]))
                for k in dimensions & vectors), f"{pin}: invalid reference dimensions")
    size = ref["size"]
    output = row["result"]["format"]
    word_bytes = SIZE_T_BYTES[row["success"]["live_limit"]]
    required = ref["reference_bytes"]
    if source in {"linear_grid", "spectral_grid", "tensor_grid", "discrete_grid"}:
        require(row["inputs"][0]["layout"][:1] == [size], f"{pin}: reference size differs from operand layout")
    if source == "counts":
        # counts.c reports active uint32_t words, a size_t per dense value,
        # and either an interval (two doubles) or a uint32_t result field.
        words = size // 32 + 4
        interval = output == "scalar.interval@1"
        values = 2 if len(row["inputs"]) == 2 or interval else 1
        require(ref["dense_words"] == words, f"{pin}: invalid reference dimensions")
        for operand, side in zip(row["inputs"], ("terms_left", "terms_right")):
            # The sparse representation exposes the term count; the legacy
            # representation leaves that layout field at zero.
            if operand["format"] == "count.dyadic_sparse@1" and operand["layout"][:1] != [0]:
                require(operand["layout"][:1] == [ref[side]], f"{pin}: reference terms differ from operand layout")
        require(required == values * (4 * words + word_bytes) + (16 if interval else 4),
                f"{pin}: invalid reference payload")
    elif source == "linear_grid":
        entries = 1 if output.startswith("scalar.") else size if output.startswith("vector.") else size * size
        require(ref["checked_entries"] == entries, f"{pin}: invalid reference dimensions")
        require(required == word_bytes + 8 * entries, f"{pin}: invalid reference payload")
    elif source == "spectral_grid":
        entries = 1 if output.startswith("scalar.") else 1 << size
        require(ref["entries_checked"] == entries, f"{pin}: invalid reference dimensions")
        require(required == 8 * entries, f"{pin}: invalid reference payload")
    elif source == "tensor_grid":
        require(ref["grid_points"] == 1 << size, f"{pin}: invalid reference dimensions")
    elif source == "discrete_grid":
        assignments = 6 ** (size // 2) * 2 ** (size % 2) if ref["axis"] == "chain_axes" else 1 << size
        require(ref["axes"] == size and ref["assignments"] == assignments, f"{pin}: invalid reference dimensions")


def validate_grid(pin, design, data, registration, budget, clock):
    measurements, refs = data["observations"], data["references"]
    for rows, field in ((measurements, "variant"), (refs, "scale")):
        # Native grids publish each list in generator order. Sorting here
        # would hide a label swap on a context or fixed-width fixture.
        require(tuple(r[field] for r in rows) == SCALES,
                f"{pin}: incomplete or reordered scale grid")
    signatures = {tuple((v["format"], v["domain"], v["guarantee"])
                        for v in [*row["inputs"], row["result"]]) for row in measurements}
    guarantee = {"exact": 0, "enclosed": 1}[registration["guarantee"]]
    require(len(signatures) == 1 and measurements[0]["result"]["guarantee"] == guarantee,
            f"{pin}: grid domain or guarantee changed")
    require(not data["receipts"], f"{pin}: misplaced oracle receipt")
    for point, ref in zip(measurements, refs):
        require(ref["pin"] == pin and ref["statistics"] == series(ref, clock), f"{pin}: bad reference record")
        check_reference(pin, design, ref, SCALES)
        trial = ref["memory_trial"]
        required = ref["reference_bytes"]
        require(trial.keys() == {"executed", "duration_ns", "limit", "bytes"} and
                unsigned(required) and required > 0 and unsigned(trial["duration_ns"]) and
                unsigned(trial["limit"]) and trial["limit"] == budget["bytes"] and
                unsigned(trial["bytes"]) and trial["bytes"] == required and
                trial["executed"] is (required <= trial["limit"]) and
                (trial["executed"] or trial["duration_ns"] == 0), f"{pin}: reference admission")
        validate_reference_dimensions(ref, point, design["grid"], pin)


def validate_oracles(pin, data, contract):
    measurements = data["observations"]
    require(not data["references"] and all(r["variant"] == "" for r in measurements) and
            contract in data["receipts"], f"{pin}: missing independent oracle receipt")
    domains = {(tuple(v["domain"] for v in r["inputs"]), r["result"]["domain"]) for r in measurements}
    seen = set()
    for receipt in data["receipts"]:
        require(receipt.keys() == contract.keys() and receipt["ctest"] == contract["ctest"] and
                isinstance(receipt["case"], str) and re.fullmatch("[a-z0-9-]+", receipt["case"]) and
                unsigned(receipt["checks"]) and receipt["checks"] > 0 and
                isinstance(receipt["operand_domains"], list) and all(map(unsigned, receipt["operand_domains"])) and
                unsigned(receipt["result_domain"]), f"{pin}: invalid oracle receipt")
        signature = (tuple(receipt["operand_domains"]), receipt["result_domain"])
        require(signature in domains, f"{pin}: no measurement matches the oracle domains")
        require((receipt["case"], signature) not in seen, f"{pin}: duplicate oracle receipt")
        seen.add((receipt["case"], signature))


def validate(report, generating=False):
    library = report.get("provenance", {}).get("library")
    require(library == "static" or isinstance(library, str) and re.fullmatch("[0-9a-f]{64}", library),
            "missing library identity")
    require(report["schema"] == SCHEMA and report["work_model"] in ("mesh.work.v1", "mesh.work.v2") and report["precise"] is True,
            "incorrect report type or measurement policy")
    timing_profile = report.get("timing_profile")
    require("timing_profile" not in report or isinstance(timing_profile, str)
            and timing_profile in REGISTRATION_TIMING_PROFILES, "invalid timing profile")
    v2 = report["work_model"] == "mesh.work.v2"
    require(report.get("work_policy") in (("guaranteed", "incremental") if v2 else (None,)),
            "incorrect work policy")
    validate_identity(report)
    selection = report["selection"]
    require((set(selection) == {"owner", "operation"} or
             set(selection) == {"owner", "operation", "pins"} and isinstance(selection["pins"], list)) and
            set(report["budget"]) == {"work", "bytes", "output", "time_ns"} and
            all(unsigned(v) and v > 0 for v in report["budget"].values()), "invalid selection or limits")
    selected = select(**selection)
    groups = programs(selected)
    sources = defaultdict(set)
    for source, pins in groups.items():
        for pin in pins:
            sources[pin].add(source)
    require(len(GRIDS) == sum(map(len, GRID_OWNERS.values())), "duplicate grid owner")
    designs = catalogue(select(), GRIDS)
    records = report["registrations"]
    require(records.keys() == selected.keys() and report["binaries"].keys() == groups.keys(),
            "incomplete pin or binary coverage")
    for source, binary in report["binaries"].items():
        require(re.fullmatch("[0-9a-f]{64}", binary["sha256"]), f"{source}: invalid binary fingerprint")
        validate_clock(source, binary["clock"], timing_profile)
        if source in GRID_OWNERS:
            phases = binary["phases"]
            require(set(phases) == {"imports", "reads", "routed"} and
                    all(len(pair) == 2 and all(map(unsigned, pair)) and (pair[0] or not pair[1])
                        for pair in phases.values()) and
                    phases["imports"][0] > 0, f"{source}: invalid phase totals")
    total = dict(observations=0, references=0, fixed={"ok": 0, BUDGET: 0})
    diagnostics = set()
    machine_widths = set()
    for pin, registration in selected.items():
        record = records[pin]
        if generating:
            record["design"] = designs[pin]
        require(record["design"] == designs[pin], f"{pin}: comparison contract drift")
        require(record["registration"] == registration, f"{pin}: contract drift")
        require(record["sources"].keys() == sources[pin], f"{pin}: incomplete source coverage")
        contract = registration["contract_evidence"]
        for source, data in record["sources"].items():
            clock = report["binaries"][source]["clock"]
            measurements = data["observations"]
            require(measurements and len({r["shape"] for r in measurements}) == len(measurements),
                    f"{pin}: missing or duplicate observation in {source}")
            for row in measurements:
                require(row.get("work_policy") == report.get("work_policy") and
                        row["work_model"] == report["work_model"],
                        f"{pin}: mixed work accounting")
                validate_measurement(row, registration, report["budget"], clock)
                diagnostics.add("reserved_units" in row["success"])
                machine_widths.add(row["success"]["work_limit"])
                total["observations"] += 1
                total["fixed"][row["fixed"]["status"]] += 1
            if source == designs[pin]["grid"]:
                validate_grid(pin, designs[pin], data, registration, report["budget"], clock)
                total["references"] += len(data["references"])
            else:
                validate_oracles(pin, data, contract)
    require(len(diagnostics) == 1, "mixed legacy and instrumented trials")
    require(len(machine_widths) == 1, "mixed platform word sizes")
    analysis = analyze(records, SCALES, report["budget"], report["binaries"])
    if generating:
        report["analysis"] = analysis
    else:
        require(report["analysis"] == analysis, "inconsistent pin, budget or grid summary")
    return total
