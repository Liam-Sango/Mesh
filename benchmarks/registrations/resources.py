"""Rank live-memory admission gaps across oracle and grid fixtures."""
import argparse
from collections import Counter
from pathlib import Path
import sys

if __package__ in (None, ""):
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from inventory.catalogue import read_json, require
from registrations.analysis import observation
from registrations.report import validate
from reporting.evidence import publish


def audit(report):
    validate(report)
    cap = report["budget"]["bytes"]
    counts = Counter()
    rows = []
    for pin, record in report["registrations"].items():
        for source, data in record["sources"].items():
            kind = "grid" if source == record["design"]["grid"] else "oracle"
            for row in data["observations"]:
                point = observation(row)
                admitted, peak = point["admitted_extra_bytes"], point["peak_extra_bytes"]
                # Pinned replays use the same prepared operands and route. A
                # different allocation path would invalidate this comparison.
                counters = ("peak_bytes", "live_bytes", "alloc_calls", "work_units", "output_bytes")
                for label in ("byte_admission", "work_admission", "fixed"):
                    if row[label]["status"] == "ok":
                        require(all(row["success"][k] == row[label][k] for k in counters),
                                f"{pin}: {label} replay changed resource usage")
                require(admitted >= peak, f"{pin}: admission below observed peak")
                outcome = ("fits" if row["memory_trial"]["executed"] else
                           "peak_exceeds_cap" if peak > cap else "admission_only_refusal")
                counts[kind, outcome] += 1
                rows.append(dict(pin=pin, source=source, kind=kind, memory=outcome,
                                 gap_bytes=admitted - peak, admission_over_peak=admitted / peak if peak else None,
                                 **{key: point[key] for key in ("shape", "variant", "peak_extra_bytes",
                                    "admitted_extra_bytes", "admitted_work", "work", "fixed_status")}))
    outcomes = ("fits", "peak_exceeds_cap", "admission_only_refusal")
    summary = {kind: {key: counts[kind, key] for key in outcomes} for kind in ("oracle", "grid")}
    return dict(schema="mesh.registration-resources.v1", selection=report["selection"],
                provenance=report["provenance"], budget=report["budget"], work_model=report["work_model"],
                registrations=len(report["registrations"]), fixtures=len(rows), summary=summary,
                rows=sorted(rows, key=lambda x: -x["gap_bytes"]))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("capture", type=Path)
    parser.add_argument("--json", required=True, type=Path)
    parser.add_argument("--require-fit", action="store_true", help="fail on any memory-only refusal")
    args = parser.parse_args()
    try:
        require(args.json.resolve() != args.capture.resolve(), "output would overwrite the capture")
        result = audit(read_json(args.capture))
        publish(args.json, result)
    except (ArithmeticError, AttributeError, IndexError, KeyError, OSError, TypeError, ValueError) as error:
        parser.error(str(error))
    print(result["registrations"], "registrations,", result["fixtures"], "fixtures")
    for kind, counts in result["summary"].items():
        print(kind, counts)
    print("Largest admission gaps in bytes")
    for row in result["rows"][:10]:
        print(row["gap_bytes"], row["pin"], row["source"], row["variant"], row["shape"])
    return int(args.require_fit and any(row["memory"] != "fits" for row in result["rows"]))


if __name__ == "__main__":
    sys.exit(main())
