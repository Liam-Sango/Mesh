"""Linux affinity, load monitoring and independent timing controls for captures."""
from array import array
from contextlib import contextmanager
from functools import partial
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
LOCAL_CEILING = 20.0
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


def select_cpu(cpu=None):
    """Choose a permitted logical CPU on the quietest observed physical core."""
    if sys.platform != "linux" or not hasattr(os, "sched_getaffinity"):
        raise ValueError("guarded benchmark captures require Linux CPU affinity")
    allowed = os.sched_getaffinity(0)
    if cpu is None:
        before = cpu_ticks()
        time.sleep(SAMPLE_INTERVAL)
        after = cpu_ticks()

        def core_load(candidate):
            cpus = [candidate, *thread_siblings(candidate, after)]
            loads = [percent_busy(before, after, f"cpu{lane}") for lane in cpus]
            # Prefer a quiet whole core and use high CPU IDs to break ties.
            return max(load if load is not None else math.inf for load in loads), -candidate

        return min(allowed, key=core_load)
    if type(cpu) is not int or cpu not in allowed:
        raise ValueError(f"CPU {cpu} is outside the allowed affinity mask {sorted(allowed)}")
    return cpu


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


def load_reasons(sample, siblings, cpu_ceiling, local_ceiling):
    reasons = []

    def unavailable(value):
        return type(value) not in (int, float) or not 0 <= value <= 100

    host = sample.get("host_busy_pct")
    if unavailable(host):
        reasons.append("host_load_unavailable")
    elif host > cpu_ceiling:
        reasons.append("host_cpu_ceiling")
    if unavailable(sample.get("cpu_busy_pct")):
        reasons.append("cpu_load_unavailable")
    peers = sample.get("sibling_busy_pct", {})
    for peer in siblings:
        value = peers.get(str(peer))
        if unavailable(value):
            reasons.append("sibling_load_unavailable")
        elif value > local_ceiling:
            reasons.append("sibling_cpu_ceiling")
    return reasons


def run_guarded(command, env, cpu, log_path, *, cpu_ceiling=CPU_CEILING, idle_wait=IDLE_WAIT,
                sample_interval=SAMPLE_INTERVAL, local_ceiling=LOCAL_CEILING, timeout=None, cwd=None):
    """Run one capture with a bounded idle gate and a whole-command CPU monitor."""
    cpu = select_cpu(cpu)
    for name, value, lower, upper in (
        ("CPU ceiling", cpu_ceiling, 0, CPU_CEILING), ("local CPU ceiling", local_ceiling, 0, 100),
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
            prior_ticks = cpu_ticks()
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
                # A short final interval can contain no ticks for a lane.
                # Extend that observation once instead of ignoring the gap.
                if process.returncode is not None and any(
                        percent_busy(prior_ticks, ticks, f"cpu{lane}") is None
                        for lane in (cpu, *siblings)):
                    time.sleep(min(sample_interval, 0.05))
                    ticks = cpu_ticks()
                sample = load_sample(prior_ticks, ticks, cpu, siblings, elapsed)
                record["telemetry"].append(sample)
                reasons.extend(load_reasons(sample, siblings, cpu_ceiling, local_ceiling))
                if timeout is not None and elapsed >= timeout:
                    reasons.append("capture_timeout")
                if reasons or process.returncode is not None:
                    break
                prior_ticks = ticks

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
        except (OSError, ValueError) as error:
            reasons.append("isolation_error")
            record["error"] = str(error)
        finally:
            if process is not None and process.returncode is None:
                kill_group(process)
                record["returncode"] = process.wait()

    record["valid"] = not reasons
    return record


def telemetry_median(record, key, *, positive=False, maximum=math.inf):
    values = [sample.get(key) for sample in record.get("telemetry", [])]
    if any(value is not None and (type(value) not in (int, float) or
                                  not math.isfinite(value) or not 0 <= value <= maximum or
                                  (positive and value == 0)) for value in values):
        raise ValueError("invalid telemetry")
    observed = [value for value in values if value is not None]
    return median(observed) if observed else None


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
        for record in (a, b):
            limits = record.get("limits", {})
            for sample in record.get("telemetry", []):
                reasons.update(load_reasons(sample, record.get("siblings", []),
                                            limits.get("cpu_ceiling", CPU_CEILING),
                                            limits.get("local_ceiling", LOCAL_CEILING)))
        host_a, host_b = (telemetry_median(record, "host_busy_pct", maximum=100) for record in (a, b))
        if host_a is None or host_b is None:
            reasons.add("pair_host_load_missing")
        elif abs(host_a - host_b) > HOST_LOAD_DRIFT:
            reasons.add("pair_host_load_drift")
        freq_a, freq_b = (telemetry_median(record, "frequency_khz", positive=True) for record in (a, b))
        if (freq_a is None) != (freq_b is None):
            reasons.add("pair_frequency_availability_mismatch")
        elif freq_a is not None and max(freq_a, freq_b) > min(freq_a, freq_b) * (1 + FREQUENCY_DRIFT):
            reasons.add("pair_frequency_drift")
    except (TypeError, ValueError, AttributeError):
        reasons.add("invalid_telemetry")
    return sorted(reasons)
