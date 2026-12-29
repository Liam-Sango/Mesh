"""Check the physical control evidence contract, decisions and exact power."""

from copy import deepcopy
import json
from math import comb
from pathlib import Path
import sys
import unittest

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "benchmarks"))
from registrations import physical
from registrations.inference import assess


def observation(workload="arithmetic", factor=115, look="diagnostic", candidate_percent=None):
    """Create a capture with the native AB/BA schedule and known window lengths."""
    pair_count, target = physical.LOOKS[look]
    candidate = factor if candidate_percent is None else candidate_percent
    base_units = 2000
    witness = {str(value): f"{value:016x}" for value in {100, factor}}
    clock = 15_000_000

    def batch(effect, units):
        nonlocal clock
        start = clock + 71
        clock = start + target * effect // 100
        return dict(start_ns=start, end_ns=clock, units=base_units * units // 100,
                    checksum=witness[str(units)])

    calibration = [batch(100, 100) for _ in range(3)]
    rows = []
    for index in range(1, pair_count + 1):
        order, sequence = ("AB", "ABBAAB") if index % 2 else ("BA", "BAABBA")
        arms = {"A": [], "B": []}
        for arm in sequence:
            arms[arm].append(batch(100, 100) if arm == "A" else batch(candidate, factor))
        rows.append(dict(pair=index, factor=factor, fixture_position=1, order=order,
                         baseline=arms["A"], candidate=arms["B"]))
    return dict(workload=workload, target_batch_ns=target, base_units=base_units,
                calibrated_batch_ns=target, warmup_batches=3, batches_per_arm=3,
                pair_count=pair_count, pairs=rows, calibration_batches=calibration,
                reference_checksums=witness)


class PhysicalCaptureTest(unittest.TestCase):
    def test_prespecified_family(self):
        self.assertEqual(physical.WORKLOADS, ("arithmetic", "memory", "allocation", "symbolic", "numerical"))
        self.assertEqual(physical.FACTORS, (100, 105, 110, 115, 120, 130, 150))
        self.assertEqual(physical.FAMILY_SIZE, 35)
        self.assertEqual(list(physical.LOOKS.items()), [
            ("diagnostic", (32, 1_000_000)), ("standard", (64, 5_000_000)),
            ("precise", (128, 10_000_000)), ("extended", (256, 20_000_000)),
        ])
        self.assertEqual(physical.PROFILES, dict(diagnostic="diagnostic", standard="standard", release="standard"))
        self.assertEqual([physical.next_look(look) for look in physical.LOOKS],
                         ["standard", "precise", "extended", None])

    def test_all_cells_have_exact_units_and_expected_inference(self):
        for workload in physical.WORKLOADS:
            for factor in physical.FACTORS:
                for look, (count, target) in physical.LOOKS.items():
                    with self.subTest(workload=workload, factor=factor, look=look):
                        raw = observation(workload, factor, look)
                        physical.validate_capture(raw, workload, factor, look)
                        args = physical.command(Path("/native/control"), workload, factor, look)
                        self.assertEqual(args, ["/native/control", "--series", workload, str(target),
                                                str(count), str(factor)])
                        inferred = physical.assess_capture(raw)
                        self.assertEqual(inferred, assess([factor / 100] * count, 35, (32, 64, 128, 256)))
                        self.assertEqual(physical.verdict(factor, inferred, look), "passed")

    def test_sidecar_order_includes_only_measured_windows(self):
        raw = observation()
        for pair in raw["pairs"]:
            self.assertEqual(len(pair["baseline"]), len(pair["candidate"]))
        expected = sorted([batch["start_ns"], batch["end_ns"]]
                          for pair in raw["pairs"] for arm in ("baseline", "candidate")
                          for batch in pair[arm])
        self.assertEqual(len(expected), 32 * 3 * 2)
        self.assertEqual(physical.timed_windows(raw), expected)
        self.assertGreater(expected[0][0], raw["calibration_batches"][-1]["end_ns"])

    def test_refuses_mismatched_metadata_and_batch_evidence(self):
        raw = observation()
        modifications = (
            ("workload", "memory"),
            ("target_batch_ns", 5_000_000),
            ("pair_count", 31),
            ("warmup_batches", 0),
            ("base_units", 2001),
            ("base_units", 1_000_020),
            ("calibrated_batch_ns", 999_999),
            (("calibration_batches", 1, "start_ns"), 1),
            (("reference_checksums", "115"), raw["reference_checksums"]["100"]),
            (("reference_checksums", "115"), "F" * 16),
            (("pairs", 0, "factor"), 100),
            (("pairs", 0, "fixture_position"), True),
            (("pairs", 0, "order"), "BA"),
            (("pairs", 0, "baseline", 0, "checksum"), "0" * 16),
            (("pairs", 0, "candidate", 0, "units"), raw["base_units"]),
            (("pairs", 0, "candidate", 0, "end_ns"), 2**64),
            (("pairs", 0, "candidate", 0, "start_ns"), raw["pairs"][0]["baseline"][0]["start_ns"]),
            (("pairs", 1), raw["pairs"][0]),
        )
        for path, replacement in modifications:
            with self.subTest(path=path, replacement=replacement):
                corrupted = deepcopy(raw)
                path = path if isinstance(path, tuple) else (path,)
                current = corrupted
                for key in path[:-1]:
                    current = current[key]
                current[path[-1]] = replacement
                with self.assertRaises(ValueError):
                    physical.validate_capture(corrupted, "arithmetic", 115, "diagnostic")

    def test_refuses_contiguous_arms_and_incomplete_look(self):
        contiguous = observation()
        first = contiguous["pairs"][0]
        # Keep each arm in timestamp order, but group the three A windows
        # before the three B windows. Sorting the windows would miss this.
        windows = physical.timed_windows(contiguous)[:6]
        for batch, (start, end) in zip(first["baseline"] + first["candidate"], windows):
            batch.update(start_ns=start, end_ns=end)
        with self.assertRaisesRegex(ValueError, "out-of-order"):
            physical.validate_capture(contiguous, "arithmetic", 115, "diagnostic")
        incomplete = observation()
        incomplete["pairs"].pop()
        with self.assertRaisesRegex(ValueError, "incomplete"):
            physical.validate_capture(incomplete, "arithmetic", 115, "diagnostic")


