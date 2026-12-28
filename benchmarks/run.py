"""Run the development benchmark and validate a complete, fresh report."""
import argparse
import json
import math
import platform
import re
import subprocess
import sys
from pathlib import Path


sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from mesh_inventory import catalogue_entries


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


def check_output_boundary(measured, probe, suffix):
    """The refused limit must be exactly one byte below this case's output."""
    kind, separator, raw = str(measured.get("output", "")).rpartition(":")
    if not separator or not kind or not raw.isdecimal() or int(raw) <= 0:
        raise ValueError("missing measured output size")
    size = int(raw)
    if suffix == "output":
        valid = probe.get("output_pass_bytes") == size and probe.get("output_refusal_bytes") == size - 1
    elif "output_cap" in measured:
        valid = (measured["output_cap"] == size and probe.get("output_cap") == size - 1
                 and probe.get("output") == measured["output"])
    else:
        valid = probe.get("output") == f"{kind}:{size - 1}"
    if not valid or probe.get("direct") != "budget" or probe.get("routed") != "budget":
        raise ValueError(f"invalid output boundary for {measured['case']}")


INFERENCE_JOBS = {"S51": "validate", "S52": "prepare", "S53": "condition",
                  "S54": "statistics", "S55": "topk"}


def validate_inference(identifier, row):
    # Each seed fixes a message tree. S52 reuses one preparation for the
    # total and two endpoint marginals, including decoding all nine words.
    expected = {1: "chain", 2: "star", 3: "binary"}
    job = INFERENCE_JOBS[identifier]
    outputs = {"validate": "u64:48", "prepare": "i64:72", "condition": "i64:8",
               "statistics": "i64:16", "topk": f"u64:{8 * (1 + 3 * (1 + row['axes']))}"}
    if (row["case"] != "inference" or row.get("topology") != expected.get(row["seed"])
            or row.get("bags") != row["axes"] - 1 or row.get("output") != outputs[job]
            or row.get("output_cap") != int(outputs[job].split(":")[1])
            or row.get("implementation") != f"{identifier}.inference.{job}.v1"
            or row["references"] != ["specialized", "explicit"]):
        raise ValueError("invalid inference fixture")
    if job != "prepare":
        return
    validate_prepared_queries(row, 3)


def validate_prepared_queries(row, count):
    if row.get("query_count") != count:
        raise ValueError("incomplete prepared queries")
    for method in ("direct", "routed"):
        setup = row.get(f"setup_{method}_work")
        queries = row.get(f"queries_{method}_work")
        if (type(setup) is not int or type(queries) is not int or min(setup, queries) <= 0
                or setup + queries != row.get(method + "_charged_work")
                or not isinstance(row.get(f"setup_{method}_us"), dict)
                or not isinstance(row.get(f"queries_{method}_us"), dict)):
            raise ValueError(f"incomplete {method} query accounting")


COMPILED_JOBS = {"S56": "circuit.total", "S57": "frontier.compile", "S58": "zdd.union",
                 "S59": "circuit.prepare", "S60": "add.sum"}


def validate_compiled(identifier, row):
    axes, seed = row["axes"], row["seed"]
    sampling = identifier == "S59"
    depth = 0 if sampling else axes if identifier == "S57" else axes - seed
    size = 8 * (axes + 2) if sampling else 8
    output = f"u64:{size}" if sampling else "i64:8"
    if (row["case"] != "compiled" or row.get("depth") != depth
            or row.get("output") != output or row.get("output_cap") != size
            or row.get("implementation") != f"{identifier}.{COMPILED_JOBS[identifier]}.v1"
            or row["references"] != ["specialized", "explicit"]):
        raise ValueError("invalid compiled fixture")
    if sampling:
        validate_prepared_queries(row, 1)
        # A biased coordinate takes two bits per attempt, with 3/4 acceptance.
        # The first stream rejects once per coordinate, the third never does.
        expected = {"draws": 1, "actual_bits": axes * {1: 4, 2: 1, 3: 2}[seed],
                    "expected_bits_upper": axes * (2 if seed == 2 else 4),
                    "expected_bits_numerator": axes if seed == 2 else 8 * axes,
                    "expected_bits_denominator": 1 if seed == 2 else 3}
        if any(type(row.get(k)) is not int or row[k] != v for k, v in expected.items()):
            raise ValueError("invalid sample bit accounting")


