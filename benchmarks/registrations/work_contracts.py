"""Reconcile v2 enrollment, proof dependencies and independent comparison fixtures.

Run from the repository root with python3 -m benchmarks.registrations.work_contracts
or import records from the benchmark runner. This inventory never confers review.
"""
import argparse
import json
import re
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[2]
if __name__ == "__main__":
    sys.path.insert(0, str(ROOT / "benchmarks"))

from inventory.catalogue import read_json, require
from registrations.contracts import catalogue
from registrations.report import GRIDS, GRID_OWNERS, programs, select, validate

# Phase boundaries are control flow, independent of the particular workload.
PHASES = {
    "S27": "factorization, observations, solves and per-entry evaluation",
    "S29": "reverse row traversal, support insertion and sampling",
    "S33": "bucket, assignment and factor visits, normalization and witness",
    "S34": "term, axis and candidate visits, witness staging",
    "S49": "component dispatch, CP or TT extraction and tile visits",
    "S76": "tree levels, polynomial products, remainders and interpolation",
    "S77": "series coefficients, recurrence terms and output staging",
    "S79": "basis count, exponent visits and jet arithmetic",
    "S80": "Haar levels, coefficient visits and output staging",
    "S83": "constraint rows, dense dot products and correction entries",
    "S87": "Jacobian elimination and substitution visits",
    "S92": "chart cells, rule visits and weighted accumulation",
    **{f"S{i:02}": "facade staging and bounded core callback batches" for i in range(1, 8)},
}
CORE = dict(kernel="../core/vector.c", guard="matching vector dimensions and numeric domains",
            resource_bound="one lookup or a traversal of the selected vector length",
            coefficient_domains="input vector domain", acceptance_oracle="vector operation oracle")


def dispatch_records(pins):
    """Resolve each selector to its actual compiled module, including bridges."""
    index = (ROOT / "include/internal/registry/index.h").read_text(encoding="utf-8")
    registry = (ROOT / "src/registry/modules.c").read_text(encoding="utf-8")

    def table(text, name):
        return text.split(f"{name}[] = {{", 1)[1].split("};", 1)[0]

    slots = list(map(int, re.findall(r"\d+", table(index, "selector_slots"))))
    positions = [(int(m), int(offset)) for m, offset in
                 re.findall(r"\{(\d+), (\d+)\}", table(index, "positions"))]
    modules = ["legacy"] + re.findall(r"&(\w+)", table(registry, "modules"))
    definitions = {"legacy": ("src/specialists/legacy/routes.c", False)}
    for path in sorted((ROOT / "src").rglob("*.c")):
        text = path.read_text(encoding="utf-8")
        for module, fields in re.findall(r"const MeshNativeModule (\w+)\s*=\s*\{([^{}]*)\};", text):
            require(module not in definitions, f"ambiguous module {module}")
            definitions[module] = (path.relative_to(ROOT).as_posix(), ".probe_metered" in fields)
    dispatch = {}
    for key, first, count in re.findall(r'\{"([^"]+)", (\d+), (\d+),', table(index, "selector_keys")):
        if key not in pins:
            continue
        require(count == "1" and key not in dispatch, f"ambiguous selector {key}")
        slot = slots[int(first)]
        module_number, offset = positions[slot]
        module = modules[module_number]
        source, hook = definitions[module]
        dispatch[key] = dict(slot=slot, module=module, offset=offset, source=source,
                             has_metered_probe_hook=hook)
    require({row["slot"] for row in dispatch.values()} == set(range(len(pins)))
            and len(positions) == len(pins), "incomplete dispatch map")
    return dispatch


def enrollment_costs(pins):
    """Count visits and right edges separately from the C lookup implementation."""
    costs = {}

    def visit(keys, depth, right):
        if keys:
            mid = len(keys) // 2
            costs[keys[mid]] = dict(visits=depth, right_edges=right, units=6 * depth + right)
            visit(keys[:mid], depth + 1, right)
            visit(keys[mid + 1:], depth + 1, right + 1)

    visit(pins, 1, 0)
    return costs


