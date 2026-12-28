"""Check the exact bounds and synthetic controls used by paired comparisons."""

from copy import deepcopy
import json
import math
from pathlib import Path
import sys
import unittest

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "benchmarks"))
from registrations.compare_pins import TRACKED_FIELDS, resource_changes
from registrations.decisions import accounting_gaps, accounting_review
from registrations.inference import assess, controls


class ArchivedReviewTest(unittest.TestCase):
    def setUp(self):
        pin = "B02.legacy.control.v1"
        keys = [(pin, "grid", scale) for scale in ("small", "medium", "large")]
        self.key = (pin, "oracle", "shape")
        keys.append(self.key)
        capture = dict(compare_widths=False, report=dict(registrations={pin: {}}),
                       fixtures={key: dict(payload=dict(result="0" * 16, inputs=[])) for key in keys},
                       resources={key: dict(capacity_witness=dict(gate_count=1), mesh_deadline_fit=True)
                                  for key in keys})
        self.old, self.new = ([deepcopy(capture) for _ in range(10)] for _ in range(2))

    def review(self, reviews=None):
        pairs = list(zip(self.old, self.new))
        measurements = [dict(ratio=1.0, conservative_ratio=0.99) for _ in pairs]
        report = dict(metrics=[dict(reference=False, ratios=measurements) for _ in self.old[0]["fixtures"]],
                      pairs=pairs, resource_changes=resource_changes(pairs),
                      accounting_gaps=accounting_gaps(self.old, self.new))
        accounting_review(report, reviews or {})
        return report

    def test_incomplete_archive_only_gives_diagnostics(self):
        self.assertEqual(self.review()["status"], "passed")
        for capture in self.old + self.new:
            del capture["fixtures"][self.key]["payload"]
        report = self.review()
        self.assertEqual(report["status"], "inconclusive")
        self.assertEqual(report["accounting_gaps"], ["missing_payload"])
        self.assertEqual(report["inference_counts"], {"preserved": 4})
        for capture in self.old + self.new:
            del capture["fixtures"][self.key]
            del capture["resources"][self.key]
        self.assertEqual(self.review()["accounting_gaps"], ["incomplete_inventory"])

    def test_width_matching_is_diagnostic(self):
        for capture in self.old + self.new:
            capture["compare_widths"] = True
        report = self.review()
        self.assertEqual(report["accounting_gaps"], ["width_comparison"])
        self.assertEqual(report["status"], "inconclusive")

    def test_witness_requires_review_and_must_be_stable(self):
        self.assertIn("capacity_witness", TRACKED_FIELDS)
        self.new[0]["resources"][self.key]["mesh_deadline_fit"] = False
        self.assertEqual(self.review()["status"], "passed")
        for capture in self.new:
            capture["resources"][self.key]["capacity_witness"]["gate_count"] = 2
        report = self.review()
        self.assertEqual(report["status"], "review_required")
        approvals = {key: "reviewed gate count" for key in report["deterministic_changes"]}
        self.assertEqual(self.review(approvals)["status"], "passed")
        for capture in self.old[0], self.new[0]:
            capture["resources"][self.key]["capacity_witness"]["gate_count"] = 3
        report = self.review(approvals)
        self.assertEqual(report["accounting_gaps"], ["unstable_baseline_resources", "unstable_candidate_resources"])
        self.assertEqual(report["status"], "inconclusive")


class BenchmarkInferenceTest(unittest.TestCase):
    def test_exact_rank_and_family_correction(self):
        n = 64
        family_size = 256
        looks = (32, n)
        ratios = list(range(1, n + 1))
        result = assess(reversed(ratios), family_size, looks)
        rank = result["order_statistic"]
        tail = sum(math.comb(n, k) for k in range(rank))
        budget_denominator = 40 * family_size * len(looks)
        self.assertLessEqual(tail * budget_denominator, 2**n)
        self.assertGreater((tail + math.comb(n, rank)) * budget_denominator, 2**n)
        self.assertEqual(result["lower"], ratios[rank - 1])
        self.assertEqual(result["upper"], ratios[-rank])
        self.assertAlmostEqual(result["median_ratio"], math.sqrt(32 * 33))
        self.assertGreater(assess(ratios, 1, 1)["order_statistic"], rank)

    def test_decisions_require_bounds_on_the_correct_side(self):
        for ratio, expected in ((0.9, "improved"), (1.0, "preserved"),
                                (1.14, "preserved"), (1.15, "inconclusive"),
                                (1.16, "regression")):
            with self.subTest(ratio=ratio):
                result = assess([ratio] * 64, 64, 3)
                self.assertEqual(result["status"], expected)
                self.assertEqual(result["median_ratio"], ratio)
                self.assertEqual((result["lower"], result["upper"]), (ratio, ratio))
        self.assertEqual(assess([1.0] * 30 + [1.3] * 34, 64, 3)["status"], "inconclusive")

    def test_small_samples_have_unbounded_intervals(self):
        result = assess([1.5] * 4, 1, 1)
        self.assertEqual(result["status"], "inconclusive")
        self.assertEqual(result["median_ratio"], 1.5)
        self.assertIsNone(result["lower"])
        self.assertIsNone(result["upper"])
        self.assertIsNone(assess([], 1, 1)["median_ratio"])
        self.assertEqual(assess([1.5] * 6, 1, 1)["order_statistic"], 1)

    def test_invalid_observations_and_look_schedule(self):
        for ratios, family_size, looks in (([math.nan], 1, 1), ([math.inf], 1, 1),
                                          ([0], 1, 1), ([-1], 1, 1), ([True], 1, 1),
                                          ([1], 0, 1), ([1], 1, 0), ([1], 1, (32, 64)),
                                          ([1], 1, (1, 1)), ([1], 1, ())):
            with self.subTest(ratios=ratios, family_size=family_size, looks=looks):
                with self.assertRaises(ValueError):
                    assess(ratios, family_size, looks)

    def test_noisy_controls(self):
        result = controls()
        json.dumps(result, allow_nan=False)
        self.assertTrue(result["passed"])
        self.assertLessEqual(result["family_noncoverage_rate"], 0.05)
        self.assertLessEqual(result["aa"]["false_improvement_rate"], 0.05)
        self.assertLessEqual(result["boundary_false_decision_rate"], 0.05)
        effects = {effect["slowdown_percent"]: effect["looks"][-1]["rates"]
                   for effect in result["effects"]}
        self.assertEqual(set(effects), {0, 5, 10, 15, 20, 30, 50})
        for percent, expected in ((0, "preserved"), (5, "preserved"), (10, "preserved"),
                                  (15, "inconclusive"), (20, "regression"),
                                  (30, "regression"), (50, "regression")):
            with self.subTest(percent=percent):
                self.assertGreater(effects[percent][expected], 0.9)


if __name__ == "__main__":
    unittest.main()
