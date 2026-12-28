"""Validate instrumented observations before publishing a report."""
from datetime import datetime, timezone
import hashlib
import json
import os
from pathlib import Path
import platform
from statistics import median
import subprocess
import tempfile


REGISTRATION_TIMING_PROFILES = {
    "quick": (50_000, 4096),
    "standard": (1_000_000, 131_072),
    "precise": (5_000_000, 524_288),
    "release": (10_000_000, 1_048_576),
}


def native_environment(**controls):
    """Only the current invocation may select fixtures, budgets or instrumentation."""
    env = {key: value for key, value in os.environ.items() if not key.startswith("MESH_BENCH_")}
    env.update(controls)
    return env


def fingerprint(path):
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1 << 20), b""):
            digest.update(block)
    return digest.hexdigest()


def provenance(binary, command):
    def git(*args):
        try:
            return subprocess.check_output(["git", *args], cwd=Path(__file__).resolve().parents[2],
                                           stderr=subprocess.DEVNULL, text=True).strip()
        except (OSError, subprocess.CalledProcessError):
            return None

    status = git("status", "--porcelain")
    return dict(utc=datetime.now(timezone.utc).isoformat(), runner_revision=git("rev-parse", "HEAD"),
                revision=os.getenv("MESH_BENCH_REVISION"),
                dirty={"0": False, "1": True}.get(os.getenv("MESH_BENCH_DIRTY")),
                runner_dirty=None if status is None else bool(status), command=command,
                binary_sha256=fingerprint(binary),
                build=os.getenv("MESH_BENCH_BUILD", "unspecified"),
                machine=platform.machine(), processor=platform.processor(), cpus=os.cpu_count(),
                affinity=sorted(os.sched_getaffinity(0)) if hasattr(os, "sched_getaffinity") else None,
                python=platform.python_version())


def publish(path, report):
    path.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(dir=path.parent, delete=False, mode="w", encoding="utf-8") as f:
        temporary = Path(f.name)
        try:
            json.dump(report, f, indent=2, allow_nan=False)
            f.write("\n")
            f.close()
            temporary.replace(path)
        finally:
            if temporary.exists():
                temporary.unlink()


def check_series(item, row, clock, key):
    name = key[2]
    phased = (name.startswith(("setup_", "queries_")) or
              row["timing"] == "phases" and name.startswith(("direct_", "routed_")))
    counts = item["iterations"]
    if (item["mode"] != ("phase" if phased else "batched") or len(counts) != 7
            or any(type(n) is not int or not 1 <= n <= 4096 or n & (n - 1) for n in counts)
            or len(set(counts)) != 1 or (not clock["precise"] and counts[0] != 1)):
        raise ValueError(f"unexpected timer mode or batch sizes for {key}")


def measurements(path, groups, precise):
    rows = iter(path.read_text(encoding="utf-8").splitlines())
    clock = json.loads(next(rows, "{}"))
    if (clock.get("type") != "clock" or not clock.get("clock") or clock["resolution_ns"] <= 0
            or clock["read_overhead_ns"] < 0 or clock["precise"] is not precise):
        raise ValueError("missing or inconsistent timing metadata")
    required = {(i, index, k) for i, g in groups.items() for index, row in enumerate(g["cases"])
                for k in row if k.endswith("_us") and k != "construction_us"}
    metrics = []
    for line in rows:
        item = json.loads(line)
        identifier, index, name = item["id"], item["row"], item["name"]
        group = groups[identifier]
        if item["type"] != "metric" or type(index) is not int or not 0 <= index < len(group["cases"]):
            raise ValueError(f"invalid raw metric {item}")
        row = group["cases"][index]
        if row["timing"] == "checked_trial" and name in ("structured_us", "explicit_us"):
            name = row["references"][int(name == "explicit_us")] + "_us"
        key = identifier, index, name
        if key not in required:
            raise ValueError(f"unexpected raw measurement {key}")
        required.remove(key)
        check_series(item, row, clock, key)
        times, batches = item["elapsed_ns"], item["iterations"]
        if (len(times) != 7 or len(batches) != 7 or any(type(t) is not int or t < 0 for t in times)
                or any(type(n) is not int or not 1 <= n <= 4096 for n in batches)):
            raise ValueError(f"invalid samples for {key}")
        values = [t / n for t, n in zip(times, batches)]
        center = median(values)
        for field, observation in zip(("minimum", "median", "maximum"), (min(values), center, max(values))):
            if abs(row[name][field] * 1000 - observation) > 0.501:
                raise ValueError(f"raw {field} inconsistent with {key}")
        floor = max(clock["resolution_ns"], clock["read_overhead_ns"])
        phase = item["mode"] == "phase"
        metrics.append(dict(item, name=name, median_ns=center,
                            mad_ns=median(abs(t - center) for t in values),
                            near_clock_floor=(center if phase else median(times)) <= 10 * floor))
    if required:
        raise ValueError(f"missing {len(required)} raw metrics including {min(required)}")
    return dict(clock=clock, metrics=metrics)
