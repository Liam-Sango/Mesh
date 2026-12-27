#!/usr/bin/env python3
"""Check the registry contract, replay evidence and compiled reference suite."""

import argparse
import json
from pathlib import Path
import re

from mesh_registry_docs import BRIDGE_CONTRACTS, REFERENCE_CASES, ROUTE_CONTRACTS, catalogue_entries
from mesh_request_schemas import registry_schemas


ROW = re.compile(
    r"(?:(?P<test>\d+):\s+)?registration_check (?P<pin>\S+) op=(?P<operation>\S+) domain=(?P<domain>[0-8]) "
    r"inputs=(?P<inputs>\(none\)|[0-8](?:,[0-8])*) "
    r"guards=(?P<guards>[1-9]\d*) faults=(?P<faults>[1-9]\d*) "
    r"work=(?P<work>[1-9]\d*) live_extra=(?P<live>[1-9]\d*) "
    r"format=(?P<format>\S+) guarantee=(?P<guarantee>[0-2])"
)
IMPORT_ROW = re.compile(
    r"(?:(?P<test>\d+):\s+)?import_check (?P<selector>\S+) format=(?P<format>\S+) "
    r"domain=(?P<domain>[0-8]) size=(?P<size>[1-9]\d*) "
    r"guards=3 faults=(?P<faults>[1-9]\d*) work=[1-9]\d* live_extra=[1-9]\d*"
)
ORACLE_ROW = re.compile(
    r"(?P<test>\d+):\s+registration_oracle (?P<pin>\S+) "
    r"inputs=(?P<inputs>\(none\)|[0-8](?:,[0-8])*) domain=(?P<domain>[0-8]) "
    r"case=(?P<case>[a-z][a-z0-9-]*) checks=(?P<checks>[1-9]\d*)"
)
EXPORT_ROW = re.compile(
    r"(?:\d+:\s+)?export_check (?P<format>\S+) target=(?P<target>\S+) domain=(?P<domain>[0-8]) "
    r"bytes=(?P<bytes>\d+) guards=3 faults=(?P<faults>[1-9]\d*) edge=(?P<edge>[01])"
)
REGISTRY_ROW = re.compile(
    r"(?P<specialist>\S+) (?P<pin>\S+) (?P<operation>\S+) (?P<inputs>\S+) -> (?P<output>\S+) "
    r"(?P<guarantee>exact|enclosed|ieee64) status=(?P<status>available|unavailable)"
    r"(?: reason=(?P<reason>\S+))? contract=(?P<contract>.+)"
)
# These exercised format/target pairs distinguish the bounded CP and vector
# exporters and the specialist formats that own dedicated export targets.
REQUIRED_EXPORT_FORMATS = {
    "array/row-major-i64": {"function.cp@1", "vector.number@1"},
    "array/row-major-u64": {"vector.u64@1"},
    "array/row-major-f64": {"function.cp@1", "vector.number@1"},
    "array/u32": {"signal.modular@1"},
    "text/canonical": {"count.dyadic_sparse@1", "scalar.rational@1"},
}
# An import selector suffix denotes a typed schema for the same representation.
# These imports instead convert to a different, documented canonical format.
CANONICAL_IMPORT_FORMATS = {
    "function.dense_constant_certified@1": "function.cp@1",
    "function.dense_product_certified@1": "function.cp@1",
    "linear.csc@1": "linear.csr@1",
    "linear.dense_diagonal_certified@1": "linear.banded@1",
}
# Fixed ABI values from MeshDomain. These are representative cross-domain
# guard replays already exercised by tensor, numerical, geometry, expression
# and grid tests. They do not enumerate every domain supported by a route.
BOOLEAN, NATURAL, GF2, INTEGER, RATIONAL, MODULAR, MINPLUS, INTERVAL = map(str, range(8))
MULTIDOMAIN_REPLAYS = {
    "B05.cp_to_tt.v1": {RATIONAL, INTERVAL},
    "B06.kronecker_to_mpo.v1": {RATIONAL, INTERVAL},
    "B11.grid.kronecker.v1": {RATIONAL, INTERVAL},
    "S26.cp.multiply.v1": {RATIONAL, INTERVAL},
    "S40.interpolate.v1": {RATIONAL, INTERVAL},
    "S40.monomial.v1": {RATIONAL, INTERVAL},
    "S44.affine3.compose.v1": {RATIONAL, INTERVAL},
    "S45.expression.evaluate.v1": {RATIONAL, INTERVAL},
    "S46.expression.gradient.v1": {RATIONAL, INTERVAL},
    "S47.grid.cp.v1": {RATIONAL, INTERVAL},
    "S48.filter.cp.v1": {RATIONAL, INTERVAL},
    "S49.field.to_cp.v1": {INTEGER, INTERVAL},
    "S49.field.to_tt.v1": {INTEGER, INTERVAL},
}
# Same-result modes must exercise their actual inputs. The Walsh bridge also
# requires its control operand after the spectrum, in a different domain.
OPERAND_DOMAIN_REPLAYS = {
    "S18.tt.expectation.v1": {((domain, domain), RATIONAL) for domain in (NATURAL, INTEGER, RATIONAL)},
    "S24.walsh.pullback.v1": {((domain, GF2), domain) for domain in (INTEGER, RATIONAL, INTERVAL)},
    "S30.recurrence.advance.v1": {((MODULAR,), NATURAL), ((GF2,), GF2)},
    "S33.factor_graph.witness.v1": {((domain,), NATURAL) for domain in (BOOLEAN, MINPLUS)},
    "S35.numeric_dag.reachability.v1": {((domain,), BOOLEAN) for domain in (BOOLEAN, NATURAL, RATIONAL, MINPLUS)},
    "S38.pgf.moments12.v1": {((domain,), INTEGER) for domain in (RATIONAL, INTERVAL)},
    "S39.stats.moments12.v1": {((domain,), INTEGER) for domain in (INTEGER, RATIONAL, INTERVAL)},
    "S43.box.empty.v1": {((domain,), BOOLEAN) for domain in (RATIONAL, INTERVAL)},
}
# Public constructors and typed selector alternatives outside the specialist examples.
ADDITIONAL_IMPORT_SELECTORS = frozenset("""
automata.weighted@1/numeric-input
distribution.bernoulli_pgf@1/interval-input
distribution.markov@1/enclosed-input
factor.graph@1/observable-input
field.cp_or_tt@1
field.cp_or_tt@1/vector-input
field.separable_discrete@1
function.cp@1/i64-input
function.dense_constant_certified@1
function.dense_product_certified@1
geometry.affine3_instances@1
graph.dag@1
linear.csc@1
linear.dense_diagonal_certified@1
map.modular_affine@1
polynomial.newton@1
scalar.bigint@1
scalar.bool@1
scalar.gf2@1
scalar.i64@1
scalar.interval@1
scalar.minplus@1
scalar.natural@1
sequence.linear_recurrence@1/modular-input
stats.weighted_summary@1/numeric-input
system.woodbury@1/enclosed-input
vector.u64@1
""".split())


