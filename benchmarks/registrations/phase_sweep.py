"""Replay small prepared incremental calls, refusing each observed root work gate in turn."""
import argparse
from collections import Counter
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys

if __package__ in (None, ""):
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from inventory.catalogue import require, unique_object
from registrations.report import SCHEMA, library_identity, oracle, programs, select, validate, validate_trial
from reporting.evidence import provenance, publish


def fingerprint(path):
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1 << 20), b""):
            digest.update(block)
    return digest.hexdigest()


def key(row):
    return row["pin"], row["variant"], row["shape"]


def verify(row, work_limit, gate_limit, reference):
    success = row["success"]
    count = row["gate_count"]
    gates = row["boundaries"]
    require(type(count) is int and count > 0 and row["trace_capacity"] >= success["work_units"],
            f"{key(row)}: missing gate coverage")
    require(row.get("operand_fingerprint_scheme") == reference.get("operand_fingerprint_scheme") and
            all(row[field] == reference[field] for field in
                ("success", "operand_exports", "width_independent_shape")),
            f"{key(row)}: traced replay differs from the prepared baseline")
    require(row["trace_capacity"] == reference["work_admission"]["work_limit"],
            f"{key(row)}: observed capacity differs from adjacent replay")
    if "capacity_witness" in reference:
        require(count == reference["capacity_witness"]["gate_count"],
                f"{key(row)}: root gate count changed")
    small = count <= gate_limit and success["work_units"] <= work_limit
    require(row["within_gate_limit"] == (count <= gate_limit)
            and row["within_work_limit"] == (success["work_units"] <= work_limit),
            f"{key(row)}: inconsistent small-case classification")
    require(len(gates) == (count if small else 0), f"{key(row)}: incomplete gate records")
    if gates and "capacity_witness" in reference:
        peak = max(gates, key=lambda g: g["committed"] + g["required"])
        require(all(peak[k] == reference["capacity_witness"][k]
                    for k in ("gate", "phase", "node", "committed", "required")),
                f"{key(row)}: first maximum gate changed")
    balanced = (row["trace_balanced"] and success["status"] == "ok" and not success["saturated"]
                and success["reserved_units"] - success["released_units"] == success["inner_units"]
                and success["inner_units"] + success["direct_units"] == success["work_units"])
    verified = 0
    previous = 0
    for ordinal, gate in enumerate(gates):
        refusal = gate["refusal"]
        committed, headroom = gate["committed"], gate["required"]
        require(gate["ordinal"] == ordinal and previous <= committed <= success["work_units"]
                and headroom > 0, f"{key(row)}: unordered gate sequence")
        previous = committed
        # Earlier reservations were accepted before the injected limit.
        # Check their peaks against the original cap, then verify the exact
        # one-short local balance and retained charge below.
        maximum = success["work_limit"]
        validate_trial(dict(refusal, work_limit=maximum), reference["baseline_live_bytes"],
                       row["pin"], "work_refusal", maximum)
        valid = (gate["reached"] and gate["prefix_matched"] and gate["trace_balanced"]
                 and gate["retained"] and gate["first_failure"]
                 and refusal["status"] == "resource limit exceeded" and refusal["resource"] == 1
                 and refusal["work_limit"] == committed + headroom - 1
                 and refusal["work_units"] == committed
                 and refusal["debit_fingerprint"] == gate["prefix_debits"]
                 and refusal["requested"] == headroom and refusal["remaining"] == headroom - 1
                 and refusal["node"] == gate["node"] and refusal["phase"] == gate["phase"]
                 and not refusal["broken_proof"] and not refusal["saturated"]
                 and refusal["reserved_units"] - refusal["released_units"] == refusal["inner_units"]
                 and refusal["direct_units"] + refusal["inner_units"] == committed)
        require(valid == gate["passed"], f"{key(row)}: inconsistent gate verdict")
        verified += valid
    correct_capacity = not small or row["trace_capacity"] == max(
        (gate["committed"] + gate["required"] for gate in gates), default=0)
    require(verified == row["passed"], f"{key(row)}: inconsistent gate totals")
    return balanced and correct_capacity


