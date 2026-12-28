#!/usr/bin/env python3
"""Measure timing bias and slowdown detection under controlled SMT sibling load."""

import argparse
import itertools
import json
import math
import os
from pathlib import Path
import random
import re
from statistics import median, variance
import subprocess
import sys
import tempfile
import time

if __package__ in (None, ""):
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from inventory.catalogue import unique_object
from registrations import inference, isolation
from registrations.controls import publish_new
from reporting.evidence import fingerprint, native_environment, provenance


DUTIES = (0, 5, 10, 20, 30, 50, 75, 100)
WORKLOADS = ("arithmetic", "memory", "allocation", "symbolic", "numerical")
PROFILES = {"smoke": (1, 30), "characterize": (12, 30), "full": (24, 120)}
ARM_ORDERS = tuple(itertools.permutations(("quiet", "loaded", "injected")))
ORDER_SEED = 97841
INJECTED_FACTOR = 130
MIN_BATCHES = 5
MIN_COVERAGE_PCT = 90.0
MIN_TARGET_CPU_PCT = 95.0
VARIANCE_RATIO_LIMIT = 1.25
BIAS_RATIO_LIMIT = 1.05
OTHER_SIBLING_LIMIT = isolation.LOCAL_CEILING
LANE_EXCESS_LIMIT = 15.0
WARMUP_MS = 10
WORKERS = 2
SHA = re.compile(r"[a-f0-9]{16}")


def plan(repeats):
    """Order cells randomly within repeats and balance all six arm orders."""
    cells = list(itertools.product(range(len(WORKLOADS)), DUTIES))
    rng = random.Random(ORDER_SEED)
    trials, schedule = [], []
    for repeat in range(repeats):
        order = list(enumerate(cells))
        rng.shuffle(order)
        for position, (index, (work, duty)) in enumerate(order, 1):
            roles = ARM_ORDERS[(repeat + index) % len(ARM_ORDERS)]
            arms = {}
            for role in roles:
                identifier = len(schedule) + 1
                arms[role] = {"id": identifier}
                schedule.append((identifier, work, 0 if role == "quiet" else duty,
                                 INJECTED_FACTOR if role == "injected" else 100))
            trials.append(dict(repeat=repeat + 1, position=position, workload=WORKLOADS[work],
                               requested_duty_pct=duty, order=list(roles), arms=arms))
    return trials, schedule


def topology(cpu, sibling):
    if sys.platform != "linux" or not hasattr(os, "sched_getaffinity"):
        raise ValueError("the experiment requires Linux CPU affinity")
    allowed = os.sched_getaffinity(0)
    if any(lane is not None and lane not in allowed for lane in (cpu, sibling)):
        raise ValueError("a requested CPU is outside the allowed affinity mask")
    before = isolation.cpu_ticks()
    pairs = [(target, peer) for target in sorted(allowed) if cpu is None or target == cpu
             for peer in isolation.thread_siblings(target, before)
             if peer in allowed and (sibling is None or peer == sibling)]
    if not pairs:
        raise ValueError("no permitted SMT sibling pair matches the requested CPUs")
    if len(pairs) > 1:
        time.sleep(isolation.SAMPLE_INTERVAL)
        after = isolation.cpu_ticks()

        def load(pair):
            target, peer = pair
            lanes = [target, *isolation.thread_siblings(target, after)]
            observed = [isolation.percent_busy(before, after, f"cpu{lane}") for lane in lanes]
            return (max(busy if busy is not None else math.inf for busy in observed), pair)

        pairs.sort(key=load)
    target, peer = pairs[0]
    return dict(cpu=target, sibling_cpu=peer, online_siblings=isolation.thread_siblings(target, before))


def preflight(cpus, ceiling, record, wait):
    """Require room for both fully runnable workers and a quiet physical core."""
    before = isolation.cpu_ticks()
    start = time.monotonic()
    deadline = start + wait
    while True:
        time.sleep(min(isolation.SAMPLE_INTERVAL, max(0, deadline - time.monotonic())))
        after = isolation.cpu_ticks()
        now = time.monotonic()
        sample = isolation.load_sample(before, after, cpus["cpu"], cpus["online_siblings"], now - start)
        online = sum(name != "cpu" for name in after)
        sample["worker_headroom_pct"] = 100 * WORKERS / max(1, online)
        record.append(sample)
        if not isolation.idle_violations(sample, ceiling, OTHER_SIBLING_LIMIT):
            return True
        if now >= deadline:
            return False
        before = after


