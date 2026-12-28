#!/usr/bin/env python3
"""Compare paired, independently captured specialist benchmark reports."""
import argparse
from collections import Counter
from datetime import datetime
import math
from pathlib import Path
import re
from statistics import median
import sys

from inventory.catalogue import catalogue, read_json, require, verify_report
from reporting.contracts import check_grid, digest, projection
from reporting.evidence import check_series, publish
from reporting.scaling import fixture
from reporting.grid import catalogue_entries, validate, validate_sweep
from run import selected_families, selection_rows

BUILD_FIELDS = ("binary_sha256", "revision", "dirty")
ENVIRONMENT_FIELDS = ("build", "machine", "processor", "cpus", "affinity")
CLOCK_FIELDS = ("clock", "resolution_ns", "precise", "max_batch")
METRIC_MODES = ("phase", "batched")
FLOOR_MULTIPLE = 10
MAD_MULTIPLE = 3


def finite_number(value):
    return type(value) in (int, float) and math.isfinite(value)


def read_report(path, families):
    report = read_json(path)
    mode = report.get("mode")
    require(report.get("schema") == "mesh.benchmark.v1" and mode in ("quick", "full"),
            "expected a quick or full mesh.benchmark.v1 report")
    require(report.get("work_model") == "mesh.work.v1" and report.get("samples") == 7,
            "unexpected benchmark work or sample model")
    require(isinstance(report.get("platform"), str) and report["platform"], "missing platform identity")
    provenance = report.get("provenance")
    require(isinstance(provenance, dict), "missing provenance")
    require(re.fullmatch(r"[0-9a-f]{64}", provenance.get("binary_sha256", "")),
            "invalid benchmark binary SHA-256")
    require("revision" in provenance and (provenance["revision"] is None
            or re.fullmatch(r"[0-9a-f]{40}|[0-9a-f]{64}", provenance["revision"])),
            "invalid revision")
    require("dirty" in provenance and (provenance["dirty"] is None or type(provenance["dirty"]) is bool),
            "invalid worktree state")
    require(all(field in provenance for field in ENVIRONMENT_FIELDS), "incomplete environment provenance")
    stamp = datetime.fromisoformat(provenance["utc"])
    require(stamp.utcoffset() is not None, "run identity needs a timezone-aware capture timestamp")

    groups = report["specialists"]
    verify_report(report, families)
    require(report["contracts"] == {i: families[i]["workloads"] for i in groups},
            "reference or pipeline contract drift")
    sweeps = {s["id"]: s["sweep"] for s in catalogue_entries()}
    seeds = 1 if mode == "quick" else 3
    for identifier, group in groups.items():
        check_grid(identifier, group, seeds)
        for row in group["cases"]:
            validate(row, normalized=True)
        validate_sweep(identifier, group, sweeps[identifier], seeds)
    selection = report.get("selection")
    if selection is not None:
        require(isinstance(selection.get("operation"), str) and selection["operation"],
                "missing requested operation in selection")
        selected, pins = selected_families(argparse.Namespace(**selection), families)
        require(groups.keys() == selected.keys() and
                selection["rows"] == selection_rows(groups, selected, pins), "selection mismatch")
    report["path"] = str(path)
    report["capture_time"] = stamp
    report["timers"] = read_metrics(report["instrumentation"], groups, report["samples"])
    return report


def read_metrics(instrumentation, groups, samples):
    clock = instrumentation["clock"]
    require(isinstance(clock["clock"], str) and clock["clock"]
            and type(clock["resolution_ns"]) is int and clock["resolution_ns"] > 0
            and type(clock["read_overhead_ns"]) is int and clock["read_overhead_ns"] >= 0
            and type(clock["precise"]) is bool, "invalid clock metadata")
    limit = clock.get("max_batch", 4096)
    require(type(limit) is int and 1 <= limit <= 4096, "invalid calibration batch cap")
    expected = {
        (identifier, index, name): series
        for identifier, group in groups.items()
        for index, row in enumerate(group["cases"])
        for name, series in row.items()
        if name.endswith("_us") and isinstance(series, dict)
    }
    timers = {}
    for metric in instrumentation["metrics"]:
        key = metric["id"], metric["row"], metric["name"]
        require(type(metric["row"]) is int and key in expected and key not in timers,
                f"unexpected or duplicate raw timing {key}")
        check_series(metric, groups[key[0]]["cases"][key[1]], clock, key)
        timers[key] = measure(metric, expected[key], clock, samples, limit, key)
    missing = expected.keys() - timers.keys()
    require(not missing, f"missing {len(missing)} raw timings" + (f", including {min(missing)}" if missing else ""))
    require(timers, "no repeated timings found")
    return timers


