"""Check the SMT experiment's schedule, evidence, and host CPU guard."""

from collections import Counter
from io import StringIO
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import Mock, patch

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "benchmarks"))
from registrations import interference

BINARY = Path(sys.argv.pop(1)).resolve() if len(sys.argv) > 1 and not sys.argv[1].startswith("-") else None


def sample(host, local=0.0):
    return dict(host_busy_pct=host, cpu_busy_pct=local, sibling_busy_pct={"1": local})


def arm_record(identifier, work, duty, units=20, times=None):
    return dict(type="arm", id=identifier, workload=work, duty_pct=duty, units=units,
                scheduled_ns=40_000_000, target_cpu_ns=29_000_000, target_wall_ns=30_000_000,
                sibling_cpu_ns=int(duty * 400_000), sibling_wall_ns=40_000_000,
                sibling_busy_ticks=duty, sibling_total_ticks=100,
                warmup_checksum="a" * 16, checksum="f" * 16,
                elapsed_ns=[2_000_000] * 15 if times is None else times)


class InterferenceTest(unittest.TestCase):
    def test_full_schedule_crosses_workloads_with_duties_and_balances_orders(self):
        repeats, duration = interference.PROFILES["full"]
        trials, schedule = interference.plan(repeats)
        self.assertEqual((trials, schedule), interference.plan(repeats))
        self.assertEqual(len(trials), len(interference.WORKLOADS) * len(interference.DUTIES) * repeats)
        self.assertEqual([arm[0] for arm in schedule], list(range(1, 3 * len(trials) + 1)))
        for work, workload in enumerate(interference.WORKLOADS):
            for duty in interference.DUTIES:
                cells = [trial for trial in trials
                         if trial["workload"] == workload and trial["requested_duty_pct"] == duty]
                self.assertEqual(Counter(tuple(t["order"]) for t in cells),
                                 dict.fromkeys(interference.ARM_ORDERS, repeats // 6))
                for trial in cells:
                    for role, arm in trial["arms"].items():
                        expected = (arm["id"], work, 0 if role == "quiet" else duty,
                                    130 if role == "injected" else 100)
                        self.assertEqual(schedule[arm["id"] - 1], expected)

    def test_preflight_reserves_both_workers(self):
        ticks = {"cpu": None, **{f"cpu{cpu}": None for cpu in range(8)}}
        cpus = dict(cpu=0, sibling_cpu=1, online_siblings=[1])
        for host, expected in ((45.0, True), (45.01, False)):
            record = []
            with (patch.object(interference.isolation, "cpu_ticks", return_value=ticks),
                  patch.object(interference.isolation, "load_sample", return_value=sample(host)),
                  patch.object(interference.time, "sleep")):
                ready = interference.preflight(cpus, 70, record, 0)
            self.assertEqual(ready, expected)
            self.assertEqual(record[0]["worker_headroom_pct"], 25.0)

    def test_running_host_violation_kills_process_group_and_retains_sample(self):
        process = Mock(returncode=None)
        process.wait.side_effect = [
            subprocess.TimeoutExpired("native", interference.isolation.SAMPLE_INTERVAL), -9
        ]
        telemetry = sample(70.01, local=100)
        guard = dict(started=False, killed_process_group=False, returncode=None, reasons=[],
                     preflight=[], telemetry=[])
        cpus = dict(cpu=0, sibling_cpu=1, online_siblings=[1])
        with (patch.object(interference, "preflight", return_value=True),
              patch.object(interference.isolation, "cpu_ticks", return_value={}),
              patch.object(interference.isolation, "load_sample", return_value=telemetry),
              patch.object(interference.isolation, "kill_group", return_value=True) as kill,
              patch.object(interference.subprocess, "Popen", return_value=process) as launch):
            interference.capture(Path("/unused"), cpus, 70, 30, [None], guard, None, None, None)
        self.assertEqual(guard["reasons"], ["host_cpu_ceiling"])
        self.assertEqual(guard["telemetry"], [telemetry])
        self.assertEqual(guard["returncode"], -9)
        self.assertTrue(guard["started"])
        self.assertTrue(guard["killed_process_group"])
        self.assertTrue(launch.call_args.kwargs["start_new_session"])
        kill.assert_called_once_with(process)

    def test_partial_trace_preserves_completed_arms(self):
        trials, schedule = interference.plan(1)
        dirty_trace = []
        for index, _ in enumerate(interference.WORKLOADS):
            dirty_trace.append(dict(type="calibration", workload=index, units=20,
                                    trial_units=20, trial_ns=200_000))
        identifier, work, duty, factor = schedule[0]
        dirty_trace.append(arm_record(identifier, work, duty, 20 * factor // 100))
        raw = StringIO("\n".join(map(json.dumps, dirty_trace)) + '\n{"type":"arm",')
        report = dict(calibration={}, capture={"reasons": ["host_cpu_ceiling"]},
                      trace_errors=[], native_completion=None)
        interference.read_trace(raw, 30, schedule, trials, report)
        self.assertEqual(report["observed_arms"], 1)
        self.assertEqual(len(report["trace_errors"]), 1)
        self.assertEqual(report["capture"]["reasons"],
                         ["host_cpu_ceiling", "incomplete_or_invalid_trace"])
        self.assertEqual(trials[0]["arms"][trials[0]["order"][0]]["median_elapsed_ns"], 2_000_000)

    def test_final_interval_checks_uncontrolled_siblings(self):
        process = Mock(returncode=0)
        process.wait.return_value = 0
        ticks = [{"cpu": (0, 0), "cpu2": (0, 0)}, {"cpu": (1, 5), "cpu2": (1, 2)}]
        telemetry = sample(20, local=100)
        telemetry["sibling_busy_pct"]["2"] = 50
        guard = dict(started=False, killed_process_group=False, returncode=None, reasons=[],
                     preflight=[], telemetry=[])
        cpus = dict(cpu=0, sibling_cpu=1, online_siblings=[1, 2])
        with (patch.object(interference, "preflight", return_value=True),
              patch.object(interference.isolation, "cpu_ticks", side_effect=ticks),
              patch.object(interference.isolation, "load_sample", return_value=telemetry),
              patch.object(interference.isolation, "kill_group", return_value=False),
              patch.object(interference.subprocess, "Popen", return_value=process)):
            interference.capture(Path("/unused"), cpus, 70, 30, [None], guard, None, None, None)
        self.assertEqual(guard["reasons"], ["unexpected_sibling_load"])
        self.assertEqual(guard["telemetry"], [telemetry])

    def test_arm_measurement_includes_bursts_and_flags_incomplete_work(self):
        expected = (1, 0, 10, 100)
        times = [1_000_000] * 24 + [2_000_000] * 3
        raw = arm_record(1, 0, 10, times=times)
        arm = interference.validate_arm(raw, expected, 20, 30)
        self.assertEqual(arm["issues"], [])
        self.assertEqual(arm["median_elapsed_ns"], 1_000_000)
        self.assertEqual(arm["mean_elapsed_ns"], 30_000_000 / 27)
        clipped = dict(raw, elapsed_ns=times[:-3], target_cpu_ns=22_000_000)
        arm = interference.validate_arm(clipped, expected, 20, 30)
        self.assertEqual(arm["issues"], ["insufficient_timing_coverage", "target_descheduled"])
        self.assertEqual(arm["timing_coverage_pct"], 80)

    def test_reports_bias_variance_and_detection_without_changing_guard(self):
        repeats, _ = interference.PROFILES["full"]
        trials, _ = interference.plan(repeats)
        for trial in trials:
            for role in trial["arms"]:
                quiet = 20_000 + trial["repeat"]
                elapsed = quiet * {"quiet": 100, "loaded": 101, "injected": 131}[role] // 100
                duty = 0 if role == "quiet" else trial["requested_duty_pct"]
                trial["arms"][role].update(mean_elapsed_ns=elapsed,
                                           realized_sibling_duty_pct=duty,
                                           os_sibling_busy_pct=duty, issues=[])
        summaries = interference.summarize(trials, repeats)
        self.assertAlmostEqual(summaries[0]["median_bias_pct"], 1, places=2)
        self.assertGreater(summaries[0]["loaded_log_time_variance"], 0)
        self.assertEqual(summaries[0]["injected_inference"]["status"], "regression")
        self.assertEqual(summaries[0]["injected_trials_above_margin"], repeats)
        recommendation = interference.recommendation(summaries, True)
        self.assertEqual(recommendation["status"], "retain_existing_guard")
        self.assertEqual(recommendation["review_candidates_pct"], [30, 50, 75, 100])
        self.assertEqual(interference.recommendation(summaries, False)["review_candidates_pct"], [])
        self.assertEqual(interference.recommendation(summaries[1:], True)["review_candidates_pct"], [])

    @unittest.skipIf(BINARY is None, "native workload path not supplied")
    def test_native_smoke_dose_schedule_and_raw_evidence(self):
        command = ROOT / "benchmarks/registrations/interference.py"
        with tempfile.TemporaryDirectory() as folder:
            output = Path(folder) / "interference.json"
            result = subprocess.run(
                [sys.executable, str(command), "--binary", str(BINARY), "--json", str(output)],
                check=False, timeout=35, capture_output=True, text=True)
            self.assertTrue(output.is_file(), result.stderr)
            report = json.loads(output.read_text(encoding="utf-8"))
        blocked = report["capture"]
        if report["status"] == "aborted":
            environmental = {"idle_wait_expired", "host_cpu_ceiling", "lane_load_unavailable",
                             "host_load_unavailable", "unexpected_sibling_load"}
            if (environmental.intersection(blocked["reasons"]) or
                    "no permitted SMT sibling pair" in blocked.get("error", "") or
                    "requires Linux CPU affinity" in blocked.get("error", "")):
                self.assertEqual(result.returncode, 2, result.stderr)
                self.assertEqual(report["recommendation"]["review_candidates_pct"], [])
                self.skipTest(str(blocked["reasons"]))
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(report["status"], "completed")
        self.assertEqual(report["capture"]["reasons"], [])
        self.assertEqual(report["topology"]["online_siblings"].count(report["topology"]["sibling_cpu"]), 1)
        self.assertEqual(report["observed_arms"], 3 * len(interference.DUTIES) * len(interference.WORKLOADS))
        self.assertEqual(report["trace_errors"], [])
        self.assertEqual(report["recommendation"]["review_candidates_pct"], [])
        self.assertTrue(any(row["complete_trials"] == row["usable_trials"] == 1 for row in report["summary"]))
        self.assertTrue(all(len(arm["elapsed_ns"]) > 0 for trial in report["trials"]
                            for arm in trial["arms"].values()))
        self.assertTrue(all(entry["host_busy_pct"] <= 70 for entry in report["capture"]["telemetry"]))


if __name__ == "__main__":
    unittest.main()
