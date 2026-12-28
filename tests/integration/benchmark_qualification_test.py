"""Integration checks for the registration campaign and its native controls."""
from contextlib import redirect_stdout
from io import StringIO
from pathlib import Path
import sys
import tempfile
import time
from types import SimpleNamespace
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "benchmarks"))
from registrations import controls, qualification as q
from registrations.decisions import decision, overall, transitions

PIN = "S08.compare.left.v1"
KEY = (PIN, "source", "shape", "pinned")


class Campaign(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.args = SimpleNamespace(output=Path(directory.name), end=time.monotonic() + 60,
                                    retries=1, counts={PIN: 1}, operation=PIN,
                                    plan="release", family=8211)

    def test_inventory(self):
        inventory = q.fixture_counts(q.select())
        self.assertEqual((len(inventory), sum(inventory.values())), (394, 2737))
        rows = {(PIN, "source", i): {"payload": {}} for i in range(3)}
        data = dict(fixtures=rows, samples={(*key, "reference"): {} for key in rows})
        q.check_inventory(data, {PIN: 3})
        data["samples"].popitem()
        with self.assertRaisesRegex(ValueError, "reference"):
            q.check_inventory(data, {PIN: 3})
        rows.popitem()
        with self.assertRaisesRegex(ValueError, "observations"):
            q.check_inventory(data, {PIN: 3})

    def test_full_family(self):
        for ratio, expected in [(1, "preserved"), (1.15, "inconclusive"), (1.2, "regression")]:
            self.assertEqual(decision([ratio] * 24, 8211, 3, 24)["status"], expected)
        self.assertEqual(decision([1.] * 31 + [2.], 8211, 3, 32)["status"], "preserved")
        self.assertEqual(decision([1.] * 31 + [None], 8211, 3, 32)["reason"], "clock_floor")
        self.assertEqual(decision([1.] * 31, 8211, 3, 32)["reason"], "incomplete_pairs")

    def test_rejected_order_repeats(self):
        with patch.object(q, "record_pair", side_effect=[None, {KEY: 1}, {KEY: 2}]) as record:
            ratios, n = q.collect(self.args, None, "v1", 0, "quick", 2, PIN, {PIN: 1}, {})
        self.assertEqual([call.args[3] for call in record.call_args_list], [q.SIDES, q.SIDES, q.SIDES[::-1]])
        self.assertEqual((ratios[KEY], n), ([1, 2], 2))

    def test_fresh_look_and_stopping(self):
        other = (PIN, "source", "other", "pinned")
        self.args.counts[PIN] = 2
        with patch.object(q, "collect", side_effect=[
                ({KEY: [1.15] * 24, other: [1.] * 24}, 24),
                ({KEY: [1.2] * 32, other: [2.] * 32}, 32)]) as collect:
            result = q.assess_policy(self.args, "v1", None, {"looks": []})
        self.assertEqual(collect.call_count, 2)
        self.assertEqual(result["counts"], {"preserved": 1, "regression": 1, "inconclusive": 0})
        self.assertEqual([len(row["history"]) for row in result["fixtures"]], [2, 1])

    def test_expiry_and_failure(self):
        self.args.end = 0
        result = q.assess_policy(self.args, "v1", None, {"looks": []})
        self.assertEqual(result["missing"], 1)
        self.assertEqual(overall(result["counts"], {}), "inconclusive")
        summary = {"attempts": []}
        with patch.object(q, "capture", return_value=dict(reasons=["capture_exit"], log="test")):
            with self.assertRaisesRegex(ValueError, "benchmark failed"):
                q.record_pair(self.args, None, self.args.output, q.SIDES, {}, "v1", "quick", PIN, summary)
        self.assertEqual(q.read_json(self.args.output / "report.json")["status"], "invalid_evidence")
        self.assertFalse(q.read_json(self.args.output / "pair.json")["accepted"])

    def test_exact_review(self):
        change = dict(pin=PIN, source="source", shape="shape", pair="a",
                      fields={"mesh_deadline_fit": {"baseline": True, "candidate": False},
                              "work": {"baseline": 1, "candidate": 2}})
        events, deadlines = transitions("v1", [change], {})
        self.assertEqual((len(events), len(deadlines)), (1, 1))
        approval = {next(iter(events)): "reviewed"}
        self.assertEqual(overall({"preserved": 1}, events), "review_required")
        for model, expected in [("v1", "passed"), ("incremental", "review_required")]:
            approved, _ = transitions(model, [change], approval)
            self.assertEqual(overall({"preserved": 1}, approved), expected)

    def test_controls_only_retry_interruption(self):
        self.args.retries = 3
        with patch.object(q, "native_attempt", side_effect=[
                dict(passed=False, retryable=True), dict(passed=False)]) as attempt:
            result = q.native_check(self.args)
        self.assertFalse(result["passed"])
        self.assertEqual(attempt.call_count, 2)

    def test_interrupted_partner(self):
        evidence = q.Evidence()
        self.args.cpu = 1
        with patch.object(q, "capture", side_effect=[
                dict(reasons=[], log="test", returncode=0, sha256="one"),
                dict(reasons=["capture_timeout"], log="test", returncode=-9)]), \
                patch.object(q, "fingerprint", return_value="one"), \
                patch.object(q, "read_report", return_value=dict(fixtures={})):
            with self.assertRaisesRegex(ValueError, "missing or extra"):
                q.record_pair(self.args, evidence, self.args.output, q.SIDES, {PIN: 1},
                              "v1", "quick", PIN, {"attempts": []})

    def test_reference_symmetry(self):
        ratios = [0.5, 1.5] * 6
        self.assertAlmostEqual(q.reference_center(ratios) *
                               q.reference_center([1 / r for r in ratios]), 1.)

    def test_invalid_native_receipt(self):
        self.args.candidate = binary
        self.args.cpu = 0
        self.args.build = "cc"
        self.args.timeout = 2
        self.args.cpu_ceiling = 70
        q.publish(self.args.output / "native.json", {})
        with patch.object(q, "run_guarded", return_value=dict(valid=True, reasons=[])):
            result = q.native_attempt(self.args, self.args.output)
        self.assertFalse(result["passed"])
        self.assertIn("invalid_evidence", result["reasons"])
        self.assertIn("sha256", result)

    def test_complete_campaign_scope(self):
        root = self.args.output
        for side in q.SIDES:
            directory = root / side
            directory.mkdir()
            path = directory / "mesh_benchmark"
            path.touch()
            setattr(self.args, side, path)
            setattr(self.args, side + "_revision", None)
        (root / "candidate" / "mesh_benchmark_controls").touch()
        self.args.__dict__.update(cpu=0, models=q.MODELS, cpu_ceiling=70, timeout=10,
                                  seconds=120, build="cc", reviews=None, operation=None)

        def sample(args, policy, evidence, summary):
            self.assertEqual(args.family, 8211)
            return dict(counts={"preserved": sum(args.counts.values())}, missing=0)

        with patch.object(q, "select_cpu", return_value=0), \
                patch.object(q, "native_check", side_effect=[{"passed": False}, {"passed": True}]), \
                patch.object(q, "controls", return_value={"passed": True}), \
                patch.object(q, "assess_policy", side_effect=sample) as assess, redirect_stdout(StringIO()):
            self.args.output = root / "blocked"
            self.assertEqual(q.qualify(self.args), 2)
            self.assertEqual(q.read_json(self.args.output / "report.json")["status"], "invalid_controls")
            assess.assert_not_called()
            self.args.output = root / "complete"
            self.assertEqual(q.qualify(self.args), 0)
            report = q.read_json(self.args.output / "report.json")
            self.assertEqual(set(report["policies"]), set(q.MODELS))
            self.assertEqual(report["status"], "passed")
            with self.assertRaises(FileExistsError):
                q.qualify(self.args)

    def test_native_replay(self):
        report = controls.run(binary, 2, ["smoke"])
        controls.validate(report, binary, 2)
        report["fixtures"][0]["pairs"][0]["ratio"] += 1
        with self.assertRaises(ValueError):
            controls.validate(report, binary, 2)


if __name__ == "__main__":
    binary = Path(sys.argv.pop(1)).resolve()
    unittest.main()