def measure(metric, printed, clock, samples, limit, key):
    mode = metric["mode"]
    elapsed, iterations = metric["elapsed_ns"], metric["iterations"]
    require(mode in METRIC_MODES, f"unknown timer mode for {key}")
    require(len(elapsed) == len(iterations) == samples
            and all(type(value) is int and 0 <= value < 1 << 64 for value in elapsed)
            and all(type(value) is int and 1 <= value <= limit for value in iterations),
            f"invalid raw sample vectors for {key}")
    individual = [value / count for value, count in zip(elapsed, iterations)]
    center = median(individual)
    mad = median(abs(value - center) for value in individual)
    floor = max(clock["resolution_ns"], clock["read_overhead_ns"])
    near_floor = (center if mode == "phase" else median(elapsed)) <= FLOOR_MULTIPLE * floor
    require(all(finite_number(metric[field]) and math.isclose(metric[field], value, abs_tol=1e-7)
                for field, value in (("median_ns", center), ("mad_ns", mad)))
            and metric.get("near_clock_floor") is near_floor, f"inconsistent raw timing summary for {key}")
    for field, actual in (("minimum", min(individual)), ("median", center), ("maximum", max(individual))):
        require(finite_number(printed[field]) and abs(printed[field] * 1000 - actual) <= 0.501,
                f"raw timing does not match printed {field} for {key}")
    floor_per_job = floor if mode == "phase" else floor / median(iterations)
    return {"mode": mode, "median_ns": center, "mad_ns": mad, "near_clock_floor": near_floor,
            "median_iterations": median(iterations), "floor_ns_per_job": floor_per_job}


def matching_pair_reports(baseline, candidate):
    reports = baseline + candidate
    first = reports[0]
    stamps = set()
    records = set()
    for cohort, label in ((baseline, "baseline"), (candidate, "candidate")):
        fingerprint = {field: cohort[0]["provenance"][field] for field in BUILD_FIELDS}
        for report in cohort:
            path = report["path"]
            build = {field: report["provenance"][field] for field in BUILD_FIELDS}
            require(build == fingerprint, f"{path}: {label} cohort mixes build identities")
            capture = report["capture_time"]
            require(capture not in stamps, f"{path}: repeated capture timestamp")
            stamps.add(capture)
            raw = digest(sorted((metric["id"], metric["row"], metric["name"], metric["elapsed_ns"],
                                 metric["iterations"]) for metric in report["instrumentation"]["metrics"]))
            require(raw not in records, f"{path}: repeated sample vectors")
            records.add(raw)

    environment = first["provenance"]
    clock = first["instrumentation"]["clock"]
    fixture_hashes = {i: digest(projection(group)) for i, group in first["specialists"].items()}
    for report in reports[1:]:
        path = report["path"]
        for field in ("mode", "platform", "work_model", "samples", "budget", "selection"):
            require(report.get(field) == first.get(field), f"{path}: differing benchmark {field}")
        for field in ENVIRONMENT_FIELDS:
            require(report["provenance"][field] == environment[field],
                    f"{path}: differing environment {field}")
        report_clock = report["instrumentation"]["clock"]
        for field in CLOCK_FIELDS:
            require(report_clock.get(field) == clock.get(field), f"{path}: differing timing clock {field}")
        require(report["specialists"].keys() == first["specialists"].keys(),
                f"{path}: selected specialist grids differ")
        for identifier, group in report["specialists"].items():
            require(digest(projection(group)) == fixture_hashes[identifier],
                    f"{path}: fixture, output or route drift for {identifier}")
        require(report["timers"].keys() == first["timers"].keys(), f"{path}: repeated metric identities differ")
        for key, measurement in report["timers"].items():
            require(measurement["mode"] == first["timers"][key]["mode"], f"{path}: timer mode drift for {key}")
    return fixture_hashes


