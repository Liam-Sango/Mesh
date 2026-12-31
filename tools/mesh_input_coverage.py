"""Attribute public-input contract evidence to passing native tests."""

from collections import defaultdict
from hashlib import sha256
import json
import re

from mesh_input_inventory import build_inventory

# Each named regression must actually run. Specialist labels alone are not
# evidence of composition, reusable plans, or extension callbacks.
CONTRACTS = {
    "adapters": "adapters_test",
    "legacy": "core_test",
    "extension": "extension_test",
    "planner": "api_planner_test",
    "conversions": "conversion_planner_test",
    "resources": "api_resource_test",
    "implicit_composition": "implicit_pipeline_test",
    "polynomial_composition": "polynomial_pipeline_test",
    "plan_reuse": "plan_reuse_stress_test",
    "generated_composition": "vt_plan_composition_test",
    "generated_values": "vt_representations_test",
    "descriptor_layouts": "vt_layouts_test",
}


def layouts(log, passed, selectors):
    expected = {(key, name) for key, row in selectors.items() if len(row["descriptors"]) > 1
                for name in row["descriptors"]}
    seen = {}
    for line in log.splitlines():
        if "mesh_layout" not in line:
            continue
        match = re.fullmatch(r"(\d+):\s+mesh_layout(_alias)? (\S+) (\S+)(?: (\S+))?", line.strip())
        if not match or (match[1], CONTRACTS["descriptor_layouts"]) not in passed:
            raise ValueError(f"Unattributed layout evidence: {line}")
        _, alias, key, name, target = match.groups()
        if (key, name) not in expected or (key, name) in seen:
            raise ValueError(f"Unexpected or duplicate layout: {key} {name}")
        if alias or target:
            if not alias or (key, name, target) != (
                    "field.cp_or_tt@1", "MeshStructuredVectorFieldInput", "field.cp_or_tt@1/vector-input"):
                raise ValueError(f"Unexpected layout alias: {line}")
        seen[key, name] = target or key
    if missing := expected - seen.keys():
        raise ValueError(f"Missing layout evidence: {sorted(missing)}")
    return [{"selector": key, "descriptor": name, "via": seen[key, name]} for key, name in sorted(seen)]


def replay_order(features):
    """Greedily prioritize new semantic coverage. Never use this to skip the full suite."""
    remaining = set().union(*features.values())
    order = []
    while remaining:
        test = min(features, key=lambda name: (-len(features[name] & remaining), name))
        gain = features[test] & remaining
        order.append({"ctest": test, "additional": len(gain)})
        remaining -= gain
    return order


def generated_checks(records):
    expected = {
        "S42.piecewise.integral.q.v1": ("oriented-trapezoids", 60),
        "S91.moments.get.v1": ("enumerated-affine-population", 180),
        "S80.haar.point.v1": ("enumerated-subset-haar", 315),
    }
    counts = {}
    for pin, (case, minimum) in expected.items():
        rows = [row for row in records[pin]["oracle_receipts"]
                if row["ctest"] == CONTRACTS["generated_values"] and row["case"] == case]
        if len(rows) != 1 or rows[0]["checks"] < minimum:
            raise ValueError(f"{pin}: missing or reduced {case} checks")
        counts[case] = rows[0]["checks"]
    return counts


def functional_report(matrix, imports, exports, passed, log):
    records = matrix["registrations"]
    inventory = build_inventory(records, imports, exports)
    executed = {name for _, name in passed}
    if missing := set(CONTRACTS.values()) - executed:
        raise ValueError(f"Missing public-input contract tests: {sorted(missing)}")
    inventory["layout_checks"] = layouts(log, passed, inventory["selectors"])
    inventory["contract_tests"] = CONTRACTS
    inventory["generated_checks"] = generated_checks(records)
    goals = defaultdict(set)
    for name in CONTRACTS.values():
        goals[name].add(("contract", name))
    for key, group in imports.items():
        for row in group["fixtures"]:
            goals[row["ctest"]].add(("import", key, row["domain"]))
    for key, group in exports.items():
        for fmt, rows in group.items():
            for row in rows:
                goals[row["ctest"]].add(("export", key, fmt, row["domain"]))
    for pin, record in records.items():
        route = inventory["registrations"][pin]
        for section in ("replays", "oracle_receipts"):
            witnesses = set()
            for row in record[section]:
                test = row["ctest"]
                if section == "oracle_receipts" and test == "registry_examples":
                    continue
                witnesses.add(test)
                goals[test].add((section, pin, tuple(row["operand_domains"]), row["result_domain"],
                                 row.get("case")))
            if not witnesses and record["status"] == "available":
                raise ValueError(f"{pin}: missing {section}")
            route[section] = sorted(witnesses)
    if missing := goals.keys() - executed:
        raise ValueError(f"Missing passing tests: {sorted(missing)}")
    inventory["replay_order"] = replay_order(goals)
    inventory["counts"]["semantic_goals"] = sum(item["additional"] for item in inventory["replay_order"])
    inventory["counts"]["available"] = sum(row["status"] == "available" for row in records.values())
    inventory["counts"]["explicit_layout_checks"] = len(inventory["layout_checks"])
    return inventory