def read_registry(path, parser):
    catalogue = {entry["id"]: entry for entry in catalogue_entries()}
    if set(catalogue) != set(REFERENCE_CASES):
        parser.error("catalogue and reference examples must identify the same specialists")
    required = {(specialist, op["request"]): op["contract"]
                for specialist, entry in catalogue.items() for op in entry["operations"]}
    contracts = {**BRIDGE_CONTRACTS, **required}
    groups = set()
    registered_operations = set()
    registry = {}
    group = None
    for line in path.read_text(encoding="utf-8").splitlines():
        if not line:
            continue
        if line.startswith("@@ "):
            group = line[3:]
            if group in groups:
                parser.error(f"duplicate registry group {group}")
            groups.add(group)
            continue
        row = REGISTRY_ROW.fullmatch(line)
        if not row or row["specialist"] != group:
            parser.error(f"unrecognized registry row {line!r}")
        pin = row["pin"]
        if pin in registry:
            parser.error(f"duplicate implementation {pin}")
        if row["status"] == "unavailable":
            if row["guarantee"] != "enclosed" or row["reason"] != "fp-environment":
                parser.error(f"invalid environment-unavailability declaration for {pin}")
        elif row["reason"] is not None:
            parser.error(f"unexpected unavailability reason for available implementation {pin}")
        operation = (group, row["operation"])
        expected = ROUTE_CONTRACTS.get(pin) or contracts.get(operation)
        try:
            compiled_contract = json.loads(row["contract"])
        except ValueError:
            parser.error(f"invalid compiled contract for {pin}")
        if not expected or compiled_contract != expected:
            parser.error(f"missing or mismatched catalogue contract for {pin}")
        registered_operations.add(operation)
        registry[pin] = row
    expected_groups = set(catalogue) | {"core"}
    if groups != expected_groups:
        parser.error(f"missing registry groups {sorted(expected_groups - groups)}; "
                     f"unexpected groups {sorted(groups - expected_groups)}")
    missing = set(required) - registered_operations
    if missing:
        parser.error(f"missing catalogue operations {sorted(missing)}")
    return registry


