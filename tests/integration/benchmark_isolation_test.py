"""Exercise Linux capture isolation with deterministic load and control inputs."""
import copy
from hashlib import sha256
import json
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "benchmarks"))
from registrations import isolation


def sample(host=10.0, sibling=5.0, khz=2_000_000):
    return dict(elapsed_seconds=0.1, host_busy_pct=host, cpu_busy_pct=10.0,
                sibling_busy_pct={"1": sibling}, frequency_khz=khz)


def controls():
    return {name: [100 * index] * 5 for index, name in enumerate(isolation.CONTROL_NAMES, 1)}


def receipt():
    return dict(valid=True, reasons=[], started=True, returncode=0, cpu=0, siblings=[1],
                limits={"cpu_ceiling": 70.0}, telemetry=[sample()],
                controls=dict(before=controls(), after=controls()))


def timed_receipt(windows, readings):
    return dict(receipt(), timed_windows=windows, timed_windows_count=len(windows),
                telemetry=[dict(reading, start_ns=index * 100, end_ns=(index + 1) * 100)
                           for index, reading in enumerate(readings)])


class PairTests(unittest.TestCase):
    def test_percent_busy_counts_iowait_as_idle_and_requires_valid_delta(self):
        before = {"cpu": (100, 200)}
        self.assertEqual(isolation.percent_busy(before, {"cpu": (125, 250)}, "cpu"), 50)
        self.assertIsNone(isolation.percent_busy(before, before, "cpu"))
        self.assertIsNone(isolation.percent_busy(before, {}, "cpu"))
        self.assertIsNone(isolation.percent_busy(before, {"cpu": (135, 220)}, "cpu"))

    def test_pair_rejection_is_symmetric(self):
        baseline = receipt()
        self.assertEqual(isolation.pair_reasons(baseline, receipt()), [])
        variants = {
            "pair_cpu_mismatch": dict(cpu=1),
            "pair_host_load_drift": dict(telemetry=[sample(host=32.0)]),
            "pair_frequency_drift": dict(telemetry=[sample(khz=2_600_000)]),
            "pair_frequency_availability_mismatch": dict(telemetry=[sample(khz=None)]),
            "pair_host_load_missing": dict(telemetry=[sample(host=None)]),
            "invalid_telemetry": dict(telemetry=[sample(host=101.0)]),
            "invalid_capture": dict(valid=False, reasons=["host_cpu_ceiling"]),
        }
        for reason, change in variants.items():
            with self.subTest(reason=reason):
                modified = {**baseline, **change}
                reasons = isolation.pair_reasons(baseline, modified)
                self.assertIn(reason, reasons)
                self.assertEqual(reasons, isolation.pair_reasons(modified, baseline))

    def test_missing_frequency_is_allowed_when_consistently_unavailable(self):
        a = receipt()
        a["telemetry"] = [sample(khz=None)]
        self.assertEqual(isolation.pair_reasons(a, copy.deepcopy(a)), [])

    def test_pair_rechecks_every_interval_even_if_medians_match(self):
        for reason, reading in (
                ("host_cpu_ceiling", sample(host=75)),
                ("host_load_unavailable", sample(host=None)),
                ("sibling_load_unavailable", sample(sibling=None)),
                ("sibling_cpu_ceiling", sample(sibling=30)),
                ("cpu_load_unavailable", dict(sample(), cpu_busy_pct=None))):
            with self.subTest(reason=reason):
                a, b = receipt(), receipt()
                a["telemetry"] = [sample(), reading, sample()]
                self.assertEqual(isolation.pair_reasons(a, b), [reason])
                self.assertEqual(isolation.pair_reasons(b, a), [reason])

    def test_untimed_sibling_load_and_frequency_do_not_distort_timed_comparison(self):
        a = timed_receipt([[100, 200]], [sample(), sample(), sample()])
        idle_load = sample(host=65, sibling=90, khz=3_000_000)
        b = timed_receipt([[100, 200]], [idle_load, sample(), idle_load])
        self.assertEqual(isolation.pair_reasons(a, b), [])

        b["telemetry"][0]["host_busy_pct"] = 71
        self.assertEqual(isolation.pair_reasons(a, b), ["host_cpu_ceiling"])

    def test_timed_sibling_spike_is_weighted_by_overlap(self):
        a = timed_receipt([[0, 100], [190, 200]], [sample(sibling=0), sample(sibling=35)])
        overlaps, summary, reasons = isolation.timed_interference(a, isolation.LOCAL_CEILING)
        self.assertEqual(overlaps, [100, 10])
        self.assertEqual(summary["covered_ns"], 110)
        self.assertAlmostEqual(summary["siblings"]["1"]["busy_pct"], 350 / 110)
        self.assertEqual(summary["siblings"]["1"]["peak_pct"], 35)
        self.assertEqual(summary["siblings"]["1"]["above_ceiling_ns"], 10)
        self.assertEqual(reasons, set())

        b = timed_receipt([[0, 10], [100, 200]], a["telemetry"])
        self.assertEqual(isolation.pair_reasons(b, b), ["sibling_cpu_ceiling"])

    def test_sustained_and_severe_interference_reject_below_cumulative_ceiling(self):
        windows = [[90, 110], [200, 300]]
        a = timed_receipt(windows, [sample(sibling=25), sample(sibling=25), sample(sibling=0)])
        self.assertEqual(isolation.pair_reasons(a, a), ["sibling_cpu_sustained"])

        b = timed_receipt(windows, [sample(sibling=45), sample(sibling=0), sample(sibling=0)])
        self.assertEqual(isolation.pair_reasons(b, b), ["sibling_cpu_severe"])

    def test_timed_sibling_imbalance_rejects_each_pair_order(self):
        a = timed_receipt([[0, 100]], [sample(sibling=2)])
        b = timed_receipt([[0, 100]], [sample(sibling=16)])
        self.assertEqual(isolation.pair_reasons(a, b), ["pair_sibling_load_drift"])
        self.assertEqual(isolation.pair_reasons(b, a), ["pair_sibling_load_drift"])

    def test_missing_incomplete_or_invalid_timed_data_rejects_the_pair(self):
        cases = (
            ("timed_windows_missing", [], sample()),
            ("timed_windows_uncovered", [[90, 110]], sample()),
            ("timed_windows_invalid", [[0, 90], [70, 100]], sample()),
            ("sibling_load_unavailable", [[0, 100]], sample(sibling=None)),
        )
        for reason, windows, reading in cases:
            with self.subTest(reason=reason):
                a = timed_receipt(windows, [reading])
                self.assertIn(reason, isolation.pair_reasons(a, a))

    def test_independent_control_drift_and_stability(self):
        a, b = receipt(), receipt()
        b["controls"]["after"]["memory_copy_ns"] = [240] * 5
        self.assertEqual(isolation.pair_reasons(a, b), [])

        b["controls"]["after"]["allocation_ns"] = [360] * 5
        reasons = isolation.pair_reasons(a, b)
        self.assertIn("memory_copy_ns_drift", reasons)
        self.assertIn("allocation_ns_drift", reasons)

        b["controls"]["before"] = copy.deepcopy(b["controls"]["after"])
        self.assertEqual(isolation.pair_reasons(a, b),
                         ["pair_allocation_ns_drift", "pair_memory_copy_ns_drift"])
        b["controls"]["after"]["pointer_chase_ns"] = [700] * 5
        self.assertIn("pointer_chase_ns_drift", isolation.pair_reasons(a, b))
        b["controls"]["after"]["floating_point_ns"] = [0] * 5
        self.assertIn("floating_point_ns_missing", isolation.pair_reasons(a, b))

    def test_pointer_control_uses_one_dependent_cycle(self):
        size = 100
        links = isolation.pointer_ring(size)
        self.assertEqual(links, isolation.pointer_ring(size))
        reached = set()
        index = 0
        for _ in range(size):
            reached.add(index)
            index = links[index]
        self.assertEqual(len(reached), size)
        self.assertEqual(index, 0)