def observation_ratio(old, new, threshold):
    old_center, new_center = old["median_ns"], new["median_ns"]
    ratio = new_center / old_center if old_center else None
    floor_limited = old["near_clock_floor"] or new["near_clock_floor"]
    conservative = None
    if not floor_limited and old_center and new_center:
        old_radius = max(MAD_MULTIPLE * old["mad_ns"], old["floor_ns_per_job"])
        new_radius = max(MAD_MULTIPLE * new["mad_ns"], new["floor_ns_per_job"])
        conservative = max(0, new_center - new_radius) / (old_center + old_radius)
    return {
        "baseline": old, "candidate": new, "ratio": ratio, "conservative_ratio": conservative,
        "supports_slowdown": conservative is not None and conservative > threshold,
    }


def metric_result(key, pairs, threshold):
    identifier, row, name = key
    observations = [observation_ratio(old["timers"][key], new["timers"][key], threshold)
                    for old, new in pairs]
    ratios = [observation["ratio"] for observation in observations if observation["ratio"] is not None]
    reliable = [observation for observation in observations if observation["conservative_ratio"] is not None]
    supported = sum(observation["supports_slowdown"] for observation in observations)
    center = median(ratios) if ratios else None
    if supported == len(pairs):
        status = "repeatable_slowdown"
    elif len(reliable) < len(pairs):
        status = "near_clock_floor"
    elif any(ratio > threshold for ratio in ratios):
        status = "unconfirmed_slowdown"
    else:
        status = "within_threshold"
    case = pairs[0][0]["specialists"][identifier]["cases"][row]
    reference = name in {reference + "_us" for reference in case["references"]}
    return {"specialist": identifier, "row": row, "case": case["case"], "seed": case["seed"],
            "encoding": case.get("encoding"), "metric": name, "reference": reference,
            "status": status, "median_ratio": center, "supporting_pairs": supported,
            "usable_pairs": len(reliable), "ratios": observations}


def report_identity(report):
    clock = report["instrumentation"]["clock"]
    return {"path": report["path"], "provenance": report["provenance"], "clock": clock}


def resource_changes(pairs):
    scales = {s["id"]: s["sweep"]["scale"] for s in catalogue_entries()}
    changes = []
    for index, (old, new) in enumerate(pairs, start=1):
        for identifier, group in old["specialists"].items():
            selected = None
            if old.get("selection"):
                selected = {fixture(group["cases"][index], scales[identifier])
                            for index in old["selection"]["rows"][identifier]}
            old_native = projection(group, native=True)
            new_native = projection(new["specialists"][identifier], native=True)
            for section in ("cases", "boundaries"):
                for row, (left, right) in enumerate(zip(old_native[section], new_native[section])):
                    if selected is not None and fixture(left, scales[identifier]) not in selected:
                        continue
                    observed = {key: {"baseline": value, "candidate": right[key]}
                                for key, value in left.items() if value != right[key]}
                    if observed:
                        changes.append({"pair": index, "specialist": identifier, "section": section,
                                        "row": row, "fields": observed})
    return changes


def compare(baseline, candidate, slowdown_percent):
    require(len(baseline) == len(candidate) and len(baseline) >= 2,
            "provide equal baseline and candidate lists, with at least two independent captures per list")
    fixtures = matching_pair_reports(baseline, candidate)
    pairs = list(zip(baseline, candidate))
    threshold = 1 + slowdown_percent / 100
    selection = baseline[0].get("selection")
    keys = sorted(key for key in baseline[0]["timers"]
                  if selection is None or key[1] in selection["rows"][key[0]])
    metrics = [metric_result(key, pairs, threshold) for key in keys]
    mesh = Counter(row["status"] for row in metrics if not row["reference"])
    controls = Counter(row["status"] for row in metrics if row["reference"])
    status = ("regression" if mesh["repeatable_slowdown"] else "passed"
              if mesh["within_threshold"] or mesh["unconfirmed_slowdown"] else "inconclusive")
    return {"schema": "mesh.benchmark-comparison.v1", "status": status, "mode": baseline[0]["mode"],
            "minimum_slowdown_percent": slowdown_percent, "clock_floor_multiple": FLOOR_MULTIPLE,
            "mad_multiple": MAD_MULTIPLE, "fixture_fingerprints": fixtures, "selection": selection,
            "pairs": [{"baseline": report_identity(old), "candidate": report_identity(new)} for old, new in pairs],
            "mesh_metric_counts": dict(mesh), "reference_metric_counts": dict(controls),
            "metrics": metrics, "resource_changes": resource_changes(pairs)}


