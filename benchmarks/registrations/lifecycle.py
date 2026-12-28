"""Run each scale grid with real v2 contexts, including imports and teardown."""
import argparse
from collections import defaultdict
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

if __package__ in (None, ""):
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from inventory.catalogue import require
from registrations.report import GRID_OWNERS, programs, select, library_identity
from reporting.evidence import provenance, publish


def measure(executable, pins, policy, sidecar):
    env = dict(os.environ, MESH_BENCH_LIFECYCLE=policy, MESH_BENCH_PINS=",".join(pins),
               MESH_BENCH_SAMPLES=str(sidecar), MESH_BENCH_PRECISE="0", MESH_BENCH_WORK_POLICY="")
    env.pop("MESH_BENCH_VARIANT", None)
    digest = hashlib.sha256(executable.read_bytes()).hexdigest()
    process = subprocess.run([str(executable)], env=env, text=True, capture_output=True)
    require(digest == hashlib.sha256(executable.read_bytes()).hexdigest(),
            "grid executable changed during capture")
    created, destroyed, calls, phases = [], [], defaultdict(list), []
    for line in process.stdout.splitlines():
        if line.startswith("mesh_created "):
            created.append(int(line.split()[1]))
        elif line.startswith("mesh_destroyed "):
            used, peak, output, direct, scoped = map(int, line.split()[1:])
            destroyed.append(dict(work=used, peak_bytes=peak, emitted_bytes=output,
                                  direct=direct, scoped=scoped))
        elif line.startswith("mesh_application "):
            _, pin, delta = line.split()
            calls[pin].append(int(delta))
        elif line.startswith("mesh_phases "):
            phases.append(json.loads(line.split(" ", 1)[1]))
    missing = sorted(set(pins) - calls.keys())
    complete = (process.returncode == 0 and len(created) == len(destroyed) > 0
                and len(phases) == 1 and not missing and set(calls) == set(pins)
                and all(len(samples) == 3 for samples in calls.values()))
    return dict(complete=complete, exit_code=process.returncode, stderr=process.stderr,
                sha256=digest, missing=missing,
                creation_work=created, contexts=destroyed, calls=calls, phases=phases)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path, help="directory containing mesh_pin_*")
    parser.add_argument("--json", required=True, type=Path)
    args = parser.parse_args()
    directory = args.directory.resolve()
    if args.json.name.startswith("mesh_pin_"):
        parser.error("refusing to replace a fixture binary")
    library = library_identity(directory, args.json)
    report = dict(schema="mesh.grid-lifecycle.v1", work_model="mesh.work.v2", scope="grid",
                  library=library, provenance=provenance(Path(__file__), sys.argv), policies={})
    groups = programs(select())
    success = True
    with tempfile.TemporaryDirectory() as folder:
        for policy in ("guaranteed", "incremental"):
            rows = report["policies"][policy] = {}
            for source in GRID_OWNERS:
                exe = directory / ("mesh_pin_" + source + (".exe" if os.name == "nt" else ""))
                result = measure(exe, groups[source], policy, Path(folder) / (source + ".jsonl"))
                rows[source] = result
                if not result["complete"]:
                    success = False
                    print(policy, source, result["exit_code"], result["stderr"][:300], flush=True)
            print(policy, sum(len(r["calls"]) for r in rows.values()), "registrations",
                  sum(len(r["contexts"]) for r in rows.values()), "contexts", flush=True)
    require(library == library_identity(directory, args.json), "shared library changed during capture")
    publish(args.json, report)
    return 0 if success else 1


if __name__ == "__main__":
    sys.exit(main())
