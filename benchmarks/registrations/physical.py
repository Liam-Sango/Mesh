"""Prespecified capture design and decisions for the paired physical controls."""

from math import comb, fsum, isfinite
import re
from statistics import median

from registrations.inference import FAMILY_ALPHA, STATUSES, THRESHOLD, assess


WORKLOADS = ("arithmetic", "memory", "allocation", "symbolic", "numerical")
FACTORS = (100, 105, 110, 115, 120, 130, 150)
LOOKS = {
    "diagnostic": (32, 1_000_000),
    "standard": (64, 5_000_000),
    "precise": (128, 10_000_000),
    "extended": (256, 20_000_000),
}
PROFILES = {"diagnostic": "diagnostic", "standard": "standard", "release": "standard"}
BATCHES = 3
WARMUP_BATCHES = 3
FAMILY_SIZE = len(WORKLOADS) * len(FACTORS)
LOOK_ORDER = tuple(LOOKS)
LOOK_SIZES = tuple(pairs for pairs, _ in LOOKS.values())
# The 15% control must separate the two neighboring injected effects.
BOUNDARY_BOUNDS = (1.10, 1.20)
POWER_PROBABILITIES = (0.50, 0.55, 0.60, 0.65, 0.70, 0.75, 0.80, 0.90)
POWER_TARGET = 0.90
DESIGN_PROBABILITY = 0.65
CHECKSUM = re.compile(r"[0-9a-f]{16}")
UINT64_MAX = (1 << 64) - 1
MAX_BASE_UNITS = 1_000_000


def _design(workload, factor, look):
    if workload not in WORKLOADS or type(factor) is not int or factor not in FACTORS or look not in LOOKS:
        raise ValueError("invalid physical control cell or look")
    return LOOKS[look]


def command(binary, workload, factor, look):
    """Invoke exactly one workload, factor and look."""
    pairs, target_ns = _design(workload, factor, look)
    return [str(binary), "--series", workload, str(target_ns), str(pairs), str(factor)]


def _uint(value, minimum=0, maximum=UINT64_MAX):
    return type(value) is int and minimum <= value <= maximum


def _batches(raw, count, units, checksum):
    if not isinstance(raw, list) or len(raw) != count:
        raise ValueError("wrong number of physical control batches")
    for batch in raw:
        if (not isinstance(batch, dict) or batch.keys() != {"start_ns", "end_ns", "units", "checksum"}
                or not _uint(batch["start_ns"], 1) or not _uint(batch["end_ns"], batch["start_ns"] + 1)
                or not _uint(batch["units"], units, units) or batch["checksum"] != checksum):
            raise ValueError("invalid physical control batch or checksum")


def _duration(batch):
    return batch["end_ns"] - batch["start_ns"]


def _interleaved(pair):
    first, second = ("baseline", "candidate") if pair["order"] == "AB" else ("candidate", "baseline")
    for index in range(BATCHES):
        if index % 2:
            yield pair[second][index]
            yield pair[first][index]
        else:
            yield pair[first][index]
            yield pair[second][index]


def _ordered_end(batches, previous_end):
    for batch in batches:
        if batch["start_ns"] < previous_end:
            raise ValueError("overlapping or out-of-order physical control batch windows")
        previous_end = batch["end_ns"]
    return previous_end