class PhysicalInferenceTest(unittest.TestCase):
    def test_inconclusive_can_advance_without_pooling(self):
        for look, (pairs, _) in physical.LOOKS.items():
            with self.subTest(look=look):
                result = assess([1.10] * (pairs // 2) + [1.20] * (pairs // 2), 35, physical.LOOK_SIZES)
                self.assertEqual(result["n"], pairs)
                self.assertEqual(result["status"], "inconclusive")
                expected = "inconclusive" if look == "extended" else "escalate"
                for factor in (110, 115, 120):
                    self.assertEqual(physical.verdict(factor, result, look), expected)
                self.assertEqual(physical.verdict(100, result, look), "failed")

    def test_aa_requires_unity_and_a_strictly_preserved_upper_endpoint(self):
        for lower, upper, expected in ((0.99, 1.01, "passed"), (1, 1.14, "passed"),
                                       (1, 1.15, "escalate"), (1.01, 1.14, "failed"),
                                       (1.01, 1.16, "failed"), (0.95, 0.99, "failed")):
            with self.subTest(lower=lower, upper=upper):
                result = assess([lower] * 32 + [upper] * 32, 35, physical.LOOK_SIZES)
                self.assertEqual(physical.verdict(100, result, "standard"), expected)

    def test_boundary_requires_finite_interval_around_threshold(self):
        for lower, upper in ((1.149, 1.159), (1.15, 1.15), (1.149, 1.15), (1.15, 1.151)):
            result = dict(status="inconclusive", lower=lower, upper=upper)
            self.assertEqual(physical.verdict(115, result, "standard"), "passed")
        for lower, upper in ((None, None), (1.05, 1.19), (1.14, 1.21), (1.16, 1.17), (1.13, float("inf"))):
            result = dict(status="inconclusive", lower=lower, upper=upper)
            self.assertEqual(physical.verdict(115, result, "standard"), "escalate")
            self.assertEqual(physical.verdict(115, result, "extended"), "inconclusive")

    def test_decisive_incorrect_outcomes_are_terminal(self):
        for factor, ratio in ((100, 0.99), (100, 1.25), (110, 1.17), (115, 1.14),
                              (115, 1.16), (120, 1.14), (150, 0.98)):
            for look, (pairs, _) in physical.LOOKS.items():
                with self.subTest(factor=factor, ratio=ratio, look=look):
                    result = assess([ratio] * pairs, 35, physical.LOOK_SIZES)
                    self.assertEqual(physical.verdict(factor, result, look), "failed")

    def test_fixed_look_power_and_exact_family_budget(self):
        power = physical.power_table()
        self.assertEqual(power, physical.power_table())
        json.dumps(power, allow_nan=False)
        self.assertEqual(power["confidence"], 0.95)
        self.assertEqual(power["tail_alpha"], 0.05 / (2 * 35 * 4))
        self.assertEqual([row["order_statistic"] for row in power["looks"]], [6, 18, 44, 100])
        self.assertEqual([row["supporting_pairs"] for row in power["looks"]], [27, 47, 85, 157])
        index = power["probabilities"].index(0.65)
        for row in power["looks"]:
            n, required = row["pairs"], row["supporting_pairs"]
            numerator = sum(comb(n, k) * 13**k * 7**(n - k) for k in range(required, n + 1))
            self.assertAlmostEqual(row["power"][index], numerator / 20**n)
            self.assertLessEqual(row["power"][0], power["tail_alpha"])
        self.assertLess(power["looks"][-2]["power"][index], 0.9)
        self.assertGreaterEqual(power["looks"][-1]["power"][index], 0.9)
        self.assertTrue(power["target_met"])


if __name__ == "__main__":
    unittest.main()
