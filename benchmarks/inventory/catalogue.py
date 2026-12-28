"""Load and check the benchmark inventory against the compiled registry."""
import argparse
from collections import Counter, defaultdict
import json
from pathlib import Path
import re
import subprocess
import sys

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
FAMILY_IDS = tuple(f"S{i:02d}" for i in range(1, 101))
OWNERS = (*FAMILY_IDS, "core")
NATIVE_REGISTRATION_FIELDS = (
    "specialist", "implementation", "operation", "inputs", "output",
    "guarantee", "status", "reason", "contract",
)
NATIVE_REGISTRATION = re.compile(
    r"(?P<specialist>\S+) (?P<implementation>\S+) (?P<operation>\S+) "
    r"(?P<inputs>\S+) -> (?P<output>\S+) (?P<guarantee>exact|enclosed|ieee64) "
    r"status=(?P<status>available|unavailable)(?: reason=(?P<reason>\S+))? "
    r"contract=(?P<contract>.+)"
)
TIMED_COVERAGE = ("measured_directly", "measured_composed", "supporting")
ALL_COVERAGE = (*TIMED_COVERAGE, "contract_only", "outstanding")
REFERENCE_SCOPES = ("same_observation", "fixture_shortcut", "weaker_result")


def require(condition, message):
    if not condition:
        raise ValueError(message)


def unique_object(pairs):
    result = {}
    for key, value in pairs:
        require(key not in result, f"duplicate JSON field {key!r}")
        result[key] = value
    return result


def read_json(path):
    with path.open(encoding="utf-8") as data:
        return json.load(data, object_pairs_hook=unique_object)


def catalogue():
    """Return 100 families in registry order, with copied workload and coverage data."""
    families, _ = load()
    return families


def registrations():
    """Return all 394 registrations in compiled describe order, including core."""
    _, routes = load()
    return routes


def workload_for(family, row):
    """Match a report row by exact case and, where reported, exact encoding."""
    return next(
        (workload for workload in family["workloads"]
         if workload_key(workload) == workload_key(row)), None
    )


def resolve_operation(selector, specialist=None):
    """Resolve an exact implementation pin or operation ID in registry order."""
    if specialist is not None:
        require(specialist in OWNERS, f"unknown specialist {specialist!r}")
    routes = registrations()
    selected = [row for row in routes if specialist is None or row["specialist"] == specialist]
    pins = tuple(row for row in selected if row["implementation"] == selector)
    return pins or tuple(row for row in selected if row["operation"] == selector)


def workload_key(row):
    return row["case"], row.get("encoding")


