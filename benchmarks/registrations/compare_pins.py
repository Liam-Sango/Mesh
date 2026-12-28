#!/usr/bin/env python3
"""Compare independently captured registration benchmarks in matched pairs."""
import argparse
from collections import Counter
from datetime import datetime
from pathlib import Path
from statistics import median
import sys

if __package__ in (None, ""):
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from compare import CLOCK_FIELDS, ENVIRONMENT_FIELDS, FLOOR_MULTIPLE, MAD_MULTIPLE
from compare import finite_number, observation_ratio, summarize
from inventory.catalogue import read_json, require
from registrations.report import validate
from reporting.contracts import digest
from reporting.evidence import publish


TRIALS = ("success", "fixed", "work_admission", "work_refusal", "byte_admission", "byte_refusal")
SHAPE_FIELDS = ("pin", "operation", "variant", "shape", "attribute_shape", "attribute_count", "work_model")
TRACKED_FIELDS = ("baseline_live_bytes", "comparison", *TRIALS)


def value_shape(value):
    return {field: item for field, item in value.items() if field != "stored_bytes"}


def read_report(path):
    report = read_json(path)
    validate(report)
    stamp = datetime.fromisoformat(report["provenance"]["utc"])
    fixtures, samples, resources = {}, {}, {}
    for pin, record in report["registrations"].items():
        for source, data in record["sources"].items():
            clock = report["binaries"][source]["clock"]
            refs = {ref["scale"]: ref for ref in data["references"]}
            for row in data["observations"]:
                key = (pin, source, row["shape"])
                fixture = {field: row[field] for field in SHAPE_FIELDS}
                fixture["inputs"] = [value_shape(value) for value in row["inputs"]]
                fixture["result"] = value_shape(row["result"])
                fixture["receipts"] = sorted(map(digest, data["receipts"]))
                fixtures[key] = fixture
                resources[key] = {field: row[field] for field in TRACKED_FIELDS}
                resources[key]["input_stored_bytes"] = [value["stored_bytes"] for value in row["inputs"]]
                resources[key]["result_stored_bytes"] = row["result"]["stored_bytes"]
                resources[key]["enclosures"] = row.get("enclosures")
                memory = row["memory_trial"]
                deadline = report["budget"]["time_ns"]
                resources[key]["mesh_memory_admitted"] = memory["executed"]
                resources[key]["mesh_deadline_fit"] = memory["executed"] and memory["duration_ns"] <= deadline
                samples[(*key, "pinned")] = timing(row, clock)
                ref = refs.get(row["variant"])
                if ref is not None:
                    fixture["reference"] = {field: value for field, value in ref.items()
                                            if field not in ("statistics", "elapsed_ns", "iterations", "memory_trial", "reference_bytes")}
                    resources[key]["reference_bytes"] = ref["reference_bytes"]
                    trial = ref["memory_trial"]
                    resources[key]["reference_memory_admitted"] = trial["executed"]
                    resources[key]["reference_deadline_fit"] = trial["executed"] and trial["duration_ns"] <= deadline
                    samples[(*key, "reference")] = timing(ref, clock)
    return dict(path=str(path), report=report, stamp=stamp, fixtures=fixtures, samples=samples, resources=resources)


def timing(row, clock):
    floor = max(clock["resolution_ns"], clock["read_overhead_ns"])
    iterations = median(row["iterations"])
    return dict(row["statistics"], median_iterations=iterations, floor_ns_per_job=floor / iterations,
                elapsed_ns=row["elapsed_ns"], iterations=row["iterations"])


def binary_identity(capture):
    return {source: info["sha256"] for source, info in capture["report"]["binaries"].items()}


def build_identity(capture):
    provenance = capture["report"]["provenance"]
    fields = ("library", "revision", "dirty", "runner_revision", "runner_dirty", "runner_sha256")
    return binary_identity(capture), {field: provenance[field] for field in fields}


def check_pairs(baseline, candidate):
    require(len(baseline) == len(candidate) and len(baseline) >= 2,
            "provide equal baseline and candidate lists, with at least two independent captures per list")
    first = baseline[0]
    native = first["report"]
    stamps, vectors = set(), set()
    for label, cohort in (("baseline", baseline), ("candidate", candidate)):
        build = build_identity(cohort[0])
        for capture in cohort:
            path, report = capture["path"], capture["report"]
            require(build_identity(capture) == build, f"{path}: {label} cohort mixes build identities")
            require(capture["stamp"] not in stamps, f"{path}: repeated capture timestamp")
            stamps.add(capture["stamp"])
            for method in ("pinned", "reference"):
                raw = digest([(key, timing["elapsed_ns"], timing["iterations"])
                              for key, timing in sorted(capture["samples"].items()) if key[-1] == method])
                require(raw not in vectors, f"{path}: repeated sample vectors for {method}")
                vectors.add(raw)
            for field in ("schema", "selection", "budget", "work_model", "platform", "precise"):
                require(report[field] == native[field], f"{path}: differing registration benchmark {field}")
            for field in (*ENVIRONMENT_FIELDS, "runner_sha256", "python"):
                require(report["provenance"][field] == native["provenance"][field],
                        f"{path}: differing environment {field}")
            for source, binary in report["binaries"].items():
                clock = native["binaries"][source]["clock"]
                for field in (*CLOCK_FIELDS, "target_batch_ns"):
                    require(binary["clock"][field] == clock[field], f"{path}: differing clock {field} for {source}")
            require(capture["fixtures"].keys() == first["fixtures"].keys(),
                    f"{path}: differing pin, source or shape identities")
            for key, fixture in capture["fixtures"].items():
                require(fixture == first["fixtures"][key], f"{path}: differing fixture or reference identity for {key}")
            require(capture["samples"].keys() == first["samples"].keys(), f"{path}: differing timing identities")


