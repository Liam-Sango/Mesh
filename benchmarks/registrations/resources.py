"""Audit sampled registration workloads and project resource admission."""
import argparse
from collections import Counter, defaultdict
from pathlib import Path
import sys

if __package__ in (None, ""):
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from inventory.catalogue import read_json, require
from registrations.analysis import observation
from registrations.sources import complete_coverage
from registrations.report import SCALES, BASE_TRIALS, BUDGET, RESOURCES, TOTAL_PROFILES, select, validate
from reporting.evidence import publish


MEMORY_OUTCOMES = ("fits", "peak_exceeds_cap", "admission_only_refusal")
BLOCKERS = ("work_charge", "work_admission", "resident_live", "live_peak", "live_admission", "output_charge")
MEASURED_PROFILES = {"constrained": "fixed", "default": "default_budget", "high_capacity": "high_capacity"}
MEASURED_TRIALS = (*MEASURED_PROFILES.values(), "work_only", "output_only")
V2_ATTRIBUTION = ("peak_reserved", "largest_reservation", "largest_phase", "opaque_units", "released_units")
COMPARABLE = ("work", "admitted_work", "peak_extra_bytes", "admitted_extra_bytes", "gap_bytes",
              "baseline_live_bytes", "input_bytes", "result_bytes", "output_bytes", "allocations",
              "work_admission_gap", "reserved_units", "inner_units", "direct_units", "unspent_units")


def profile_limits(budget):
    profiles = {"constrained": dict(work=budget["work"], bytes=budget["bytes"], output=budget["output"],
                                   live_scope="increment_above_resident")}
    for name, label in MEASURED_PROFILES.items():
        if label in TOTAL_PROFILES:
            work, live, output = TOTAL_PROFILES[label]
            profiles[name] = dict(work=work, bytes=live, output=output, live_scope="total")
    return profiles


def projection(row, limits):
    """Use the first exceeded threshold per resource, retaining independent blockers."""
    blockers = []
    if row["work"] > limits["work"]:
        blockers.append("work_charge")
    elif row["admitted_work"] > limits["work"]:
        blockers.append("work_admission")
    resident = row["baseline_live_bytes"] if limits["live_scope"] == "total" else 0
    if resident > limits["bytes"]:
        blockers.append("resident_live")
    elif resident + row["peak_extra_bytes"] > limits["bytes"]:
        blockers.append("live_peak")
    elif resident + row["admitted_extra_bytes"] > limits["bytes"]:
        blockers.append("live_admission")
    if row["output_bytes"] > limits["output"]:
        blockers.append("output_charge")
    return dict(fits=not blockers, blockers=blockers)


def work_attribution(trial):
    if "released_units" in trial:
        return dict(direct_units=trial["direct_units"], reserved_units=trial["reserved_units"],
                    inner_units=trial["inner_units"], saturated=trial["saturated"],
                    **{key: trial[key] for key in V2_ATTRIBUTION})
    reserved, inner = trial.get("reserved_units"), trial.get("inner_units")
    if reserved is None or inner is None:
        return dict(reserved_units=None, inner_units=None, direct_units=None, unspent_units=None)
    return dict(reserved_units=reserved, inner_units=inner,
                direct_units=trial["work_units"] - reserved, unspent_units=reserved - inner)


