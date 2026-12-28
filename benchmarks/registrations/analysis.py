"""Compare prepared calls at measured points, preserving uncertainty and refusals."""
from collections import Counter, defaultdict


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


def time_comparison(mesh, reference):
    # Descriptive only. Paired comparisons between builds use compare_pins.py.
    if any(t["near_clock_floor"] or not t["median_ns"] for t in (mesh, reference)):
        return None, "clock_floor"
    delta = reference["median_ns"] - mesh["median_ns"]
    spread = 3 * (mesh["mad_ns"] + reference["mad_ns"])
    outcome = "overlap" if abs(delta) <= spread else "mesh" if delta > 0 else "reference"
    return reference["median_ns"] / mesh["median_ns"], outcome


def capacity(samples, method, criterion):
    fits = [sample["variant"] for sample in samples if sample[method][criterion]]
    misses = [sample["variant"] for sample in samples if not sample[method][criterion]]
    return dict(largest_fit=fits[-1] if fits else None, first_miss=misses[0] if misses else None)


def trial_summary(trial, budget, floor):
    # A completion deadline records late work. It does not interrupt C code.
    admitted = trial["executed"]
    return dict(memory_fit=admitted, near_clock_floor=admitted and trial["duration_ns"] <= 10 * floor,
                duration_ns=trial["duration_ns"] if admitted else None,
                deadline_fit=admitted and trial["duration_ns"] <= budget["time_ns"])


def profile(record, scales, budget, binaries):
    groups = record["sources"]
    original = next(data for data in groups.values() if data["receipts"])
    points = [observation(row) for row in original["observations"]]
    result = dict(oracle_fixtures=len(points), fixed_successes=sum(p["fixed_status"] == "ok" for p in points),
                  work_range=[min(p["work"] for p in points), max(p["work"] for p in points)],
                  max_extra_bytes=max(p["peak_extra_bytes"] for p in points))
    source = record["design"]["grid"]
    clock = binaries[source]["clock"]
    floor = max(clock["read_overhead_ns"], clock["resolution_ns"])
    data = groups[source]
    rows = {r["variant"]: r for r in data["observations"]}
    refs = {r["scale"]: r for r in data["references"]}
    curve = []
    for label in scales:
        row, ref = rows[label], refs[label]
        point = observation(row)
        ratio, faster = time_comparison(row["statistics"], ref["statistics"])
        peak = point["peak_extra_bytes"]
        point.update(reference_median_ns=ref["statistics"]["median_ns"],
                     reference_near_clock_floor=ref["statistics"]["near_clock_floor"],
                     reference_scope=ref["scope"], axis=ref["axis"], size=ref["size"],
                     mesh=trial_summary(row["memory_trial"], budget, floor),
                     reference=trial_summary(ref["memory_trial"], budget, floor),
                     reference_bytes=ref["reference_bytes"],
                     reference_payload_over_mesh_peak=ref["reference_bytes"] / peak if peak else None,
                     reference_ns_over_mesh_ns=ratio, lower_median=faster,
                     dimensions={k: v for k, v in ref.items() if k not in (
                         "statistics", "elapsed_ns", "iterations", "pin", "method", "scope", "scale",
                         "axis", "size", "reference_bytes", "memory_trial")})
        bounds = row.get("enclosures", [])
        point["verification"] = dict(guarantee=record["registration"]["guarantee"],
                                     interval_count=len(bounds),
                                     maximum_width=max((b - a for a, b in bounds), default=None))
        curve.append(point)
    fits = [p["variant"] for p in curve if p["fixed_status"] == "ok"]
    refused = [p["variant"] for p in curve if p["fixed_status"] != "ok"]
    limits = {method: {field: capacity(curve, method, field) for field in ("memory_fit", "deadline_fit")}
              for method in ("mesh", "reference")}
    transitions = [b["variant"] for a, b in zip(curve, curve[1:])
                   if {a["lower_median"], b["lower_median"]} == {"mesh", "reference"}]
    result["grid"] = dict(source=source, kind=record["design"]["kind"], samples=curve, capacity=limits,
                          sampled_lead_changes=transitions, largest_verified=fits[-1] if fits else None,
                          first_refused=refused[0] if refused else None)
    return result


def summary(records, scales, budget, binaries):
    operations = defaultdict(list)
    profiles = {}
    kinds, outcomes = Counter(), Counter()
    for pin, record in records.items():
        operations[record["registration"]["operation"]].append(pin)
        profiles[pin] = profile(record, scales, budget, binaries)
        kinds[record["design"]["kind"]] += 1
        outcomes.update(p["lower_median"] for p in profiles[pin]["grid"]["samples"])
    return dict(profiles=profiles, operations=dict(operations), scale_kinds=dict(kinds),
                lower_medians=dict(outcomes), scaled_pins=len(profiles))


def show(report):
    print("Pin                                          axis                   M fit    R fit    reference / Mesh time")
    for pin, profile_data in report["analysis"]["profiles"].items():
        grid = profile_data["grid"]
        limits = grid["capacity"]
        fits = [limits[method]["deadline_fit"]["largest_fit"] or "-" for method in ("mesh", "reference")]
        ratios = [p["reference_ns_over_mesh_ns"] for p in grid["samples"]]
        ratios = " ".join(f"{value:.3g}" if value is not None else "?" for value in ratios)
        for index, method in enumerate(("mesh", "reference")):
            if any(point[method]["near_clock_floor"] for point in grid["samples"]):
                fits[index] += "*"
        design = report["registrations"][pin]["design"]
        print(f"{pin:44} {grid['samples'][0]['axis']:22} {fits[0]:8} {fits[1]:8} {ratios}  [{design['kind']}, {design['scope']}]")
    print("Fit is the largest sampled level within both the byte budget and completion deadline.")
    print("M uses Mesh admission, R uses declared reference payload. ? indicates clock-limited timing.")
    print("* marks clock-limited single calls. Ratios reflect the stated fixture and output scope only.")
    print("Scale classifications", report["analysis"]["scale_kinds"])