def check_example_run(log, imports, receipts, parser):
    test_numbers = re.findall(r"(?m)^\s*Start\s+(\d+): registry_examples\s*$", log)
    if len(test_numbers) != 1:
        parser.error("missing or duplicate registry_examples CTest run")
    number = test_numbers[0]
    if not re.search(rf"(?m)^[ \t]*{number}: {len(REFERENCE_CASES)} specialist contracts passed independent checks\s*$", log) or not re.search(
            rf"(?m)\bTest\s+#\s*{number}: registry_examples\s+\.+\s+Passed\b", log):
        parser.error("the separate registry_examples CTest run did not report passing its independent oracles")
    required = {selector for example in REFERENCE_CASES.values() for _, _, selector in example["operands"]}
    observed = {row["selector"] for row in imports if row["test"] == number}
    if required - observed:
        parser.error(f"registry_examples is missing typed input evidence for {sorted(required - observed)}")
    reference_cases = {(case["pin"], f"reference-s{specialist[1:]}")
                       for specialist, case in REFERENCE_CASES.items()}
    checked = {(row["pin"], row["case"]) for row in receipts if row["test"] == number}
    if checked != reference_cases:
        parser.error(f"registry_examples is missing exact-pin oracle receipts {sorted(reference_cases - checked)}; "
                     f"unexpected receipts {sorted(checked - reference_cases)}")
    print(f"Verified the independent registry examples completed for all {len(REFERENCE_CASES)} specialists, "
          f"with {len(checked)} exact pins and {len(required)} required typed selectors observed in that test.")


def ordered_inputs(text):
    return () if text == "(none)" else tuple(text.split(","))


