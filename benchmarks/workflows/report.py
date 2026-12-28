"""Check workflow answers with exact arithmetic and summarize experiment samples."""

from fractions import Fraction
import json
from math import ceil
from pathlib import Path
from statistics import median
import subprocess

from . import numerical


METHODS = ("compiled", "routed", "reference")
SCALES = {"reciprocal-multipoint": (4, 8, 16), "certified-sensitivity": (2, 3, 4)}
DATASETS = range(3)
TRIALS = range(7)
REUSE_COUNT = 9
CALLS = range(1 + REUSE_COUNT)
PHASES = ("import", "prepare", "compile", "first", "reuse", "decode")
RESOURCES = ("work_budget", "resident_bytes", "peak_bytes", "retained_setup_bytes",
             "result_payload_bytes", "emitted_bytes")
COEFFICIENTS = ((1, 1, 2, -1, 0, 1), (1, -2, -1, 1, 0, -1), (1, 1, -2, -1, 0, 0))
FAILURE_STAGE = {
    "reciprocal-multipoint": "polynomial.tree_interpolate",
    "certified-sensitivity": "implicit.directional",
}
OUTPUTS = {
    "reciprocal-multipoint": ("samples", "recovered_coefficients"),
    "certified-sensitivity": ("root", "directional_derivative", "image_enclosure"),
}


def require(condition, message):
    if not condition:
        raise ValueError(message)


def convolution(a, b, n):
    return tuple(sum(a[j] * b[k - j] for j in range(k + 1)) for k in range(n))


