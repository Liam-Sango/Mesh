"""Guarded control scheduling, independent evidence and replay checks."""
from pathlib import Path
import sys
import tempfile
import time
from types import SimpleNamespace
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "benchmarks"))
from benchmark_physical_test import observation
from registrations import control_campaign as cc
from registrations.checkpoint import Journal


class PhysicalCampaign(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        root = Path(temp.name)
        self.args = SimpleNamespace(output=root, journal=Journal(root, {}, False), plan="standard",
                                    end=time.monotonic() + 60, retries=1)

    def test_matrix(self):
        with patch.object(cc, "attempt", return_value=dict(status="passed")) as sample:
            result = cc.native_check(self.args)
        self.assertTrue(result["passed"])
        self.assertEqual(result["counts"], {"passed": 35})
        self.assertEqual({call.args[-1] for call in sample.call_args_list}, {"standard"})
        self.assertEqual({(row["workload"], row["factor"]) for row in result["cells"]},
                         {(w, f) for w in cc.physical.WORKLOADS for f in cc.physical.FACTORS})

    def test_retry_and_fresh_look(self):
        def run(*args):
            return dict(status=next(statuses))
        statuses = iter(["rejected", "escalate", "escalate", "inconclusive"])
        with patch.object(cc, "attempt", side_effect=run) as sample:
            result = cc.measure(self.args, "memory", 120)
        self.assertEqual(["standard", "standard", "precise", "extended"],
                         [call.args[-1] for call in sample.call_args_list])
        self.assertEqual(result["status"], "inconclusive")

    def test_failed_look_is_final(self):
        with patch.object(cc, "attempt", return_value=dict(status="failed")) as sample:
            result = cc.measure(self.args, "numerical", 115)
        self.assertEqual(result["status"], "failed")
        self.assertEqual(sample.call_count, 1)

    def test_exhaustion_cannot_escalate(self):
        with patch.object(cc, "attempt", return_value=dict(status="rejected")) as sample:
            result = cc.measure(self.args, "allocation", 120)
        self.assertEqual(result["status"], "rejected")
        self.assertEqual(sample.call_count, 2)

    def test_interrupted_look_resumes_without_replacing_measurements(self):
        def expire(*args):
            self.args.end = 0
            return dict(status="escalate")

        with patch.object(cc, "attempt", side_effect=expire):
            result = cc.measure(self.args, "memory", 120)
        self.assertEqual(result["status"], "pending")
        self.args.journal = Journal(self.args.output, {}, True)
        self.args.end = time.monotonic() + 60
        with patch.object(cc, "attempt", side_effect=[dict(status="escalate"), dict(status="passed")]) as sample:
            result = cc.measure(self.args, "memory", 120)
        self.assertEqual(result["status"], "passed")
        self.assertEqual([(call.args[2], call.args[-1]) for call in sample.call_args_list],
                         [("sealed", "standard"), ("new", "precise")])

    def test_replayed_verdict_is_binding(self):
        with patch.object(cc, "attempt", return_value=dict(status="failed")):
            cc.measure(self.args, "memory", 120)
        self.args.journal = Journal(self.args.output, {}, True)
        with patch.object(cc, "attempt", return_value=dict(status="passed")), self.assertRaises(ValueError):
            cc.measure(self.args, "memory", 120)

    def test_environment_keeps_frequency_context(self):
        row = cc.environment(dict(cpu=2, telemetry=[
            dict(frequency_khz=100, timed_overlap_ns=0),
            dict(frequency_khz=500, timed_overlap_ns=1),
            dict(frequency_khz=600, timed_overlap_ns=1)]))
        self.assertEqual(row["frequency_khz"], [500, 550, 600])
        self.assertEqual(row["frequency_readings"], 2)


class GuardEvidence(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        root = Path(temp.name)
        binary = root / cc.BINARY
        binary.write_bytes(b"control")
        self.args = SimpleNamespace(output=root, journal=Journal(root, {}, False), plan="diagnostic",
                                    candidate=root / "mesh_benchmark", control_sha256=cc.fingerprint(binary),
                                    end=time.monotonic() + 60, retries=1, cpu=2, cpu_ceiling=70, timeout=120)
        self.raw = observation(factor=100)
        self.folder = root / "control-arithmetic-100-diagnostic-000"

    def capture(self, command, env, cpu, path, *, cpu_ceiling, timeout):
        cc.publish(path, self.raw)
        sidecar = Path(env["MESH_BENCH_WINDOWS"])
        windows = cc.physical.timed_windows(self.raw)
        sidecar.write_text("".join(f"{start} {end}\n" for start, end in windows))
        limits = dict(cpu_ceiling=cpu_ceiling, timeout=timeout, idle_wait=10, local_ceiling=20,
                      sample_interval=0.25)
        idle = dict(host_busy_pct=10, cpu_busy_pct=0, sibling_busy_pct={"3": 0}, worker_headroom_pct=5)
        sample = dict(idle, cpu_busy_pct=100, start_ns=1, end_ns=windows[-1][1] + 1,
                      frequency_khz=3000000)
        controls = {k: [100] * 5 for k in cc.isolation.CONTROL_NAMES}
        host = dict(cpu=cpu, started=True, valid=True, returncode=0, reasons=[], siblings=[3],
                    idle=[idle], prelaunch=[idle], telemetry=[sample], elapsed_seconds=0.25,
                    controls=dict(before=controls, after=controls.copy()), limits=limits)
        cc.read_timed_windows(sidecar, host)
        overlaps, host["sibling_interference"], _ = cc.timed_interference(host, 20)
        sample["timed_overlap_ns"], = overlaps
        return host

    def test_saved_host_and_native_evidence_are_replayed_without_recapture(self):
        with patch.object(cc, "run_guarded", side_effect=self.capture) as guarded:
            result = cc.measure(self.args, "arithmetic", 100)
            self.assertEqual(result["status"], "passed")
            self.args.journal = Journal(self.args.output, {}, True)
            self.assertEqual(cc.measure(self.args, "arithmetic", 100), result)
            guarded.assert_called_once()
        sidecar = self.folder / "native.windows"
        sidecar.write_text("1 2\n")
        with self.assertRaisesRegex(ValueError, "windows mismatch"):
            cc.attempt(self.args, self.folder, "interrupted", "arithmetic", 100, "diagnostic")

    def test_bias_is_terminal_even_when_inside_the_slowdown_margin(self):
        self.raw = observation(factor=100, candidate_percent=105)
        with patch.object(cc, "run_guarded", side_effect=self.capture) as guarded:
            result = cc.measure(self.args, "arithmetic", 100)
        guarded.assert_called_once()
        self.assertEqual(result["status"], "failed")
        self.assertEqual(result["attempts"][0]["failure"], "aa_interval_excludes_unity")

    def test_missing_monitor_cannot_replace_completed_windows(self):
        self.args.journal.begin(self.folder)
        (self.folder / "native.windows").write_text("1 2\n")
        self.args.journal = Journal(self.args.output, {}, True)
        with patch.object(cc, "run_guarded") as guarded, self.assertRaisesRegex(ValueError, "orphaned"):
            cc.measure(self.args, "arithmetic", 100)
        guarded.assert_not_called()

    def test_valid_flag_cannot_override_monitor_evidence(self):
        with patch.object(cc, "run_guarded", side_effect=self.capture):
            cc.measure(self.args, "arithmetic", 100)
        path = self.folder / "host.json"
        original = path.read_bytes()
        for section, key, value in (("limits", "local_ceiling", 100),
                                    ("prelaunch", "cpu_busy_pct", 99),
                                    ("telemetry", "host_busy_pct", 80),
                                    ("telemetry", "timed_overlap_ns", 0),
                                    ("telemetry", "frequency_khz", -1),
                                    ("controls", "after", {})):
            with self.subTest(section=section, key=key):
                path.write_bytes(original)
                host = cc.read_json(path)
                target = host[section]
                if isinstance(target, list):
                    target = target[0]
                target[key] = value
                cc.publish(path, host)
                with self.assertRaises(ValueError):
                    cc.attempt(self.args, self.folder, "interrupted", "arithmetic", 100, "diagnostic")

    def test_environment_rejection_skips_inference_but_still_validates_work(self):
        def noisy(*args, **kwargs):
            host = self.capture(*args, **kwargs)
            host["telemetry"][0]["host_busy_pct"] = 80
            host.update(valid=False, reasons=["host_cpu_ceiling"])
            self.raw["pairs"][0]["candidate"][0]["units"] += 1
            return host

        with patch.object(cc, "run_guarded", side_effect=noisy) as guarded, \
                patch.object(cc.physical, "assess_capture") as infer, \
                self.assertRaisesRegex(ValueError, "batch or checksum"):
            cc.measure(self.args, "arithmetic", 100)
        self.assertEqual(guarded.call_count, 2)
        infer.assert_not_called()

    def test_isolation_errors_are_terminal(self):
        failed = dict(cpu=2, reasons=["isolation_error"], error="cannot launch")
        with patch.object(cc, "run_guarded", return_value=failed) as guarded, \
                self.assertRaisesRegex(ValueError, "cannot launch"):
            cc.measure(self.args, "arithmetic", 100)
        guarded.assert_called_once()


if __name__ == "__main__":
    unittest.main()