def check_oracle_receipts(log, rows, parser, require_oracles=False):
    names = dict(re.findall(r"(?m)^\s*Start\s+(\d+):\s+(\S+)\s*$", log))
    replay_keys = {(row["test"], row["pin"], row["inputs"], row["domain"]) for row in rows}
    seen, receipts = set(), []
    for line in log.splitlines():
        if "registration_oracle " not in line:
            continue
        row = ORACLE_ROW.fullmatch(line.strip())
        if not row:
            parser.error(f"incomplete registration oracle receipt {line!r}")
        signature = tuple(row[key] for key in ("test", "pin", "inputs", "domain"))
        if row["test"] not in names or signature not in replay_keys:
            parser.error(f"registration oracle receipt has no matching pinned fixture {signature}")
        key = (*signature, row["case"])
        if key in seen:
            parser.error(f"duplicate registration oracle receipt {key}")
        seen.add(key)
        receipts.append(row)
    signatures = {(row["pin"], row["inputs"], row["domain"]) for row in receipts}
    replay_signatures = {(row["pin"], row["inputs"], row["domain"]) for row in rows}
    missing = replay_signatures - signatures
    if require_oracles and missing:
        parser.error(f"replayed pin/ordered-operand/result-domain signatures without an oracle receipt {sorted(missing)}")
    pins = {pin for pin, _, _ in signatures}
    replay_pins = {pin for pin, _, _ in replay_signatures}
    checks = sum(int(row["checks"]) for row in receipts)
    print(f"Verified {len(receipts)} independent oracle receipts across {len(signatures)} "
          f"pin/ordered-operand/result-domain signatures and {len(pins)} pins ({checks} checks).")
    print(f"Oracle receipts are absent for {len(missing)} replayed signatures and {len(replay_pins - pins)} replayed pins.")
    return names, receipts


def write_matrix(path, registry, test_names, replays, receipts):
    kinds = ("specialist", "operation", "inputs", "output", "guarantee", "status", "reason")
    pins = {pin: {**{key: row[key] for key in kinds}, "replays": [], "oracle_receipts": []}
            for pin, row in sorted(registry.items())}
    for rows, section in ((replays, "replays"), (receipts, "oracle_receipts")):
        for row in rows:
            record = {"ctest": test_names.get(row["test"]),
                      "operand_domains": [int(item) for item in ordered_inputs(row["inputs"])],
                      "result_domain": int(row["domain"])}
            if section == "oracle_receipts":
                record.update(case=row["case"], checks=int(row["checks"]))
            else:
                record.update(guards=int(row["guards"]), allocation_faults=int(row["faults"]),
                              work_cap=int(row["work"]), extra_live_bytes=int(row["live"]))
            pins[row["pin"]][section].append(record)
        for routes in pins.values():
            routes[section].sort(key=lambda item: (item["ctest"] or "", item["operand_domains"],
                                                   item["result_domain"], item.get("case", "")))
    report = {
        "schema_version": 1,
        "scope": "Common guard replays and explicit test receipts. Missing oracle receipts are unverified here.",
        "registrations": pins,
    }
    path.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")