def validate_capture(raw, workload, factor, look):
    """Check schedule, exact injected units, semantic witnesses and monotonic timing."""
    pairs, target_ns = _design(workload, factor, look)
    fixed = dict(target_batch_ns=target_ns, pair_count=pairs, batches_per_arm=BATCHES,
                 warmup_batches=WARMUP_BATCHES)
    if (not isinstance(raw, dict) or raw.keys() != {
        *fixed, "workload", "base_units", "calibrated_batch_ns", "calibration_batches",
        "reference_checksums", "pairs",
    } or raw["workload"] != workload or any(not _uint(raw[k], v, v) for k, v in fixed.items())):
        raise ValueError("physical control capture does not match the scheduled design")

    base = raw["base_units"]
    calibrated = raw["calibrated_batch_ns"]
    if not _uint(base, 20, MAX_BASE_UNITS) or base % 20 or not _uint(calibrated, target_ns // 2, 2 * target_ns):
        raise ValueError("invalid physical control calibration")

    references = raw["reference_checksums"]
    if (not isinstance(references, dict) or references.keys() != {"100", str(factor)}
            or any(not isinstance(checksum, str) or not CHECKSUM.fullmatch(checksum)
                   for checksum in references.values())
            or len(set(references.values())) != len(references)):
        raise ValueError("invalid independent physical control checksums")

    reference, injected = references["100"], references[str(factor)]
    calibration = raw["calibration_batches"]
    _batches(calibration, BATCHES, base, reference)
    if calibrated != median(map(_duration, calibration)):
        raise ValueError("calibration median differs from its physical batch windows")
    previous_end = _ordered_end(calibration, 0)

    observations = raw["pairs"]
    if not isinstance(observations, list) or len(observations) != pairs:
        raise ValueError("incomplete physical control observations")
    for index, pair in enumerate(observations, 1):
        expected_order = "AB" if index % 2 else "BA"
        if (not isinstance(pair, dict) or pair.keys() != {
            "pair", "factor", "fixture_position", "order", "baseline", "candidate",
        } or not _uint(pair["pair"], index, index) or not _uint(pair["factor"], factor, factor)
                or not _uint(pair["fixture_position"], 1, 1) or pair["order"] != expected_order):
            raise ValueError("invalid physical control pair schedule")
        _batches(pair["baseline"], BATCHES, base, reference)
        _batches(pair["candidate"], BATCHES, base * factor // 100, injected)
        previous_end = _ordered_end(_interleaved(pair), previous_end)


def timed_windows(raw):
    """Return the validated measurement windows in guard sidecar order."""
    return [[batch["start_ns"], batch["end_ns"]]
            for pair in raw["pairs"] for batch in _interleaved(pair)]


def assess_capture(raw):
    """Compute exact simultaneous intervals from one validated look of paired ratios."""
    ratios = (
        median(map(_duration, pair["candidate"])) / median(map(_duration, pair["baseline"]))
        for pair in raw["pairs"]
    )
    return assess(ratios, FAMILY_SIZE, LOOK_SIZES)


def next_look(look):
    if look not in LOOKS:
        raise ValueError("unknown physical control look")
    following = LOOK_ORDER.index(look) + 1
    return LOOK_ORDER[following] if following < len(LOOK_ORDER) else None


def expected_status(factor):
    if type(factor) is not int or factor not in FACTORS:
        raise ValueError("unknown physical control factor")
    if factor == 115:
        return "inconclusive"
    return "preserved" if factor < 115 else "regression"


def verdict(factor, result, look):
    """Advance only inconclusive looks that lack the evidence for their expected result."""
    following = next_look(look)
    expected = expected_status(factor)
    status = result["status"]
    if status not in STATUSES:
        raise ValueError("unknown physical control inference status")
    lower, upper = result["lower"], result["upper"]
    # A/A must detect systematic timing bias in either direction. Excluding
    # unity is already decisive even if the interval straddles the margin.
    if factor == 100 and lower is not None and upper is not None and not lower <= 1 <= upper:
        return "failed"
    if status != "inconclusive":
        return "passed" if status == expected else "failed"
    if expected == "inconclusive":
        if (lower is not None and upper is not None and isfinite(lower) and isfinite(upper)
                and BOUNDARY_BOUNDS[0] < lower <= THRESHOLD <= upper < BOUNDARY_BOUNDS[1]):
            return "passed"
    return "escalate" if following is not None else "inconclusive"


def _binomial_tail(n, minimum, probability):
    return fsum(comb(n, k) * probability**k * (1 - probability)**(n - k)
                for k in range(minimum, n + 1))


def power_table():
    """Return fixed-look exact-binomial power for an interval beyond a threshold."""
    rows = []
    for look, (n, target_ns) in LOOKS.items():
        design = assess([1.0] * n, FAMILY_SIZE, LOOK_SIZES)
        rank = design["order_statistic"]
        required = n - rank + 1
        rows.append(dict(look=look, pairs=n, target_batch_ns=target_ns, order_statistic=rank,
                         supporting_pairs=required,
                         power=[_binomial_tail(n, required, p) for p in POWER_PROBABILITIES]))
    return dict(
        family_size=FAMILY_SIZE, look_count=len(LOOKS), confidence=1 - FAMILY_ALPHA,
        tail_alpha=FAMILY_ALPHA / (2 * FAMILY_SIZE * len(LOOKS)),
        threshold=THRESHOLD, boundary_bounds=list(BOUNDARY_BOUNDS),
        design_probability=DESIGN_PROBABILITY, target_power=POWER_TARGET,
        probabilities=list(POWER_PROBABILITIES), looks=rows,
        target_met=rows[-1]["power"][POWER_PROBABILITIES.index(DESIGN_PROBABILITY)] >= POWER_TARGET,
        assumptions=("At a fixed look, independent pairs each have probability p of falling strictly "
                     "on the intended side of the decision threshold. Power is the probability that "
                     "the entire interval falls on that side for one cell, without conditioning on "
                     "whether the look was reached. It does not predict a work factor's time ratio, "
                     "A/A or boundary acceptance, or the probability of passing the campaign."),
    )
