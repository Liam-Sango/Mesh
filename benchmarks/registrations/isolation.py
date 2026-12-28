"""Linux affinity, load monitoring and independent timing controls for captures."""
from array import array
from contextlib import contextmanager
from functools import partial
from hashlib import sha256
import math
import os
from pathlib import Path
import random
import signal
from statistics import median
import subprocess
import sys
import time


CPU_CEILING = 70.0
IDLE_WAIT = 10.0
SAMPLE_INTERVAL = 0.25
CORE_PROFILE_INTERVALS = 5
LOCAL_CEILING = 20.0
WINDOWS_ENV = "MESH_BENCH_WINDOWS"
# One moderately shifted control can be noisy. Reject a broad shift or a
# severe shift in a single control. Compare to the faster of both medians
# so a pair's classification does not depend on its execution order.
CONTROL_DRIFT = 0.15
SINGLE_CONTROL_DRIFT = 0.30
CONTROL_BATCHES = 5
HOST_LOAD_DRIFT = 20.0
FREQUENCY_DRIFT = 0.25
CONTROL_NAMES = ("arithmetic_ns", "memory_copy_ns", "allocation_ns",
                 "floating_point_ns", "pointer_chase_ns")
CPU_SYSFS = Path("/sys/devices/system/cpu")


def select_cpu(cpu=None, *, profile=None):
    """Choose a permitted logical CPU on the quietest observed physical core."""
    if sys.platform != "linux" or not hasattr(os, "sched_getaffinity"):
        raise ValueError("guarded benchmark captures require Linux CPU affinity")
    allowed = os.sched_getaffinity(0)
    if cpu is None:
        return profile_cores(allowed, profile)
    if type(cpu) is not int or cpu not in allowed:
        raise ValueError(f"CPU {cpu} is outside the allowed affinity mask {sorted(allowed)}")
    return cpu


def profile_cores(allowed, profile):
    previous = cpu_ticks()
    remaining = set(allowed)
    cores = []
    while remaining:
        lane = min(remaining)
        lanes = sorted([lane, *thread_siblings(lane, previous)])
        candidates = sorted(remaining.intersection(lanes))
        cores.append(dict(lanes=lanes, allowed=candidates, busy_pct=[],
                          lane_busy_pct={str(lane): [] for lane in lanes}))
        remaining.difference_update(candidates)

    host_loads = []
    for _ in range(CORE_PROFILE_INTERVALS):
        time.sleep(SAMPLE_INTERVAL)
        current = cpu_ticks()
        host_loads.append(percent_busy(previous, current, "cpu"))
        for core in cores:
            loads = []
            for label, readings in core["lane_busy_pct"].items():
                load = percent_busy(previous, current, f"cpu{label}")
                readings.append(load)
                loads.append(load)
            core["busy_pct"].append(None if None in loads else max(loads))
        previous = current

    def score(loads):
        if None in loads:
            return (math.inf,) * 3
        return median(loads), sum(loads) / len(loads), max(loads)

    # Give recurring load more weight than an isolated peak. High CPU IDs
    # break exact ties, and a missing reading always ranks last.
    for core in cores:
        core["preferred_cpu"] = min(core["allowed"], key=lambda lane: (
            *score(core["lane_busy_pct"][str(lane)]), -lane))
    cores.sort(key=lambda core: (*score(core["busy_pct"]), -core["preferred_cpu"]))
    selected = cores[0]["preferred_cpu"] if cores and None not in cores[0]["busy_pct"] else None
    if profile is not None:
        profile.update(sample_interval=SAMPLE_INTERVAL, host_busy_pct=host_loads,
                       selected_cpu=selected, cores=cores)
    if selected is None:
        raise ValueError("no allowed physical core has complete load telemetry")
    return selected


@contextmanager
def affinity(cpu):
    original = os.sched_getaffinity(0)
    os.sched_setaffinity(0, {cpu})
    try:
        yield
    finally:
        os.sched_setaffinity(0, original)


def thread_siblings(cpu, online=None):
    path = CPU_SYSFS / f"cpu{cpu}" / "topology" / "thread_siblings_list"
    siblings = set()
    for part in path.read_text().strip().split(","):
        first, separator, last = part.partition("-")
        siblings.update(range(int(first), 1 + int(last if separator else first)))
    if cpu not in siblings:
        raise ValueError("selected CPU missing from thread sibling list")
    # A sibling outside our cpuset can still share the physical core.
    if online is None:
        online = cpu_ticks()
    return sorted(sibling for sibling in siblings - {cpu} if f"cpu{sibling}" in online)