def check_route_replays(rows, registry, parser):
    checked = {row["pin"] for row in rows}
    available = {pin for pin, route in registry.items() if route["status"] == "available"}
    if available != checked:
        parser.error(f"unverified available pins {sorted(available - checked)}; "
                     f"unexpected pins {sorted(checked - available)}")
    try:
        schemas = registry_schemas(registry.keys())
    except ValueError as error:
        parser.error(str(error))
    seen = set()
    signatures = set()
    for row in rows:
        pin = row["pin"]
        route = registry[pin]
        if row["operation"] != route["operation"]:
            parser.error(f"{pin} replayed {row['operation']}, expected {route['operation']}")
        arity = len(ordered_inputs(route["inputs"]))
        inputs = ordered_inputs(row["inputs"])
        if len(inputs) != arity:
            parser.error(f"{pin} replayed {len(inputs)} ordered operand domains, expected arity {arity}")
        base_guards = 4 + bool(arity) + 2 * arity
        schema = schemas[pin]
        minimum = base_guards + (bool(schema.required) and not schema.empty_alternative)
        maximum = base_guards + bool(schema.required or schema.optional)
        if not minimum <= int(row["guards"]) <= maximum:
            parser.error(f"{pin} reported {row['guards']} replay guards for arity {arity}; "
                         f"expected {minimum}–{maximum} with its documented attributes")
        signature = (pin, inputs, row["domain"])
        key = (row["test"], signature)
        if row["test"] is not None and key in seen:
            parser.error(f"duplicate pin/operand/result-domain replay in CTest output {key}")
        seen.add(key)
        signatures.add(signature)

    domains = {(row["pin"], row["domain"]) for row in rows}
    missing_pins = (set(MULTIDOMAIN_REPLAYS) | set(OPERAND_DOMAIN_REPLAYS)) - set(registry)
    if missing_pins:
        parser.error(f"missing representative multi-domain registrations {sorted(missing_pins)}")
    interval_supported = not any(route["reason"] == "fp-environment" for route in registry.values())
    required = {(pin, domain) for pin, expected in MULTIDOMAIN_REPLAYS.items() for domain in expected
                if pin in available and (domain != INTERVAL or interval_supported)}
    if required - domains:
        parser.error(f"missing representative pin/result-domain replays {sorted(required - domains)}")
    required_signatures = {
        (pin, inputs, result)
        for pin, expected in OPERAND_DOMAIN_REPLAYS.items() for inputs, result in expected
        if pin in available and (interval_supported or INTERVAL not in (*inputs, result))
    }
    if required_signatures - signatures:
        parser.error(f"missing representative ordered operand-domain replays {sorted(required_signatures - signatures)}")
    guards = sum(int(row["guards"]) for row in rows)
    faults = sum(int(row["faults"]) for row in rows)
    print(f"Verified {len(checked)} available registrations in {len(rows)} fixtures "
          f"({len(signatures)} pin/ordered-operand/result-domain signatures across {len(domains)} pin/result-domain pairs), "
          f"{guards} malformed and ownership refusals, "
          f"{faults} allocation failures and {2 * len(rows)} adjacent work/live cap pairs.")
    print(f"Verified {len(required)} required representative result-domain replays and "
          f"{len(required_signatures)} required ordered operand-domain replays against the compiled operations.")
    if set(registry) - available:
        print(f"Unavailable in this environment: {', '.join(sorted(set(registry) - available))}")