def capture(binary, cpus, ceiling, duration, schedule, record, source, stdout, stderr):
    """Supervise both workers in one process group and keep the first bad sample."""
    process = None
    reasons = record["reasons"]
    try:
        if not preflight(cpus, ceiling, record["preflight"], isolation.IDLE_WAIT):
            reasons.append("idle_wait_expired")
            return
        # Bound native failure independently of the observed load.
        timeout = len(schedule) * (duration + WARMUP_MS + 20) / 1000 + 30
        before = isolation.cpu_ticks()
        began = time.monotonic()
        process = subprocess.Popen(
            [str(binary), str(os.getpid()), str(cpus["cpu"]), str(cpus["sibling_cpu"]), str(duration)],
            env=native_environment(), start_new_session=True, stdin=source, stdout=stdout, stderr=stderr)
        record["started"] = True
        while True:
            try:
                process.wait(timeout=isolation.SAMPLE_INTERVAL)
            except subprocess.TimeoutExpired:
                pass
            after = isolation.cpu_ticks()
            elapsed = time.monotonic() - began
            lanes = [cpus["cpu"], *cpus["online_siblings"]]
            host = isolation.percent_busy(before, after, "cpu")
            busy = {lane: isolation.percent_busy(before, after, f"cpu{lane}") for lane in lanes}
            # A very short last interval may have no per-lane ticks. Never
            # dilute an observed violation by extending the sample.
            if (process.returncode is not None and (host is None or None in busy.values())
                    and (host is None or host <= ceiling)
                    and not any(busy[lane] is not None and busy[lane] > OTHER_SIBLING_LIMIT
                                for lane in cpus["online_siblings"] if lane != cpus["sibling_cpu"])):
                time.sleep(0.05)
                after = isolation.cpu_ticks()
                elapsed = time.monotonic() - began
            sample = isolation.load_sample(before, after, cpus["cpu"], cpus["online_siblings"], elapsed)
            record["telemetry"].append(sample)
            host = sample["host_busy_pct"]
            if isolation.unavailable_percent(host):
                reasons.append("host_load_unavailable")
            elif host > ceiling:
                reasons.append("host_cpu_ceiling")
            siblings = sample["sibling_busy_pct"]
            if isolation.unavailable_percent(sample["cpu_busy_pct"]) or any(
                    isolation.unavailable_percent(siblings.get(str(lane))) for lane in cpus["online_siblings"]):
                reasons.append("lane_load_unavailable")
            elif any(value > OTHER_SIBLING_LIMIT for lane, value in siblings.items()
                     if lane != str(cpus["sibling_cpu"])):
                reasons.append("unexpected_sibling_load")
            if elapsed >= timeout:
                reasons.append("capture_timeout")
            if process.returncode:
                reasons.append("capture_exit")
            if reasons or process.returncode is not None:
                break
            before = after
    except KeyboardInterrupt:
        reasons.append("interrupted")
    except (OSError, ValueError) as error:
        reasons.append("capture_error")
        record["error"] = str(error)
    finally:
        if process is not None:
            if isolation.kill_group(process):
                record["killed_process_group"] = True
                if not reasons:
                    reasons.append("capture_left_descendants")
            record["returncode"] = process.wait()


def uint(value, minimum=0, maximum=(1 << 64) - 1):
    return type(value) is int and minimum <= value <= maximum


