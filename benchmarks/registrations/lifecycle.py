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
from registrations.report import GRID_OWNERS, SCALES, programs, select, library_identity
from reporting.evidence import provenance, publish


# These fixtures can select one exact case, including its original preparation.
ISOLATABLE = {
    "fields", "tensor_grid", "spectral_grid", "discrete_grid",
    "linx_direct_grid", "linx_models_grid", "mathx_poly_grid", "mathx_cert_grid",
}
MESH_BUDGET, MESH_RANGE = 4, 5
# MeshResourceKind in mesh.h: capacity limits and derived arithmetic range.
ARITHMETIC_RANGE = 10
CAPACITY_RESOURCES = {*range(1, 9), ARITHMETIC_RANGE}
DIAGNOSTIC = ("status", "resource", "node", "work", "requested", "remaining", "work_limit",
              "available", "direct", "scoped", "opaque", "reserved", "peak_reserved", "released",
              "owned_live_bytes", "broken_proof")


def capture(executable, pins, policy, sidecar, digest, case=None):
    env = dict(os.environ, MESH_BENCH_LIFECYCLE=policy, MESH_BENCH_PINS=",".join(pins),
               MESH_BENCH_SAMPLES=str(sidecar), MESH_BENCH_PRECISE="0", MESH_BENCH_WORK_POLICY="")
    for key in ("MESH_BENCH_VARIANT", "MESH_BENCH_CASE_PIN", "MESH_BENCH_CASE_SCALE"):
        env.pop(key, None)
    if case is not None:
        env.update(MESH_BENCH_CASE_PIN=case[0], MESH_BENCH_CASE_SCALE=case[1])
    process = subprocess.run([str(executable)], env=env, text=True, capture_output=True)
    require(digest == hashlib.sha256(executable.read_bytes()).hexdigest(),
            "grid executable changed during capture")
    created, destroyed, calls, phases, outcomes = [], [], defaultdict(list), [], []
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
        elif line.startswith("mesh_outcome "):
            _, scale, stage, operation, *fields = line.split(" ", 4 + len(DIAGNOSTIC))
            diagnostic = dict(zip(DIAGNOSTIC, map(int, fields[:-1]), strict=True))
            diagnostic["broken_proof"] = bool(diagnostic["broken_proof"])
            outcomes.append(dict(scale=scale, stage=stage, id=operation, phase=fields[-1], **diagnostic))
    return dict(exit_code=process.returncode, stderr=process.stderr, creation_work=created,
                contexts=destroyed, calls=calls, phases=phases, outcomes=outcomes)


def balanced_contexts(run):
    return all(ctx["work"] == ctx["direct"] + ctx["scoped"] for ctx in run["contexts"])


def balanced(run):
    return (run["exit_code"] == 0 and len(run["creation_work"]) == len(run["contexts"]) > 0
            and len(run["phases"]) == 1 and balanced_contexts(run))


def balanced_event(event):
    total = event["direct"] + event["scoped"]
    return (not event["reserved"] and not event["broken_proof"] and event["work"] <= total
            and total + event["available"] == event["work_limit"])


def refusal(run):
    if run["exit_code"] <= 0 or not run["outcomes"]:
        return None
    event = run["outcomes"][-1]
    if (len(run["phases"]) != 1 or not balanced_contexts(run) or
            len(run["contexts"]) >= len(run["creation_work"]) or not refusal_event(event)):
        return None
    return event


def refusal_event(event):
    """Validate the failed operation independently of its process exit."""
    status, resource, stage = event["status"], event["resource"], event["stage"]
    if stage not in {"pinned", "support", "routed", "import", "read"}:
        return False
    if status == MESH_RANGE:
        # A scalar read can return RANGE for an unexpected fractional value.
        # It is not evidence of a dispatch or capacity refusal.
        if resource != ARITHMETIC_RANGE or stage == "read":
            return False
    elif status != MESH_BUDGET or resource not in CAPACITY_RESOURCES:
        return False
    return bool(event["phase"] and balanced_event(event) and
                (resource == ARITHMETIC_RANGE or event["requested"] > event["remaining"]))


def matching_dispatches(run, expected):
    seen = set()
    calls = defaultdict(list)
    for event in run["outcomes"]:
        if event["stage"] != "pinned":
            continue
        key = (event["id"], event["scale"])
        if key not in expected or key in seen or not balanced_event(event):
            return None
        seen.add(key)
        if event["status"] == 0:
            calls[event["id"]].append(event["work"])
    return seen if calls == run["calls"] else None