def cpu_ticks():
    result = {}
    with Path("/proc/stat").open() as stream:
        for line in stream:
            label, *fields = line.split()
            if not label.startswith("cpu"):
                break
            # Guest ticks are already included in user and nice.
            ticks = list(map(int, fields[:8]))
            total = sum(ticks)
            result[label] = (total - sum(ticks[3:5]), total)
    return result


def percent_busy(before, after, label):
    if label not in before or label not in after:
        return None
    busy = after[label][0] - before[label][0]
    total = after[label][1] - before[label][1]
    return 100 * busy / total if total > 0 and 0 <= busy <= total else None


def frequency_khz(cpu):
    try:
        value = int((CPU_SYSFS / f"cpu{cpu}" / "cpufreq" / "scaling_cur_freq").read_text())
        return value if value > 0 else None
    except (OSError, ValueError):
        return None


def load_sample(before, after, cpu, siblings, elapsed):
    return dict(elapsed_seconds=elapsed, host_busy_pct=percent_busy(before, after, "cpu"),
                cpu_busy_pct=percent_busy(before, after, f"cpu{cpu}"),
                sibling_busy_pct={str(peer): percent_busy(before, after, f"cpu{peer}") for peer in siblings},
                frequency_khz=frequency_khz(cpu))


def idle_violations(sample, cpu_ceiling, local_ceiling):
    checks = [(sample["host_busy_pct"], cpu_ceiling - sample["worker_headroom_pct"]),
              (sample["cpu_busy_pct"], local_ceiling)]
    checks.extend((value, local_ceiling) for value in sample["sibling_busy_pct"].values())
    return any(value is None or value > ceiling for value, ceiling in checks)


def idle_samples(cpu, siblings, ceiling, local_ceiling, wait, interval):
    began = time.monotonic()
    deadline = began + wait
    before = cpu_ticks()
    result = []
    while True:
        time.sleep(min(interval, max(0, deadline - time.monotonic())))
        after = cpu_ticks()
        now = time.monotonic()
        sample = load_sample(before, after, cpu, siblings, now - began)
        # /proc/stat's aggregate covers all online CPUs, including those
        # outside our affinity mask. Reserve one fully busy logical CPU.
        online = sum(label != "cpu" for label in after)
        sample["worker_headroom_pct"] = 100 / max(1, online)
        result.append(sample)
        if not idle_violations(sample, ceiling, local_ceiling):
            return result, True
        if now >= deadline:
            return result, False
        before = after


def arithmetic_control():
    value = 1
    for step in range(250_000):
        value = (1_664_525 * value + step + 1_013_904_223) & 0xffffffff
    return value


def memory_copy_control(source, target):
    for _ in range(16):
        target[:] = source


def allocation_control():
    return [bytearray(1024) for _ in range(8192)]


def floating_point_control():
    value = 0.5
    for _ in range(500_000):
        value = value * 0.9999997 + 0.0000001
    return value


def pointer_chase_control(links):
    position = 0
    for _ in range(len(links)):
        position = links[position]
    return position


def pointer_ring(size):
    order = list(range(size))
    random.Random(43871).shuffle(order)
    links = array("I", [0]) * size
    for previous, current in zip(order, order[1:]):
        links[previous] = current
    links[order[-1]] = order[0]
    return links


def measure_controls(cpu):
    """Time five standalone workloads with the capture's affinity."""
    with affinity(cpu):
        source = bytearray(8 * 1024 * 1024)
        target = bytearray(source)
        workloads = (arithmetic_control, partial(memory_copy_control, source, target),
                     allocation_control, floating_point_control,
                     partial(pointer_chase_control, pointer_ring(131_072)))
        results = {name: [] for name in CONTROL_NAMES}
        for work in workloads:
            work()
        for _ in range(CONTROL_BATCHES):
            for name, work in zip(CONTROL_NAMES, workloads):
                start = time.perf_counter_ns()
                result = work()
                results[name].append(time.perf_counter_ns() - start)
                # In particular, free the allocation control's blocks outside timing.
                del result
    return results


