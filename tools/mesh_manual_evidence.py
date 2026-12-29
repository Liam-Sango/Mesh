"""Reconcile portable test results and observed prepared-call signatures.

Ordinary manual builds use the checked-in difference only. Refreshing it
requires three complete registration captures from the same fixture set.
"""
import argparse
import hashlib
import json
from pathlib import Path
import sys

TOOLS = Path(__file__).resolve().parent
SNAPSHOT = TOOLS / "manual_comparisons.json"
DOMAINS = ("BOOL", "NAT", "GF2", "Z", "Q", "MODULAR", "MINPLUS", "INTERVAL", "IEEE64")
GUARANTEES = ("exact", "enclosed", "ieee64")


def digest(rows):
    data = json.dumps(rows, sort_keys=True, separators=(",", ":")).encode()
    return hashlib.sha256(data).hexdigest()


def evidence(results):
    """Reject stale comparisons when the oracle snapshot changes."""
    diff = json.loads(SNAPSHOT.read_text(encoding="utf-8"))
    if diff["oracle_sha256"] != digest(results):
        raise ValueError("Replay changed. Refresh manual_comparisons.json with mesh_manual_evidence.py")
    if diff["routes"].keys() - results.keys():
        raise ValueError("Unknown route in manual comparison")
    prepared = {}
    for pin, cases in results.items():
        routes = diff["routes"].get(pin, {})
        only = routes.get("test_only", [])
        extra = routes.get("prepared_only", [])
        if any(case not in cases for case in only) or any(case in cases for case in extra):
            raise ValueError(f"Inconsistent evidence for {pin}")
        prepared[pin] = sorted([case for case in cases if case not in only] + extra)
    if not all(prepared.values()) or digest(prepared) != diff["prepared_sha256"]:
        raise ValueError("Incomplete or altered prepared-call example inventory")
    return prepared


def signatures(report):
    observed = {}
    for pin, registration in report["registrations"].items():
        cases = set()
        for source in registration["sources"].values():
            for row in source["observations"]:
                result = row["result"]
                operands = ", ".join(DOMAINS[item["domain"]] for item in row["inputs"])
                cases.add((operands or "—", result["format"], DOMAINS[result["domain"]],
                           GUARANTEES[result["guarantee"]]))
        observed[pin] = sorted(map(list, cases))
    return observed


def fixture_identity(report):
    """Compare the full prepared input set before collapsing repeated signatures."""
    programs = {name: data["sha256"] for name, data in report["binaries"].items()}
    fixtures = {
        (pin, source, row["shape"]): (row["variant"], row.get("payload", {}).get("inputs"))
        for pin, registration in report["registrations"].items()
        for source, data in registration["sources"].items()
        for row in data["observations"]
    }
    return report["provenance"]["library"], programs, fixtures


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path, help="directory with v1, guaranteed and incremental JSON reports")
    parser.add_argument("--refresh", action="store_true", help="replace the portable difference after validation")
    args = parser.parse_args()
    sys.path.insert(0, str(TOOLS.parent / "benchmarks"))
    from inventory.catalogue import read_json
    from registrations.report import validate
    from registrations.sources import complete_coverage

    tests = read_json(TOOLS / "manual_results.json")
    prepared = identity = None
    for model in ("v1", "guaranteed", "incremental"):
        report = read_json(args.directory / (model + ".json"))
        validate(report)
        if report.get("work_policy", "v1") != model:
            parser.error(f"wrong policy in {model}.json")
        if not complete_coverage(report["registrations"]):
            parser.error(f"incomplete per-pin oracle inventory in {model}.json")
        inputs = fixture_identity(report)
        if identity is not None and inputs != identity:
            parser.error(f"build or prepared fixtures differ in {model}.json")
        identity = inputs
        current = signatures(report)
        if current.keys() != tests.keys() or not all(current.values()):
            parser.error(f"incomplete registration set in {model}.json")
        if prepared is not None and current != prepared:
            parser.error(f"result signatures differ in {model}.json")
        prepared = current
        del report
    routes = {}
    for pin, cases in sorted(tests.items()):
        if cases != prepared[pin]:
            routes[pin] = dict(test_only=[x for x in cases if x not in prepared[pin]],
                               prepared_only=[x for x in prepared[pin] if x not in cases])
    diff = dict(oracle_sha256=digest(tests), prepared_sha256=digest(prepared), routes=routes)
    if args.refresh:
        SNAPSHOT.write_text(json.dumps(diff, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    if evidence(tests) != prepared:
        parser.error("checked-in comparison differs from captures")
    print(f"Verified {len(tests)} registrations, {len(routes)} with different example sets")


if __name__ == "__main__":
    main()
