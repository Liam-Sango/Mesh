"""Distribution-free inference for independent paired benchmark ratios."""

import math
import random
from collections import Counter
from functools import lru_cache


THRESHOLD = 1.15
FAMILY_ALPHA = 0.05
STATUSES = ("improved", "preserved", "regression", "inconclusive")


@lru_cache(maxsize=512)
def _order_statistic(n, family_size, looks):
    """Return the largest one-based rank allowed by the exact binomial tail."""
    # The two tails, fixtures, and prespecified looks share a 1/20 error budget.
    denominator = 40 * family_size * looks
    outcomes = 1 << n
    tail = 0
    combinations = 1
    for rank in range(1, (n + 1) // 2 + 1):
        tail += combinations
        if tail * denominator > outcomes:
            return rank - 1
        combinations = combinations * (n - rank + 1) // rank
    return (n + 1) // 2


def assess(ratios, family_size, looks):
    """Assess candidate/baseline ratios from independent paired observations.

    `looks` is the total prespecified number of looks, or their increasing
    sample sizes. An assessment must use a scheduled size when sizes are given.
    The interval has simultaneous coverage of at least 95% over all fixtures
    and looks without assuming independence between fixtures or looks.
    """
    if type(family_size) is not int or family_size < 1:
        raise ValueError("family_size must be a positive integer")
    values = list(ratios)
    n = len(values)
    if type(looks) is not int:
        if not isinstance(looks, (tuple, list)) or not looks:
            raise ValueError("looks must be a positive count or increasing sample sizes")
        if any(type(size) is not int or size < 1 for size in looks) or any(
                previous >= current for previous, current in zip(looks, looks[1:])):
            raise ValueError("look sample sizes must be positive and strictly increasing")
        if n not in looks:
            raise ValueError("observed sample size is not a prespecified look")
        looks = len(looks)
    if looks < 1:
        raise ValueError("look count must be positive")

    if any(isinstance(value, bool) or not math.isfinite(value) or value <= 0
           for value in values):
        raise ValueError("paired ratios must be finite and positive")
    values.sort()
    median = None
    if n % 2:
        median = values[n // 2]
    elif n:
        left, right = values[n // 2 - 1:n // 2 + 1]
        median = left if left == right else math.exp((math.log(left) + math.log(right)) / 2)

    # Logarithms preserve order. Use original ratios at the endpoints to avoid
    # a rounding change when a measured ratio equals a decision threshold.
    rank = _order_statistic(n, family_size, looks)
    lower, upper = (values[rank - 1], values[n - rank]) if rank else (None, None)
    status = "inconclusive"
    if rank:
        if upper < 1.0:
            status = "improved"
        elif upper < THRESHOLD:
            status = "preserved"
        elif lower > THRESHOLD:
            status = "regression"
    return {
        "status": status,
        "n": n,
        "median_ratio": median,
        "lower": lower,
        "upper": upper,
        "order_statistic": rank or None,
        "family_size": family_size,
        "looks": looks,
        "confidence": 1 - FAMILY_ALPHA,
        "tail_alpha": FAMILY_ALPHA / (2 * family_size * looks),
        "threshold": THRESHOLD,
    }


def controls():
    """Exercise scheduled decisions on reproducible synthetic log-time pairs."""
    seed = 84319
    trials = 256
    family_size = 8
    looks = (32, 64, 128)
    injections = (0, 5, 10, 15, 20, 30, 50)
    rng = random.Random(seed)
    outcomes = {percent: [Counter() for _ in looks] for percent in injections}
    coverage_failures = 0
    aa_false_improvement = 0
    boundary_false_decisions = 0

    for _ in range(trials):
        coverage_failed = aa_failed = boundary_failed = False
        for _ in range(family_size):
            # Baseline and candidate draw the same run noise. An occasional
            # delay of 0.45 log units is equally likely to affect either run.
            # Multiplying candidate time by the known effect shifts the median.
            log_times = ((rng.gauss(0, 0.05), rng.gauss(0, 0.05)) for _ in range(looks[-1]))
            ratios = [math.exp(candidate - baseline
                               + (rng.choice((-0.45, 0.45)) if rng.random() < 0.04 else 0))
                      for baseline, candidate in log_times]
            for percent in injections:
                truth = 1 + percent / 100
                shifted = [ratio * truth for ratio in ratios]
                for index, size in enumerate(looks):
                    result = assess(shifted[:size], family_size, looks)
                    status = result["status"]
                    outcomes[percent][index][status] += 1
                    if result["lower"] is not None:
                        coverage_failed |= not result["lower"] <= truth <= result["upper"]
                    aa_failed |= percent == 0 and status == "improved"
                    boundary_failed |= percent == 15 and status != "inconclusive"
        coverage_failures += coverage_failed
        aa_false_improvement += aa_failed
        boundary_false_decisions += boundary_failed

    cases = trials * family_size
    effects = []
    for percent, per_look in outcomes.items():
        effects.append({
            "slowdown_percent": percent,
            "looks": [
                {"n": size, "count": cases,
                 "rates": {status: counts[status] / cases for status in STATUSES}}
                for size, counts in zip(looks, per_look)
            ],
        })
    family_noncoverage_rate = coverage_failures / trials
    aa_false_improvement_rate = aa_false_improvement / trials
    boundary_false_decision_rate = boundary_false_decisions / trials
    passed = (
        family_noncoverage_rate <= FAMILY_ALPHA
        and aa_false_improvement_rate <= FAMILY_ALPHA
        and boundary_false_decision_rate <= FAMILY_ALPHA
        and all(outcomes[percent][-1]["preserved"] / cases >= 0.9 for percent in (0, 5, 10))
        and all(outcomes[percent][-1]["regression"] / cases >= 0.9 for percent in (20, 30, 50))
    )
    return {
        "seed": seed,
        "trials": trials,
        "family_size": family_size,
        "looks": list(looks),
        "family_noncoverage_rate": family_noncoverage_rate,
        "aa": {"false_improvement_rate": aa_false_improvement_rate, "looks": effects[0]["looks"]},
        "boundary_false_decision_rate": boundary_false_decision_rate,
        "effects": effects,
        "passed": passed,
    }