def kill_group(process):
    try:
        os.killpg(process.pid, signal.SIGKILL)
    except ProcessLookupError:
        return False
    return True


def control_drift(left, right):
    reasons = []
    moderate = []
    severe = []
    for name in CONTROL_NAMES:
        vectors = [entry.get(name) for entry in (left, right)]
        if any(not isinstance(samples, list) or len(samples) != CONTROL_BATCHES or
               any(type(ns) is not int or ns <= 0 for ns in samples) for samples in vectors):
            reasons.append(f"{name}_missing")
            continue
        a, b = (median(samples) for samples in vectors)
        if max(a, b) > min(a, b) * (1 + CONTROL_DRIFT):
            moderate.append(f"{name}_drift")
        if max(a, b) > min(a, b) * (1 + SINGLE_CONTROL_DRIFT):
            severe.append(f"{name}_drift")
    reasons.extend(moderate if len(moderate) >= 2 else severe)
    return reasons


def unavailable_percent(value):
    return type(value) not in (int, float) or not 0 <= value <= 100


def load_reasons(sample, siblings, cpu_ceiling, local_ceiling):
    reasons = []
    host = sample.get("host_busy_pct")
    if unavailable_percent(host):
        reasons.append("host_load_unavailable")
    elif host > cpu_ceiling:
        reasons.append("host_cpu_ceiling")
    if unavailable_percent(sample.get("cpu_busy_pct")):
        reasons.append("cpu_load_unavailable")
    peers = sample.get("sibling_busy_pct", {})
    for peer in siblings:
        value = peers.get(str(peer))
        if unavailable_percent(value):
            reasons.append("sibling_load_unavailable")
        elif value > local_ceiling:
            reasons.append("sibling_cpu_ceiling")
    return reasons


def read_timed_windows(path, record):
    try:
        raw = path.read_bytes()
    except FileNotFoundError:
        return
    record["timed_windows_sha256"] = sha256(raw).hexdigest()
    if not raw:
        return
    if not raw.endswith(b"\n"):
        raise ValueError("timed_windows_invalid")
    windows = []
    for line in raw[:-1].split(b"\n"):
        start, separator, end = line.partition(b" ")
        if not separator or not (start.isdigit() and end.isdigit()) or max(len(start), len(end)) > 20:
            raise ValueError("timed_windows_invalid")
        windows.append([int(start), int(end)])
    record["timed_windows"] = windows
    record["timed_windows_count"] = len(windows)


def check_interval(start, end, previous_end, reason):
    if type(start) is not int or type(end) is not int or not previous_end <= start < end:
        raise ValueError(reason)


def timed_overlaps(windows, telemetry):
    """Measure the intersection of the batch windows and CPU tick intervals."""
    previous_end = 0
    for window in windows:
        if not isinstance(window, list) or len(window) != 2:
            raise ValueError("timed_windows_invalid")
        start, end = window
        check_interval(start, end, previous_end, "timed_windows_invalid")
        previous_end = end

    overlaps = []
    index = previous_end = 0
    for sample in telemetry:
        start, end = sample.get("start_ns"), sample.get("end_ns")
        check_interval(start, end, previous_end, "timed_telemetry_invalid")
        previous_end = end
        overlap = 0
        while index < len(windows):
            window_start, window_end = windows[index]
            if window_start >= end:
                break
            overlap += max(0, min(end, window_end) - max(start, window_start))
            if window_end > end:
                break
            index += 1
        overlaps.append(overlap)
    return overlaps


