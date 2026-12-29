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
from registrations import controls, control_campaign as cc, qualification as q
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

    def test_rejected_group_remains_pending_after_resume(self):
        args = self.args
        args.cpu, args.retries = 0, 0
        args.group_size = 1
        second = "S09.other.v1"
        args.counts[second] = 1
        args.journal = q.Journal(args.output, args.counts, False)
        plan = (("quick", 1), ("precise", 32))
        # Interrupt the only attempt in the first group before an arm completes.
        with patch.dict(q.PLANS, release=plan), patch.object(q, "capture", side_effect=KeyboardInterrupt), \
                self.assertRaises(KeyboardInterrupt):
            q.assess_policy(args, "v1", None, dict(looks=[], attempts=[]))
        self.assertFalse(list(args.output.glob("*/pair.json")))
        args.journal = q.Journal(args.output, args.counts, True)
        summary = dict(looks=[], attempts=[])
        original = q.record_pair

        def sample(args, evidence, folder, order, expected, policy, profile, pins, summary):
            if args.attempt_state == "interrupted":
                return original(args, evidence, folder, order, expected, policy, profile, pins, summary)
            return {(pins[0], *KEY[1:]): 1.}

        with patch.dict(q.PLANS, release=plan), \
                patch.object(q, "record_pair", side_effect=sample), patch.object(q, "capture") as capture:
            result = q.assess_policy(args, "v1", None, summary)
            capture.assert_not_called()
        self.assertIn("interrupted", summary["attempts"][0]["reasons"])
        self.assertEqual([(row["pins"], row["accepted"]) for row in summary["looks"]],
                         [([PIN], 0), ([second], 1), ([PIN], 32), ([second], 32)])
        self.assertEqual(result["counts"]["preserved"], 2)
        self.assertEqual(result["missing"], 0)

    def test_windows_match_record_and_samples(self):
        path = self.args.output / "arm.windows"
        path.write_bytes(b"10 15\n20 27\n")
        record = {}
        q.read_timed_windows(path, record)
        capture = dict(samples={KEY: dict(elapsed_ns=[5, 7])})
        q.check_windows(record, capture, path)
        record["timed_windows"][0] = [11, 16]
        with self.assertRaisesRegex(ValueError, "changed after capture"):
            q.check_windows(record, capture, path)
        q.read_timed_windows(path, record)
        capture["samples"][KEY]["elapsed_ns"] = [5, 6]
        with self.assertRaisesRegex(ValueError, "measured batches"):
            q.check_windows(record, capture, path)

    def test_first_observation_must_match_planned_build(self):
        directory = self.args.output
        plan = dict(baseline=str(directory / "mesh_benchmark"), baseline_revision="r1", build="cc",
                    identity=dict(builds={"baseline": {str(directory / "mesh_pin_source"): "original"}},
                                  libraries={"baseline": "static"}, runner_sha256="runner"))
        report = dict(provenance=dict(build="cc", revision="r1", library="static", runner_sha256="runner"),
                      binaries={"source": {"sha256": "original"}})
        evidence = q.Evidence(plan)
        evidence.check_build("baseline", report)
        report["binaries"]["source"]["sha256"] = "replaced"
        with self.assertRaisesRegex(ValueError, "binary differs"):
            evidence.check_build("baseline", report)
        report["provenance"]["library"] = "replaced"
        with self.assertRaisesRegex(ValueError, "provenance differs"):
            evidence.check_build("baseline", report)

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
        self.args.journal = q.Journal(self.args.output, {}, False)
        with patch.object(cc, "attempt", side_effect=[
                dict(status="rejected"), dict(status="failed")]) as attempt:
            result = cc.measure(self.args, "arithmetic", 120)
        self.assertEqual(result["status"], "failed")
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
        self.args.control_sha256 = "known"
        q.publish(self.args.output / "native.json", {})
        host = dict(valid=True, reasons=[], returncode=0, cpu=0)
        with patch.object(cc, "run_guarded", return_value=host) as guard, \
                patch.object(cc, "fingerprint", return_value="known"), patch.object(cc, "check_host"), \
                self.assertRaisesRegex(ValueError, "physical control capture"):
            cc.attempt(self.args, self.args.output, "new", "arithmetic", 120, "standard")
        self.assertIn("MESH_BENCH_WINDOWS", guard.call_args.args[1])

    def test_linux_required_before_directory_creation(self):
        self.args.output /= "evidence"
        with patch.object(sys, "platform", "win32"), self.assertRaisesRegex(ValueError, "requires Linux"):
            q.qualify(self.args)
        self.assertFalse(self.args.output.exists())

    @unittest.skipUnless(sys.platform == "linux", "campaign lock and boot identity require Linux")
    def test_complete_campaign_scope(self):
        root = self.args.output
        for side in q.SIDES:
            directory = root / side
            directory.mkdir()
            path = directory / "mesh_benchmark"
            path.touch()
            setattr(self.args, side, path)
            setattr(self.args, side + "_revision", None)
        (root / "candidate" / q.BINARY).touch()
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

    def test_partition_all_policies(self):
        inventory = q.fixture_counts(q.select())
        for size in (1, 17, 32, 64, 394):
            groups = list(q.groups(set(inventory), size))
            self.assertEqual([pin for group in groups for pin in group], sorted(inventory))
            self.assertLessEqual(max(map(len, groups)), size)
            self.assertLessEqual(max(map(len, groups)) - min(map(len, groups)), 1)
        self.args.counts = inventory
        self.args.group_size = 32
        self.args.plan = "diagnostic"
        self.args.operation = None

        def capture(args, evidence, policy, stage, profile, target, pins, expected, summary):
            self.assertEqual(set(expected), set(pins))
            return {(name, "grid", i, "pinned"): [1.] for name in pins
                    for i in range(expected[name])}, 1

        with patch.object(q, "collect", side_effect=capture) as collect:
            for model in q.MODELS:
                summary = {"looks": []}
                result = q.assess_policy(self.args, model, None, summary)
                self.assertEqual(result["counts"], {"inconclusive": 2737})
                self.assertEqual(result["missing"], 0)
                self.assertEqual(len(summary["looks"]), 13)
        self.assertEqual(collect.call_count, 39)

    def test_journal_integrity_and_order(self):
        root = self.args.output
        first, second = root / "first", root / "second"
        journal = q.Journal(root, {"family": 8211}, False)
        self.assertEqual(journal.begin(first), "new")
        (first / "arm").write_text("evidence")
        journal.finish(first)
        journal.begin(second)
        with self.assertRaisesRegex(ValueError, "campaign changed"):
            q.Journal(root, {"family": 1}, True)
        resumed = q.Journal(root, {"family": 8211}, True)
        with self.assertRaisesRegex(ValueError, "out-of-order"):
            resumed.begin(second)
        self.assertEqual(resumed.begin(first), "sealed")
        resumed.finish(first)
        self.assertEqual(resumed.begin(second), "interrupted")
        resumed.finish(second)
        self.assertFalse(resumed.replaying())
        (first / "arm").write_text("replacement")
        with self.assertRaisesRegex(ValueError, "changed"):
            q.Journal(root, {"family": 8211}, True).begin(first)
        resumed.fail()
        with self.assertRaisesRegex(ValueError, "invalid evidence"):
            q.Journal(root, {"family": 8211}, True)

    def test_replay_does_not_resample_rejected_pair(self):
        args = self.args
        args.cpu = 1
        args.retries = 0
        args.journal = q.Journal(args.output, {}, False)
        summary = dict(attempts=[])
        def reject(args, folder, side, *rest):
            host = dict(valid=False, reasons=["prelaunch_load"], returncode=None, log="none")
            q.publish(folder / (side + "-host.json"), host)
            return host
        with patch.object(q, "capture", side_effect=reject) as capture:
            q.collect(args, None, "v1", 0, "quick", 1, [PIN], {PIN: 1}, summary)
            self.assertEqual(capture.call_count, 2)
        args.journal = q.Journal(args.output, {}, True)
        args.end = 0
        replay = dict(attempts=[])
        with patch.object(q, "capture") as capture:
            q.collect(args, None, "v1", 0, "quick", 1, [PIN], {PIN: 1}, replay)
            capture.assert_not_called()
        self.assertEqual(replay, summary)
        self.assertFalse(args.journal.replaying())

    @unittest.skipUnless(sys.platform == "linux", "campaign lock and boot identity require Linux")
    def test_resume_accepts_identical_builds_only(self):
        args = self.args
        root = args.output
        for side in q.SIDES:
            path = root / side / "mesh_benchmark"
            path.parent.mkdir()
            path.touch()
            setattr(args, side, path)
            setattr(args, side + "_revision", None)
        (root / "candidate" / q.BINARY).touch()
        args.__dict__.update(cpu=0, models=["v1"], cpu_ceiling=70, timeout=10, operation=None,
                             seconds=10, build="cc", reviews=None, output=root / "evidence")
        with patch.object(q, "select_cpu", return_value=0), patch.object(q, "execute", return_value=2):
            q.qualify(args)
            args.resume = True
            args.seconds = 100
            q.qualify(args)
            args.group_size = 16
            with self.assertRaisesRegex(ValueError, "original plan"):
                q.qualify(args)
            args.group_size = 32
            args.baseline.write_text("changed")
            with self.assertRaisesRegex(ValueError, "original plan"):
                q.qualify(args)

    def test_native_replay(self):
        report = controls.run(binary, 2, ["smoke"])
        controls.validate(report, binary, 2)
        report["fixtures"][0]["pairs"][0]["ratio"] += 1
        with self.assertRaises(ValueError):
            controls.validate(report, binary, 2)


if __name__ == "__main__":
    binary = Path(sys.argv.pop(1)).resolve()
    unittest.main()
