"""Compare isolated, instrumented accounting replays with ordinary v2 captures."""
import argparse
from collections import Counter, defaultdict
import json
import os
from pathlib import Path
import subprocess
import sys

if __package__ in (None, ""):
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from registrations.sources import complete_coverage
from inventory.catalogue import read_json, require, unique_object
from registrations.phase_sweep import key
from registrations.work_contracts import capture_identity, records
from registrations.report import oracle, programs, select, unsigned, validate
from reporting.evidence import fingerprint, native_environment, provenance, publish


PRIMITIVES = ("multiplies", "divisions", "shifts", "linear_limb_ops", "limb_passes")


PRICES = (*PRIMITIVES, "repriced", "structural", "structural_visits", "unpriced_visits")
TOTALS = ("charged", *PRICES, "enrollment_units", "unrepriced")


def verify(row, reference):
    trial = reference["success"]
    for field in ("operand_fingerprint_scheme", "operand_exports", "pin", "shape", "variant",
                  "capacity_witness", "success", "result"):
        require(row[field] == reference[field], f"changed {field}")
    for field, name in (("charged", "work_units"), ("scoped", "inner_units"),
                        ("peak", "peak_reserved"), ("issued", "reserved_units"),
                        ("released", "released_units"), ("debits", "debit_fingerprint")):
        require(row[field] == trial[name], f"changed {name}")
    require(all(unsigned(row.get(name)) for name in ("opened", *PRICES)),
            "invalid recount totals")
    require(sum(row[k] for k in PRIMITIVES) <= row["repriced"] <= row["charged"] and
            bool(row["repriced"]) == any(row[k] for k in PRIMITIVES) and
            (row["opened"] or not row["issued"]) and
            row["issued"] == row["released"] + row["scoped"], "unbalanced recount")
    sites, total, events = set(), 0, 0
    for path, line, visits, units, maximum in row["sites"]:
        require(isinstance(path, str) and path and all(unsigned(x) for x in (line, visits, units, maximum))
                and line and visits and maximum <= units <= visits * maximum
                and (path, line) not in sites, "invalid debit site")
        sites.add((path, line))
        total += units
        events += visits
    require(events == sum(row[k] for k in PRIMITIVES) + row["structural_visits"] + row["unpriced_visits"],
            "missing or duplicated debit visits")
    require(not row["structural"] or row["structural_visits"], "missing structural visits")
    require(total == row["charged"], "missing or duplicated site work")


def capture(directory, source, pins, report):
    exe = directory / ("mesh_pin_" + source + (".exe" if os.name == "nt" else ""))
    digest = fingerprint(exe)
    env = native_environment(MESH_BENCH_PINS=",".join(pins), MESH_BENCH_WORK_POLICY=report["work_policy"],
                             MESH_BENCH_PRECISE=str(int(report["precise"])))
    process = subprocess.run([str(exe)], env=env, text=True, capture_output=True)
    require(process.returncode == 0 and digest == fingerprint(exe),
            f"{source}: changed or failed executable {process.returncode} {process.stderr[:500]}")
    expected, receipts = {}, Counter()
    for pin in pins:
        group = report["registrations"][pin]["sources"][source]
        for ref in group["observations"]:
            require(key(ref) not in expected, "ambiguous observation")
            expected[key(ref)] = ref
        for receipt in group["receipts"]:
            receipts[pin, json.dumps(receipt, sort_keys=True)] += 1
    recounted = []
    for line in process.stdout.splitlines():
        if line.startswith("registration_oracle "):
            pin, receipt = oracle(line, source)
            if pin in pins:
                receipts[pin, json.dumps(receipt, sort_keys=True)] -= 1
        elif line.startswith("mesh_recount "):
            row = json.loads(line.partition(" ")[2], object_pairs_hook=unique_object)
            require(key(row) in expected, f"{source}: unexpected case {key(row)}")
            verify(row, expected.pop(key(row)))
            recounted.append(dict(source=source, **row))
    require(not expected and not any(receipts.values()), f"{source}: missing cases or changed oracle receipts")
    return digest, recounted


def enrollment_sites():
    """Resolve both source positions independently of the debit trace."""
    path = Path(__file__).resolve().parents[2] / "src/registry/modules.c"
    source = path.read_text(encoding="utf-8")
    start = source.index("MeshApiStatus mesh_work_registered(")
    stop = source.index("\n}", start)
    lines = [index for index, line in enumerate(source[:stop].splitlines(), 1)
             if index > source.count("\n", 0, start) and "mesh_api_charge(" in line]
    require(len(lines) == 2, "enrollment routine changed")
    return lines