def timed_interference(record, local_ceiling):
    telemetry = record.get("telemetry", [])
    if record.get("whole_arm_sibling") is True:
        if "timed_windows" in record:
            raise ValueError("timed_windows_invalid")
        if not telemetry:
            raise ValueError("sibling_load_unavailable")
        windows = [[telemetry[0].get("start_ns"), telemetry[-1].get("end_ns")]]
    else:
        windows = record.get("timed_windows")
        if not isinstance(windows, list) or len(windows) != record.get("timed_windows_count"):
            raise ValueError("timed_windows_invalid")
        if not windows:
            raise ValueError("timed_windows_missing")
    overlaps = timed_overlaps(windows, telemetry)
    timed_ns = sum(end - start for start, end in windows)
    covered_ns = sum(overlaps)
    summary = dict(timed_ns=timed_ns, covered_ns=covered_ns,
                   sample_count=sum(bool(ns) for ns in overlaps), siblings={})
    reasons = set()
    if covered_ns != timed_ns:
        reasons.add("timed_windows_uncovered")
    for peer in record.get("siblings", []):
        label = str(peer)
        observed_ns = above_ns = consecutive = longest = 0
        peak = None
        busy_time = 0.0
        previous_end = None
        for sample, overlap in zip(telemetry, overlaps):
            load = sample.get("sibling_busy_pct", {}).get(label)
            if overlap and not unavailable_percent(load):
                observed_ns += overlap
                busy_time += overlap * load
                peak = load if peak is None else max(peak, load)
                if load > local_ceiling:
                    above_ns += overlap
                    consecutive = consecutive + 1 if sample["start_ns"] == previous_end else 1
                    longest = max(longest, consecutive)
                    previous_end = sample["end_ns"]
                    continue
            consecutive = 0
        busy = busy_time / observed_ns if observed_ns == timed_ns else None
        summary["siblings"][label] = dict(observed_ns=observed_ns, busy_pct=busy, peak_pct=peak,
                                          above_ceiling_ns=above_ns, consecutive_samples=longest)
        if observed_ns != covered_ns:
            reasons.add("sibling_load_unavailable")
        if busy is not None and busy > local_ceiling:
            reasons.add("sibling_cpu_ceiling")
        # Allow an isolated moderate spike only when timed cumulative load
        # remains within the original ceiling.
        if longest >= 2:
            reasons.add("sibling_cpu_sustained")
        if peak is not None and peak > 2 * local_ceiling:
            reasons.add("sibling_cpu_severe")
    return overlaps, summary, reasons