def summarize(rows, limits, *, by_workload=False):
    profiles = {}
    v2 = "released_units" in rows[0]
    attribution = ("reserved_units", "inner_units", "direct_units") + (V2_ATTRIBUTION if v2 else ("unspent_units",))
    trial_counts = {label: Counter(row["measured_status"].get(label, "unobserved") for row in rows)
                    for label in MEASURED_TRIALS}
    for name, budget in limits.items():
        by_pin = defaultdict(list)
        blockers = Counter()
        comparisons = Counter()
        label = MEASURED_PROFILES[name]
        for row in rows:
            point = row["projections"][name]
            by_pin[row["pin"]].append(point["fits"])
            blockers.update(point["blockers"])
            status = row["measured_status"].get(label)
            if status is not None:
                comparisons[(status == "ok") == point["fits"]] += 1
        fits = sum(sum(values) for values in by_pin.values())
        status = trial_counts[label]
        profiles[name] = dict(limits=budget, evidence="projected_from_observed_resource_thresholds",
                              fits=fits, misses=len(rows) - fits,
                              registrations_all_fit=sum(all(values) for values in by_pin.values()),
                              registrations_none_fit=sum(not any(values) for values in by_pin.values()),
                              blockers={key: blockers[key] for key in BLOCKERS},
                              prepared=len(rows), attempted=status["ok"] + status[BUDGET],
                              rejected_before_start=status["resident_live"], unobserved=status["unobserved"],
                              succeeded=status["ok"], failed=status[BUDGET], measured_status=dict(status),
                              measured_agreements=comparisons[True], measured_disagreements=comparisons[False])
    measured = Counter(row["memory"] for row in rows)
    attributed = [row for row in rows if row["reserved_units"] is not None]
    result = dict(registrations=len({row["pin"] for row in rows}), fixtures=len(rows),
                  measured_memory={key: measured[key] for key in MEMORY_OUTCOMES},
                  measured_fixed=dict(trial_counts["fixed"]),
                  measured_work_only=dict(trial_counts["work_only"]),
                  maximum={key: max(row[key] for row in rows)
                           for key in ("peak_extra_bytes", "admitted_extra_bytes", "gap_bytes",
                                       "work", "admitted_work", "work_admission_gap", "output_bytes")},
                  work_attribution=dict(fixtures=len(attributed), missing=len(rows) - len(attributed),
                                        maximum={key: max((row[key] for row in attributed), default=None)
                                                 for key in attribution}),
                  profiles=profiles)
    if v2:
        result["measured_output_only"] = dict(trial_counts["output_only"])
        result["work_attribution"]["saturated"] = sum(row["saturated"] for row in rows)
        result["refusals"] = {label: dict(Counter(row["refusals"][label]["resource"] for row in rows
                                                  if label in row["refusals"]))
                              for label in (*MEASURED_TRIALS, "work_refusal", "byte_refusal")}
    if by_workload:
        result["largest_gap"] = fixture_identity(max(rows, key=lambda row: row["gap_bytes"]))
    return result


def fixture_identity(row):
    return {key: row[key] for key in ("pin", "source", "shape")}