def validate_arm(raw, expected, units, duration):
    identifier, work, duty, factor = expected
    exact = dict(id=identifier, workload=work, duty_pct=duty, units=units * factor // 100,
                 scheduled_ns=(duration + WARMUP_MS) * 1_000_000)
    elapsed = raw.get("elapsed_ns")
    fields = {"type", *exact, "elapsed_ns", "warmup_checksum", "checksum", "target_cpu_ns",
              "target_wall_ns", "sibling_cpu_ns", "sibling_wall_ns", "sibling_busy_ticks",
              "sibling_total_ticks"}
    if (raw.keys() != fields or any(raw[key] != value or not uint(raw[key]) for key, value in exact.items())
            or not isinstance(elapsed, list) or len(elapsed) > 512
            or any(not uint(ns, 1) for ns in elapsed)
            or any(not isinstance(raw.get(key), str) or not SHA.fullmatch(raw[key])
                   for key in ("checksum", "warmup_checksum"))
            or any(not uint(raw.get(key)) for key in ("target_cpu_ns", "sibling_cpu_ns"))
            or not uint(raw.get("target_wall_ns"), 1)
            or not uint(raw.get("sibling_wall_ns"), raw["scheduled_ns"])
            or sum(elapsed) > min(raw["target_wall_ns"], duration * 1_000_000)):
        raise ValueError("invalid native observation")
    busy, total = raw.get("sibling_busy_ticks"), raw.get("sibling_total_ticks")
    if (busy is not None or total is not None) and (not uint(total, 1) or not uint(busy, 0, total)):
        raise ValueError("invalid sibling tick observation")

    observed = 100 * raw["sibling_cpu_ns"] / raw["sibling_wall_ns"]
    target = 100 * raw["target_cpu_ns"] / raw["target_wall_ns"]
    coverage = 100 * sum(elapsed) / (duration * 1_000_000)
    lane = None if total is None else 100 * busy / total
    issues = []
    if len(elapsed) < MIN_BATCHES:
        issues.append("insufficient_batches")
    if coverage < MIN_COVERAGE_PCT:
        issues.append("insufficient_timing_coverage")
    if target < MIN_TARGET_CPU_PCT:
        issues.append("target_descheduled")
    # Process accounting can lead the monotonic clock by a few microseconds.
    if max(target, observed) > 101:
        issues.append("inconsistent_cpu_clocks")
    if abs(observed - duty) > max(2.0, duty * 0.10):
        issues.append("duty_not_realized")
    if lane is None:
        issues.append("sibling_ticks_unavailable")
    elif lane - observed > LANE_EXCESS_LIMIT:
        issues.append("unexpected_sibling_load")
    return dict(raw, realized_sibling_duty_pct=observed, os_sibling_busy_pct=lane,
                target_cpu_pct=target, timing_coverage_pct=coverage,
                mean_elapsed_ns=sum(elapsed) / len(elapsed) if elapsed else None,
                median_elapsed_ns=median(elapsed) if elapsed else None, issues=issues)


def read_trace(stream, duration, schedule, trials, report):
    stream.seek(0)
    calibration = report["calibration"]
    by_id = {arm["id"]: trial["arms"] for trial in trials for arm in trial["arms"].values()}
    role_by_id = {arm["id"]: role for trial in trials for role, arm in trial["arms"].items()}
    next_id = 1
    for line in stream:
        try:
            raw = json.loads(line, object_pairs_hook=unique_object)
            kind = raw["type"]
            if kind == "calibration":
                work = len(calibration)
                if (raw.keys() != {"type", "workload", "units", "trial_units", "trial_ns"}
                        or next_id != 1 or work >= len(WORKLOADS) or raw["workload"] != work
                        or not uint(raw["workload"]) or not uint(raw["units"], 10, 20_000)
                        or raw["units"] % 10 or not uint(raw["trial_units"], 20, 20_000)
                        or not uint(raw["trial_ns"], 1)):
                    raise ValueError("invalid calibration record")
                calibration[WORKLOADS[work]] = raw
            elif kind == "arm":
                if next_id > len(schedule) or len(calibration) != len(WORKLOADS):
                    raise ValueError("unexpected arm")
                expected = schedule[next_id - 1]
                units = calibration[WORKLOADS[expected[1]]]["units"]
                by_id[next_id][role_by_id[next_id]] = validate_arm(raw, expected, units, duration)
                next_id += 1
            elif kind == "complete":
                if (raw.keys() != {"type", "arms", "sibling_checksum"}
                        or next_id != len(schedule) + 1 or report["native_completion"] is not None
                        or not uint(raw["arms"]) or raw["arms"] != len(schedule)
                        or not SHA.fullmatch(raw["sibling_checksum"])):
                    raise ValueError("invalid completion record")
                report["native_completion"] = raw
            else:
                raise ValueError("unexpected native record")
        except (ValueError, KeyError, TypeError) as error:
            report["trace_errors"].append(dict(line=line.rstrip(), error=str(error)))
    report["observed_arms"] = next_id - 1
    if report["trace_errors"] or report["native_completion"] is None:
        report["capture"]["reasons"].append("incomplete_or_invalid_trace")


