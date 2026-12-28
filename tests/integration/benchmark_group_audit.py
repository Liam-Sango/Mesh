"""Compare grouped native replays with a complete registration audit.

This checks coverage, deterministic observations and timing instrumentation.
It deliberately makes no performance inference about these captures.
"""
import argparse
from collections import Counter
from pathlib import Path
import subprocess
import sys
import tempfile

BENCHMARKS = Path(__file__).resolve().parents[2] / "benchmarks"
sys.path.insert(0, str(BENCHMARKS))

from inventory.catalogue import require
from registrations.compare_pins import read_report, resource_changes
from registrations.decisions import DEADLINES
from registrations.isolation import read_timed_windows, timed_overlaps
from registrations.qualification import MODELS, check_inventory, check_windows, fixture_counts, groups
from registrations.report import select
from reporting.evidence import native_environment


def audit(binary, directory, policy, size):
    counts = fixture_counts(select())
    full = read_report(directory / (policy + ".json"))
    check_inventory(full, counts)
    require(full["report"].get("work_policy", "v1") == policy, "unexpected audit model")
    checked = Counter()
    with tempfile.TemporaryDirectory() as temp:
        for i, pins in enumerate(groups(counts, size)):
            output = Path(temp) / f"{i}.json"
            windows = output.with_suffix(".windows")
            command = [sys.executable, str(BENCHMARKS / "run.py"), "--binary", str(binary),
                       "--registrations", "--pins", *pins, "--json", str(output)]
            if policy != "v1":
                command.extend(["--work-policy", policy])
            subprocess.run(command, check=True, stdout=subprocess.DEVNULL,
                           env=native_environment(MESH_BENCH_WINDOWS=str(windows)))
            capture = read_report(output)
            check_inventory(capture, {pin: counts[pin] for pin in pins})
            record = {}
            read_timed_windows(windows, record)
            timed_overlaps(record["timed_windows"], [])  # Check chronological, disjoint intervals.
            check_windows(record, capture, windows)
            for key, fixture in capture["fixtures"].items():
                require(full["fixtures"].get(key) == fixture, f"grouped fixture mismatch: {key}")
            require(capture["samples"].keys() <= full["samples"].keys(), "unexpected sample")
            for change in resource_changes([(capture, full)]):
                require(change["fields"].keys() <= DEADLINES, f"grouped resource mismatch: {change}")
            checked.update(capture["samples"].keys())
    require(checked == Counter(full["samples"].keys()), "incomplete or repeated measurements")
    print(policy, len(counts), "registrations,", len(full["fixtures"]), "fixtures,",
          len(checked) - len(full["fixtures"]), "references,", 7 * len(checked), "windows", flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    parser.add_argument("audit", type=Path)
    parser.add_argument("--group-size", type=int, default=32)
    args = parser.parse_args()
    require(1 <= args.group_size < 394, "use at least two groups")
    for model in MODELS:
        audit(args.binary, args.audit, model, args.group_size)