def comparison(rows, baseline, candidate_budget):
    def keyed(fixtures):
        return {tuple(fixture_identity(row).values()): row for row in fixtures}

    old, new = keyed(baseline["rows"]), keyed(rows)
    common = old.keys() & new.keys()
    excluded = []
    comparable = COMPARABLE
    if baseline.get("work_policy"):
        # Shape equality alone cannot establish that two admission
        # thresholds measure the same operands and sequence of debits.
        for key in sorted(common):
            left, right = old[key], new[key]
            if left["operand_fingerprint_scheme"] != right["operand_fingerprint_scheme"]:
                reason = "operand_scheme_changed"
            elif left["operand_exports"] != right["operand_exports"]:
                reason = "operand_exports_changed"
            elif left["debit_fingerprint"] != right["debit_fingerprint"]:
                reason = "debit_stream_changed"
            elif None in left["operand_exports"]:
                reason = "operand_exports_unavailable"
            else:
                continue
            common.remove(key)
            excluded.append(dict(**fixture_identity(right), reason=reason))
        comparable = tuple(k for k in COMPARABLE if k != "unspent_units") + V2_ATTRIBUTION
    old_budget = baseline["budget"]
    limits = profile_limits(old_budget)
    candidate_limits = profile_limits(candidate_budget)
    changes = []
    counts = Counter()
    profile_counts = defaultdict(Counter)
    observed = defaultdict(Counter)
    for key in sorted(common):
        before, after = old[key], new[key]
        deltas = {k: after[k] - before[k] for k in comparable
                  if not (k in ("released_units", "reserved_units") and
                          (before.get("saturated") or after.get("saturated")))
                  and None not in (before[k], after[k]) and after[k] != before[k]}
        counts.update(deltas.keys())
        transitions, measured = {}, {}
        for name, budget in limits.items():
            # Compare both fixture sets at the same limits, including the
            # baseline capture's incremental constrained limits.
            left, right = before["projections"][name], projection(after, budget)
            profile_counts[name][left["fits"], right["fits"]] += 1
            if left != right:
                transitions[name] = dict(baseline=left, candidate=right)
            label = MEASURED_PROFILES[name]
            first, second = (row["measured_status"].get(label) for row in (before, after))
            if budget == candidate_limits[name] and None not in (first, second):
                observed[name][first == "ok", second == "ok"] += 1
                if first != second:
                    measured[name] = dict(baseline=first, candidate=second)
        if deltas or transitions or measured:
            changes.append(dict(**fixture_identity(after), deltas=deltas, profile_changes=transitions,
                                measured_changes=measured))
    return dict(provenance=baseline["provenance"], selection=baseline["selection"], budget=old_budget,
                profiles={name: dict(limits=budget, recovered=profile_counts[name][False, True],
                                     regressed=profile_counts[name][True, False],
                                     still_fits=profile_counts[name][True, True],
                                     still_misses=profile_counts[name][False, False],
                                     measured_pairs=sum(observed[name].values()),
                                     measured_recovered=observed[name][False, True],
                                     measured_regressed=observed[name][True, False])
                          for name, budget in limits.items()},
                excluded=excluded, matched_fixtures=len(common), matched_registrations=len({key[0] for key in common}),
                baseline_only=[fixture_identity(old[key]) for key in sorted(old.keys() - new.keys())],
                candidate_only=[fixture_identity(new[key]) for key in sorted(new.keys() - old.keys())],
                delta_counts={key: counts[key] for key in comparable}, changes=changes)