SYSTEM_JOBS = {"S64": "blocks.solve", "S66": "pattern.analyze", "S67": "ldlt.solve",
               "S71": "bareiss.solve", "S72": "schur.solve",
               "S68": "qr.factor", "S69": "cg.solve", "S70": "gmres.solve",
               "S74": "inverse.certify", "S75": "network.resistance"}
TRANSFORM_JOBS = {"S76": "tree.evaluate", "S77": "series.reciprocal", "S78": "convolution.integer",
                  "S79": "jet.derivative", "S80": "haar.point"}
MODEL_JOBS = {"S73": "sylvester.solve", "S81": "rounding.error", "S82": "hmatrix.matvec",
              "S83": "projection.residual", "S85": "reduced.error"}
OPTIMIZATION_JOBS = {"S86": "expression.hvp", "S88": "quadratic.optimality", "S89": "lp.value",
                     "S90": "proximal.solve", "S99": "support.vertices"}
COMBINATORIAL_JOBS = {"S92": "parse.count", "S93": "tree.weight", "S94": "subset.zeta",
                      "S95": "matroid.graphic_independent", "S100": "monte.estimate"}
VALIDATED_JOBS = {"S84": "chebyshev.evaluate", "S87": "implicit.directional",
                  "S96": "quadrature.integrate", "S97": "contraction.enclose", "S98": "taylor.advance"}
REDUCTION_JOBS = {**VALIDATED_JOBS, **COMBINATORIAL_JOBS, **OPTIMIZATION_JOBS, **MODEL_JOBS, **SYSTEM_JOBS, **TRANSFORM_JOBS, "S61": "histogram.sum", "S62": "lumping.quotient", "S63": "group.orbits",
                  "S65": "population.factorial", "S91": "moments.apply"}


