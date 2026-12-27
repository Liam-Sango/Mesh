"""Run the development benchmark and validate a complete, fresh report."""
import argparse
import json
import platform
import re
import subprocess
import sys
from pathlib import Path


def value(token):
    sample = re.fullmatch(r"([\d.]+)\[([\d.]+),([\d.]+)\]", token)
    if sample:
        median, low, high = map(float, sample.groups())
        if not 0 <= low <= median <= high:
            raise ValueError(f"invalid sample range {token}")
        return dict(median=median, minimum=low, maximum=high)
    if re.fullmatch(r"-?(0|[1-9]\d*)", token):
        return int(token)
    if re.fullmatch(r"-?\d+\.\d+", token):
        return float(token)
    return token


def fields(tokens):
    result = {}
    for token in tokens:
        key, raw = token.split("=", 1)
        if key in result:
            raise ValueError(f"duplicate field {key}")
        result[key] = value(raw)
    return result


def validate(row):
    # DAG checks all four return codes in C before emitting the record.
    if row["case"] == "dag":
        refs = ["propagation", "explicit"]
    else:
        status = "infeasible" if row.get("feasible") == "no" else "ok"
        refs = [k for k, v in row.items() if v == status and k not in ("direct", "routed")]
        if len(refs) != 2 or any(row[k] != status for k in ("direct", "routed")):
            raise ValueError(f"methods disagree on {row['case']}")
    row["references"] = refs
    for method in ("direct", "routed"):
        peak = row.get(method + "_peak_bytes", row.get(method + "_peak"))
        work = row.get(method + "_work", row.get(method + "_charged_work"))
        if work is None:
            work = sum(v for k, v in row.items() if k.startswith(method + "_") and k.endswith("_work"))
        if not (0 < peak <= row["byte_cap"] and 0 < work <= row["work_cap"]):
            raise ValueError(f"invalid resource usage for {method}")
    for name in refs:
        memory = next((row[k] for k in (name + "_peak_bytes", name + "_upper_bytes",
                                        name + "_bytes_upper", "reference_upper_bytes") if k in row), 0)
        work = row.get(name + "_upper_work", row.get(name + "_work_upper", 0))
        if not (0 < memory <= row["byte_cap"] and 0 < work <= row["work_cap"]):
            raise ValueError(f"invalid reference bounds for {name}")
    if "direct_us" in row:
        # Match the two reference timers to the names used in this case.
        for key, name in zip(("structured_us", "explicit_us"), refs):
            row[name + "_us"] = row.pop(key)
        row["timing"] = "checked_trial"
    else:
        row["timing"] = "job" if "direct_job_us" in row else "phases"
    for method in refs + ["direct", "routed"]:
        if not samples(row, method):
            raise ValueError(f"missing timings for {method}")


def samples(row, method):
    return [v["median"] for k, v in row.items() if isinstance(v, dict)
            and k.endswith("_us") and (k == method + "_us" or k.startswith(method + "_"))]


def parse(output, expected, seeds):
    results = {}
    pending = {}
    current = None
    for line in output.splitlines():
        if not line.strip():
            continue
        kind, *tokens = line.split()
        if kind == "@@":
            identifier, name = tokens
            if identifier in results or pending or expected.get(identifier) != name:
                raise ValueError(f"unexpected specialist {identifier}")
            current = results[identifier] = dict(name=name, cases=[], boundaries=[], routes=[])
        elif current is None:
            raise ValueError("missing specialist header")
        elif kind.startswith("route="):
            route = kind.split("=", 1)[1]
            if not route.startswith(identifier + "."):
                raise ValueError(f"unexpected route {route}")
            if route not in current["routes"]:
                current["routes"].append(route)
        elif kind == "timings" and not pending:
            pending = fields(tokens)
        elif kind.startswith("work_caps_"):
            row = dict(case=kind[len("work_caps_"):], **fields(tokens))
            if not row.get("implementation", identifier + ".").startswith(identifier + "."):
                raise ValueError(f"wrong implementation for {identifier}")
            if kind.endswith(("_adjacent", "_output")):
                current["boundaries"].append(row)
            else:
                row.update(pending)
                validate(row)
                current["cases"].append(row)
            pending = {}
        else:
            raise ValueError(f"unrecognized benchmark record {kind}")
    if pending or results.keys() != expected.keys():
        raise ValueError("incomplete specialist report")
    for identifier, group in results.items():
        for seed in range(1, seeds + 1):
            rows = [r for r in group["cases"] if r["seed"] == seed and r.get("feasible") != "no"]
            if len(rows) < 2 or not group["boundaries"]:
                raise ValueError(f"incomplete scale or boundary sweep for {identifier}, seed {seed}")
    return results


def summary(results):
    print("Checked cases    routed us     ref 1 us     ref 2 us   peak B  timing         specialist")
    for identifier, group in results.items():
        rows = group["cases"]
        def span(method):
            totals = [sum(samples(r, r["references"][method] if isinstance(method, int) else method))
                      for r in rows]
            return f"{min(totals):.3g}-{max(totals):.3g}"
        peak = max(r.get("routed_peak_bytes", r.get("routed_peak")) for r in rows)
        print(f"{identifier} {len(rows):6} {span('routed'):>13} {span(0):>12} "
              f"{span(1):>12} {peak:8}  {rows[0]['timing']:14} {group['name']}")
    print("Ranges across cases use medians, summed for phased runs. Peak is Mesh routed live bytes.")
    print("Reference names, memory bounds, scales, direct calls and boundary checks are in JSON.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    modes = parser.add_mutually_exclusive_group()
    modes.add_argument("--quick", action="store_true", help="one seed per scale (default)")
    modes.add_argument("--full", action="store_true", help="three seeds per scale")
    parser.add_argument("--binary", type=Path, default=Path("build/make/benchmarks/mesh_benchmark"))
    parser.add_argument("--specialist", type=str.upper, metavar="ID")
    parser.add_argument("--json", type=Path, metavar="FILE")
    args = parser.parse_args()
    sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
    from mesh_inventory import catalogue_entries
    expected = {s["id"]: s["slug"] for s in catalogue_entries()}
    mode = "full" if args.full else "quick"
    command = [str(args.binary.resolve()), "--" + mode]
    if args.specialist:
        if args.specialist not in expected:
            parser.error("unknown specialist " + args.specialist)
        expected = {args.specialist: expected[args.specialist]}
        command.append(args.specialist)
    try:
        run = subprocess.run(command, stdout=subprocess.PIPE, text=True, check=True)
        results = parse(run.stdout, expected, 3 if args.full else 1)
        report = dict(schema="mesh.benchmark.v1", mode=mode, platform=platform.platform(),
                      samples=7, work_model="mesh.work.v1", specialists=results)
        path = args.json or args.binary.parent / (mode + "-" + (args.specialist or "all") + ".json")
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(json.dumps(report, indent=2, allow_nan=False) + "\n", encoding="utf-8")
    except (OSError, subprocess.CalledProcessError, ValueError, KeyError, TypeError) as error:
        parser.error(str(error))
    summary(results)
    print(f"Saved {path}")


if __name__ == "__main__":
    main()
