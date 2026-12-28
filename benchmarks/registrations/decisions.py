"""Separate paired timing inference from exact resource and output contracts."""
from collections import Counter
import re

from inventory.catalogue import require, read_json
from reporting.contracts import digest
from .inference import assess
from .sources import oracle_counts

DEADLINES = {"mesh_deadline_fit", "reference_deadline_fit"}


def read_reviews(path):
    """A review covers an exact field transition on one policy and shape."""
    reviewed = read_json(path) if path else {}
    require(isinstance(reviewed, dict) and all(
        re.fullmatch(r"[0-9a-f]{64}", key) and isinstance(reason, str) and reason.strip()
        for key, reason in reviewed.items()), "expected change digest to review rationale mapping")
    return reviewed


def transitions(policy, changes, reviews):
    deterministic, deadlines = {}, []
    for row in changes:
        for field, difference in row["fields"].items():
            event = dict(policy=policy, pin=row["pin"], source=row["source"], shape=row["shape"],
                         field=field, **difference)
            if field in DEADLINES:
                deadlines.append(dict(pair=row["pair"], **event))
                continue
            key = digest(event)
            deterministic.setdefault(key, dict(change=event, rationale=reviews.get(key), pairs=[]))
            deterministic[key]["pairs"].append(row["pair"])
    return deterministic, deadlines


def decision(ratios, family_size, looks, expected):
    # Keep the entire scheduled set. Removing a floor-limited or missing
    # observation after seeing its ratio would change the sampling plan.
    usable = [value for value in ratios if value is not None]
    result = assess(usable, family_size, looks)
    if len(usable) != expected:
        result.update(status="inconclusive", lower=None, upper=None, order_statistic=None,
                      reason="incomplete_pairs" if len(ratios) < expected else "clock_floor")
    elif result["lower"] is None:
        result["reason"] = "insufficient_pairs"
    elif result["status"] == "inconclusive":
        result["reason"] = "interval_crosses_margin"
    return result


def overall(counts, changes):
    if counts.get("regression"):
        return "regression"
    if any(not item["rationale"] for item in changes.values()):
        return "review_required"
    if not counts or counts.get("inconclusive"):
        return "inconclusive"
    return "passed"


def accounting_gaps(baseline, candidate):
    """Check additional evidence needed for a gate after matching all capture keys."""
    first = baseline[0]
    gaps = []
    # Payload hashes include widths. The relaxed matcher drops them and
    # cannot establish equivalent results, even with a reviewed width change.
    if first["compare_widths"]:
        gaps.append("width_comparison")
    elif any("payload" not in row for row in first["fixtures"].values()):
        gaps.append("missing_payload")
    counts = oracle_counts()
    expected = {pin: counts[pin] + 3 for pin in first["report"]["registrations"]}
    if Counter(key[0] for key in first["fixtures"]) != expected:
        gaps.append("incomplete_inventory")
    for side, cohort in (("baseline", baseline), ("candidate", candidate)):
        original = cohort[0]["resources"]
        if any(value != original[key][field]
               for capture in cohort[1:] for key, resource in capture["resources"].items()
               for field, value in resource.items() if field not in DEADLINES):
            gaps.append(f"unstable_{side}_resources")
    return gaps


def accounting_review(report, reviews):
    """One fixed look for archived captures. A live campaign also checks load."""
    family = sum(not row["reference"] for row in report["metrics"])
    counts = Counter()
    for row in report["metrics"]:
        if row["reference"]:
            continue
        ratios = [p["ratio"] if p["conservative_ratio"] is not None else None for p in row["ratios"]]
        outcome = decision(ratios, family, 1, len(report["pairs"]))
        row["inference"] = outcome
        counts[outcome["status"]] += 1
    changes, deadlines = transitions(report.get("work_policy") or "v1", report["resource_changes"], reviews)
    report.update(accounting_review=True, assessment_scope="archived_pairs_without_host_controls",
                  inference_counts=dict(counts), deterministic_changes=changes, deadline_changes=deadlines,
                  status="inconclusive" if report["accounting_gaps"] else overall(counts, changes))
