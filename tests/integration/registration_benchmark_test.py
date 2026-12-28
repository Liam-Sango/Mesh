"""Exercise real pin captures and rejection of missing, stale or corrupted evidence."""
import copy
from datetime import timedelta
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
BENCH = ROOT / "benchmarks"
sys.path.insert(0, str(BENCH))
from registrations.analysis import time_comparison
from registrations.contracts import catalogue
from registrations.report import BUDGET, GRIDS, GRID_OWNERS, programs, select, validate
from registrations.sources import check_sources
from registrations.compare_pins import compare, read_report

DIRECTORY = Path(sys.argv.pop(1)).resolve()
RUN = [sys.executable, str(BENCH / "run.py"), "--registrations", "--binary", str(DIRECTORY / "mesh_benchmark")]


class RegistrationTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.folder = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.folder.cleanup)
        cls.path = Path(cls.folder.name) / "addition.json"
        subprocess.run([*RUN, "--operation", "count.add", "--json", cls.path], check=True)
        cls.report = json.loads(cls.path.read_bytes())

    def test_catalogue_and_selection(self):
        check_sources()
        self.assertEqual(len(select()), 394)
        self.assertEqual(len(select("core")), 3)
        self.assertEqual(len(programs(select())), 90)
        self.assertEqual(len(GRID_OWNERS), 25)
        self.assertEqual(set(GRIDS), {row["specialist"] for row in select().values()})
        self.assertEqual(len(catalogue(select(), GRIDS)), 394)
        self.assertEqual(len(self.report["analysis"]["profiles"]), 4)
        self.assertEqual(len(select("S01", "map.compose")), 2)
        self.assertEqual(len(self.report["registrations"]), 4)
        self.assertEqual(validate(self.report)["references"], 12)
        self.assertEqual(self.report["analysis"]["scaled_pins"], 4)

    def test_isolated_cap_and_core(self):
        target = Path(self.folder.name) / "core.json"
        subprocess.run([*RUN, "--specialist", "core", "--operation", "mesh.vector.contract.v1",
                        "--work-cap", "1", "--byte-cap", "1", "--output-cap", "1", "--json", target], check=True)
        report = json.loads(target.read_bytes())
        summary = validate(report)
        self.assertEqual(summary["fixed"][BUDGET], summary["observations"])
        self.assertEqual(summary["references"], 3)
        grid = report["analysis"]["profiles"]["mesh.vector.contract.v1"]["grid"]
        for method in ("reference", "mesh"):
            self.assertIsNone(grid["capacity"][method]["memory_fit"]["largest_fit"])
            self.assertEqual(grid["capacity"][method]["deadline_fit"]["first_miss"], "small")

    def test_context_and_deadline(self):
        target = Path(self.folder.name) / "endpoint.json"
        subprocess.run([*RUN, "--operation", "S14.relation.endpoint.v1",
                        "--time-cap-ns", "1", "--json", target], check=True)
        report = json.loads(target.read_bytes())
        self.assertEqual(validate(report)["references"], 3)
        profile = report["analysis"]["profiles"]["S14.relation.endpoint.v1"]
        self.assertEqual(profile["grid"]["kind"], "context")
        self.assertEqual(report["budget"]["time_ns"], 1)
        for sample in profile["grid"]["samples"]:
            for method in ("mesh", "reference"):
                trial = sample[method]
                self.assertTrue(trial["memory_fit"])
                self.assertEqual(trial["deadline_fit"], trial["duration_ns"] <= 1)

    def test_enclosure_coverage(self):
        target = Path(self.folder.name) / "bounds.json"
        pin = "S02.moments.v1"
        subprocess.run([*RUN, "--operation", pin, "--json", target], check=True)
        report = json.loads(target.read_bytes())
        validate(report)
        profile = report["analysis"]["profiles"][pin]
        for sample in profile["grid"]["samples"]:
            self.assertEqual(sample["verification"]["interval_count"], 2)
            self.assertGreaterEqual(sample["verification"]["maximum_width"], 0)
        record = report["registrations"][pin]["sources"]["probability_grid"]
        record["observations"][0]["enclosures"][0] = [1, 0]
        with self.assertRaisesRegex(ValueError, "invalid enclosure data"):
            validate(report, generating=True)

    def test_uncertainty(self):
        base = dict(median_ns=120, mad_ns=2, near_clock_floor=False)
        self.assertEqual(time_comparison(base, base), (1.0, "overlap"))
        self.assertEqual(time_comparison(base, dict(base, median_ns=240)), (2.0, "mesh"))
        self.assertEqual(time_comparison(base, dict(base, median_ns=60)), (0.5, "reference"))
        self.assertEqual(time_comparison(base, dict(base, near_clock_floor=True)), (None, "clock_floor"))

    def test_reject_changed_design_even_when_regenerating_analysis(self):
        for field in ("method", "scope", "axis", "size", "reference_bytes", "memory_trial",
                      "phases", "memory_limit", "duplicate", "domain", "guarantee", "admission"):
            report = copy.deepcopy(self.report)
            refs = report["registrations"]["S08.add.sparse.v1"]["sources"]["counts"]["references"]
            ref = refs[0]
            measurement = report["registrations"]["S08.add.sparse.v1"]["sources"]["counts"]["observations"][0]
            if field in ("domain", "guarantee"):
                measurement["result"][field] ^= 1
            elif field == "admission":
                trial = measurement["memory_trial"]
                trial["executed"] = not trial["executed"]
            elif field == "phases":
                report["binaries"]["counts"]["phases"]["imports"][0] = 0
            elif field == "memory_trial":
                ref[field]["executed"] = not ref[field]["executed"]
            elif field == "memory_limit":
                ref["memory_trial"]["limit"] += 1
            elif field == "duplicate":
                refs.append(copy.deepcopy(ref))
            elif field in ("size", "reference_bytes"):
                ref[field] += 1
            else:
                ref[field] += "_changed"
            with self.subTest(field=field), self.assertRaises(ValueError):
                validate(report, generating=True)

    def test_corruption(self):
        for key in ("selection", "clock", "source", "domain", "receipts", "timing", "benchmark", "budget",
                    "admission", "refusal", "reference", "grid", "summary", "peak", "comparison",
                    "result_format", "platform", "provenance", "runner", "utc", "clock_name", "clock_type", "target"):
            report = copy.deepcopy(self.report)
            record = report["registrations"]["S08.add.sparse.v1"]
            data = record["sources"]["count_scaling_test"]
            row = data["observations"][0]
            grid = record["sources"]["counts"]
            if key == "selection":
                report["selection"]["operation"] = None
            elif key == "clock":
                report["binaries"]["counts"]["clock"]["resolution_ns"] = 0
            elif key in ("platform", "provenance"):
                report.pop(key)
            elif key == "runner":
                report["provenance"]["runner_sha256"] = "invalid"
            elif key == "utc":
                report["provenance"]["utc"] = "2026-01-01T00:00:00"
            elif key == "clock_name":
                report["binaries"]["counts"]["clock"].pop("clock")
            elif key == "clock_type":
                report["binaries"]["counts"]["clock"]["type"] = "metric"
            elif key == "target":
                report["binaries"]["counts"]["clock"]["target_batch_ns"] += 1
            elif key == "result_format":
                row["result"]["format"] = "tuple@1"
            elif key == "source":
                record["sources"].pop("counts")
            elif key == "domain":
                for point in data["observations"]:
                    point["result"]["domain"] = 7
            elif key == "receipts":
                data["receipts"].clear()
            elif key == "timing":
                row["iterations"].pop()
            elif key == "benchmark":
                row["pin"] = "S08.add.left.v1"
            elif key == "budget":
                row["fixed"]["work_limit"] += 1
            elif key == "admission":
                row["work_admission"]["work_limit"] += 1
            elif key == "refusal":
                row["byte_refusal"]["status"] = "ok"
            elif key == "reference":
                grid["references"][0]["scale"] = grid["references"][1]["scale"]
            elif key == "grid":
                grid["observations"].pop()
            elif key == "summary":
                report["analysis"]["scaled_pins"] = 0
            elif key == "peak":
                row["success"]["peak_bytes"] = 0
            else:
                row["comparison"].clear()
            with self.subTest(key=key), self.assertRaises(ValueError):
                validate(report)

    def test_reference_batch_calibration(self):
        for iterations in ([1] * 6 + [2], [3] * 7, [8192] * 7, [131072] * 7):
            report = copy.deepcopy(self.report)
            ref = report["registrations"]["S08.add.sparse.v1"]["sources"]["counts"]["references"][0]
            ref["iterations"] = iterations
            with self.subTest(iterations=iterations), self.assertRaisesRegex(ValueError, "invalid sample vector"):
                validate(report)

    def test_paired_decisions(self):
        # Inject deterministic samples after decoding to avoid testing host jitter.
        original = read_report(self.path)

        def capture(index, cost):
            item = copy.deepcopy(original)
            item["stamp"] += timedelta(seconds=index)
            for sample in item["samples"].values():
                sample.update(elapsed_ns=[cost + index] * 7, iterations=[1] * 7,
                              median_ns=cost + index, mad_ns=0, near_clock_floor=False,
                              floor_ns_per_job=1)
            return item

        base = [capture(1, 10000), capture(2, 10000)]
        after = [capture(3, 10000), capture(4, 10000)]
        self.assertEqual(compare(base, after)["status"], "passed")
        recycled = copy.deepcopy(after)
        for key in base[0]["samples"]:
            if key[-1] == "pinned":
                recycled[0]["samples"][key] = base[0]["samples"][key]
        with self.assertRaisesRegex(ValueError, "repeated sample vectors for pinned"):
            compare(base, recycled)
        slow = [capture(5, 20000), capture(6, 20000)]
        self.assertEqual(compare(base, slow)["status"], "regression")
        slow[0]["report"]["provenance"]["library"] = "a" * 64
        with self.assertRaisesRegex(ValueError, "mixes build identities"):
            compare(base, slow)

    def test_capture_reuse(self):
        capture = read_report(self.path)
        with self.assertRaises(ValueError):
            compare([capture, capture], [capture, capture])

    def test_failed_selection_preserves_report(self):
        before = self.path.read_bytes()
        result = subprocess.run([*RUN, "--operation", "missing", "--json", self.path], stderr=subprocess.PIPE)
        self.assertNotEqual(result.returncode, 0)
        self.assertEqual(self.path.read_bytes(), before)


if __name__ == "__main__":
    unittest.main()