def validate_reduction(identifier, row):
    n, seed = row["size"], row["seed"]
    if identifier == "S66":
        answer = seed - 1 + sum(i * i for i in range(n + 2 - seed))
    elif identifier == "S74":
        answer = 2 * seed
    elif identifier == "S75":
        answer = n * seed
    elif identifier == "S76":
        answer = n * seed
    elif identifier == "S77":
        answer = seed ** (n - 1)
    elif identifier == "S78":
        answer = n * seed * seed
    elif identifier == "S79":
        answer = 2 * seed * seed
    elif identifier == "S80":
        answer = seed + 2
    elif identifier == "S73":
        answer = seed
    elif identifier == "S81":
        answer = seed ** 2
    elif identifier in {"S82", "S85"}:
        answer = n * seed
    elif identifier == "S83":
        answer = (n - 1) * seed ** 2
    elif identifier in {"S84", "S98"}:
        answer = n * seed
    elif identifier in {"S87", "S97"}:
        answer = seed
    elif identifier == "S96":
        answer = seed ** n
    elif identifier == "S86":
        answer = 2 * n * seed
    elif identifier == "S88":
        answer = n * seed ** 2
    elif identifier == "S89":
        answer = seed
    elif identifier == "S90":
        answer = n + seed - 1
    elif identifier == "S92":
        answer = (math.comb(2 * n - 2, n - 1) // n) << (seed % (n + 1))
    elif identifier == "S93":
        answer = (seed + 1) << (n - 1)
    elif identifier == "S94":
        answer = n * seed
    elif identifier == "S95":
        answer = int(seed % 2 == 0)
    elif identifier == "S100":
        answer = seed + 1
    elif identifier == "S99":
        answer = n * (seed + n)
    elif identifier in SYSTEM_JOBS:
        answer = seed
    elif identifier == "S61":
        answer = (n * (n + 1) + 4 * seed) * 2 ** (n - 2)
    elif identifier == "S62":
        answer = 1 + seed % 2
    elif identifier == "S63":
        answer = sum((seed + 1) ** math.gcd(i, n) for i in range(n)) // n
    elif identifier == "S65":
        answer = (n * seed // 2 - 1) ** 2
    else:
        answer = n + (n + seed) ** 2
    if (row["case"] != "reduction" or row.get("answer") != answer
            or row.get("implementation") != f"{identifier}.{REDUCTION_JOBS[identifier]}.v1"
            or row.get("output") != "i64:8" or row.get("output_cap") != 8
            or row["references"] != ["specialized", "explicit"]):
        raise ValueError("invalid scalar observation")


def validate_sweep(identifier, group, spec, seeds):
    """Match each measured workload with exactly one probe per declared limit."""
    sizes = spec["sizes"]
    encodings = spec.get("encodings", [None])
    required = {(seed, size, encoding, False) for seed in range(1, seeds + 1)
                for size in sizes for encoding in encodings}
    # Fixed infeasible fixtures run even in quick mode.
    for size, seed in zip(sizes, spec.get("infeasible_seeds", [])):
        required.update((seed, size, encoding, True) for encoding in encodings)

    def key(row):
        seed, size = row.get("seed"), row.get(spec["scale"])
        if type(seed) is not int or type(size) is not int:
            raise ValueError(f"missing seed or scale for {identifier}")
        return seed, size, row.get("encoding"), row.get("feasible") == "no"

    cases = {key(row): row for row in group["cases"]}
    if len(cases) != len(group["cases"]) or cases.keys() != required:
        raise ValueError(f"duplicate, missing or unexpected scale for {identifier}")

    if identifier in INFERENCE_JOBS:
        for measured in cases.values():
            validate_inference(identifier, measured)
    if identifier in COMPILED_JOBS:
        for measured in cases.values():
            validate_compiled(identifier, measured)
    if identifier in REDUCTION_JOBS:
        for measured in cases.values():
            validate_reduction(identifier, measured)
    pending = {(case, limit) for case in cases for limit in spec["limits"]}
    for row in group["boundaries"]:
        case = key(row)
        base, suffix = row["case"].rsplit("_", 1)
        # The original single-limit sweep omits the work label.
        limit = row.get("limit", "output" if suffix == "output" else None)
        if limit is None and spec["limits"] == ["work"]:
            limit = "work"
        if (case, limit) not in pending or base != cases[case]["case"]:
            raise ValueError(f"unexpected or duplicate boundary for {identifier}")
        pending.remove((case, limit))
        measured = cases[case]
        # A tighter probe must describe the same workload as its successful
        # case. Axes alone do not identify the shape of a bag tree.
        if identifier in INFERENCE_JOBS or identifier in COMPILED_JOBS or identifier in REDUCTION_JOBS:
            if identifier in REDUCTION_JOBS:
                shape = ("answer",)
            else:
                shape = ("bags", "topology") if identifier in INFERENCE_JOBS else ("depth",)
            if (suffix != "adjacent" or any(row.get(field) != measured[field]
                    for field in (*shape, "implementation", "output"))
                    or row.get("output_cap") != measured["output_cap"] - (limit == "output")):
                raise ValueError(f"boundary fixture mismatch for {identifier}")
        if "implementation" in row and row["implementation"] != measured.get("implementation"):
            raise ValueError(f"boundary implementation mismatch for {identifier}")
        if limit == "output":
            check_output_boundary(measured, row, suffix)
        if suffix == "output":
            if limit != "output":
                raise ValueError(f"wrong output probe type for {identifier}")
            continue
        methods = ["direct", "routed", *measured["references"]]
        statuses = [row.get(method) for method in methods]
        if (not row.get("direct_stage") or not row.get("routed_stage")
                or "budget" not in statuses or any(s not in ("budget", "ok", "infeasible") for s in statuses)
                or row.get("work_cap") != measured["work_cap"] - (limit == "work")
                or row.get("byte_cap") != measured["byte_cap"] - (limit == "bytes")):
            raise ValueError(f"invalid {limit} boundary for {identifier}")
    if pending:
        raise ValueError(f"incomplete boundary sweep for {identifier}")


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
    sweeps = {s["id"]: s["sweep"] for s in catalogue_entries()}
    for identifier, group in results.items():
        validate_sweep(identifier, group, sweeps[identifier], seeds)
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
    modes.add_argument("--validated-scale", action="store_true", help="validated continuous capacity grid")
    modes.add_argument("--full", action="store_true", help="three seeds per scale")
    parser.add_argument("--binary", type=Path, default=Path("build/make/benchmarks/mesh_benchmark"))
    parser.add_argument("--specialist", type=str.upper, metavar="ID")
    parser.add_argument("--json", type=Path, metavar="FILE")
    args = parser.parse_args()
    if args.validated_scale:
        if args.specialist:
            parser.error("--validated-scale runs the complete capacity grid")
        from validated_scale import run_scale
        try:
            run_scale(args.binary, args.json)
        except (OSError, subprocess.CalledProcessError, ValueError, ZeroDivisionError) as error:
            parser.error(str(error))
        return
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