def verify_enrollment(row, expected, lines):
    """Each prepared pin performs exactly one enrollment search."""
    seen = {line: (visits, units, maximum) for path, line, visits, units, maximum in row["sites"]
            if path.replace("\\", "/").endswith("src/registry/modules.c")}
    for line, count, price in zip(lines, (expected["visits"], expected["right_edges"]), (6, 1)):
        require(seen.get(line) == ((count, count * price, price) if count else None),
                f"{key(row)}: incorrect enrollment charge")
    row["enrollment_units"] = expected["units"]
    row["unrepriced"] = row["charged"] - row["repriced"] - row["structural"] - row["enrollment_units"]
    require(row["unpriced_visits"] == expected["visits"] + expected["right_edges"],
            f"{key(row)}: unexpected unpriced debit visits")
    require(row["unrepriced"] == 0, f"{key(row)}: missing or overlapping price coverage")


def summarize(cases, contracts):
    """Retain separate observed maxima for every registration and its residual."""
    grouped = defaultdict(list)
    for row in cases:
        grouped[row["pin"]].append(row)
    summary = {}
    for pin, rows in sorted(grouped.items()):
        totals = {k: sum(r[k] for r in rows) for k in TOTALS}
        gates = [r["capacity_witness"] for r in rows]
        observed = max(g["committed"] + g["required"] for g in gates)
        contract = contracts[pin]
        witness = next(r for r in rows if sum(r["capacity_witness"][k] for k in ("committed", "required")) == observed)
        summary[pin] = dict(cases=len(rows), totals=totals, maximum_observed_capacity=observed,
                            capacity_case={k: witness[k] for k in ("source", "shape", "variant", "capacity_witness")},
                            contract={k: contract[k] for k in ("operation", "source", "dispatch", "bound_notes",
                                                              "proof_dependencies", "review")},
                            maximum_observed_charge=max(r["charged"] for r in rows),
                            distinct_sites=len({(s[0], s[1]) for r in rows for s in r["sites"]}))
    return summary


def price_stream(cases):
    """Equal totals alone would miss a reordered sequence of debits."""
    prices = {(r["source"], *key(r), tuple(r["operand_exports"])):
              (r["debits"], *(r[k] for k in PRICES)) for r in cases}
    require(len(prices) == len(cases), "duplicate case")
    return prices


def run(directory, evidence):
    result = dict(schema="mesh.work-recount.v2", provenance=provenance(Path(__file__), sys.argv),
                  sites=["source", "line", "visits", "total", "maximum"], binaries={}, policies={})
    pins = select()
    contracts = {r["implementation"]: r for r in records()}
    lines = enrollment_sites()
    previous = baseline = None
    for policy in ("guaranteed", "incremental"):
        path = evidence / (policy + ".json")
        report = read_json(path)
        summary = validate(report)
        require(complete_coverage(report["registrations"]), f"{policy}: incomplete oracle inventory")
        require(report["work_policy"] == policy and pins.keys() == report["registrations"].keys(),
                "wrong policy or registration inventory")
        identity = capture_identity(report)
        require(baseline is None or identity == baseline, "changed policy capture inputs or binaries")
        baseline = identity
        cases = []
        for source, group in programs(pins).items():
            digest, rows = capture(directory, source, group, report)
            require(result["binaries"].setdefault(source, digest) == digest, "different builds across policies")
            for row in rows:
                verify_enrollment(row, contracts[row["pin"]]["enrollment"], lines)
            cases.extend(rows)
        require(len(cases) == summary["observations"] and {r["pin"] for r in cases} == set(pins), "incomplete recount")
        totals = {k: sum(r[k] for r in cases) for k in TOTALS}
        prices = price_stream(cases)
        if previous is not None:
            require(prices.keys() == previous.keys(), "policy cases changed")
            result["policy_price_differences"] = sum(previous[k] != prices[k] for k in prices)
            require(not result["policy_price_differences"], "tariffs or debit order differ between policies")
        previous = prices
        require(all(totals[k] for k in PRIMITIVES), "missing arithmetic hook coverage")
        result["policies"][policy] = dict(baseline=fingerprint(path), cases=cases, totals=totals,
                                          registrations=summarize(cases, contracts))
        print(policy, len(pins), "registrations", len(cases), "cases", totals, flush=True)
        del report
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    parser.add_argument("--evidence", type=Path, required=True)
    parser.add_argument("--json", type=Path, required=True)
    args = parser.parse_args()
    require(not args.json.name.startswith("mesh_pin_") and
            args.json.resolve() not in {(args.evidence / (p + ".json")).resolve()
                                        for p in ("guaranteed", "incremental")}, "output collides with input")
    publish(args.json, run(args.directory.resolve(), args.evidence))