def write_report(directory, report):
    lines = ["# Functional input coverage", "", "Measure | Count", "--- | ---:"]
    lines.extend(f"{name.replace('_', ' ')} | {count}" for name, count in report["counts"].items())
    lines.extend(["", report["scope"], "", "Explicit layout checks name the actual selector used. "
                  "A passing contract test covers its fixtures only. The replay order prioritizes "
                  "previously unseen semantic goals and does not measure source or fuzz coverage.",
                  "", "Test | Additional goals", "--- | ---:"])
    lines.extend(f"`{item['ctest']}` | {item['additional']}" for item in report["replay_order"])
    (directory / "input-coverage.md").write_text("\n".join(lines) + "\n", encoding="utf-8")
    (directory / "input-coverage.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print("Verified public inputs:", report["counts"])


def transfer_signatures(memory):
    """Preserve the CTest witnesses and domains while omitting allocator costs."""
    def witnesses(rows):
        return sorted((row["ctest"], row["domain"]) for row in rows)

    return {
        "imports": {key: (record["format"], witnesses(record["fixtures"]))
                    for key, record in memory["imports"].items()},
        "exports": {target: {fmt: witnesses(rows) for fmt, rows in group.items()}
                    for target, group in memory["exports"].items()},
    }


def comparison(directory):
    """Compare exercised contracts on like ABIs, excluding costs and durations."""
    def read(name):
        return json.loads((directory / name).read_text(encoding="utf-8"))

    report = read("input-coverage.json")
    matrix = read("matrix.json")["registrations"]
    grid = read("input-grids.json")
    for name, digest in grid["evidence_sha256"].items():
        if name not in ("input-coverage.json", "matrix.json", "memory-coverage.json"):
            raise ValueError(f"Unexpected input report {name}")
        if sha256((directory / name).read_bytes()).hexdigest() != digest:
            raise ValueError(f"Stale input grids for {directory / name}")
    if len(grid["evidence_sha256"]) != 3:
        raise ValueError("Incomplete input report binding")
    if (len(matrix) != 394 or matrix.keys() != report["registrations"].keys() or
            matrix.keys() != grid["registrations"].keys() or grid["scales"] != ["small", "medium", "large"]):
        raise ValueError(f"Incomplete public input evidence in {directory}")
    results = {}
    for pin, row in matrix.items():
        if row["status"] != "available" or not row["replays"] or not row["oracle_receipts"]:
            raise ValueError(f"{pin}: comparison requires all registrations on both builds")
        signatures = sorted((item["ctest"], item["operand_domains"], item["result_domain"])
                            for item in row["replays"])
        results[pin] = (report["registrations"][pin], signatures, row["oracle_receipts"],
                        grid["registrations"][pin])
    inputs = {key: report[key] for key in (
        "selectors", "exports", "layout_checks", "contract_tests", "generated_checks", "request_schemas")}
    inputs["transfers"] = transfer_signatures(read("memory-coverage.json"))
    return results, inputs


def compare(left, right):
    if left.resolve() == right.resolve():
        raise ValueError("Use distinct build directories")
    before, old_inputs = comparison(left)
    after, new_inputs = comparison(right)
    changed = [pin for pin in sorted(before.keys() | after.keys()) if before.get(pin) != after.get(pin)]
    if changed:
        raise ValueError(f"Divergent registration evidence: {changed}")
    for key in old_inputs:
        if old_inputs[key] != new_inputs[key]:
            raise ValueError(f"Divergent input evidence: {key}")
    print(f"Matched functional evidence across {len(before)} registrations in {left} and {right}")


if __name__ == "__main__":
    import argparse
    from pathlib import Path

    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("left", type=Path)
    parser.add_argument("right", type=Path)
    args = parser.parse_args()
    compare(args.left, args.right)
