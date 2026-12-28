"""Validate the specialist stress sweep against independent exact formulas."""

from fractions import Fraction
import json
from math import ceil
from pathlib import Path
import platform
from statistics import median
import subprocess


SAMPLES = 7
PEAK_LIMIT = 32 * 1024**2
WORK_LIMIT = 2**40
METHODS = ("direct", "routed")
PROFILES = {
    "S84": (("polynomial", "geometric"), (8, 16, 32)),
    "S98": (("coupled-forward", "coupled-backward", "affine-radius"), (2, 4, 8)),
    "S100": (("dyadic-table", "short-tape"), (4, 8, 16)),
}


def chebyshev(size, profile):
    t = {8: Fraction(-3, 8), 16: Fraction(1, 8), 32: Fraction(5, 8)}[size]
    basis = [1, t]
    for _ in range(2, size):
        basis.append(2 * t * basis[-1] - basis[-2])
    if profile == "polynomial":
        coefficients = [Fraction((11 * i + size) % 17 - 8, 1 + i % 4) for i in range(size)]
        exact = sum(a * b for a, b in zip(coefficients, basis, strict=True))
        return (exact, exact), dict(mapped_point=str(t), exact_polynomial_value=str(exact))

    ratio = Fraction(-1, 2)
    errors = [Fraction(i % 4 == 1, 2**i) for i in range(size)]
    center = sum((3 * ratio**i + errors[i]) * basis[i] for i in range(size))
    radius = sum(errors) + 3 * abs(ratio)**size / (1 - abs(ratio))
    bounds = (center - radius, center + radius)
    exact = 3 * (1 - ratio * t) / (1 - 2 * ratio * t + ratio**2)
    if not bounds[0] <= exact <= bounds[1]:
        raise ValueError("geometric Chebyshev oracle failed containment")
    return bounds, dict(mapped_point=str(t), series_value=str(exact), width=str(2 * radius))


def taylor(steps, profile):
    h = {"coupled-forward": Fraction(1, 32), "coupled-backward": Fraction(-1, 32),
         "affine-radius": Fraction(1, 16)}[profile]
    initial = Fraction(-1, 4)
    if profile.startswith("coupled-"):
        # Integrate y' as a polynomial in x using dx/dt = 1/2.
        speed = Fraction(1, 2)
        x = initial + steps * h * speed
        integral = -(x**3 - initial**3) / 4 + (x**2 - initial**2) / 4
        y = Fraction(1, 8) + integral / speed
        return (x, x, y, y), dict(endpoint_time=str(steps * h), widths=["0", "0"])

    slope, equilibrium, box = Fraction(-1, 2), Fraction(1, 2), 2
    scaled_slope = h * slope
    factor = 1 + scaled_slope + scaled_slope**2 / 2 + scaled_slope**3 / 6
    center = equilibrium + (initial - equilibrium) * factor**steps
    gain = 1 / (1 - abs(scaled_slope))
    majorant_at_box = abs(slope) * box + Fraction(1, 4)
    local_tail = abs(slope)**3 * majorant_at_box * h**4 / 24
    initial_radius = Fraction(1, 128)
    radius = initial_radius * gain**steps + local_tail * (gain**steps - 1) / (gain - 1)
    return (center - radius, center + radius), dict(endpoint_time=str(steps * h), width=str(2 * radius))


def monte(table_size, profile):
    values = tuple(Fraction((13 * i + table_size) % 21 - 11, 3) for i in range(table_size))
    delta, epsilon = Fraction(1, 8), 2
    draw_minimum = ceil((max(values) - min(values))**2 * (1 + delta.denominator.bit_length()) /
                        (2 * epsilon**2))
    draws = draw_minimum - 1 if profile == "short-tape" else 16 * table_size
    facts = dict(draws=draws, required_draws=draw_minimum, range=str(max(values) - min(values)),
                 population_mean=str(sum(values) / table_size), deterministic_replay=True)
    if profile == "short-tape":
        return (), facts

    # Recover each table index directly from the seeded replay sequence.
    state = 31991 + table_size
    total = Fraction(0)
    for _ in range(draws):
        state = (1664525 * state + 1013904223) % 2**32
        index = (state // 2**24) % table_size
        total += values[index]
    return (total / draws, epsilon, 1 - delta, draws), facts


def timings(values):
    counts = list(map(int, values))
    if len(counts) != SAMPLES or any(n < 0 for n in counts):
        raise ValueError("invalid stress timing samples")
    midpoint = median(counts)
    return dict(elapsed_ns=counts, median_ns=midpoint,
                mad_ns=median(abs(n - midpoint) for n in counts), min_ns=min(counts), max_ns=max(counts))


def validate(output):
    oracles = {"S84": chebyshev, "S98": taylor, "S100": monte}
    expected_keys = {(identifier, profile, size, method)
                     for identifier, (profiles, scales) in PROFILES.items()
                     for profile in profiles for size in scales for method in METHODS}
    observations = []
    for line in output.splitlines():
        identifier, profile, extent, method, status, work, peak, emitted, *fields = line.split()
        size = int(extent)
        key = (identifier, profile, size, method)
        if key not in expected_keys:
            raise ValueError(f"unexpected or duplicate stress fixture {key}")
        expected_keys.remove(key)
        expected, quality = oracles[identifier](size, profile)
        answer = fields[2 * SAMPLES:]
        if answer != list(map(str, expected)) or status != ("ok" if expected else "guarantee"):
            raise ValueError(f"incorrect stress outcome {key}")
        work, peak, emitted = map(int, (work, peak, emitted))
        if not (0 < work <= WORK_LIMIT and 0 < peak <= PEAK_LIMIT and emitted == sum(map(len, answer))):
            raise ValueError(f"invalid resource accounting {key}")
        observations.append(dict(specialist=identifier, profile=profile, size=size, method=method,
                                 status=status, answers=answer, validation=quality, charged_work=work,
                                 peak_bytes=peak, emitted_bytes=emitted,
                                 import_timing=timings(fields[:SAMPLES]),
                                 call_timing=timings(fields[SAMPLES:2 * SAMPLES])))
    if expected_keys:
        raise ValueError(f"missing stress outcomes: {sorted(expected_keys)}")
    return observations


def run(binary, destination=None):
    completed = subprocess.run([str(Path(binary).resolve()), "--stress"], check=True,
                               text=True, stdout=subprocess.PIPE)
    observations = validate(completed.stdout)
    accepted = sum(row["status"] == "ok" for row in observations)
    result = dict(schema="mesh.benchmark.stress.v1", platform=platform.platform(),
                  budget=dict(work=WORK_LIMIT, bytes=PEAK_LIMIT),
                  work_model="mesh.work.v1", counts=dict(attempted=len(observations),
                                                         accepted=accepted,
                                                         refused=len(observations) - accepted),
                  observations=observations)
    if destination is not None:
        path = Path(destination)
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(json.dumps(result, indent=2, allow_nan=False) + "\n", encoding="utf-8")
    return result