def check_manual_results(rows, registry, refresh, parser):
    """Keep a portable set of observed results, independent of timing, pointers and test order."""
    domains = ("BOOL", "NAT", "GF2", "Z", "Q", "MODULAR", "MINPLUS", "INTERVAL", "IEEE64")
    guarantees = ("exact", "enclosed", "ieee64")
    results = {}
    for row in rows:
        operands = ", ".join(domains[int(d)] for d in ordered_inputs(row["inputs"])) or "—"
        case = (operands, row["format"], domains[int(row["domain"])], guarantees[int(row["guarantee"])])
        results.setdefault(row["pin"], set()).add(case)
    observed = {pin: sorted(map(list, cases)) for pin, cases in results.items()}
    path = Path(__file__).with_name("manual_results.json")
    if refresh:
        if set(observed) != set(registry):
            parser.error("refresh requires a host with every built-in registration available")
        lines = [f"  {json.dumps(pin)}: {json.dumps(observed[pin], ensure_ascii=False)}" for pin in sorted(observed)]
        path.write_text("{\n" + ",\n".join(lines) + "\n}\n", encoding="utf-8")
    else:
        saved = json.loads(path.read_text(encoding="utf-8"))
        changed = sorted(pin for pin, cases in observed.items() if saved.get(pin) != cases)
        if changed or set(saved) != set(registry):
            parser.error(f"manual result examples differ from replay for {changed or sorted(set(saved) ^ set(registry))}")
    print(f"Verified manual results for {len(observed)} implementations and "
          f"{sum(map(len, observed.values()))} distinct operand/result combinations.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("registry", type=Path, help="mesh_registry_dump output from the tested build")
    parser.add_argument("ctest", type=Path, help="complete output from ctest -V")
    parser.add_argument("--matrix", type=Path, help="write the per-registration evidence as JSON")
    parser.add_argument("--require-oracles", action="store_true", help="require an oracle receipt for every replayed signature")
    parser.add_argument("--refresh-manual-results", action="store_true",
                        help="replace manual result examples from a complete verified replay")
    args = parser.parse_args()
    if args.refresh_manual_results and not args.require_oracles:
        parser.error("--refresh-manual-results requires --require-oracles")
    registry = read_registry(args.registry, parser)
    log = args.ctest.read_text(encoding="utf-8")
    if not re.search(r"(?m)^100% tests passed, 0 tests failed out of [1-9]\d*\s*$", log):
        parser.error("CTest did not report a complete passing run")
    rows = [ROW.fullmatch(line.strip()) for line in log.splitlines() if "registration_check " in line]
    if not rows or None in rows:
        parser.error("missing or incomplete registration replay rows")
    check_route_replays(rows, registry, parser)
    test_names, receipts = check_oracle_receipts(log, rows, parser, args.require_oracles)

    imports = [IMPORT_ROW.fullmatch(line.strip()) for line in log.splitlines() if "import_check " in line]
    if not imports or None in imports:
        parser.error("missing or incomplete typed import replay rows")
    check_example_run(log, imports, receipts, parser)
    observed = {match["selector"] for match in imports}
    required = {selector for example in REFERENCE_CASES.values() for _, _, selector in example['operands']}
    required.update(ADDITIONAL_IMPORT_SELECTORS)
    if required != observed:
        parser.error(f"unverified import selectors {sorted(required - observed)}; "
                     f"unexpected selectors {sorted(observed - required)}")
    for row in imports:
        selector = row["selector"]
        expected = CANONICAL_IMPORT_FORMATS.get(selector, selector.split("/", 1)[0])
        if row["format"] != expected:
            parser.error(f"{selector} returned {row['format']}, expected canonical format {expected}")
    signatures = {(match["selector"], match["domain"], match["size"]) for match in imports}
    faults = sum(int(match["faults"]) for match in imports)
    print(f"Verified {len(observed)} typed import selectors in {len(imports)} fixtures "
          f"({len(signatures)} selector/result-domain/descriptor-size combinations), "
          f"{3 * len(imports)} malformed descriptors, {faults} allocation failures "
          f"and {2 * len(imports)} adjacent import work/live cap pairs.")

    exports = [EXPORT_ROW.fullmatch(line.strip()) for line in log.splitlines() if "export_check " in line]
    if not exports or None in exports:
        parser.error("missing or incomplete export replay rows")
    targets = {match["target"] for match in exports}
    required_targets = set(REQUIRED_EXPORT_FORMATS)
    if targets != required_targets:
        parser.error(f"unverified export targets {sorted(required_targets - targets)}; "
                     f"unexpected targets {sorted(targets - required_targets)}")
    required_pairs = {(target, format_id) for target, formats in REQUIRED_EXPORT_FORMATS.items()
                      for format_id in formats}
    observed_pairs = {(row["target"], row["format"]) for row in exports if int(row["bytes"]) > 0}
    if required_pairs - observed_pairs:
        parser.error(f"missing nonempty export format/target evidence {sorted(required_pairs - observed_pairs)}")
    if any(int(match["edge"]) != (int(match["bytes"]) > 0) for match in exports):
        parser.error("nonempty export lacks an adjacent output cap pair")
    signatures = {(match["format"], match["target"], match["domain"]) for match in exports}
    faults = sum(int(match["faults"]) for match in exports)
    edges = sum(int(match["edge"]) for match in exports)
    print(f"Verified {len(targets)} built-in export targets in {len(exports)} fixtures "
          f"({len(signatures)} format/target/domain combinations), {3 * len(exports)} guard refusals, "
          f"{faults} allocation failures and {edges} adjacent explicit output cap pairs.")
    check_manual_results(rows, registry, args.refresh_manual_results, parser)
    if args.matrix:
        write_matrix(args.matrix, registry, test_names, rows, receipts)


if __name__ == "__main__":
    main()