def metrics(values):
    return dict(n=len(values), median=median(values) if values else None,
                variance=variance(values) if len(values) > 1 else None)


def summarize(rows, repeats):
    summaries = []
    family_size = len(DUTIES) * len(WORKLOADS) * 2
    for workload, duty in itertools.product(WORKLOADS, DUTIES):
        selected = [trial for trial in rows if (trial["workload"], trial["requested_duty_pct"]) == (workload, duty)]
        paired = [(trial["arms"]["quiet"], trial["arms"]["loaded"], trial["arms"]["injected"])
                  for trial in selected]
        complete = [arms for arms in paired if all("issues" in arm for arm in arms)]
        usable = [arms for arms in complete if all(not arm["issues"] for arm in arms)]
        # Bursts may affect fewer than half the batches. Average over each
        # arm's measured work, then take the median of paired ratios.
        quiet, loaded, injected = [[arms[i]["mean_elapsed_ns"] for arms in usable]
                                   for i in range(len(ARM_ORDERS[0]))]
        bias = [b / a for a, b in zip(quiet, loaded)]
        effect = [c / b for b, c in zip(loaded, injected)]
        bias_result = inference.assess(bias, family_size, 1)
        detection = inference.assess(effect, family_size, 1)
        quiet_variance = metrics([math.log(ns) for ns in quiet])["variance"]
        loaded_variance = metrics([math.log(ns) for ns in loaded])["variance"]
        spread = (loaded_variance / quiet_variance) if quiet_variance else None
        lower, upper = bias_result["lower"], bias_result["upper"]
        supports_review = (
            repeats == PROFILES["full"][0] and len(usable) == repeats
            and lower is not None and 1 / BIAS_RATIO_LIMIT < lower <= upper < BIAS_RATIO_LIMIT
            and spread is not None and spread <= VARIANCE_RATIO_LIMIT
            and detection["status"] == "regression"
        )
        summaries.append(dict(
            workload=workload, requested_duty_pct=duty, complete_trials=len(complete),
            usable_trials=len(usable), quiet_ns=metrics(quiet), loaded_ns=metrics(loaded),
            injected_ns=metrics(injected), quiet_log_time_variance=quiet_variance,
            loaded_log_time_variance=loaded_variance, loaded_to_quiet_log_variance_ratio=spread,
            paired_log_ratio_variance=metrics([math.log(ratio) for ratio in bias])["variance"],
            realized_sibling_duty_pct={role: metrics(
                [arms[index]["realized_sibling_duty_pct"] for arms in complete])
                for index, role in enumerate(("quiet", "loaded", "injected"))},
            os_sibling_busy_pct={role: metrics(
                [arms[index]["os_sibling_busy_pct"] for arms in complete
                 if arms[index]["os_sibling_busy_pct"] is not None])
                for index, role in enumerate(("quiet", "loaded", "injected"))},
            median_bias_pct=None if not bias else (bias_result["median_ratio"] - 1) * 100,
            bias_inference=bias_result, injected_inference=detection,
            injected_trials_above_margin=sum(ratio > inference.THRESHOLD for ratio in effect),
            supports_host_specific_followup=supports_review,
        ))
    return summaries