@unittest.skipUnless(sys.platform == "linux", "Linux CPU affinity required")
class CaptureTests(unittest.TestCase):
    def test_auto_cpu_selection_accounts_for_siblings_outside_affinity(self):
        loads = [[5] * 5, [10] * 5, [0, 40, 40, 40, 40], [15, 30, 15, 15, 15]]
        readings = [{f"cpu{cpu}": (sum(load[:index]), 100 * index) for cpu, load in enumerate(loads)}
                    for index in range(isolation.CORE_PROFILE_INTERVALS + 1)]
        profile = {}
        with patch.object(os, "sched_getaffinity", return_value={0, 1, 3}), \
             patch.object(isolation, "cpu_ticks", side_effect=readings), \
             patch.object(isolation, "thread_siblings", side_effect=lambda cpu, _online: [cpu ^ 2]) as siblings, \
             patch.object(isolation.time, "sleep") as sleep:
            self.assertEqual(isolation.select_cpu(profile=profile), 1)
            self.assertEqual(isolation.select_cpu(0), 0)
            with self.assertRaisesRegex(ValueError, "outside the allowed affinity"):
                isolation.select_cpu(2)
        self.assertEqual(sleep.call_count, isolation.CORE_PROFILE_INTERVALS)
        self.assertEqual(siblings.call_count, 2)
        self.assertEqual(profile["selected_cpu"], 1)
        self.assertEqual([core["allowed"] for core in profile["cores"]], [[1, 3], [0]])
        self.assertEqual(profile["cores"][1]["lane_busy_pct"]["2"], loads[2])

    def launch(self, source, readings, *, ready=True, prelaunch=True, sample_interval=0.1, windowed=False,
               sibling=1, **options):
        effective = os.sched_getaffinity(0)
        cpu = max(effective)
        with tempfile.TemporaryDirectory() as folder:
            log = Path(folder) / "capture.log"
            env = {key: value for key, value in os.environ.items() if key != isolation.WINDOWS_ENV}
            if windowed:
                env[isolation.WINDOWS_ENV] = str(Path(folder) / "capture.windows")
            with patch.object(isolation, "thread_siblings", return_value=[sibling]), \
                 patch.object(isolation, "idle_samples",
                              side_effect=[([sample()], ready), ([sample()], prelaunch)]), \
                 patch.object(isolation, "measure_controls", return_value=controls()), \
                 patch.object(isolation, "load_sample", side_effect=readings):
                result = isolation.run_guarded([sys.executable, "-c", source], env, cpu, log,
                                               sample_interval=sample_interval, **options)
            lines = log.read_text()
        self.assertEqual(os.sched_getaffinity(0), effective)
        self.assertEqual(json.loads(json.dumps(result, allow_nan=False)), result)
        return result, lines

    def test_affinity_is_inherited_and_parent_affinity_restored(self):
        result, log = self.launch("import os; print(sorted(os.sched_getaffinity(0)))", [sample()] * 10)
        self.assertTrue(result["valid"], result)
        self.assertEqual(log.strip(), str([result["cpu"]]))
        self.assertEqual(result["returncode"], 0)

    def test_host_ceiling_during_capture_terminates_process_group(self):
        program = """
import subprocess, sys, time
subprocess.Popen([sys.executable, "-c", "import time; time.sleep(1); print('survived')"])
print("started", flush=True)
time.sleep(30)
"""
        result, log = self.launch(program, [sample(), sample(host=80)])
        self.assertIn("host_cpu_ceiling", result["reasons"])
        self.assertFalse(result["valid"])
        self.assertLess(result["returncode"], 0)
        self.assertEqual(log.strip(), "started")

    def test_guard_records_batch_windows_against_its_tick_intervals(self):
        program = """
import os, time
start = time.monotonic_ns()
time.sleep(0.015)
end = time.monotonic_ns()
with open(os.environ['MESH_BENCH_WINDOWS'], 'a') as output:
    output.write(f'{start} {end}\\n')
"""
        result, _ = self.launch(program, [sample()] * 10, windowed=True)
        self.assertTrue(result["valid"], result)
        self.assertEqual(result["timed_windows_count"], 1)
        (start, end), = result["timed_windows"]
        self.assertEqual(result["timed_windows_sha256"], sha256(f"{start} {end}\n".encode()).hexdigest())
        self.assertEqual(sum(row["timed_overlap_ns"] for row in result["telemetry"]), end - start)
        self.assertEqual(result["sibling_interference"]["siblings"]["1"]["busy_pct"], 5)

    def test_guard_rejects_missing_windows_and_keeps_whole_capture_reasons(self):
        result, _ = self.launch("pass", [sample(sibling=35)] * 10, windowed=True)
        self.assertFalse(result["valid"])
        self.assertEqual(result["reasons"], ["sibling_cpu_ceiling", "timed_windows_missing"])
        self.assertEqual(result["timed_windows_count"], 0)

    def test_whole_arm_sibling_policy_allows_isolated_moderate_spike(self):
        result, _ = self.launch("import time; time.sleep(0.22)",
                                [sample(sibling=25)] + [sample(sibling=0)] * 10,
                                whole_arm_sibling=True)
        self.assertTrue(result["valid"], result)
        self.assertTrue(result["whole_arm_sibling"])
        self.assertEqual(result["sibling_interference"]["siblings"]["1"]["peak_pct"], 25)
        self.assertLess(result["sibling_interference"]["siblings"]["1"]["busy_pct"], isolation.LOCAL_CEILING)

    def test_idle_failure_never_launches_command(self):
        result, log = self.launch("raise SystemExit(7)", [], ready=False)
        self.assertFalse(result["started"])
        self.assertEqual(result["reasons"], ["idle_wait_expired"])
        self.assertEqual(log, "")

    def test_load_spike_after_controls_prevents_launch(self):
        result, log = self.launch("raise SystemExit(7)", [], prelaunch=False)
        self.assertFalse(result["started"])
        self.assertEqual(result["controls"], {"before": controls()})
        self.assertEqual(result["reasons"], ["prelaunch_load"])
        self.assertEqual(log, "")

    def test_capture_timeout_terminates_healthy_load(self):
        result, _ = self.launch("import time; time.sleep(30)", [sample()] * 10, timeout=0.15)
        self.assertEqual(result["reasons"], ["capture_timeout"])
        self.assertLess(result["returncode"], 0)
        self.assertLess(result["elapsed_seconds"], 3.0)
        self.assertGreaterEqual(result["elapsed_seconds"], 0.15)

    def test_all_five_controls_report_positive_timings(self):
        effective = os.sched_getaffinity(0)
        measured = isolation.measure_controls(max(effective))
        self.assertEqual(set(measured), set(isolation.CONTROL_NAMES))
        self.assertEqual(os.sched_getaffinity(0), effective)
        for samples in measured.values():
            self.assertEqual(len(samples), isolation.CONTROL_BATCHES)
            self.assertTrue(all(type(ns) is int and ns > 0 for ns in samples))

    def test_subprocess_failure_survives_as_evidence(self):
        result, _ = self.launch("raise SystemExit(7)", [sample()] * 10)
        self.assertFalse(result["valid"])
        self.assertEqual(result["returncode"], 7)
        self.assertIn("capture_exit", result["reasons"])

    def test_failure_is_retained_when_final_sample_exceeds_ceiling(self):
        result, _ = self.launch("raise SystemExit(7)", [sample(host=80)], sample_interval=1)
        self.assertCountEqual(result["reasons"], ["capture_exit", "host_cpu_ceiling"])

    def test_final_zero_tick_lane_cannot_mask_observed_load(self):
        cpu = max(os.sched_getaffinity(0))
        target, peer = f"cpu{cpu}", f"cpu{cpu + 1}"
        for host, extended_host in ((70, 50), (71, 50), (60, 75)):
            ticks = [{"cpu": (0, 0), target: (0, 0), peer: (0, 0)},
                     {"cpu": (host, 100), target: (0, 0), peer: (1, 1)},
                     {"cpu": (extended_host * 2, 200), target: (1, 5), peer: (1, 5)}]
            with self.subTest(host=host, extended_host=extended_host), \
                 patch.object(isolation, "cpu_ticks", side_effect=ticks) as read:
                record, _ = self.launch("pass", isolation.load_sample, sample_interval=1,
                                        whole_arm_sibling=True, sibling=cpu + 1)
                self.assertEqual(read.call_count, 2 if host > 70 else 3)
                self.assertEqual("host_cpu_ceiling" in record["reasons"], max(host, extended_host) > 70)
                self.assertIn("sibling_cpu_severe", record["reasons"])
                self.assertEqual(record["telemetry"][0]["sibling_busy_pct"][str(cpu + 1)], 100)

    def test_missing_sibling_telemetry_stops_capture(self):
        result, _ = self.launch("import time; time.sleep(30)", [sample(sibling=None)])
        self.assertFalse(result["valid"])
        self.assertEqual(result["reasons"], ["sibling_load_unavailable"])

    def test_idle_gate_reserves_capacity_for_one_worker(self):
        before = {"cpu": (0, 0), "cpu0": (0, 0), "cpu1": (0, 0)}
        after = {"cpu": (50, 200), "cpu0": (0, 100), "cpu1": (50, 100)}
        with patch.object(isolation, "cpu_ticks", side_effect=[before, after]), \
             patch.object(isolation.time, "sleep"), \
             patch.object(isolation.time, "monotonic", side_effect=[0, 0, 0.1]):
            readings, ready = isolation.idle_samples(0, [], 70, 20, 0.1, 0.1)
        self.assertFalse(ready)
        self.assertEqual(readings[0]["worker_headroom_pct"], 50)

    def test_idle_wait_is_bounded_under_sustained_load(self):
        with patch.object(isolation, "load_sample", return_value=sample(host=80.0)), \
             patch.object(isolation.time, "sleep") as sleep, \
             patch.object(isolation.time, "monotonic", side_effect=[0, 0, 0.1, 0.1, 0.2]):
            readings, idle = isolation.idle_samples(max(os.sched_getaffinity(0)), [], 70, 20, 0.2, 0.1)
        self.assertFalse(idle)
        self.assertEqual(len(readings), 2)
        self.assertEqual(sleep.call_count, 2)


if __name__ == "__main__":
    unittest.main()