def load():
    routes = read_json(HERE / "registrations.json")
    workload_data = read_json(HERE / "workloads.json")
    require(list(workload_data) == list(FAMILY_IDS), "expected the 100 workload families in registry order")
    require(len(routes) == 394, f"expected 394 registrations, found {len(routes)}")
    by_owner = defaultdict(list)
    by_pin = {}
    for route in routes:
        pin, owner = route["implementation"], route["specialist"]
        require(owner in OWNERS, f"unknown registration owner {owner!r}")
        require(pin not in by_pin, f"duplicate registration {pin}")
        require(all(route.get(name) for name in NATIVE_REGISTRATION_FIELDS if name != "reason"),
                f"incomplete native contract for {pin}")
        require(route["coverage"] in ALL_COVERAGE, f"unknown coverage for {pin}")
        require(route["evidence"], f"missing coverage evidence for {pin}")
        evidence = route["contract_evidence"]
        require(evidence.get("ctest") and evidence.get("case") and evidence.get("checks", 0) > 0,
                f"missing independent contract receipt for {pin}")
        by_owner[owner].append(route)
        by_pin[pin] = route
    require(tuple(by_owner) == OWNERS and len(by_owner["core"]) == 3,
            "registration owners must be in compiled describe order, including core")
    require(routes == [route for owner in OWNERS for route in by_owner[owner]],
            "registration owner blocks must be contiguous")

    specialist_catalogue = read_json(ROOT / "tools/specialists.json")
    require([row["id"] for row in specialist_catalogue] == list(FAMILY_IDS),
            "specialist catalogue membership or order differs")
    families = {}
    covered = defaultdict(set)
    for entry in specialist_catalogue:
        identifier = entry["id"]
        workloads = workload_data[identifier]
        keys = [workload_key(row) for row in workloads]
        require(keys and len(keys) == len(set(keys)), f"missing or duplicate workloads for {identifier}")
        require(set(entry["sweep"].get("encodings", [None])) == {encoding for _, encoding in keys},
                f"workload encodings differ for {identifier}")
        for workload in workloads:
            validate_workload(identifier, workload, by_pin, covered)
        own = by_owner[identifier]
        families[identifier] = {
            "id": identifier, "name": entry["slug"], "workloads": workloads,
            "primary_pins": list(dict.fromkeys(pin for job in workloads for pin in job["primary_pins"])),
            "registrations": own,
            "coverage": {row["implementation"]: row for row in own},
            "references": {"/".join(part for part in key if part is not None): row["references"]
                           for key, row in zip(keys, workloads)},
        }
    for pin, row in by_pin.items():
        linked = covered[pin]
        seen = {role for _, _, role in linked}
        expected = row["coverage"] if row["coverage"] in TIMED_COVERAGE else None
        strongest = next((role for role in TIMED_COVERAGE if role in seen), None)
        require(expected == strongest, f"coverage for {pin} disagrees with its workload roles")
        if strongest:
            cited = {(entry["specialist"], entry["workload"], entry["kind"]) for entry in row["evidence"]}
            require(cited == linked, f"coverage evidence for {pin} disagrees with its workload links")
    return families, routes


def validate_workload(identifier, workload, by_pin, covered):
    case, encoding = workload_key(workload)
    pins = workload["primary_pins"]
    pipeline = workload["pipeline"]
    roles = workload["roles"]
    require(workload["output"] and workload["evidence"], f"incomplete workload evidence for {identifier} {case}")
    require(pins and len(pins) == len(set(pins)) and all(pin in pipeline for pin in pins),
            f"invalid primary pins for {identifier} {case}")
    require(set(roles) == set(pipeline) | set(workload.get("route_alternatives", [])),
            f"coverage roles differ from pipeline and route evidence for {identifier} {case}")
    for pin, role in roles.items():
        require(pin in by_pin and by_pin[pin]["status"] == "available" and role in TIMED_COVERAGE,
                f"invalid workload route {pin!r} for {identifier} {case}")
        require(role != "supporting" or pin not in pins, f"supporting route {pin} cannot be primary")
        label = f"{case} ({encoding})" if encoding else case
        covered[pin].add((identifier, label, role))
    require(all(by_pin[pin]["specialist"] == identifier for pin in pins),
            f"wrong primary route owner for {identifier} {case}")
    references = workload["references"]
    require(len(references) == 2 and len({ref["name"] for ref in references}) == 2,
            f"expected two distinct references for {identifier} {case}")
    for ref in references:
        require(ref["name"] and ref["method"] and ref["assumption"] and ref["scope"] in REFERENCE_SCOPES,
                f"incomplete reference audit for {identifier} {case}")


def verify_registry(native, routes):
    """Require exactly the same ordered native rows, including metadata and contracts."""
    actual = []
    sections = []
    for line in native.splitlines():
        if line.startswith("@@ "):
            sections.append(line[3:])
            continue
        match = NATIVE_REGISTRATION.fullmatch(line)
        require(match is not None, f"unrecognized compiled registration {line!r}")
        row = match.groupdict()
        require(sections and row["specialist"] == sections[-1], f"wrong registry section for {line!r}")
        row["contract"] = json.loads(row["contract"])
        actual.append(row)
    require(tuple(sections) == OWNERS, "compiled registry owner blocks differ")
    require(len(actual) == len(routes), f"compiled registry has {len(actual)} rows, inventory has {len(routes)}")
    for index, (compiled, route) in enumerate(zip(actual, routes), start=1):
        mismatches = [field for field in NATIVE_REGISTRATION_FIELDS if compiled[field] != route.get(field)]
        require(not mismatches, f"registry row {index} ({compiled['implementation']}) differs in {', '.join(mismatches)}")