def measurement(executable, source, pins, baseline, work_limit, gate_limit):
    require(executable.is_file(), f"missing {executable}")
    digest = fingerprint(executable)
    require(digest == baseline["binaries"][source]["sha256"], f"{source}: changed executable")
    env = dict(os.environ, MESH_BENCH_PINS=",".join(pins), MESH_BENCH_WORK_POLICY="incremental",
               MESH_BENCH_SWEEP_WORK=str(work_limit), MESH_BENCH_SWEEP_GATES=str(gate_limit),
               MESH_BENCH_PRECISE=str(int(baseline["precise"])))
    for name in ("MESH_BENCH_VARIANT", "MESH_BENCH_LIFECYCLE", "MESH_BENCH_SAMPLES"):
        env.pop(name, None)
    process = subprocess.run([str(executable)], env=env, text=True, capture_output=True)
    require(digest == fingerprint(executable), f"{source}: executable changed during capture")
    expected, expected_receipts = {}, Counter()
    for pin in pins:
        group = baseline["registrations"][pin]["sources"][source]
        for item in group["observations"]:
            require(key(item) not in expected, f"{source}: ambiguous reference fixture {key(item)}")
            expected[key(item)] = item
        for item in group["receipts"]:
            expected_receipts[pin, json.dumps(item, sort_keys=True)] += 1
    rows, actual_receipts, problems = {}, Counter(), []
    for line in process.stdout.splitlines():
        if line.startswith("registration_oracle "):
            pin, receipt = oracle(line, source)
            if pin in pins:
                actual_receipts[pin, json.dumps(receipt, sort_keys=True)] += 1
        elif line.startswith("mesh_phase_sweep "):
            try:
                row = json.loads(line.partition(" ")[2], object_pairs_hook=unique_object)
                identity = key(row)
                require(identity not in rows, f"{source}: duplicate fixture {identity}")
                if not verify(row, work_limit, gate_limit, expected[identity]):
                    problems.append(f"{identity}: invalid unrestricted ledger trace")
                rows[identity] = row
                # Keep every failure. The trace digest binds all successful
                # records without retaining gigabytes of repeated diagnostics.
                row["failures"] = [gate for gate in row.pop("boundaries") if not gate["passed"]]
            except (KeyError, TypeError, ValueError) as error:
                problems.append(str(error))
    missing = sorted(expected.keys() - rows.keys())
    added = sorted(rows.keys() - expected.keys())
    if actual_receipts != expected_receipts:
        problems.append("oracle receipt inventory changed")
    counts = dict(expected=len(expected), observed=len(rows), small=0, large=0, zero_gates=0,
                  eligible_gates=0, attempted_gates=0, passed_gates=0, failed_gates=0)
    for row in rows.values():
        if row["within_gate_limit"] and row["within_work_limit"]:
            counts["small"] += 1
            counts["zero_gates"] += row["gate_count"] == 0
            counts["eligible_gates"] += row["gate_count"]
        else:
            counts["large"] += 1
        counts["attempted_gates"] += row["passed"] + len(row.get("failures", ()))
        counts["passed_gates"] += row["passed"]
    counts["failed_gates"] = counts["attempted_gates"] - counts["passed_gates"]
    complete = (process.returncode == 0 and not problems and not missing and not added
                and counts["attempted_gates"] == counts["eligible_gates"])
    return dict(complete=complete, sha256=digest,
                trace_sha256=hashlib.sha256(process.stdout.encode()).hexdigest(),
                exit_code=process.returncode, stderr=process.stderr,
                counts=counts, missing=missing, added=added, problems=problems, cases=list(rows.values()))


def covered_pins(sources):
    return {case["pin"] for group in sources.values() for case in group["cases"]
            if case["gate_count"] and case["passed"] == case["gate_count"]}


