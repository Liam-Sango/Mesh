"""Describe sampled reach and transitions without assuming monotone admission."""
from collections import defaultdict


def fixture(row, scale):
    return row["seed"], row[scale], row.get("encoding"), row.get("feasible") == "no"


def reach(groups, sweeps, selection=None):
    output = {}
    for identifier, group in groups.items():
        scale = sweeps[identifier]["scale"]
        probes = {fixture(p, scale): p for p in group["boundaries"] if "context_usage" in p}
        series = defaultdict(list)
        for index, row in enumerate(group["cases"]):
            if selection and index not in selection["rows"][identifier]:
                continue
            key = fixture(row, scale)
            p = probes[key]
            expected = "infeasible" if key[3] else "ok"
            for method in ("direct", "routed", *row["references"]):
                if p[method] not in (expected, "budget"):
                    raise ValueError(f"wrong fixed outcome for {identifier} {method}")
                series[key[0], key[2], key[3], method].append(
                    dict(size=key[1], case_index=index, status=p[method], stage=p.get(method + "_stage")))
        results = []
        for (seed, encoding, infeasible, method), points in series.items():
            points.sort(key=lambda point: point["size"])
            success = [p["size"] for p in points if p["status"] != "budget"]
            refused = [p["size"] for p in points if p["status"] == "budget"]
            results.append(dict(method=method, seed=seed, encoding=encoding, infeasible=infeasible,
                                largest_verified=max(success, default=None), first_refused=min(refused, default=None),
                                points=points))
        output[identifier] = dict(scale=scale, series=results)
    return output


def transitions(groups, sweeps, metrics, families, workload_for, selection=None):
    """Only pair like-for-like observed totals. Never sum phases into job timings."""
    by_row = defaultdict(dict)
    for item in metrics:
        by_row[item["id"], item["row"]][item["name"]] = item
    curves = defaultdict(list)
    for identifier, group in groups.items():
        scale = sweeps[identifier]["scale"]
        for index, row in enumerate(group["cases"]):
            if selection and index not in selection["rows"][identifier]:
                continue
            data = by_row[identifier, index]
            for ref in workload_for(families[identifier], row)["references"]:
                if ref["scope"] != "same_observation" or row["timing"] == "phases":
                    continue
                suffix = "_job_us" if row["timing"] == "job" else "_us"
                mesh = data["routed" + suffix]
                other = data.get(ref["name"] + suffix, data.get(ref["name"] + "_us"))
                if not other or mesh["near_clock_floor"] or other["near_clock_floor"]:
                    continue
                delta = mesh["median_ns"] - other["median_ns"]
                noise = 3 * (mesh["mad_ns"] + other["mad_ns"])
                winner = "uncertain" if abs(delta) <= noise else ("routed" if delta < 0 else "reference")
                key = identifier, row["seed"], row.get("encoding"), row.get("feasible"), ref["name"]
                curves[key].append(dict(size=row[scale], case_index=index, faster=winner))
    results = []
    for (identifier, seed, encoding, feasible, reference), points in curves.items():
        points.sort(key=lambda point: point["size"])
        changes = [[a["size"], b["size"]] for a, b in zip(points, points[1:])
                   if {a["faster"], b["faster"]} == {"reference", "routed"}]
        results.append(dict(id=identifier, seed=seed, encoding=encoding, feasible=feasible,
                            reference=reference, points=points, observed_switches=changes))
    return results