def recommendation(summaries, completed):
    supported = []
    for duty in DUTIES:
        rows = [row for row in summaries if row["requested_duty_pct"] == duty]
        if (not completed or {row["workload"] for row in rows} != set(WORKLOADS)
                or not all(row["supports_host_specific_followup"] for row in rows)):
            break
        supported.append(duty)
    return dict(status="retain_existing_guard", supported_duties_for_host_specific_followup_pct=supported,
                existing_sibling_ceiling_pct=isolation.LOCAL_CEILING,
                review_candidates_pct=[duty for duty in supported if duty > isolation.LOCAL_CEILING])


def run(binary, profile, cpu, sibling, ceiling, command):
    repeats, duration = PROFILES[profile]
    trials, schedule = plan(repeats)
    if not math.isfinite(ceiling) or not 0 < ceiling <= isolation.CPU_CEILING:
        raise ValueError("invalid host CPU ceiling")
    guard = dict(started=False, killed_process_group=False, returncode=None, reasons=[],
                 preflight=[], telemetry=[])
    report = dict(schema_version=1, status="aborted", profile=profile, provenance=None, topology=None,
                  parameters=dict(repeats=repeats, order_seed=ORDER_SEED, duties_pct=list(DUTIES),
                                  duration_ms=duration, warmup_ms=WARMUP_MS,
                                  arm_endpoint="mean_elapsed_ns", minimum_timing_coverage_pct=MIN_COVERAGE_PCT,
                                  minimum_target_cpu_pct=MIN_TARGET_CPU_PCT,
                                  injection_work_pct=INJECTED_FACTOR - 100, host_ceiling_pct=ceiling,
                                  host_sample_interval_s=isolation.SAMPLE_INTERVAL,
                                  preflight_reserved_workers=WORKERS, review_bias_ratio=BIAS_RATIO_LIMIT,
                                  review_variance_ratio=VARIANCE_RATIO_LIMIT),
                  capture=guard, calibration={}, native_completion=None, observed_arms=0,
                  trace_errors=[], native_stderr="", trials=trials)
    try:
        report["provenance"] = provenance(binary, command)
        report["topology"] = topology(cpu, sibling)
        with tempfile.TemporaryFile(mode="w+", encoding="utf-8") as source, \
                tempfile.TemporaryFile(mode="w+", encoding="utf-8", errors="replace") as stdout, \
                tempfile.TemporaryFile(mode="w+", encoding="utf-8", errors="replace") as stderr:
            for arm in schedule:
                source.write(" ".join(map(str, arm)) + "\n")
            source.seek(0)
            capture(binary, report["topology"], ceiling, duration, schedule, guard, source, stdout, stderr)
            stderr.seek(0)
            report["native_stderr"] = stderr.read()
            if guard["started"]:
                read_trace(stdout, duration, schedule, trials, report)
        if fingerprint(binary) != report["provenance"]["binary_sha256"]:
            guard["reasons"].append("binary_changed")
    except KeyboardInterrupt:
        guard["reasons"].append("interrupted")
    except (OSError, ValueError) as error:
        guard["reasons"].append("configuration_error")
        guard["error"] = str(error)
    if not guard["reasons"]:
        report["status"] = "completed"
    report["summary"] = summarize(trials, repeats)
    report["recommendation"] = recommendation(report["summary"], report["status"] == "completed")
    return report


def main(argv=None):
    args = sys.argv[1:] if argv is None else argv
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", type=Path, required=True)
    parser.add_argument("--json", type=Path, required=True, help="unique destination for raw evidence")
    parser.add_argument("--profile", choices=PROFILES, default="smoke")
    parser.add_argument("--cpu", type=int)
    parser.add_argument("--sibling-cpu", type=int)
    parser.add_argument("--cpu-ceiling", type=float, default=isolation.CPU_CEILING)
    options = parser.parse_args(args)
    if os.path.lexists(options.json):
        parser.error("--json must name a new file")
    try:
        report = run(options.binary.resolve(), options.profile, options.cpu, options.sibling_cpu,
                     options.cpu_ceiling, [str(Path(__file__)), *args])
        publish_new(options.json, report)
    except (OSError, ValueError) as error:
        parser.exit(2, f"sibling interference: {error}\n")
    if report["status"] == "aborted":
        reasons = ", ".join(report["capture"]["reasons"])
        parser.exit(2, f"sibling interference aborted ({reasons}), see {options.json}\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