def audit(report, baseline=None):
    validate(report)
    cap = report["budget"]["bytes"]
    limits = profile_limits(report["budget"])
    counts = Counter()
    rows = []
    groups = defaultdict(list)
    for pin, record in report["registrations"].items():
        registration, design = record["registration"], record["design"]
        for source, data in record["sources"].items():
            kind = "grid" if source == design["grid"] else "oracle"
            for row in data["observations"]:
                point = observation(row)
                success = row["success"]
                admitted, peak = point["admitted_extra_bytes"], point["peak_extra_bytes"]
                outcome = ("fits" if row["memory_trial"]["executed"] else
                           "peak_exceeds_cap" if peak > cap else "admission_only_refusal")
                counts[kind, outcome] += 1
                fixture = dict(pin=pin, source=source, kind=kind, memory=outcome,
                               specialist=registration["specialist"], operation=registration["operation"],
                               scale_kind=design["kind"] if kind == "grid" else None,
                               axis=design["axis"] if kind == "grid" else None,
                               baseline_live_bytes=row["baseline_live_bytes"], output_bytes=success["output_bytes"],
                               measured_status={label: row[label]["status"] for label in MEASURED_TRIALS
                                                if label in row},
                               gap_bytes=admitted - peak, admission_over_peak=admitted / peak if peak else None,
                               work_admission_gap=point["admitted_work"] - point["work"],
                               **work_attribution(success),
                               **{key: point[key] for key in ("shape", "variant", "peak_extra_bytes",
                                  "admitted_extra_bytes", "admitted_work", "work", "fixed_status",
                                  "input_bytes", "result_bytes", "allocations")})
                for label, (_, live, _) in TOTAL_PROFILES.items():
                    if row["baseline_live_bytes"] > live:
                        fixture["measured_status"][label] = "resident_live"
                if report.get("work_policy"):
                    fixture["debit_fingerprint"] = success["debit_fingerprint"]
                    fixture["operand_exports"] = row["operand_exports"]
                    fixture["operand_fingerprint_scheme"] = row.get("operand_fingerprint_scheme")
                    fixture["refusals"] = {
                        label: dict(resource=RESOURCES[row[label]["resource"]],
                                    **{k: row[label][k] for k in ("requested", "remaining", "phase", "node",
                                                                  "work_units", "peak_bytes")})
                        for label in (*BASE_TRIALS, *MEASURED_TRIALS)
                        if label in row and row[label]["status"] == BUDGET}
                fixture["projections"] = {name: projection(fixture, budget) for name, budget in limits.items()}
                rows.append(fixture)
                for field in ("pin", "specialist", "operation", "kind", "scale_kind", "axis", "source"):
                    if fixture[field] is not None:
                        groups[field, fixture[field]].append(fixture)
    summary = {kind: {key: counts[kind, key] for key in MEMORY_OUTCOMES} for kind in ("oracle", "grid")}
    registrations = len(report["registrations"])
    available = len(select())
    workloads = defaultdict(dict)
    for (field, value), group in sorted(groups.items()):
        workloads[field][value] = summarize(group, limits, by_workload=True)
    oracles, grids = (sum(summary[kind].values()) for kind in ("oracle", "grid"))
    coverage = dict(complete=complete_coverage(registrations, available, oracles, grids, SCALES),
                    selected_registrations=registrations, available_registrations=available,
                    oracle_fixtures=oracles, grid_fixtures=grids)
    result = dict(schema="mesh.registration-resources.v2", scope="prepared_call", selection=report["selection"],
                  provenance=report["provenance"], budget=report["budget"], work_model=report["work_model"],
                  registrations=registrations, fixtures=len(rows), coverage=coverage, summary=summary,
                  overview=summarize(rows, limits), workloads=dict(workloads),
                  rows=sorted(rows, key=lambda row: (-row["gap_bytes"], *fixture_identity(row).values())))
    if report.get("work_policy"):
        result["work_policy"] = report["work_policy"]
    if baseline is not None:
        require(baseline["work_model"] == report["work_model"] and
                baseline.get("work_policy") == report.get("work_policy"), "incompatible work models or policies")
        result["baseline_comparison"] = comparison(rows, audit(baseline), report["budget"])
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("capture", type=Path)
    parser.add_argument("--baseline", type=Path, help="compare resource measurements for matching fixtures")
    parser.add_argument("--json", required=True, type=Path)
    parser.add_argument("--require-fit", action="store_true", help="fail on any measured memory-only refusal")
    parser.add_argument("--require-complete", action="store_true", help="require all registrations, oracle fixtures and grid levels")
    args = parser.parse_args()
    try:
        inputs = [path.resolve() for path in (args.capture, args.baseline) if path is not None]
        require(args.json.resolve() not in inputs, "output would overwrite a capture")
        baseline = read_json(args.baseline) if args.baseline is not None else None
        result = audit(read_json(args.capture), baseline)
        require(not args.require_complete or result["coverage"]["complete"],
                "capture does not cover the full registration and fixture inventory")
        if args.require_complete and baseline is not None:
            paired = result["baseline_comparison"]
            require(not paired["baseline_only"] and not paired["candidate_only"] and not paired["excluded"],
                    "incomplete baseline fixture pairing")
        publish(args.json, result)
    except (ArithmeticError, AttributeError, IndexError, KeyError, OSError, TypeError, ValueError) as error:
        parser.error(str(error))
    print(result["registrations"], "registrations,", result["fixtures"], "fixtures")
    for kind, counts in result["summary"].items():
        print(kind, counts)
    for name, profile in result["overview"]["profiles"].items():
        print(name, "measured", profile["measured_status"], "projected",
              profile["fits"], "fits,", profile["misses"], "misses", profile["blockers"])
    if baseline is not None:
        comparison_data = result["baseline_comparison"]
        print(comparison_data["matched_fixtures"], "matched baseline fixtures,",
              len(comparison_data["changes"]), "with resource or profile changes")
    print("Largest admission gaps in bytes")
    for row in result["rows"][:10]:
        print(row["gap_bytes"], row["pin"], row["source"], row["variant"], row["shape"])
    return int(args.require_fit and any(row["memory"] != "fits" for row in result["rows"]))


if __name__ == "__main__":
    sys.exit(main())
