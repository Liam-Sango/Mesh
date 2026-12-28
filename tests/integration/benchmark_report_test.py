"""Exercise real paired workloads and rejection of broken reports."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "benchmarks"))
import run

BINARY = Path(sys.argv.pop(1)).resolve()


class ReportTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.raw = subprocess.check_output([BINARY, "--quick", "S05"], text=True)
        cls.expected = {"S05": "independent-parity-probability"}

    def test_isolated_pair(self):
        cases = run.parse(self.raw, self.expected, 1)["S05"]["cases"]
        self.assertEqual(len(cases), 3)
        for case in cases:
            self.assertTrue(case["implementation"].startswith("S05."))
            self.assertEqual(case["seed"], 1)

    def test_failure_paths(self):
        for invalid in ("", self.raw + self.raw, self.raw.replace("S05.", "S02."),
                        self.raw.replace("routed=ok", "routed=budget", 1),
                        self.raw.replace("byte_cap=", "byte_cap=1 ignored=", 1)):
            with self.assertRaises(ValueError):
                run.parse(invalid, self.expected, 1)
        with self.assertRaises(ValueError):
            run.parse(self.raw, self.expected, 3)
        self.assertNotEqual(subprocess.run([BINARY, "--quick", "S00"]).returncode, 0)

    def test_incomplete_evidence(self):
        lines = self.raw.splitlines()
        cases = [i for i, line in enumerate(lines) if line.startswith("work_caps_grouped_probability ")]
        probes = [i for i, line in enumerate(lines) if line.startswith("work_caps_grouped_probability_adjacent ")]
        for index, replacement in (
                (cases[1], lines[cases[0]]),
                (cases[0], lines[cases[0]].replace("seed=1", "seed=2")),
                (probes[1], lines[probes[0]]),
                (probes[0], "work_caps_demo_adjacent"),
                (probes[0], lines[probes[0]].replace("direct_stage=", "ignored=")),
                (probes[0], lines[probes[0]].replace("work_cap=", "work_cap=1 ignored="))):
            altered = lines.copy()
            altered[index] = replacement
            with self.subTest(index=index, line=replacement[:70]), self.assertRaises(ValueError):
                run.parse("\n".join(altered), self.expected, 1)
        # Losing an entire scale still leaves two valid scales and their probes.
        with self.assertRaises(ValueError):
            run.parse("\n".join(lines[:cases[-1] - 1]), self.expected, 1)
        with self.assertRaises(ValueError):
            run.parse("\n".join(lines[:probes[-1] - 1]), self.expected, 1)

    def test_output_limits_match_measured_size(self):
        for ident, old, new in (("S05", "output=interval:15", "output=interval:16"),
                                ("S45", "output_cap=15", "output_cap=16"),
                                ("S12", "output_pass_bytes=8 output_refusal_bytes=7",
                                 "output_pass_bytes=99 output_refusal_bytes=98")):
            with self.subTest(ident=ident):
                raw = subprocess.check_output([BINARY, "--quick", ident], text=True)
                expected = {ident: raw.splitlines()[0].split()[2]}
                run.parse(raw, expected, 1)
                self.assertIn(old, raw)
                with self.assertRaises(ValueError):
                    run.parse(raw.replace(old, new, 1), expected, 1)

    def test_inference_tree_jobs(self):
        slugs = {entry["id"]: entry["slug"] for entry in run.catalogue_entries()}
        for number, job in enumerate(("validate", "prepare", "condition", "statistics", "topk"), 51):
            ident = f"S{number}"
            with self.subTest(ident=ident):
                raw = subprocess.check_output([BINARY, "--quick", ident], text=True)
                result = run.parse(raw, {ident: slugs[ident]}, 1)[ident]
                self.assertEqual([row["axes"] for row in result["cases"]], [4, 6, 8])
                self.assertEqual(len(result["boundaries"]), 9)
                for row in result["cases"]:
                    self.assertEqual(row["implementation"], f"{ident}.inference.{job}.v1")
                    self.assertEqual(row["references"], ["specialized", "explicit"])
                    self.assertEqual(row["bags"], row["axes"] - 1)
                with self.assertRaises(ValueError):
                    run.parse(raw.replace("bags=3", "bags=9", 1), {ident: slugs[ident]}, 1)

    def test_repeated_message_queries(self):
        raw = subprocess.check_output([BINARY, "--full", "S52"], text=True)
        expected = {"S52": "reusable-junction-tree-messages"}
        parsed = run.parse(raw, expected, 3)["S52"]
        self.assertEqual({row["topology"] for row in parsed["cases"]}, {"chain", "star", "binary"})
        for field in ("topology", "query_count", "queries_direct_work", "setup_routed_us"):
            with self.subTest(field=field), self.assertRaises(ValueError):
                run.parse(raw.replace(field + "=", "omitted=", 1), expected, 3)
        probe = next(line for line in raw.splitlines() if "limit=work " in line)
        for invalid in (raw.replace("S52.inference.prepare.v1", "S52.inference.total.v1"),
                        raw.replace("work_caps_inference", "work_caps_other"),
                        raw.replace(probe, probe.replace("output_cap=72", "output_cap=71"))):
            with self.assertRaises(ValueError):
                run.parse(invalid, expected, 3)

    def test_compiled_jobs(self):
        slugs = {entry["id"]: entry["slug"] for entry in run.catalogue_entries()}
        for number, job in enumerate(("circuit.total", "frontier.compile", "zdd.union",
                                      "circuit.prepare", "add.sum"), 56):
            ident = f"S{number}"
            expected = {ident: slugs[ident]}
            with self.subTest(ident=ident):
                raw = subprocess.check_output([BINARY, "--quick", ident], text=True)
                result = run.parse(raw, expected, 1)[ident]
                sizes = [4, 6, 8, 10] if ident == "S58" else [4, 6, 8]
                self.assertEqual([row["axes"] for row in result["cases"]], sizes)
                self.assertEqual(len(result["boundaries"]), 3 * len(sizes))
                for row in result["cases"]:
                    self.assertEqual(row["implementation"], f"{ident}.{job}.v1")
                    self.assertEqual(row["references"], ["specialized", "explicit"])
                probe = next(line for line in raw.splitlines() if "limit=bytes " in line)
                for invalid in (raw.replace("depth=", "missing=", 1),
                                raw.replace(probe, probe.replace("depth=", "missing=")),
                                raw.replace(job + ".v1", "other.v1")):
                    with self.assertRaises(ValueError):
                        run.parse(invalid, expected, 1)

    def test_compiled_bit_costs(self):
        raw = subprocess.check_output([BINARY, "--full", "S59"], text=True)
        expected = {"S59": next(e["slug"] for e in run.catalogue_entries() if e["id"] == "S59")}
        rows = run.parse(raw, expected, 3)["S59"]["cases"]
        self.assertEqual({(row["seed"], row["actual_bits"] // row["axes"]) for row in rows},
                         {(1, 4), (2, 1), (3, 2)})
        for field in ("draws", "query_count", "setup_routed_work", "queries_direct_work",
                      "actual_bits", "expected_bits_upper",
                      "expected_bits_numerator", "expected_bits_denominator"):
            with self.subTest(field=field), self.assertRaises(ValueError):
                run.parse(raw.replace(field + "=", field + "=0 ignored=", 1), expected, 3)

    def test_scalar_observations(self):
        slugs = {e["id"]: e["slug"] for e in run.catalogue_entries()}
        for ident in run.REDUCTION_JOBS:
            expected = {ident: slugs[ident]}
            raw = subprocess.check_output([BINARY, "--quick", ident], text=True)
            with self.subTest(ident=ident):
                report = run.parse(raw, expected, 1)[ident]
                self.assertEqual(len(report["cases"]), 3)
                self.assertEqual(len(report["boundaries"]), 9)
                probe = next(line for line in raw.splitlines() if "limit=bytes " in line)
                for malformed in (raw.replace("answer=", "answer=999999 ignored=", 1),
                                  raw.replace(probe, probe.replace("answer=", "missing=")),
                                  raw.replace("implementation=", "missing=", 1)):
                    with self.assertRaises(ValueError):
                        run.parse(malformed, expected, 1)

    def test_full_json(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "result.json"
            subprocess.run([sys.executable, run.__file__, "--binary", BINARY,
                            "--full", "--specialist", "S02", "--json", path], check=True)
            report = json.loads(path.read_text(encoding="utf-8"))
            self.assertEqual(list(report["specialists"]), ["S02"])
            cases = report["specialists"]["S02"]["cases"]
            self.assertEqual({case["seed"] for case in cases}, {1, 2, 3})
            self.assertEqual(len(cases), 9)


if __name__ == "__main__":
    unittest.main()
