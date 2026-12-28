"""Validate Taylor refinement and sampled-mean observations."""

from fractions import Fraction
from math import log2, sqrt


TAYLOR_STEPS = (1, 2, 4, 8)
MONTE_DRAWS = (16, 64, 256)
MONTE_SEEDS = range(8)
POPULATION = (Fraction(0), Fraction(1, 9), Fraction(4, 9), Fraction(1))
MASK = 2**32 - 1


def exponential_reference(t):
    """Exact bounds from a positive exponential series and its geometric tail."""
    term = lower = Fraction(1)
    for k in range(1, 33):
        term *= t / k
        lower += term
    return lower, lower + term * (t / 33) / (1 - t / 34)


def taylor(rows):
    time = Fraction(1, 4)
    truth_lo, truth_hi = exponential_reference(time)
    previous_width = previous_error = None
    observations = []
    for n in TAYLOR_STEPS:
        row = rows["taylor-flow", n, 0]
        lo, hi = row.pop("values")
        h = time / n
        cubic = 1 + h + h*h / 2 + h**3 / 6
        center = cubic**n
        radius = sum((Fraction(4, 24) * h**4) / (1 - h)**i for i in range(n))
        if (lo, hi) != (center - radius, center + radius) or not lo <= truth_lo <= truth_hi <= hi:
            raise ValueError(f"invalid Taylor endpoint at {n} steps")
        width = hi - lo
        errors = truth_lo - center, truth_hi - center
        if errors[0] <= 0 or previous_width is not None and (
                width >= previous_width or errors[1] >= previous_error):
            raise ValueError("Taylor refinement failed to reduce width and midpoint error")
        observed = {"steps": n, "step_size": str(h), "bounds": [str(lo), str(hi)],
                    "width": str(width), "midpoint": str(center),
                    "midpoint_absolute_error": float(errors[1]),
                    "midpoint_error_order": None if previous_error is None else
                    log2(previous_error / errors[1]),
                    "width_order": None if previous_width is None else log2(previous_width / width),
                    "contains_reference": True, "exact_rational_endpoints": True, **row}
        previous_width, previous_error = width, errors[1]
        observations.append(observed)
    return {"specialist": "S98", "ivp": "x'=x, x(0)=1", "final_time": str(time),
            "oracle": "32-term rational exponential series with geometric tail bound",
            "reference_interval": [str(truth_lo), str(truth_hi)], "observations": observations}


def next_bit(state):
    state ^= (state << 13) & MASK
    state ^= state >> 17
    state ^= (state << 5) & MASK
    return state, state >> 31


def replay(draws, seed):
    state = (0x9E3779B9 * (seed + 1)) & MASK
    samples = []
    for _ in range(draws):
        state, high = next_bit(state)
        state, low = next_bit(state)
        samples.append(POPULATION[2 * high + low])
    return sum(samples) / draws


def monte_carlo(rows):
    mean = sum(POPULATION) / len(POPULATION)
    variance = sum((x - mean)**2 for x in POPULATION) / len(POPULATION)
    observations = []
    for n, epsilon in zip(MONTE_DRAWS, map(Fraction, ("1/2", "1/4", "1/8")), strict=True):
        trials = []
        for seed in MONTE_SEEDS:
            row = rows["monte-carlo", n, seed]
            statistic, bound, confidence, draws = row.pop("values")
            oracle = replay(n, seed)
            if (statistic, bound, confidence, draws) != (oracle, epsilon, Fraction(15, 16), n):
                raise ValueError(f"wrong Monte Carlo replay at draws={n} seed={seed}")
            error = abs(statistic - mean)
            trials.append({"tape_index": seed, "observed_sample_mean": str(statistic),
                           "observed_absolute_error": str(error),
                           "contains_population_mean": error <= bound, **row})
        rmse = sqrt(sum(Fraction(t["observed_absolute_error"])**2 for t in trials) / len(trials))
        observations.append({"draws": n, "conditional_absolute_error_bound": str(epsilon),
                             "conditional_confidence": "15/16", "iid_standard_error": sqrt(variance / n),
                             "replay_rmse": rmse, "replays_covering_population_mean":
                             sum(t["contains_population_mean"] for t in trials), "replays": trials})
    return {
        "specialist": "S100", "population": [str(x) for x in POPULATION], "population_mean": str(mean),
        "exact_statistic_arithmetic": True, "tape_source": "deterministic xorshift32 replay",
        "confidence_assumption": "fresh independent fair input bits and a fixed draw count",
        "observations": observations,
    }


def validate(rows):
    expected = {("taylor-flow", n, 0) for n in TAYLOR_STEPS}
    expected |= {("monte-carlo", n, s) for n in MONTE_DRAWS for s in MONTE_SEEDS}
    if set(rows) != expected:
        raise ValueError("incomplete numerical observations")
    return {"taylor_refinement": taylor(rows), "sample_mean_uncertainty": monte_carlo(rows)}
