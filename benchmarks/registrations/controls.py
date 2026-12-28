#!/usr/bin/env python3
"""Capture native timing controls and assess each injected work factor."""

import argparse
from functools import lru_cache
import json
import os
from pathlib import Path
import random
from statistics import median
import subprocess
import sys
import tempfile

if __package__ in (None, ""):
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from inventory.catalogue import require, unique_object
from registrations.inference import assess
from reporting.contracts import digest
from reporting.evidence import fingerprint, native_environment, provenance


FACTORS = (100, 105, 110, 115, 120, 130, 150)
BATCHES = 7
ORDER_SEED = 38711


def invocation(binary, args, env):
    value = json.loads(subprocess.check_output(
        [str(binary), *map(str, args)], env=env, text=True, timeout=15), object_pairs_hook=unique_object)
    if not isinstance(value, dict):
        raise ValueError("native control must return a JSON object")
    return value


@lru_cache(maxsize=8)
def expected_checksums(base_steps):
    """Compute every factor at a checkpoint in the same independent recurrence."""
    mask = (1 << 64) - 1
    sums = dict.fromkeys(FACTORS, 0)
    for seed in range(987654321, 987654321 + BATCHES):
        state, previous = seed, 0
        for factor in FACTORS:
            steps = base_steps * factor // 100
            for _ in range(previous, steps):
                state = ((state ^ (state >> 17)) * 6364136223846793005 + 1) & mask
            sums[factor] = (sums[factor] + state) & mask
            previous = steps
    return {factor: f"{total:016x}" for factor, total in sums.items()}


def check_arm(result, factor, base_steps, seen):
    require(isinstance(result, dict), "invalid native control arm")
    samples = result.get("elapsed_ns")
    if (set(result) != {"factor", "steps", "warmup_batches", "elapsed_ns", "checksum"}
            or any(type(result[k]) is not int for k in ("factor", "steps", "warmup_batches"))
            or result["factor"] != factor or result["steps"] != base_steps * factor // 100
            or result["warmup_batches"] != 3
            or not isinstance(samples, list) or len(samples) != BATCHES
            or any(type(ns) is not int or not 0 < ns < 2**64 for ns in samples)
            or result["checksum"] != expected_checksums(base_steps)[factor]):
        raise ValueError(f"invalid native control observation for factor {factor}")
    vector = tuple(samples)
    require(vector not in seen, "repeated native control sample vector")
    seen.add(vector)


def check_pairs(pairs):
    require(type(pairs) is int and 2 <= pairs <= 64 and pairs % 2 == 0,
            "--pairs must be an even number from 2 to 64")


def assemble(info, calibration, pairs, observe):
    check_pairs(pairs)
    require(isinstance(calibration, dict) and
            set(calibration) == {"base_steps", "target_batch_ns", "calibrated_batch_ns"}
            and all(type(v) is int for v in calibration.values()), "invalid native control calibration")
    base_steps = calibration.get("base_steps")
    if (not 100 <= base_steps <= 4_000_000 or base_steps % 100
            or calibration.get("target_batch_ns") != 400_000
            or not 0 < calibration["calibrated_batch_ns"] < 2**64):
        raise ValueError("invalid native control calibration")
    # Verify the workload outside the paired capture sequence.
    expected_checksums(base_steps)
    observations = {factor: [] for factor in FACTORS}
    seen = set()
    rng = random.Random(ORDER_SEED)
    for pair in range(pairs):
        fixture_order = list(enumerate(FACTORS))
        rng.shuffle(fixture_order)
        for position, (index, factor) in enumerate(fixture_order, 1):
            order = "BA" if (pair + index) % 2 else "AB"
            roles = {"A": 100, "B": factor}
            arms = {}
            for side in order:
                arm = observe(index, pair, side, roles[side], base_steps)
                check_arm(arm, roles[side], base_steps, seen)
                arms[side] = arm
            baseline, candidate = arms["A"], arms["B"]
            observations[factor].append({
                "pair": pair + 1,
                "order": order,
                "fixture_position": position,
                "baseline": baseline,
                "candidate": candidate,
                "ratio": median(candidate["elapsed_ns"]) / median(baseline["elapsed_ns"]),
            })
    fixtures = []
    for factor, raw in observations.items():
        result = assess((pair["ratio"] for pair in raw), len(FACTORS), (pairs,))
        expected = "preserved" if factor < 115 else "regression" if factor > 115 else "inconclusive"
        fixtures.append({
            "factor": factor,
            "injected_work_percent": factor - 100,
            "expected_status": expected,
            "inference": result,
            "pairs": raw,
        })
    return {
        "schema_version": 1,
        "method": "dependent integer steps",
        "provenance": info,
        "calibration": calibration,
        "pair_count": pairs,
        "batches_per_arm": BATCHES,
        "order_seed": ORDER_SEED,
        "matches_expectations": all(row["inference"]["status"] == row["expected_status"]
                                    for row in fixtures),
        "fixtures": fixtures,
    }


def run(binary, pairs, command):
    check_pairs(pairs)
    env = native_environment()
    info = provenance(binary, command)
    calibration = invocation(binary, ("--calibrate",), env)

    def observe(index, pair, side, factor, steps):
        return invocation(binary, (factor, steps), env)

    report = assemble(info, calibration, pairs, observe)
    require(fingerprint(binary) == info["binary_sha256"], "native control binary changed during capture")
    return report


def validate(report, binary, pairs):
    """Rebuild the schedule, ratios, intervals and verdict from the recorded arms."""
    def observe(index, pair, side, factor, steps):
        row = report["fixtures"][index]["pairs"][pair]
        return row["baseline" if side == "A" else "candidate"]

    try:
        info = report["provenance"]
        require(info["binary_sha256"] == fingerprint(binary), "native control binary mismatch")
        expected = assemble(info, report["calibration"], pairs, observe)
        require(digest(report) == digest(expected), "inconsistent native control report")
    except (IndexError, KeyError, TypeError) as error:
        raise ValueError("malformed native control report") from error


def publish_new(path, report):
    """Expose a complete file atomically without replacing any existing path."""
    path.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=path.parent) as folder:
        temporary = Path(folder) / "controls.json"
        temporary.write_text(json.dumps(report, indent=2, allow_nan=False) + "\n", encoding="utf-8")
        os.link(temporary, path)


def main(argv=None):
    args = sys.argv[1:] if argv is None else argv
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", type=Path, required=True)
    parser.add_argument("--json", type=Path, required=True)
    parser.add_argument("--pairs", type=int, default=64)
    options = parser.parse_args(args)
    if options.binary.resolve() == options.json.resolve():
        parser.error("--json must differ from --binary")
    if os.path.lexists(options.json):
        parser.error("--json must name a new file")
    try:
        report = run(options.binary.resolve(), options.pairs, [str(Path(__file__)), *args])
        publish_new(options.json, report)
    except (OSError, ValueError, subprocess.SubprocessError) as error:
        parser.exit(2, f"native controls: {error}\n")
    if not report["matches_expectations"]:
        parser.exit(2, f"native controls missed expectations, see {options.json}\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
