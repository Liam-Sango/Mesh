#!/usr/bin/env python3
"""Check the registry contract, replay evidence and compiled reference suite."""

import argparse
import json
from pathlib import Path
import re

from mesh_test_inventory import check_evidence
from mesh_inventory import CAPABILITIES, PRIMARY_INPUTS, catalogue_entries
from mesh_registry_docs import BRIDGE_CONTRACTS, REFERENCE_CASES, ROUTE_CONTRACTS
from mesh_request_schemas import registry_schemas


def passing_test_count(log):
    """Accept both CTest success summaries, with and without the zero failure count."""
    totals = re.findall(r"^100% tests passed(?:, 0 tests failed)? out of ([1-9]\d*)[ \t\r]*$", log, re.M)
    return int(totals[0]) if len(totals) == 1 else 0


ROW = re.compile(
    r"(?:(?P<test>\d+):\s+)?registration_check (?P<pin>\S+) op=(?P<operation>\S+) domain=(?P<domain>[0-8]) "
    r"inputs=(?P<inputs>\(none\)|[0-8](?:,[0-8])*) "
    r"guards=(?P<guards>[1-9]\d*) faults=(?P<faults>[1-9]\d*) "
    r"work=(?P<work>[1-9]\d*) live_extra=(?P<live>[1-9]\d*) "
    r"format=(?P<format>\S+) guarantee=(?P<guarantee>[0-2]) "
    r"ownership=(?P<ownership>[1-9]\d*)(?: instrumentation=(?P<instrumentation>asan-ubsan))?"
)
IMPORT_ROW = re.compile(
    r"(?:(?P<test>\d+):\s+)?import_check (?P<selector>\S+) format=(?P<format>\S+) "
    r"domain=(?P<domain>[0-8]) size=(?P<size>[1-9]\d*) "
    r"guards=3 faults=(?P<faults>[1-9]\d*) work=(?P<work>[1-9]\d*) live_extra=(?P<live>[1-9]\d*)"
)
ORACLE_ROW = re.compile(
    r"(?P<test>\d+):\s+registration_oracle (?P<pin>\S+) "
    r"inputs=(?P<inputs>\(none\)|[0-8](?:,[0-8])*) domain=(?P<domain>[0-8]) "
    r"case=(?P<case>[a-z][a-z0-9-]*) checks=(?P<checks>[1-9]\d*)"
)
EXPORT_ROW = re.compile(
    r"(?:(?P<test>\d+):\s+)?export_check (?P<format>\S+) target=(?P<target>\S+) domain=(?P<domain>[0-8]) "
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
    "S57.frontier.compile.v1": {((domain,), RATIONAL) for domain in (BOOLEAN, RATIONAL)},
    **{f"S60.add.{name}.v1": {((domain,) * arity, domain) for domain in (INTEGER, RATIONAL)}
       for name, arity in (("add", 2), ("multiply", 2), ("evaluate", 1), ("sum", 1), ("weighted_sum", 2))},
    "S18.tt.expectation.v1": {((domain, domain), RATIONAL) for domain in (NATURAL, INTEGER, RATIONAL)},
    "S24.walsh.pullback.v1": {((domain, GF2), domain) for domain in (INTEGER, RATIONAL, INTERVAL)},
    "S30.recurrence.advance.v1": {((MODULAR,), NATURAL), ((GF2,), GF2)},
    "S33.factor_graph.witness.v1": {((domain,), NATURAL) for domain in (BOOLEAN, MINPLUS)},
    "S35.numeric_dag.reachability.v1": {((domain,), BOOLEAN) for domain in (BOOLEAN, NATURAL, RATIONAL, MINPLUS)},
    "S38.pgf.moments12.v1": {((domain,), INTEGER) for domain in (RATIONAL, INTERVAL)},
    "S39.stats.moments12.v1": {((domain,), INTEGER) for domain in (INTEGER, RATIONAL, INTERVAL)},
    **{pin: {((domain,), domain) for domain in (BOOLEAN, NATURAL, RATIONAL, MINPLUS)}
       for pin in ("S51.inference.validate.v1", "S52.inference.prepare.v1",
                   "S52.inference.total.v1", "S52.inference.marginal.v1", "S53.inference.condition.v1")},
    "S51.inference.bag.v1": {((domain,), NATURAL) for domain in (BOOLEAN, NATURAL, RATIONAL, MINPLUS)},
    "S53.inference.witness.v1": {((domain,), NATURAL) for domain in (BOOLEAN, MINPLUS)},
    "S55.inference.topk.v1": {((MINPLUS,), NATURAL)},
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
inference.input@1/from-factor-graph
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
""".split()) | frozenset(selector for case in REFERENCE_CASES.values()
                         for _, selector in case.get("related_inputs", ()))


def check_binding(entry, route, parser):
    """Check compiled pins and guarantees independently of generated examples."""
    ident, pin = entry["id"], route["pin"]
    if not pin.endswith(".v1") or (pin.startswith("S") and not pin.startswith(ident + ".")):
        parser.error(f"incorrect pin ownership or version for {ident}: {pin}")
    if ident in CAPABILITIES:
        if not pin.startswith(ident + ".") or route["guarantee"] != entry["guarantee"]:
            parser.error(f"incorrect specialist pin or guarantee for {ident}: {pin}")
        if route["operation"] not in {op["request"] for op in entry["operations"]}:
            parser.error(f"undeclared specialist observation {route['operation']} for {ident}")
        # Observations on a prepared handle consume the preparation result,
        # not the input accepted by that family's constructor.
        expected_input = {
            "chebyshev.evaluate": "vector.number@1,vector.number@1",
            "implicit.directional": "vector.number@1,vector.number@1,vector.number@1",
            "quadrature.integrate": "vector.number@1,vector.number@1",
            "contraction.enclose": "vector.number@1,vector.number@1",
            "contraction.point": "vector.number@1,vector.number@1",
            "taylor.advance": "vector.number@1,vector.number@1",
            "parse.count": "vector.number@1,vector.number@1",
            "parse.inside": "vector.number@1,vector.number@1",
            "parse.feasible": "vector.number@1,vector.number@1",
            "parse.minimum": "vector.number@1,vector.number@1",
            "parse.traceback": "vector.number@1,vector.number@1",
            "parse.gradient": "vector.number@1,vector.number@1",
            "tree.weight": "vector.number@1,vector.number@1",
            "tree.best": "vector.number@1,vector.number@1",
            "tree.witness": "vector.number@1,vector.number@1",
            "subset.zeta": "vector.number@1",
            "subset.mobius": "vector.number@1",
            "matroid.graphic_independent": "vector.number@1,vector.number@1",
            "matroid.graphic_basis": "vector.number@1,vector.number@1",
            "matroid.linear_independent": "vector.number@1,vector.number@1",
            "matroid.linear_basis": "vector.number@1,vector.number@1",
            "monte.estimate": "vector.number@1,vector.number@1",
            "calculus.hvp": "expression.dag@1,vector.number@1,vector.number@1",
            "quadratic.optimality": "vector.number@1,vector.number@1",
            "lp.maximize": "vector.number@1,vector.number@1",
            "lp.value": "vector.number@1,vector.number@1",
            "proximal.solve": "vector.number@1,vector.number@1",
            "support.vertices": "vector.number@1,vector.number@1",
            "support.bounded": "vector.number@1,vector.number@1",
            "support.sum": "convex.support@1,convex.support@1",
            "support.hull": "convex.support@1,convex.support@1",
            "support.pullback": "vector.number@1,vector.number@1",
            "support.affine": "convex.support@1,vector.number@1,vector.number@1",
            "support.value": "convex.support@1",
            "sylvester.prepare": "vector.number@1",
            "sylvester.solve": "linear.spectrum@1,linear.spectrum@1,vector.number@1",
            "rounding.compress": "function.tt@1,scalar.rational@1",
            "rounding.train": "tensor.rounding@1",
            "rounding.error": "tensor.rounding@1",
            "hmatrix.dense": "vector.number@1",
            "hmatrix.factor": "vector.number@1,vector.number@1",
            "hmatrix.hstack": "linear.hmatrix@1,linear.hmatrix@1",
            "hmatrix.vstack": "linear.hmatrix@1,linear.hmatrix@1",
            "hmatrix.add": "linear.hmatrix@1,linear.hmatrix@1",
            "hmatrix.multiply": "linear.hmatrix@1,linear.hmatrix@1",
            "hmatrix.matvec": "linear.hmatrix@1,vector.number@1",
            "projection.residual": "vector.number@1,vector.number@1",
            "projection.apply": "vector.number@1,vector.number@1",
            "reduced.build": "linear.csr@1,linear.csr@1,linear.csr@1",
            "reduced.state": "linear.reduced@1,vector.number@1,vector.number@1",
            "reduced.lift": "linear.reduced@1,vector.number@1,vector.number@1",
            "reduced.error": "linear.reduced@1,vector.number@1,vector.number@1",
            "polynomial.tree_evaluate": "polynomial.tree@1,vector.number@1",
            "polynomial.tree_interpolate": "polynomial.tree@1,vector.number@1",
            "series.add": "vector.number@1,vector.number@1",
            "series.multiply": "vector.number@1,vector.number@1",
            "signal.convolve_integer": "vector.number@1,vector.number@1",
            "signal.convolve_p2013265921": "vector.number@1,vector.number@1",
            "signal.convolve_p1811939329": "vector.number@1,vector.number@1",
            "jet.add": "algebra.jet@1,algebra.jet@1",
            "jet.multiply": "algebra.jet@1,algebra.jet@1",
            "jet.reciprocal": "algebra.jet@1",
            "jet.compose": "algebra.jet@1,algebra.jet@1",
            "jet.derivative": "algebra.jet@1",
            "haar.reconstruct": "field.haar@1",
            "haar.point": "field.haar@1",
            "haar.threshold": "field.haar@1",
            "haar.error": "field.haar@1",
            "linear.qr_factor": "linear.csr@1,linear.qr_schedule@1",
            "linear.qr_apply": "linear.qr@1,vector.number@1",
            "linear.qr_transpose": "linear.qr@1,vector.number@1",
            "linear.qr_solve": "linear.qr@1,vector.number@1",
            "linear.qr_norms": "linear.qr@1",
            "linear.cg": "linear.csr@1,vector.number@1",
            "linear.gmres": "linear.inverse@1,vector.number@1",
            "linear.certify_inverse": "linear.inverse@1,vector.number@1,vector.number@1",
            "network.potential": "linear.laplacian@1,vector.number@1",
            "network.energy": "linear.laplacian@1,vector.number@1",
            "moments.apply": "moments.raw@1,moments.transfer@1",
            "inference.bag": "inference.tree@1",
            "inference.total": "inference.messages@1",
            "inference.marginal": "inference.messages@1",
        }.get(route["operation"], PRIMARY_INPUTS[ident])
        if route["operation"] == "linear.describe_pattern":
            expected_input = "linear.pattern@1"
        elif route["operation"] == "linear.ldlt":
            expected_input = "linear.csr@1,linear.pattern@1"
        elif route["operation"] in {"linear.solve", "linear.block_apply", "linear.condense", "linear.schur_solve"}:
            factor = "linear.ldlt@1" if ident == "S67" else expected_input
            expected_input = f"{factor},vector.number@1"
        elif route["operation"] == "circuit.sample":
            expected_input = "circuit.sampler@1"
        elif ident in {"S58", "S60"} and route["operation"] in {
                "set.union", "set.intersection", "function.add", "function.multiply", "function.weighted_sum"}:
            expected_input = f"{expected_input},{expected_input}"
        if route["inputs"] != expected_input:
            parser.error(f"{pin} requires {expected_input}, got {route['inputs']}")


def read_registry(path, parser):
    catalogue = {entry["id"]: entry for entry in catalogue_entries()}
    if set(catalogue) != set(REFERENCE_CASES):
        parser.error("catalogue and reference examples must identify the same specialists")
    required = {(specialist, op["request"]): op["contract"]
                for specialist, entry in catalogue.items() for op in entry["operations"]}
    contracts = {**BRIDGE_CONTRACTS, **required}
    groups = []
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
            groups.append(group)
            continue
        row = REGISTRY_ROW.fullmatch(line)
        if not row or row["specialist"] != group:
            parser.error(f"unrecognized registry row {line!r}")
        pin = row["pin"]
        if pin in registry:
            parser.error(f"duplicate implementation {pin}")
        if group in catalogue:
            check_binding(catalogue[group], row, parser)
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
    expected_groups = [*catalogue, "core"]
    if groups != expected_groups:
        parser.error(f"expected registry groups in order {expected_groups}, got {groups}")
    for ident, case in REFERENCE_CASES.items():
        route = registry.get(case["pin"])
        if (not route or route["specialist"] != ident or route["operation"] != case["operation"]):
            parser.error(f"missing or mismatched reference pin for {ident}")
        if ident in CAPABILITIES:
            selectors = [selector for _, _, selector in case["operands"]]
            operands = selectors + (["linear.pattern@1"] if case.get("prepare_pattern") else [])
            if (set(selectors) != set(catalogue[ident]["inputs"])
                    or ordered_inputs(route["inputs"]) != tuple(operands)):
                parser.error(f"incorrect reference inputs for {ident}")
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


def passing_tests(log):
    return set(re.findall(r"(?m)\bTest\s+#\s*(\d+):\s+(\S+)\s+\.+\s+Passed\b", log))


def check_memory_evidence(rows, registry, test_names, log, parser, require_sanitizers=False):
    passed = passing_tests(log)
    by_pin = {pin: [] for pin in registry}
    for row in rows:
        test = row["test"]
        if (test, test_names.get(test)) not in passed:
            parser.error(f"{row['pin']} memory replay has no matching passing CTest run")
        if require_sanitizers and row["instrumentation"] != "asan-ubsan":
            parser.error(f"{row['pin']} in {test_names[test]} lacks ASan and UBSan evidence")
        # The native replay checks returned ownership, independent retention
        # and final cleanup, in addition to releasing each replay operand.
        expected = 3 + len(ordered_inputs(row["inputs"]))
        if int(row["ownership"]) != expected:
            parser.error(f"{row['pin']} reported {row['ownership']} ownership checks, expected {expected}")
        by_pin[row["pin"]].append(row)
    summary = {}
    for pin, replays in by_pin.items():
        available = registry[pin]["status"] == "available"
        if available != bool(replays):
            parser.error(f"{pin} has unexpected memory replay coverage for status {registry[pin]['status']}")
        summary[pin] = {
            "fixtures": len(replays),
            "guards": sum(int(row["guards"]) for row in replays),
            "allocation_faults": sum(int(row["faults"]) for row in replays),
            "work_cap_pairs": len(replays),
            "live_cap_pairs": len(replays),
            "ownership_checks": sum(int(row["ownership"]) for row in replays),
        }
    owners = {registry[pin]["specialist"] for pin, replays in by_pin.items() if replays} - {"core"}
    print(f"Verified {sum(item['ownership_checks'] for item in summary.values())} ownership checks "
          f"across {sum(bool(replays) for replays in by_pin.values())} registrations "
          f"covering {len(owners)} specialists.")
    return summary


def write_matrix(path, registry, test_names, replays, receipts, memory_evidence):
    kinds = ("specialist", "operation", "inputs", "output", "guarantee", "status", "reason")
    pins = {pin: {**{key: row[key] for key in kinds}, "replays": [], "oracle_receipts": [],
                  "memory_contract": memory_evidence[pin]}
            for pin, row in sorted(registry.items())}
    specialists = {ident: {"verified": [], "unavailable": []} for ident in REFERENCE_CASES}
    core = {"verified": [], "unavailable": []}
    for pin, record in pins.items():
        owner = record["specialist"]
        group = core if owner == "core" else specialists[owner]
        group["verified" if record["status"] == "available" else "unavailable"].append(pin)
    for rows, section in ((replays, "replays"), (receipts, "oracle_receipts")):
        for row in rows:
            record = {"ctest": test_names.get(row["test"]),
                      "operand_domains": [int(item) for item in ordered_inputs(row["inputs"])],
                      "result_domain": int(row["domain"])}
            if section == "oracle_receipts":
                record.update(case=row["case"], checks=int(row["checks"]))
            else:
                record.update(guards=int(row["guards"]), allocation_faults=int(row["faults"]),
                              work_cap=int(row["work"]), extra_live_bytes=int(row["live"]),
                              ownership_checks=int(row["ownership"]))
            pins[row["pin"]][section].append(record)
        for routes in pins.values():
            routes[section].sort(key=lambda item: (item["ctest"] or "", item["operand_domains"],
                                                   item["result_domain"], item.get("case", "")))
    report = {
        "schema_version": 1,
        "scope": "Memory contract replays and explicit test receipts. Missing oracle receipts are unverified here.",
        "registrations": pins,
        "specialist_memory_coverage": specialists,
        "core_memory_coverage": core,
    }
    path.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    return report


def check_transfer_evidence(imports, exports, test_names, log, parser):
    passed = passing_tests(log)
    selectors, formats = {}, {}
    for rows, kind, key in ((imports, "import", "selector"), (exports, "export", "target")):
        for row in rows:
            name = test_names.get(row["test"])
            if (row["test"], name) not in passed:
                parser.error(f"{row[key]} {kind} replay has no matching passing CTest run")
            # Both transfer replay paths check resource cleanup and ownership.
            fixture = {"ctest": name, "domain": int(row["domain"]), "guards": 3,
                       "cleanup": "exercised", "ownership": "exercised",
                       "allocation_faults": int(row["faults"])}
            if kind == "import":
                fixture.update(descriptor_bytes=int(row["size"]), work_cap=int(row["work"]),
                               extra_live_bytes=int(row["live"]), work_cap_pairs=1, live_cap_pairs=1)
                group = selectors.setdefault(row["selector"], {"format": row["format"], "fixtures": []})
                group["fixtures"].append(fixture)
            else:
                fixture.update(output_bytes=int(row["bytes"]), output_cap_pairs=int(row["edge"]))
                group = formats.setdefault(row["target"], {}).setdefault(row["format"], [])
                group.append(fixture)
    for group in selectors.values():
        group["fixtures"].sort(key=lambda row: (row["ctest"], row["domain"], row["descriptor_bytes"]))
    for targets in formats.values():
        for fixtures in targets.values():
            fixtures.sort(key=lambda row: (row["ctest"], row["domain"], row["output_bytes"]))
    return selectors, formats


def write_memory_coverage(directory, matrix, replays, imports, exports, ctest_total, test_names):
    registrations = matrix["registrations"]
    groups = {owner: {"exercised": [], "unavailable": [], "missing": []}
              for owner in (*matrix["specialist_memory_coverage"], "core")}
    instrumented = {}
    by_test = {}
    for row in replays:
        if row["instrumentation"] == "asan-ubsan":
            instrumented[row["pin"]] = instrumented.get(row["pin"], 0) + 1
            counts = by_test.setdefault(row["pin"], {})
            name = test_names[row["test"]]
            counts[name] = counts.get(name, 0) + 1
    coverage = {}
    for pin, item in registrations.items():
        counts = item["memory_contract"]
        state = "unavailable" if item["status"] == "unavailable" else "missing"
        if counts["fixtures"]:
            state = "exercised"
        asan_ubsan = instrumented.get(pin, 0)
        sanitizer_state = "unverified"
        if asan_ubsan:
            sanitizer_state = "exercised" if asan_ubsan == counts["fixtures"] else "partial"
        coverage[pin] = {"owner": item["specialist"], "state": state, "reason": item["reason"],
                         "cleanup": "exercised" if counts["fixtures"] else "unverified", **counts,
                         "sanitizers": {"state": sanitizer_state, "asan_ubsan_fixtures": asan_ubsan,
                                        "asan_ubsan_by_ctest": by_test.get(pin, {})},
                         "fixtures_by_ctest": item["replays"]}
        groups[item["specialist"]][state].append(pin)
    core = groups.pop("core")

    report = {
        "schema_version": 1,
        "scope": "Contract fixtures in one passing verbose CTest run.",
        "ctest_passed": ctest_total,
        "unverified_dimensions": ["fuzzing", "composition"],
        "registrations": coverage,
        "specialists": groups,
        "core": core,
        "imports": imports,
        "exports": exports,
    }
    (directory / "memory-coverage.json").write_text(json.dumps(report, indent=2, sort_keys=True) + "\n",
                                                     encoding="utf-8")
    exercised = sum(item["state"] == "exercised" for item in coverage.values())
    unavailable = sum(item["state"] == "unavailable" for item in coverage.values())
    lines = ["# Memory contract coverage", "", report["scope"], "",
             f"{ctest_total} passing CTest tests, {len(groups)} specialists, and {len(coverage)} pins "
             f"({exercised} exercised, {unavailable} unavailable, {len(coverage) - exercised - unavailable} missing).",
             "", "Sanitizer coverage counts fixtures that explicitly report ASan and UBSan instrumentation. "
             "Fuzzing and composition are unverified by these receipts.", "",
             "Zero counts indicate absent fixture evidence. Empty exports have no adjacent output-cap pair.", "",
             "## Specialist and core coverage", "", "| Owner | Exercised pins | Unavailable pins | Missing pins |",
             "| --- | ---: | ---: | ---: |"]
    for owner, group in (*groups.items(), ("core", core)):
        lines.append(f"| {owner} | {len(group['exercised'])} | {len(group['unavailable'])} | {len(group['missing'])} |")
    lines.extend(["", "## Registration evidence", "",
                  "| Pin | Owner | State | Fixtures | Guards | Allocation faults | Work cap pairs | "
                  "Live cap pairs | Ownership checks | Cleanup | ASan + UBSan |",
                  "| --- | --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | --- | --- |"])
    for pin, item in coverage.items():
        state = f"{item['state']} ({item['reason']})" if item["reason"] else item["state"]
        lines.append(f"| `{pin}` | {item['owner']} | {state} | {item['fixtures']} | {item['guards']} | "
                     f"{item['allocation_faults']} | {item['work_cap_pairs']} | {item['live_cap_pairs']} | "
                     f"{item['ownership_checks']} | {item['cleanup']} | {item['sanitizers']['state']} |")

    lines.extend(["", "## Typed import evidence", "", "Each fixture exercises ownership and cleanup.", "",
                  "| Selector | Canonical format | Fixtures | Guards | Allocation faults | Work cap pairs | Live cap pairs |",
                  "| --- | --- | ---: | ---: | ---: | ---: | ---: |"])
    for selector, item in sorted(imports.items()):
        fixtures = item["fixtures"]
        faults = sum(row["allocation_faults"] for row in fixtures)
        lines.append(f"| `{selector}` | `{item['format']}` | {len(fixtures)} | {3 * len(fixtures)} | "
                     f"{faults} | {len(fixtures)} | {len(fixtures)} |")
    lines.extend(["", "## Export evidence", "", "Each fixture exercises ownership and cleanup.", "",
                  "| Target | Source format | Fixtures | Guards | Allocation faults | Output cap pairs |",
                  "| --- | --- | ---: | ---: | ---: | ---: |"])
    for target, formats in sorted(exports.items()):
        for format_id, fixtures in sorted(formats.items()):
            faults = sum(row["allocation_faults"] for row in fixtures)
            pairs = sum(row["output_cap_pairs"] for row in fixtures)
            lines.append(f"| `{target}` | `{format_id}` | {len(fixtures)} | {3 * len(fixtures)} | {faults} | {pairs} |")
    (directory / "memory-coverage.md").write_text("\n".join(lines) + "\n", encoding="utf-8")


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
        if route["specialist"] in CAPABILITIES and row["guarantee"] != "0":
            parser.error(f"{pin} replayed without the declared exact guarantee")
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
    parser.add_argument("--matrix", type=Path, help="write the JSON matrix and companion coverage reports")
    parser.add_argument("--require-inputs", action="store_true",
                        help="check public input families and write functional evidence alongside the matrix")
    parser.add_argument("--require-oracles", action="store_true", help="require an oracle receipt for every replayed signature")
    parser.add_argument("--require-sanitizers", action="store_true",
                        help="require the ASan and UBSan build marker on every registration fixture")
    parser.add_argument("--refresh-manual-results", action="store_true",
                        help="replace manual result examples from a complete verified replay")
    args = parser.parse_args()
    if args.require_inputs and not (args.matrix and args.require_oracles):
        parser.error("--require-inputs requires --matrix and --require-oracles")
    if args.matrix:
        companions = [args.matrix.parent / name for name in (
            "input-coverage.json", "input-coverage.md", "input-grids.json",
            "memory-coverage.json", "memory-coverage.md")]
        outputs = [args.matrix, *companions]
        destinations = {path.resolve() for path in outputs}
        if len(destinations) != len(outputs) or destinations & {args.registry.resolve(), args.ctest.resolve()}:
            parser.error("matrix, companion reports and input files must use distinct paths")
        if args.require_inputs:
            for path in companions[:3]:
                path.unlink(missing_ok=True)
    if args.refresh_manual_results and not args.require_oracles:
        parser.error("--refresh-manual-results requires --require-oracles")
    registry = read_registry(args.registry, parser)
    log = args.ctest.read_text(encoding="utf-8")
    ctest_total = passing_test_count(log)
    if not ctest_total:
        parser.error("CTest did not report a complete passing run")
    rows = [ROW.fullmatch(line.strip()) for line in log.splitlines() if "registration_check " in line]
    if not rows or None in rows:
        parser.error("missing or incomplete registration replay rows")
    check_route_replays(rows, registry, parser)
    test_names, receipts = check_oracle_receipts(log, rows, parser, args.require_oracles)
    memory_evidence = check_memory_evidence(rows, registry, test_names, log, parser, args.require_sanitizers)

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
    import_evidence, export_evidence = check_transfer_evidence(imports, exports, test_names, log, parser)
    signatures = {(match["format"], match["target"], match["domain"]) for match in exports}
    faults = sum(int(match["faults"]) for match in exports)
    edges = sum(int(match["edge"]) for match in exports)
    print(f"Verified {len(targets)} built-in export targets in {len(exports)} fixtures "
          f"({len(signatures)} format/target/domain combinations), {3 * len(exports)} guard refusals, "
          f"{faults} allocation failures and {edges} adjacent explicit output cap pairs.")
    if args.require_oracles:
        try:
            check_evidence(registry, test_names, rows, receipts, log)
        except ValueError as error:
            parser.error(str(error))
    check_manual_results(rows, registry, args.refresh_manual_results, parser)
    if args.matrix:
        matrix = write_matrix(args.matrix, registry, test_names, rows, receipts, memory_evidence)
        write_memory_coverage(args.matrix.parent, matrix, rows, import_evidence, export_evidence, ctest_total, test_names)

        if args.require_inputs:
            from mesh_input_coverage import functional_report, write_report
            try:
                report = functional_report(matrix, import_evidence, export_evidence, passing_tests(log), log)
            except ValueError as error:
                parser.error(str(error))
            write_report(args.matrix.parent, report)


if __name__ == "__main__":
    main()