def run_guarded(command, env, cpu, log_path, *, cpu_ceiling=CPU_CEILING, idle_wait=IDLE_WAIT,
                sample_interval=SAMPLE_INTERVAL, local_ceiling=LOCAL_CEILING, timeout=None, cwd=None,
                whole_arm_sibling=False):
    """Apply the host ceiling throughout and evaluate sibling load during timed work."""
    cpu = select_cpu(cpu)
    window_setting = (os.environ if env is None else env).get(WINDOWS_ENV)
    if whole_arm_sibling and window_setting is not None:
        raise ValueError("whole-arm sibling scope requires an arm without batch windows")
    assess_siblings = whole_arm_sibling or window_setting is not None
    local_maximum = LOCAL_CEILING if assess_siblings else 100
    for name, value, lower, upper in (
        ("CPU ceiling", cpu_ceiling, 0, CPU_CEILING), ("local CPU ceiling", local_ceiling, 0, local_maximum),
        ("idle wait", idle_wait, 0, math.inf), ("sample interval", sample_interval, 0, math.inf),
    ):
        if not math.isfinite(value) or not lower < value <= upper:
            raise ValueError(f"invalid {name}")
    if timeout is not None and (not math.isfinite(timeout) or timeout <= 0):
        raise ValueError("invalid capture timeout")

    path = Path(log_path)
    record = dict(valid=False, reasons=[], returncode=None, started=False, cpu=cpu,
                  siblings=[], idle=[], telemetry=[], controls={}, log=str(path),
                  elapsed_seconds=None, limits=dict(cpu_ceiling=cpu_ceiling, idle_wait=idle_wait,
                                                     sample_interval=sample_interval,
                                                     local_ceiling=local_ceiling, timeout=timeout))
    if window_setting is not None:
        record.update(timed_windows=[], timed_windows_count=0, timed_windows_sha256=None,
                      sibling_interference=None)
    if whole_arm_sibling:
        record.update(whole_arm_sibling=True, sibling_interference=None)
    reasons = record["reasons"]
    with path.open("wb") as log:
        process = None
        try:
            siblings = record["siblings"] = thread_siblings(cpu)
            record["idle"], ready = idle_samples(cpu, siblings, cpu_ceiling, local_ceiling,
                                                 idle_wait, sample_interval)
            if not ready:
                reasons.append("idle_wait_expired")
                return record

            record["controls"]["before"] = measure_controls(cpu)
            # Load can change while the controls run. A failed final check
            # invalidates this attempt instead of aging its control readings.
            record["prelaunch"], ready = idle_samples(cpu, siblings, cpu_ceiling, local_ceiling,
                                                      min(idle_wait, sample_interval), sample_interval)
            if not ready:
                reasons.append("prelaunch_load")
                return record
            windows = None
            if window_setting is not None:
                if not window_setting:
                    raise ValueError(f"empty {WINDOWS_ENV}")
                windows = Path(cwd or ".") / window_setting
                windows.touch(exist_ok=False)
            prior_ticks = cpu_ticks()
            prior_ns = time.monotonic_ns()
            began = time.monotonic()
            with affinity(cpu):
                process = subprocess.Popen(command, env=env, cwd=cwd, stdout=log,
                                           stderr=subprocess.STDOUT, start_new_session=True)
            record["started"] = True

            while True:
                remaining = timeout - (time.monotonic() - began) if timeout is not None else math.inf
                try:
                    process.wait(timeout=max(0, min(sample_interval, remaining)))
                except subprocess.TimeoutExpired:
                    pass
                if process.returncode:
                    reasons.append("capture_exit")
                elapsed = time.monotonic() - began
                ticks = cpu_ticks()
                now_ns = time.monotonic_ns()
                # A short final interval can contain no ticks for a lane.
                # Extend only missing readings. Post-exit idle time must not
                # dilute a measured sibling spike or lengthen its overlap.
                if process.returncode is not None:
                    host_load = percent_busy(prior_ticks, ticks, "cpu")
                    missing = [f"cpu{lane}" for lane in (cpu, *siblings)
                               if percent_busy(prior_ticks, ticks, f"cpu{lane}") is None]
                    if missing and (host_load is None or host_load <= cpu_ceiling):
                        time.sleep(min(sample_interval, 0.05))
                        extended = cpu_ticks()
                        for label in missing:
                            if label in extended:
                                ticks[label] = extended[label]
                        extended_host = percent_busy(prior_ticks, extended, "cpu")
                        if extended_host is not None and (host_load is None or extended_host > cpu_ceiling):
                            ticks["cpu"] = extended["cpu"]
                sample = dict(load_sample(prior_ticks, ticks, cpu, siblings, elapsed),
                              start_ns=prior_ns, end_ns=now_ns)
                if assess_siblings:
                    sample["timed_overlap_ns"] = None
                record["telemetry"].append(sample)
                reasons.extend(load_reasons(sample, () if assess_siblings else siblings, cpu_ceiling, local_ceiling))
                if timeout is not None and elapsed >= timeout:
                    reasons.append("capture_timeout")
                if reasons or process.returncode is not None:
                    break
                prior_ticks, prior_ns = ticks, now_ns

            record["elapsed_seconds"] = elapsed
            killed = kill_group(process)
            if killed and not reasons:
                reasons.append("capture_left_descendants")
            record["returncode"] = process.wait()
            if (record["returncode"] and "capture_exit" not in reasons and
                    not (killed and record["returncode"] == -signal.SIGKILL)):
                reasons.append("capture_exit")
            record["controls"]["after"] = measure_controls(cpu)
            reasons.extend(control_drift(record["controls"]["before"], record["controls"]["after"]))
            if assess_siblings:
                try:
                    if windows is not None:
                        read_timed_windows(windows, record)
                    overlaps, summary, timing_reasons = timed_interference(record, local_ceiling)
                    record["sibling_interference"] = summary
                    for sample, overlap in zip(record["telemetry"], overlaps):
                        sample["timed_overlap_ns"] = overlap
                except ValueError as error:
                    timing_reasons = {str(error)}
                if timing_reasons.intersection({"timed_windows_missing", "timed_windows_invalid",
                                                "timed_windows_uncovered", "timed_telemetry_invalid"}):
                    # The sidecar cannot establish that suspicious readings were untimed.
                    for sample in record["telemetry"]:
                        timing_reasons.update(load_reasons(sample, siblings, cpu_ceiling, local_ceiling))
                reasons.extend(sorted(timing_reasons.difference(reasons)))
        except (OSError, ValueError) as error:
            reasons.append("isolation_error")
            record["error"] = str(error)
        finally:
            if process is not None and process.returncode is None:
                kill_group(process)
                record["returncode"] = process.wait()

    record["valid"] = not reasons
    return record