def supplement(directory, sources, baseline, missing):
    """For each omitted registration replay its shortest observed gate sequence.

    The limits are local to one pin and one fixture program. If additional
    cases tie or fit those limits their gates are also checked.
    """
    candidates = {}
    for source, group in sources.items():
        for case in group["cases"]:
            pin = case["pin"]
            if pin in missing:
                limits = (case["gate_count"], case["success"]["work_units"], source)
                if pin not in candidates or limits < candidates[pin]:
                    candidates[pin] = limits
    extra = {}
    for pin, (gates, work, source) in sorted(candidates.items()):
        if gates > 4096 or work >= 2**32:
            continue
        name = "mesh_pin_" + source + (".exe" if os.name == "nt" else "")
        result = measurement(directory / name, source, [pin], baseline, work, gates)
        extra[pin] = dict(result, source=source, limits=dict(gates=gates, work=work))
    return extra


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path, help="directory containing mesh_pin_*")
    parser.add_argument("--baseline", type=Path, required=True, help="prepared incremental registration capture")
    parser.add_argument("--json", type=Path, required=True)
    parser.add_argument("--specialist")
    parser.add_argument("--operation")
    parser.add_argument("--work-limit", type=int, default=4096, help="inclusive small-case committed work limit")
    parser.add_argument("--gate-limit", type=int, default=256, help="inclusive small-case gate count limit")
    parser.add_argument("--cover-registrations", action="store_true",
                        help="also inject every gate on a representative of each remaining pin")
    args = parser.parse_args()
    if not 0 < args.work_limit < 2**32 or not 0 < args.gate_limit <= 4096:
        parser.error("work limit must fit in 32 bits and gate limit must be in [1, 4096]")
    require(args.json.resolve() != args.baseline.resolve()
            and not args.json.name.startswith("mesh_pin_"), "refusing to replace a capture or executable")
    baseline_digest = fingerprint(args.baseline)
    baseline = json.loads(args.baseline.read_text(encoding="utf-8"), object_pairs_hook=unique_object)
    require(baseline["schema"] == SCHEMA and baseline.get("work_policy") == "incremental",
            "baseline must be an incremental registration capture")
    validate(baseline)
    selected = select(args.specialist, args.operation)
    require(selected.keys() <= baseline["registrations"].keys(), "baseline is missing selected registrations")
    directory = args.directory.resolve()
    library = library_identity(directory, args.json)
    require(library == baseline["provenance"]["library"], "baseline library changed")
    sources = {}
    totals = Counter()
    for source, pins in sorted(programs(selected).items()):
        name = "mesh_pin_" + source + (".exe" if os.name == "nt" else "")
        result = measurement(directory / name, source, pins, baseline, args.work_limit, args.gate_limit)
        sources[source] = result
        totals.update(result["counts"])
    covered = covered_pins(sources)
    extra = {}
    if args.cover_registrations and all(result["complete"] for result in sources.values()):
        extra = supplement(directory, sources, baseline, selected.keys() - covered)
        covered.update(covered_pins(extra))
    uncovered = sorted(selected.keys() - covered)
    supplemental_counts = Counter()
    for result in extra.values():
        supplemental_counts.update(result["counts"])
    require(library == library_identity(directory, args.json), "shared library changed during capture")
    require(baseline_digest == fingerprint(args.baseline), "baseline changed during capture")
    complete = all(result["complete"] for result in sources.values())
    complete = complete and all(result["complete"] for result in extra.values())
    passed = (complete and not totals["failed_gates"] and not supplemental_counts["failed_gates"]
              and bool(covered) and (not args.cover_registrations or not uncovered))
    identity = provenance(Path(__file__), sys.argv[1:])
    identity["runner_sha256"] = identity.pop("binary_sha256")
    identity["library"] = library
    publish(args.json, dict(schema="mesh.phase-sweep.v1", provenance=identity,
                           baseline_sha256=baseline_digest, complete=complete,
                           passed=passed, require_registration_coverage=args.cover_registrations,
                           covered_registrations=len(covered), uncovered=uncovered,
                           supplemental_counts=dict(supplemental_counts), supplemental=extra,
                           selection=dict(specialist=args.specialist, operation=args.operation),
                           limits=dict(work=args.work_limit, gates=args.gate_limit),
                           scope=dict(covered="positive root debit, reservation and admission gates",
                                      excluded=["operand preparation and caller teardown", "nested proof overruns",
                                                "uninstrumented work and zero-headroom transitions",
                                                "speculative planner checks",
                                                "alternate execution paths absent from the reference trace",
                                                "prepared cases outside the configured limits"]),
                           counts=dict(totals), sources=sources))
    print(f"{totals['small']} small cases, {totals['large']} outside limits, "
          f"{totals['passed_gates']}/{totals['eligible_gates']} eligible gates passed")
    print(f"{len(covered)}/{len(selected)} registrations with a complete case, "
          f"{supplemental_counts['passed_gates']}/{supplemental_counts['eligible_gates']} supplemental gates")
    return int(not passed)


if __name__ == "__main__":
    sys.exit(main())