def polynomial_oracle(n, dataset):
    coefficients = (COEFFICIENTS[dataset] + (0,) * n)[:n]
    negative_tail = (0,) + tuple(-x for x in coefficients[1:])
    power = (1,) + (0,) * (n - 1)
    series = power
    for _ in range(1, n):
        power = convolution(power, negative_tail, n)
        series = tuple(a + b for a, b in zip(series, power, strict=True))
    points = tuple((5 * i + 1) % n - n // 2 for i in range(n))
    samples = tuple(sum(coefficient * at**j for j, coefficient in enumerate(series)) for at in points)
    return (samples, series), coefficients


def sensitivity_oracle(n, dataset):
    sign = tuple(-1 if dataset == 1 or (dataset == 2 and i % 2 == 0) else 1 for i in range(n))
    root = tuple(sign[i] * (2 + (i + dataset + 1) % 2) for i in range(n))
    tangent = tuple(Fraction(sign[i] * (1 + (2 * i + (dataset == 1)) % 3), 3) for i in range(n))
    coupling = tuple(-1 if dataset == 1 or i % 2 else 1 for i in range(n))
    rhs = tuple(2 * r * d + c * tangent[(i + 1) % n]
                for i, (r, d, c) in enumerate(zip(root, tangent, coupling, strict=True)))
    theta = tuple(r*r + coupling[i] * root[(i + 1) % n] for i, r in enumerate(root))
    radius = Fraction(1, 4)
    contraction = tuple((1 + 2 * radius) / (2 * abs(r)) for r in root)
    enclosure = tuple(endpoint for r, q in zip(root, contraction, strict=True)
                      for endpoint in (r - q * radius, r + q * radius))
    return (root, tangent, enclosure), (coupling, theta, rhs, radius, contraction)


def accuracy(name, n, dataset, observed):
    if name == "reciprocal-multipoint":
        expected, coefficients = polynomial_oracle(n, dataset)
        product = convolution(coefficients, observed[1], n)
        err = max(abs(x - (i == 0)) for i, x in enumerate(product))
        quality = {"max_reciprocal_identity_residual": str(err)}
    else:
        expected, (coupling, theta, rhs, radius, bound) = sensitivity_oracle(n, dataset)
        root, tangent, enclosure = observed
        residual = tuple(root[i]**2 + coupling[i] * root[(i + 1) % n] - theta[i] for i in range(n))
        linear = tuple(2 * root[i] * tangent[i] + coupling[i] * tangent[(i + 1) % n] - rhs[i]
                       for i in range(n))
        intervals = tuple(zip(enclosure[::2], enclosure[1::2], strict=True))
        coverage = sum(lo <= x <= hi for x, (lo, hi) in zip(root, intervals, strict=True))
        widths = tuple(hi - lo for lo, hi in intervals)
        margin = min(min(lo - (x - radius), (x + radius) - hi)
                     for x, (lo, hi) in zip(root, intervals, strict=True))
        require(coverage == n and margin > 0 and max(bound) < 1, "enclosure certification mismatch")
        quality = {
            "max_equation_residual": str(max(map(abs, residual))),
            "max_directional_residual": str(max(map(abs, linear))),
            "covered_coordinates": coverage,
            "total_coordinates": n,
            "enclosure_widths": [str(x) for x in widths],
            "max_enclosure_width": str(max(widths)),
            "input_box_width": str(2 * radius),
            "contraction_factor_upper": str(max(bound)),
            "contraction_margin_lower": str(1 - max(bound)),
            "invariance_margin_lower": str(margin),
        }
    require(tuple(map(len, observed)) == tuple(map(len, expected)), f"{name}: output shape mismatch")
    errors = [max(abs(x - y) for x, y in zip(actual, oracle, strict=True))
              for actual, oracle in zip(observed, expected, strict=True)]
    require(not any(errors), f"{name} scale={n} dataset={dataset}: failed exact oracle")
    quality.update(
        exact=True,
        entries_checked=sum(map(len, observed)),
        max_absolute_error={key: str(err) for key, err in zip(OUTPUTS[name], errors, strict=True)},
    )
    return quality


def read_sample(items):
    trial, reuse_count = map(int, items[:2])
    width = len(PHASES)
    times = dict(zip(PHASES, map(int, items[2:2 + width]), strict=True))
    work = dict(zip(PHASES, map(int, items[2 + width:2 + 2 * width]), strict=True))
    resources = dict(zip(RESOURCES, map(int, items[2 + 2 * width:]), strict=True))
    require(trial in TRIALS and reuse_count == REUSE_COUNT and
            times["reuse"] > 0 and all(value >= 0 for value in (*times.values(), *work.values(),
                                                              *resources.values())),
            "invalid workflow sample")
    require(resources["peak_bytes"] >= resources["resident_bytes"] > 0 and
            resources["result_payload_bytes"] > 0 and sum(work.values()) <= resources["work_budget"],
            "invalid workflow resources")
    return {"trial": trial, "reuse_count": reuse_count, "elapsed_ns": times,
            "charged_work": work, **resources}


def read_refusal(name, items):
    kind, *numbers = items
    status, budget, work, peak, unchanged_slots, unchanged_live, unchanged_emission = map(int, numbers)
    require(all(v == 1 for v in (unchanged_slots, unchanged_live, unchanged_emission)) and
            0 <= work <= budget and peak > 0, "refusal mutated the output or leaked resources")
    require((kind, status) in (("compile-budget", 4), (FAILURE_STAGE[name], 6)),
            "unexpected workflow refusal")
    return kind, {"status": "budget" if status == 4 else "guarantee",
                  "work_budget": budget, "charged_work": work, "peak_bytes": peak,
                  "outputs_unchanged": True, "live_bytes_unchanged": True,
                  "emitted_bytes_unchanged": True}


def describe(values):
    middle = median(values)
    return {"median": middle, "mad": median(abs(x - middle) for x in values),
            "min": min(values), "max": max(values)}


def summarize(samples, method):
    reference = method == "reference"
    require(tuple(samples) == tuple(TRIALS), "incomplete workflow trials")
    rows = list(samples.values())
    for row in rows:
        if reference:
            require(not row["work_budget"] and not row["emitted_bytes"], "invalid reference counters")
        else:
            require(row["emitted_bytes"] > 0 and
                    row["charged_work"]["first"] > 0 and row["charged_work"]["reuse"] > 0 and
                    row["peak_bytes"] <= 256 * 1024**2, "invalid Mesh counters")
            require(bool(row["charged_work"]["compile"]) == (method == "compiled"),
                    "unexpected compile work")
    phases = {p: describe([r["elapsed_ns"][p] / (r["reuse_count"] if p == "reuse" else 1)
                          for r in rows]) for p in PHASES}
    first = [sum(r["elapsed_ns"][p] for p in PHASES[:4]) for r in rows]
    return {
        "duration_ns": phases,
        "fresh_first_result_ns": describe(first),
        "peak_bytes": max(r["peak_bytes"] for r in rows),
        "mesh_work_units": None if reference else dict(rows[-1]["charged_work"]),
        "memory_scope": "caller fixture and reference workspace" if reference else
                        "caller allowance and Mesh context high-water accounting",
        "samples": rows,
    }


def amortization(methods):
    costs = {method: (m["fresh_first_result_ns"]["median"], m["duration_ns"]["reuse"]["median"])
             for method, m in methods.items()}
    compiled_first, compiled_next = costs["compiled"]
    comparisons = {}
    for method in ("routed", "reference"):
        other_first, other_next = costs[method]
        excess = compiled_first - other_first
        saving = other_next - compiled_next
        crossover = (max(1, 1 + ceil(excess / saving)) if saving > 0 else
                     1 if saving == 0 and excess <= 0 else None)
        comparisons[method] = {"steady_break_even_result_count": crossover,
                               "compiled_first_result_overhead_ns": excess,
                               "compiled_reuse_saving_ns": saving}
    return {
        "model": "median fresh first result plus (result count - 1) times median reused run",
        "estimated_total_ns": {str(count): {method: first + (count - 1) * repeated
                                           for method, (first, repeated) in costs.items()}
                               for count in (1, 3, 10, 100)},
        "compiled_vs": comparisons,
    }


def validate(stdout):
    grid = {(name, size): {"samples": {}, "answers": {}, "refusals": {}}
            for name, sizes in SCALES.items() for size in sizes}
    numerical_rows = {}
    for line in stdout.splitlines():
        row, name, scale, *items = line.split()
        if row == "numerical":
            seed, elapsed, work, peak, payload, coefficient_bits = map(int, items[:6])
            key = name, int(scale), seed
            require(key not in numerical_rows and elapsed >= 0 and
                    min(work, peak, payload, coefficient_bits) > 0 and peak >= payload,
                    f"invalid numerical row {line}")
            numerical_rows[key] = {"elapsed_ns": elapsed, "charged_work": work, "peak_bytes": peak,
                                   "result_payload_bytes": payload, "coefficient_bits": coefficient_bits,
                                   "values": tuple(map(Fraction, items[6:]))}
            continue
        case = grid.get((name, int(scale)))
        require(case is not None, f"unexpected workflow case {name} {scale}")
        if row == "refusal":
            label, details = read_refusal(name, items)
            target, key, value = case["refusals"], label, details
        else:
            method, *fields = items
            require(method in METHODS, f"unknown workflow method {method}")
            if row == "sample":
                sample = read_sample(fields)
                target = case["samples"].setdefault(method, {})
                key, value = sample["trial"], sample
            elif row == "answer":
                trial, call, index, *entries = fields
                target = case["answers"].setdefault(method, {})
                key, value = (int(trial), int(call), int(index)), tuple(map(Fraction, entries))
            else:
                raise ValueError(f"unknown workflow row {row}")
        require(key not in target, f"duplicate workflow row {line}")
        target[key] = value

    workflows = []
    for (name, scale), case in grid.items():
        require(set(case["samples"]) == set(METHODS) == set(case["answers"]),
                f"incomplete workflow {name} at scale {scale}")
        require(set(case["refusals"]) == {"compile-budget", FAILURE_STAGE[name]},
                "missing workflow refusals")
        methods = {}
        outputs = range(len(OUTPUTS[name]))
        for method in METHODS:
            samples = case["samples"][method]
            observed = case["answers"][method]
            require(set(observed) == {(t, c, o) for t in TRIALS for c in CALLS for o in outputs},
                    "incomplete workflow answers")
            methods[method] = summarize(samples, method)
            checks = []
            for dataset in DATASETS:
                vectors = tuple(observed[0, dataset, o] for o in outputs)
                checks.append({"dataset": dataset, "quality": accuracy(name, scale, dataset, vectors),
                               "outputs": {key: [str(x) for x in vector] for key, vector in
                                           zip(OUTPUTS[name], vectors, strict=True)}})
            for (trial, call, output), vector in observed.items():
                dataset = call % len(DATASETS)
                require(vector == observed[0, dataset, output],
                        f"{name} {scale} {method}: result altered in trial {trial} call {call}")
            methods[method]["checks"] = checks
            methods[method]["timed_results_validated"] = len(TRIALS) * len(CALLS)
        workflows.append({"workflow": name, "scale": scale, "methods": methods,
                          "refusal_probes": case["refusals"], "amortization": amortization(methods)})
    return workflows, numerical.validate(numerical_rows)


def run(binary: Path, destination: Path):
    binary = Path(binary)
    process = subprocess.run([str(binary.resolve()), "--workflows"], stdout=subprocess.PIPE,
                             text=True, check=True)
    workflows, quality = validate(process.stdout)
    report = {
        "schema": "mesh.workflows.v1",
        "timing": "monotonic elapsed nanoseconds, reuse divided by calls",
        "work_model": "mesh.work.v1",
        "workflows": workflows,
        "numerical_quality": quality,
    }
    output = Path(destination or binary.parent / "workflows.json")
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text(json.dumps(report, indent=2, allow_nan=False) + "\n", encoding="utf-8")
    print(f"Validated {len(workflows)} workflow scales, Taylor refinement and Monte Carlo replays")
    return report