def telemetry_median(record, key, *, overlaps=None, positive=False, maximum=math.inf):
    values = [sample.get(key) for sample in record.get("telemetry", [])]
    if any(value is not None and (type(value) not in (int, float) or
                                  not math.isfinite(value) or not 0 <= value <= maximum or
                                  (positive and value == 0)) for value in values):
        raise ValueError("invalid telemetry")
    if overlaps is None:
        observed = [value for value in values if value is not None]
        return median(observed) if observed else None

    observed = sorted((value, overlap) for value, overlap in zip(values, overlaps) if value is not None and overlap)
    total = sum(weight for _, weight in observed)
    elapsed = 0
    for index, (value, weight) in enumerate(observed):
        elapsed += weight
        if 2 * elapsed > total:
            return value
        if 2 * elapsed == total:
            return (value + observed[index + 1][0]) / 2
    return None


def pair_reasons(a, b):
    """Return symmetric rejection reasons without normalizing measured timings."""
    reasons = set()
    for record in (a, b):
        if (record.get("valid") is not True or record.get("started") is not True or
                record.get("returncode") != 0 or record.get("reasons")):
            reasons.add("invalid_capture")
            reasons.update(record.get("reasons", []))
        controls = record.get("controls", {})
        reasons.update(control_drift(controls.get("before", {}), controls.get("after", {})))

    for field in ("cpu", "siblings", "limits"):
        if field not in a or field not in b or a[field] != b[field]:
            reasons.add(f"pair_{field}_mismatch")
    for endpoint in ("before", "after"):
        reasons.update(f"pair_{reason}" for reason in control_drift(
            a.get("controls", {}).get(endpoint, {}), b.get("controls", {}).get(endpoint, {})))
    try:
        profiles = [("timed_windows" in record, record.get("whole_arm_sibling") is True) for record in (a, b)]
        if profiles[0] != profiles[1]:
            reasons.add("pair_sibling_scope_mismatch")
        overlaps_by_arm = []
        summaries = []
        for record, profile in zip((a, b), profiles):
            limits = record.get("limits", {})
            cpu_ceiling = limits.get("cpu_ceiling", CPU_CEILING)
            local_ceiling = limits.get("local_ceiling", LOCAL_CEILING)
            assess_siblings = any(profile)
            local_maximum = LOCAL_CEILING if assess_siblings else 100
            if not 0 < cpu_ceiling <= CPU_CEILING or not 0 < local_ceiling <= local_maximum:
                raise ValueError("invalid telemetry limits")
            siblings = record.get("siblings", [])
            overlaps = summary = None
            if assess_siblings:
                try:
                    overlaps, summary, timing_reasons = timed_interference(record, local_ceiling)
                    reasons.update(timing_reasons)
                except ValueError as error:
                    reasons.add(str(error))
            verified_windows = summary is not None and summary["covered_ns"] == summary["timed_ns"]
            for sample in record.get("telemetry", []):
                reasons.update(load_reasons(sample, () if verified_windows else siblings, cpu_ceiling, local_ceiling))
            overlaps_by_arm.append(overlaps)
            summaries.append(summary)

        if all(summary is not None for summary in summaries):
            left, right = (summary["siblings"] for summary in summaries)
            drift_limit = min(record.get("limits", {}).get("local_ceiling", LOCAL_CEILING) for record in (a, b)) / 2
            for label in left.keys() & right.keys():
                busy_a, busy_b = left[label]["busy_pct"], right[label]["busy_pct"]
                if busy_a is not None and busy_b is not None and abs(busy_a - busy_b) > drift_limit:
                    reasons.add("pair_sibling_load_drift")

        host_a, host_b = (telemetry_median(record, "host_busy_pct", overlaps=overlaps, maximum=100)
                          for record, overlaps in zip((a, b), overlaps_by_arm))
        if host_a is None or host_b is None:
            reasons.add("pair_host_load_missing")
        elif abs(host_a - host_b) > HOST_LOAD_DRIFT:
            reasons.add("pair_host_load_drift")
        freq_a, freq_b = (telemetry_median(record, "frequency_khz", overlaps=overlaps, positive=True)
                          for record, overlaps in zip((a, b), overlaps_by_arm))
        if (freq_a is None) != (freq_b is None):
            reasons.add("pair_frequency_availability_mismatch")
        elif freq_a is not None and max(freq_a, freq_b) > min(freq_a, freq_b) * (1 + FREQUENCY_DRIFT):
            reasons.add("pair_frequency_drift")
    except (TypeError, ValueError, AttributeError):
        reasons.add("invalid_telemetry")
    return sorted(reasons)
