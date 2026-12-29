"""Exercise the bounded registration schedule without running timed workloads."""
from collections import Counter, defaultdict
from pathlib import Path
import sys
import tempfile
import time
from types import SimpleNamespace
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "benchmarks"))
from registrations import qualification as q


def sample(pins, value):
    return {(pin, "source", "shape", method): value
            for pin in pins for method in ("pinned", "reference")}


class Recovery(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.root = Path(directory.name)
        self.pins = tuple(f"S01.pin{i:02d}.v1" for i in range(16))
        self.args = SimpleNamespace(output=self.root, end=time.monotonic() + 60, retries=1,
                                    counts=dict.fromkeys(self.pins, 1), plan="release", family=8211)

    def collect(self, summary, target=4):
        return q.collect(self.args, None, "v1", 0, "standard", target,
                         self.pins, self.args.counts, summary)

    def test_preserves_prefix_and_order_through_two_splits(self):
        orders = defaultdict(list)
        left, right = self.pins[:8], self.pins[8:]
        first, last = right[:4], right[4:]

        def attempt(args, evidence, folder, order, expected, policy, profile, pins, summary):
            pins = tuple(pins)
            orders[pins].append(order)
            index = len(orders[pins])
            if pins == last or (pins in (self.pins, right) and index > 1):
                return None
            return sample(pins, None if pins == self.pins else index)

        summary = {}
        with patch.object(q, "record_pair", side_effect=attempt):
            ratios, accepted = self.collect(summary)
        a, b = q.SIDES, q.SIDES[::-1]
        self.assertEqual(orders, {self.pins: [a, b, b], left: [b, a, b], right: [b, a, a],
                                  first: [a, b], last: [a, a]})
        for pins, wanted in ((left, [None, 1, 2, 3]), (first, [None, 1, 1, 2]), (last, [None, 1])):
            for pin in pins:
                with self.subTest(pin=pin):
                    self.assertEqual(ratios[pin, "source", "shape", "pinned"], wanted)
                    self.assertEqual(ratios[pin, "source", "shape", "reference"], wanted)
        self.assertEqual(accepted, 2)
        root, = summary["recovery"]
        self.assertEqual((root["status"], root["collected"], root["rejected"]), ("split", 1, 2))
        recovered, split = root["subgroups"]
        self.assertEqual((recovered["inherited"], recovered["accepted"]), (1, 4))
        self.assertEqual([row["status"] for row in split["subgroups"]], ["complete", "retries_exhausted"])

    def test_repeated_rejection_is_bounded(self):
        self.pins = tuple(f"S01.pin{i:02d}.v1" for i in range(32))
        self.args.counts = dict.fromkeys(self.pins, 1)
        self.args.retries = 3
        with patch.object(q, "record_pair", return_value=None) as attempt:
            ratios, accepted = self.collect({}, target=48)
        self.assertEqual((ratios, accepted), ({}, 0))
        self.assertEqual(Counter(len(call.args[7]) for call in attempt.call_args_list), {32: 4, 16: 8, 8: 16})

    def test_recovery_retains_reference_grid_when_parent_has_one(self):
        self.pins = self.pins[:7]
        self.args.counts = dict.fromkeys(self.pins, 1)
        summary = {}
        with patch.object(q, "record_pair", return_value=None) as attempt:
            self.collect(summary)
        self.assertEqual(attempt.call_count, 2)
        self.assertEqual(summary["recovery"][0]["status"], "retries_exhausted")

    def test_small_diagnostic_group_recovers_one_pair_per_pin(self):
        self.pins = self.pins[:2]
        self.args.counts = dict.fromkeys(self.pins, 1)
        self.args.plan = "diagnostic"

        def attempt(args, evidence, folder, order, expected, policy, profile, pins, summary):
            self.assertEqual((order, profile), (q.SIDES, "quick"))
            return sample(pins, 1.0) if len(pins) == 1 else None

        summary = {"looks": []}
        with patch.object(q, "record_pair", side_effect=attempt) as record:
            result = q.assess_policy(self.args, "v1", None, summary)
        self.assertEqual(record.call_count, 4)
        self.assertEqual([row["history"][0]["ratios"] for row in result["fixtures"]], [[1.0], [1.0]])
        self.assertEqual(summary["looks"][0]["accepted"], 1)

    def test_slice_expiration_and_zero_retries_do_not_split(self):
        summary = {}
        with patch.object(q, "remaining", side_effect=[True, False]), \
                patch.object(q, "record_pair", return_value=None):
            self.collect(summary)
        self.assertEqual(summary["recovery"][0]["status"], "slice_budget")
        self.assertNotIn("subgroups", summary["recovery"][0])

        self.args.output /= "no-retries"
        self.args.output.mkdir()
        self.args.retries = 0
        summary = {}
        with patch.object(q, "record_pair", return_value=None) as attempt:
            self.collect(summary)
        self.assertEqual(attempt.call_count, 1)
        self.assertEqual(summary["recovery"][0]["status"], "retries_exhausted")

    def test_release_looks_keep_independent_samples_and_family(self):
        self.pins = self.pins[:8]
        left, right = self.pins[:4], self.pins[4:]
        self.args.counts = dict.fromkeys(self.pins, 1)
        attempts = Counter()

        def attempt(args, evidence, folder, order, expected, policy, profile, pins, summary):
            pins = tuple(pins)
            attempts[profile, pins] += 1
            index = attempts[profile, pins]
            if profile == "standard" and (pins == self.pins and index > 1 or pins == right and index > 22):
                return None
            return {key: 1.2 if key[0] in left else value
                    for key, value in sample(pins, 1.0 if profile == "release" else 1.15).items()}

        summary = {"looks": []}
        with patch.object(q, "record_pair", side_effect=attempt), patch.object(q, "decision", wraps=q.decision) as gate:
            result = q.assess_policy(self.args, "v1", None, summary)
        fixtures = {row["pin"]: row for row in result["fixtures"]}
        self.assertEqual(result["counts"], {"preserved": 4, "regression": 4, "inconclusive": 0})
        for pin in self.pins:
            self.assertEqual([len(row["ratios"]) for row in fixtures[pin]["history"]],
                             [24] if pin in left else [23, 32, 48])
        self.assertEqual([call.args[1:] for call in gate.call_args_list],
                         [(8211, 3, 24)] * 8 + [(8211, 3, 32)] * 4 + [(8211, 3, 48)] * 4)
        self.assertEqual(summary["looks"][0]["accepted"], 23)

    def test_checkpoint_replays_interrupted_subgroup_in_schedule_order(self):
        right = self.pins[8:]

        def run(directory, interrupt):
            directory.mkdir()
            self.args.output = directory
            self.args.journal = q.Journal(directory, self.args.counts, False)

            def attempt(args, evidence, folder, order, expected, policy, profile, pins, summary):
                path = folder / "test-receipt.json"
                state = args.attempt_state
                if state == "sealed":
                    receipt = q.read_json(path)
                    self.assertEqual(receipt["order"], list(order))
                    self.assertEqual(receipt["pins"], list(pins))
                else:
                    first_right = tuple(pins) == right and folder.name.endswith("-000")
                    if interrupt and first_right and state == "new":
                        raise KeyboardInterrupt()
                    accepted = tuple(pins) != self.pins and not first_right
                    receipt = dict(directory=folder.name, pins=list(pins), order=list(order), accepted=accepted)
                    q.publish(path, receipt)
                summary["attempts"].append(receipt)
                return sample(pins, 1.0) if receipt["accepted"] else None

            summary = dict(attempts=[])
            with patch.object(q, "record_pair", side_effect=attempt):
                if interrupt:
                    with self.assertRaises(KeyboardInterrupt):
                        self.collect(summary, target=2)
                    self.assertTrue(self.args.journal.state["pending"])
                    self.args.journal = q.Journal(directory, self.args.counts, True)
                    summary = dict(attempts=[])
                result = self.collect(summary, target=2)
            self.assertFalse(self.args.journal.replaying())
            return result, summary

        uninterrupted = run(self.root / "uninterrupted", interrupt=False)
        resumed = run(self.root / "resumed", interrupt=True)
        self.assertEqual(resumed, uninterrupted)


if __name__ == "__main__":
    unittest.main()
