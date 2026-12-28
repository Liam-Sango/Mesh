"""Summarize calibrated trials without treating calls or domains as physical scales."""
from collections import defaultdict


def observation(row):
    trial = row["success"]
    resident = row["baseline_live_bytes"]
    return dict(shape=row["shape"], variant=row["variant"], work=trial["work_units"],
                peak_extra_bytes=trial["peak_bytes"] - resident, allocations=trial["alloc_calls"],
                admitted_work=row["work_admission"]["work_limit"],
                admitted_extra_bytes=row["byte_admission"]["live_limit"] - resident,
                fixed_status=row["fixed"]["status"], median_ns=row["statistics"]["median_ns"],
                near_clock_floor=row["statistics"]["near_clock_floor"],
                input_bytes=sum(i["stored_bytes"] for i in row["inputs"]),
                result_bytes=row["result"]["stored_bytes"])


def profile(record, scales):
    groups = record["sources"]
    original = next(data for data in groups.values() if data["receipts"])
    points = [observation(row) for row in original["observations"]]
    result = dict(oracle_fixtures=len(points), fixed_successes=sum(p["fixed_status"] == "ok" for p in points),
                  work_range=[min(p["work"] for p in points), max(p["work"] for p in points)],
                  max_extra_bytes=max(p["peak_extra_bytes"] for p in points))
    for source, data in groups.items():
        if not data["references"]:
            continue
        rows = {r["variant"]: r for r in data["observations"]}
        refs = {r["scale"]: r for r in data["references"]}
        curve = []
        for label in scales:
            p = observation(rows[label])
            ref = refs[label]
            p.update(reference_median_ns=ref["statistics"]["median_ns"],
                     reference_near_clock_floor=ref["statistics"]["near_clock_floor"],
                     reference_scope=ref["scope"], axis=ref["axis"],
                     dimensions={k: v for k, v in ref.items() if k not in (
                         "statistics", "elapsed_ns", "iterations", "pin", "method", "scope", "scale", "axis")})
            curve.append(p)
        fits = [p["variant"] for p in curve if p["fixed_status"] == "ok"]
        refused = [p["variant"] for p in curve if p["fixed_status"] != "ok"]
        result["grid"] = dict(source=source, samples=curve,
                              largest_verified=fits[-1] if fits else None,
                              first_refused=refused[0] if refused else None)
    return result


def summary(records, scales):
    operations = defaultdict(list)
    profiles = {}
    for pin, record in records.items():
        operations[record["registration"]["operation"]].append(pin)
        profiles[pin] = profile(record, scales)
    return dict(profiles=profiles, operations=dict(operations),
                scaled_pins=sum("grid" in p for p in profiles.values()))


def show(report):
    print("Pin                                        cases   fit       work range   peak +B  grid limit")
    for pin, profile_data in report["analysis"]["profiles"].items():
        low, high = profile_data["work_range"]
        grid = profile_data.get("grid")
        limit = (grid["largest_verified"] or "refused") if grid else "—"
        print(f"{pin:42} {profile_data['oracle_fixtures']:4} {profile_data['fixed_successes']:5}"
              f" {low:8}-{high:<8} {profile_data['max_extra_bytes']:8}  {limit}")
    print("Cases and fits count oracle fixtures. Peak is additional Mesh storage above residency.")
    print("Grid limit is the largest sampled label admitted at fixed limits. A dash means no labelled grid.")