def summarize_case(run, pin, scale):
    pinned = [event for event in run["outcomes"] if event["stage"] == "pinned"]
    failure = next((event for event in reversed(run["outcomes"]) if event["status"]), None)
    matching = (len(pinned) == 1 and pinned[0]["id"] == pin and pinned[0]["scale"] == scale)
    accepted = (matching and pinned[0]["status"] == 0 and balanced(run)
                and matching_dispatches(run, {(pin, scale)}) == {(pin, scale)})
    refused = refusal(run) is not None and matching_dispatches(run, {(pin, scale)}) is not None
    if accepted:
        outcome = "verified"
    elif refused and not pinned:
        outcome = "preparation_refused"
    elif refused:
        outcome = "pinned_refused" if failure["stage"] == "pinned" else "observation_refused"
    else:
        outcome = "unverified"
    return dict(pin=pin, scale=scale, outcome=outcome, dispatched=matching,
                pinned=pinned[0] if matching else None, failure=failure, exit_code=run["exit_code"],
                stderr=run["stderr"], contexts_created=len(run["creation_work"]),
                contexts_destroyed=len(run["contexts"]))


def measure(executable, pins, policy, sidecar, isolatable=False):
    digest = hashlib.sha256(executable.read_bytes()).hexdigest()
    run = capture(executable, pins, policy, sidecar, digest)
    expected = {(pin, scale) for pin in pins for scale in SCALES}
    pinned = [event for event in run["outcomes"] if event["stage"] == "pinned"]
    observed = matching_dispatches(run, expected)
    complete = (balanced(run) and set(run["calls"]) == set(pins)
                and all(len(samples) == 3 for samples in run["calls"].values())
                and observed == expected and len(pinned) == len(expected)
                and all(event["status"] == 0 for event in pinned))
    hard_failure = not complete and (refusal(run) is None or observed is None)
    if complete:
        cases = [dict(pin=event["id"], scale=event["scale"], outcome="verified", dispatched=True,
                      pinned=event, failure=None) for event in pinned]
    elif isolatable:
        # The aggregate run may have quit in an oracle after a successful
        # dispatch. Replay every case to unambiguously check its own teardown.
        run = dict(exit_code=0, stderr="", creation_work=[], contexts=[],
                   calls=defaultdict(list), phases=[], aggregate=run)
        cases = []
        for pin in pins:
            for scale in SCALES:
                isolated = capture(executable, [pin], policy, sidecar, digest, (pin, scale))
                case = summarize_case(isolated, pin, scale)
                cases.append(case)
                for key in ("creation_work", "contexts", "phases"):
                    run[key].extend(isolated[key])
                if case["outcome"] == "verified":
                    run["calls"][pin].append(case["pinned"]["work"])
                elif isolated["exit_code"]:
                    run["exit_code"] = isolated["exit_code"]
    else:
        # Preserve dispatch evidence from a partial run whose oracle and
        # teardown could not be attributed to individual cases.
        cases = [dict(pin=event["id"], scale=event["scale"], outcome="unverified", dispatched=True,
                      pinned=event, failure=event if event["status"] else None) for event in pinned]
    missing_cases = sorted(expected - {(case["pin"], case["scale"]) for case in cases
                                       if case["outcome"] != "unverified"})
    run.pop("outcomes", None)
    return dict(run, sha256=digest, complete=complete, observations_complete=not missing_cases,
                hard_failure=hard_failure,
                missing=sorted(set(pins) - run["calls"].keys()), missing_cases=missing_cases, cases=cases)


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
                result = measure(exe, groups[source], policy, Path(folder) / (source + ".jsonl"),
                                 isolatable=source in ISOLATABLE)
                rows[source] = result
                if not result["observations_complete"] or result["hard_failure"]:
                    success = False
                    unresolved = [case for case in result["cases"] if case["outcome"] == "unverified"]
                    aggregate = result.get("aggregate", result)
                    print(policy, source, len(result["missing_cases"]), "unverified observations",
                          "aggregate exit", aggregate["exit_code"], aggregate["stderr"][:300], flush=True)
                    for case in unresolved[:3]:
                        print(case["pin"], case["scale"], case.get("stderr", "")[:300], flush=True)
            counts = defaultdict(int)
            for result in rows.values():
                for case in result["cases"]:
                    counts[case["outcome"]] += 1
            print(policy, sum(counts.values()), "grid observations", dict(counts), flush=True)
    require(library == library_identity(directory, args.json), "shared library changed during capture")
    publish(args.json, report)
    return 0 if success else 1


if __name__ == "__main__":
    sys.exit(main())