def verify_contract_evidence(matrix, routes):
    """Require the cited receipt for every exact pin in a registration audit matrix."""
    evidence = matrix["registrations"]
    require(set(evidence) == {route["implementation"] for route in routes},
            "registration audit matrix pins differ")
    for route in routes:
        pin = route["implementation"]
        observed = evidence[pin]
        for key in ("specialist", "operation", "inputs", "output", "guarantee", "status", "reason"):
            require(observed[key] == route.get(key), f"registration audit matrix differs for {pin} in {key}")
        require(route["contract_evidence"] in observed["oracle_receipts"],
                f"registration audit matrix lacks cited receipt for {pin}")


def verify_report(report, families):
    """Require the case, encoding, reference names and emitted pins declared by the audit."""
    measured = report["specialists"]
    require(measured, "benchmark report has no measured families")
    for identifier, family_report in measured.items():
        require(identifier in families, f"unknown benchmark family {identifier}")
        family = families[identifier]
        require(family_report["name"] == family["name"], f"benchmark family {identifier} has the wrong name")
        keys = set()
        for row in family_report["cases"]:
            workload = workload_for(family, row)
            require(workload is not None, f"unknown measured workload for {identifier} {workload_key(row)}")
            require(row["references"] == [ref["name"] for ref in workload["references"]],
                    f"measured references differ for {identifier} {workload_key(row)}")
            if "implementation" in row:
                require(row["implementation"] in workload["primary_pins"],
                        f"unexpected measured implementation for {identifier} {workload_key(row)}")
            keys.add(workload_key(row))
        require(keys == {workload_key(workload) for workload in family["workloads"]},
                f"measured workloads differ for {identifier}")
        allowed = {pin for workload in family["workloads"] for pin in workload["roles"]}
        require(set(family_report.get("routes", [])) <= allowed,
                f"unexpected explained route for {identifier}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    native = parser.add_mutually_exclusive_group()
    native.add_argument("--registry", type=Path, help="text from mesh_registry_dump")
    native.add_argument("--registry-dump", type=Path, help="compiled mesh_registry_dump executable")
    parser.add_argument("--registration-report", type=Path,
                        help="validate complete isolated benchmark evidence for every registration")
    parser.add_argument("--matrix", type=Path, help="registration oracle and guard matrix JSON")
    parser.add_argument("--report", type=Path, help="complete quick/full report JSON, or a family report")
    try:
        args = parser.parse_args()
        families, routes = load()
        sys.path.insert(0, str(HERE.parent))
        from registrations.contracts import catalogue as comparison_catalogue
        from registrations.report import GRIDS, validate
        comparison_catalogue({row["implementation"]: row for row in routes}, GRIDS)
        if args.registry:
            verify_registry(args.registry.read_text(encoding="utf-8"), routes)
        if args.registry_dump:
            verify_registry(subprocess.check_output([args.registry_dump.resolve()], text=True), routes)
        if args.matrix:
            verify_contract_evidence(read_json(args.matrix), routes)
        if args.registration_report:
            from registrations.sources import complete_coverage
            measurements = read_json(args.registration_report)
            require(measurements["selection"] == {"owner": None, "operation": None},
                    "expected all registrations without a selection")
            summary = validate(measurements)
            require(complete_coverage(measurements["registrations"]), "incomplete per-pin oracle inventory")
            print(f'Isolated calls verified for {len(routes)} pins, {summary["observations"]} observations, '
                  f'{summary["references"]} timed reference cases')
        if args.report:
            verify_report(read_json(args.report), families)
    except (OSError, subprocess.CalledProcessError, AttributeError, IndexError, KeyError, TypeError, ValueError) as error:
        parser.error(str(error))
    counts = Counter(row["coverage"] for row in routes)
    print(f"Validated {len(routes)} registrations across {len(families)} benchmark families and core")
    print("Family grid roles (quick/full only)")
    for role in ALL_COVERAGE:
        print(f"  {role} {counts[role]}")


if __name__ == "__main__":
    main()