def compare_metric(key, pairs, threshold):
    pin, source, shape, metric = key
    observations = [observation_ratio(old["samples"][key], new["samples"][key], threshold) for old, new in pairs]
    ratios = [entry["ratio"] for entry in observations if entry["ratio"] is not None]
    supported = sum(entry["supports_slowdown"] for entry in observations)
    usable = sum(entry["conservative_ratio"] is not None for entry in observations)
    status = ("repeatable_slowdown" if supported == len(pairs) else "near_clock_floor" if usable < len(pairs)
              else "unconfirmed_slowdown" if any(ratio > threshold for ratio in ratios) else "within_threshold")
    fixture = pairs[0][0]["fixtures"][(pin, source, shape)]
    return dict(pin=pin, source=source, shape=shape, variant=fixture["variant"], metric=metric,
                specialist=pin, row=fixture["variant"] or shape, reference=metric == "reference",
                reference_identity=fixture.get("reference") if metric == "reference" else None, status=status,
                median_ratio=median(ratios) if ratios else None, supporting_pairs=supported,
                usable_pairs=usable, ratios=observations)


def resource_changes(pairs):
    changes = []
    for index, (old, new) in enumerate(pairs, 1):
        for key, baseline in sorted(old["resources"].items()):
            candidate = new["resources"][key]
            fields = {field: {"baseline": value, "candidate": candidate[field]}
                      for field, value in baseline.items() if value != candidate[field]}
            if fields:
                pin, source, shape = key
                changes.append(dict(pair=index, pin=pin, source=source, shape=shape, fields=fields))
    return changes


def identity(capture):
    report = capture["report"]
    binaries = binary_identity(capture)
    return dict(path=capture["path"], provenance=dict(report["provenance"], binary_sha256=digest(binaries)),
                binaries=report["binaries"])


def compare(baseline, candidate, slowdown_percent=15):
    require(finite_number(slowdown_percent) and slowdown_percent > 0, "minimum slowdown percent must be positive and finite")
    check_pairs(baseline, candidate)
    pairs = list(zip(baseline, candidate))
    metrics = [compare_metric(key, pairs, 1 + slowdown_percent / 100)
               for key in sorted(baseline[0]["samples"])]
    mesh = Counter(metric["status"] for metric in metrics if not metric["reference"])
    refs = Counter(metric["status"] for metric in metrics if metric["reference"])
    status = ("regression" if mesh["repeatable_slowdown"] else "passed"
              if mesh["within_threshold"] or mesh["unconfirmed_slowdown"] else "inconclusive")
    return dict(schema="mesh.registration-benchmark-comparison.v1", status=status, mode="registration",
                selection=baseline[0]["report"]["selection"], budget=baseline[0]["report"]["budget"],
                minimum_slowdown_percent=slowdown_percent, clock_floor_multiple=FLOOR_MULTIPLE,
                mad_multiple=MAD_MULTIPLE, pairs=[dict(baseline=identity(old), candidate=identity(new))
                                                 for old, new in pairs],
                metrics=metrics, mesh_metric_counts=dict(mesh), reference_metric_counts=dict(refs),
                resource_changes=resource_changes(pairs))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--baseline", nargs="+", type=Path, required=True)
    parser.add_argument("--candidate", nargs="+", type=Path, required=True)
    parser.add_argument("--min-slowdown-percent", type=float, default=15)
    parser.add_argument("--json", type=Path, default=Path("registration-comparison.json"), metavar="FILE")
    args = parser.parse_args()
    try:
        paths = [path.resolve() for path in args.baseline + args.candidate]
        require(len(paths) == len(set(paths)), "each baseline and candidate path must identify a different capture")
        require(args.json.resolve() not in paths, "the JSON output path overlaps a source report")
        captures = []
        for path in paths:
            try:
                captures.append(read_report(path))
            except (ArithmeticError, AttributeError, IndexError, KeyError, TypeError, ValueError) as error:
                raise ValueError(f"{path}: {error}") from error
        split = len(args.baseline)
        report = compare(captures[:split], captures[split:], args.min_slowdown_percent)
        publish(args.json, report)
    except (ArithmeticError, AttributeError, IndexError, KeyError, OSError, TypeError, ValueError) as error:
        parser.error(str(error))
    summarize(report)
    print(f"Saved {args.json}")
    return {"passed": 0, "regression": 1, "inconclusive": 2}[report["status"]]


if __name__ == "__main__":
    sys.exit(main())