def summarize(report):
    pairs = report["pairs"]
    print(f"Compared {len(pairs)} paired {report['mode']} captures at a "
          f"{report['minimum_slowdown_percent']:g}% minimum slowdown")
    for label in ("baseline", "candidate"):
        provenance = pairs[0][label]["provenance"]
        print(f"  {label} binary {provenance['binary_sha256'][:12]}, "
              f"revision {provenance['revision'] or 'unknown'}, build {provenance['build']}")
    if pairs[0]["baseline"]["provenance"]["build"] == "unspecified":
        print("  Build fingerprint was unspecified in the captures.")
    groups = (("Mesh", "mesh_metric_counts"), ("reference", "reference_metric_counts"))
    for label, key in groups:
        counts = ", ".join(f"{count} {name.replace('_', ' ')}" for name, count in sorted(report[key].items()))
        print(f"  {label} timings: {counts or 'none'}")
    if report["resource_changes"]:
        print(f"  {len(report['resource_changes'])} paired rows have resource or boundary status changes. See JSON.")
    slow = [row for row in report["metrics"] if row["status"] == "repeatable_slowdown" and not row["reference"]]
    for row in sorted(slow, key=lambda row: -row["median_ratio"])[:12]:
        print(f"  {row['specialist']} row {row['row']} {row['metric']} "
              f"{(row['median_ratio'] - 1) * 100:+.1f}% ({row['supporting_pairs']} matching pairs)")
    if len(slow) > 12:
        print(f"  {len(slow) - 12} additional repeatable slowdowns in JSON.")
    print(f"Result {report['status']}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--baseline", action="append", nargs="+", required=True, type=Path, metavar="REPORT")
    parser.add_argument("--candidate", action="append", nargs="+", required=True, type=Path, metavar="REPORT")
    parser.add_argument("--min-slowdown-percent", type=float, default=15, metavar="PERCENT")
    parser.add_argument("--json", type=Path, default=Path("benchmark-comparison.json"), metavar="FILE")
    args = parser.parse_args()
    try:
        require(finite_number(args.min_slowdown_percent) and args.min_slowdown_percent > 0,
                "minimum slowdown percent must be positive and finite")
        baseline = [path for batch in args.baseline for path in batch]
        candidate = [path for batch in args.candidate for path in batch]
        require(len(baseline) == len(candidate) and len(baseline) >= 2,
                "provide equal baseline and candidate lists, with at least two independent captures per list")
        paths = [path.resolve() for path in baseline + candidate]
        require(len(paths) == len(set(paths)), "each baseline and candidate path must identify a different capture")
        require(args.json.resolve() not in paths, "the JSON output path overlaps a source report")
        families = catalogue()
        reports = []
        for path in baseline + candidate:
            try:
                reports.append(read_report(path, families))
            except (ArithmeticError, AttributeError, KeyError, TypeError, ValueError) as error:
                raise ValueError(f"{path}: {error}") from error
        report = compare(reports[:len(baseline)], reports[len(baseline):], args.min_slowdown_percent)
        publish(args.json, report)
    except (ArithmeticError, AttributeError, KeyError, OSError, TypeError, ValueError) as error:
        parser.error(str(error))
    summarize(report)
    print(f"Saved {args.json}")
    return {"passed": 0, "regression": 1, "inconclusive": 2}[report["status"]]


if __name__ == "__main__":
    sys.exit(main())