def records():
    registry = select()
    designs = catalogue(registry, GRIDS)
    text = (ROOT / "include/internal/registry/work_v2.h").read_text(encoding="utf-8")
    pins = re.findall(r'^    "([^"]+)",$', text, re.MULTILINE)
    require(pins == sorted(registry) and len(pins) == 394, "v2 enrollment differs from registry")
    families = {item["id"]: item for item in read_json(ROOT / "tools/specialists.json")}
    require(len(families) == 100, "incomplete v2 family inventory")
    families["core"] = CORE
    dispatch = dispatch_records(pins)
    enrollment = enrollment_costs(pins)
    for pin in pins:
        entry = registry[pin]
        owner = entry["specialist"]
        family = families[owner]
        source = (ROOT / "src/specialists" / family["kernel"]).resolve()
        require(source.is_file(), f"{pin}: missing kernel source")
        yield dict(version=2, implementation=pin, specialist=owner,
                   operation=entry["operation"], inputs=entry["inputs"], output=entry["output"],
                   guarantee=entry["guarantee"], semantics=entry["contract"],
                   source=source.relative_to(ROOT).as_posix(),
                   dispatch=dispatch[pin], enrollment=enrollment[pin],
                   policies=["guaranteed", "incremental"],
                   phases=["signature and conversion checks", "runtime probe",
                           PHASES.get(owner, "native kernel"), "validate and publish"],
                   pricing="planner visits, native debits, shared arithmetic and value storage",
                   capacity="checked planner overhead plus route probe and conversion bounds",
                   proof_dependencies={k: family[k] for k in ("guard", "coefficient_domains", "resource_bound")},
                   cleanup="release temporaries and unpublished results, restore emissions, close reservations",
                   external_effects="allocator and any caller-supplied services",
                   oracle=entry["contract_evidence"], comparison=designs[pin],
                   review="pending independent event and capacity proof")


def check_grid(grid, pins, digest):
    """Tie a full context run to the prepared fixture executable."""
    require(grid["sha256"] == digest and grid["complete"] and grid["exit_code"] == 0,
            "missing or changed lifecycle executable")
    require(set(grid["calls"]) == set(pins) and all(
        len(values) == 3 and all(type(v) is int and v > 0 for v in values)
        for values in grid["calls"].values()), "missing or invalid grid calls")
    require(len(grid["creation_work"]) == len(grid["contexts"]) > 0 and
            all(ctx["work"] == ctx["direct"] + ctx["scoped"] for ctx in grid["contexts"]),
            "unbalanced lifecycle ledger")


def reconcile(directory):
    """Keep admission evidence distinct from an independent tariff proof."""
    contracts = {row["implementation"]: row for row in records()}
    groups = programs(select())
    life = read_json(directory / "life.json")
    require(life["schema"] == "mesh.grid-lifecycle.v1" and life["work_model"] == "mesh.work.v2"
            and life["scope"] == "grid", "wrong lifecycle evidence")
    identities = None
    for policy in ("guaranteed", "incremental"):
        report = read_json(directory / (policy + ".json"))
        validate(report)
        require(report["provenance"]["library"] == life["library"],
                "lifecycle and prepared calls used different libraries")
        require(report["work_policy"] == policy and contracts.keys() == report["registrations"].keys(),
                "wrong policy or incomplete registry")
        grids = life["policies"][policy]
        require(grids.keys() == GRID_OWNERS.keys(), "incomplete lifecycle grids")
        for source, grid in grids.items():
            check_grid(grid, groups[source], report["binaries"][source]["sha256"])
        seen = set()
        for pin, contract in contracts.items():
            fixtures = []
            for source, data in report["registrations"][pin]["sources"].items():
                for row in data["observations"]:
                    seen.add((pin, source, row["shape"], row["variant"], tuple(row["operand_exports"])))
                    trial = row["success"]
                    threshold = row["work_admission"]["work_limit"]
                    fixtures.append(dict(source=source, shape=row["shape"], variant=row["variant"],
                                         charged=trial["work_units"], admitted=threshold,
                                         gap=threshold - trial["work_units"], peak=trial["peak_reserved"],
                                         largest_phase=trial["largest_phase"],
                                         debit_fingerprint=trial["debit_fingerprint"],
                                         operand_exports=row["operand_exports"], comparison=row["comparison"],
                                         constrained_resource=row["fixed"]["resource"]))
            grid = grids[contract["comparison"]["grid"]]
            contract.setdefault("observations", {})[policy] = dict(
                grid_call_work=grid["calls"][pin], prepared=fixtures, budget=report["budget"])
        current = (seen, report["budget"], {k: v["sha256"] for k, v in report["binaries"].items()})
        require(len(seen) == 2737 and (identities is None or identities == current),
                "missing or changed case, budget or executable across policies")
        identities = current
        del report
    return list(contracts.values())


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--evidence", type=Path, help="directory with life, guaranteed and incremental JSON")
    args = parser.parse_args()
    print(json.dumps(reconcile(args.evidence) if args.evidence else list(records()), indent=2))
