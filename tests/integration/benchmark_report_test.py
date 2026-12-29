"""Exercise real paired workloads and rejection of broken reports."""
import json
import re
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "benchmarks"))
import run
from reporting.grid import value as parse_value

BINARY = Path(sys.argv.pop(1)).resolve()


class ReportTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.raw = subprocess.check_output([BINARY, "--quick", "S05"], text=True)
        cls.expected = {"S05": "independent-parity-probability"}

    def test_portable_hex_fingerprint(self):
        self.assertEqual(parse_value("0x1.a000000000000p-02"), "0x1.ap-2")
        self.assertEqual(parse_value("-0x0.0000000000000p+0"), "-0x0p+0")
        self.assertNotEqual(parse_value("0x1.a000000000001p-2"), "0x1.ap-2")
        padded = re.sub(r"(0x[01]\.[0-9a-f]+)(?=p)", r"\g<1>0000", self.raw)
        self.assertNotEqual(padded, self.raw)
        run.parse(padded, self.expected, 1)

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


    def test_answer_route_phase_and_model(self):
        raw = subprocess.check_output([BINARY, "--quick", "S16"], text=True)
        for mutation in (re.sub(r" result=-?\d+", " result=9876543210", raw, count=1),
                         re.sub(r"^route=.*$", "", raw, flags=re.M),
                         re.sub(r" direct_sum_us=\S+", "", raw, count=1),
                         raw.replace("mesh.work.v1", "mesh.work.v2", 1)):
            self.assertNotEqual(raw, mutation)
            with self.assertRaises(ValueError):
                run.parse(mutation, {"S16": "repeated-product-factors"}, 1)

    def test_fixed_limits(self):
        from reporting.scaling import reach
        spec = next(s for s in run.catalogue_entries() if s["id"] == "S20")
        raw = subprocess.check_output([BINARY, "--capacity", "1", "1", "S20"], text=True)
        groups = run.parse(raw, {"S20": spec["slug"]}, 3, (1, 1))
        grid = reach(groups, {"S20": spec["sweep"]})
        self.assertTrue(all(r["largest_verified"] is None for r in grid["S20"]["series"]))
        with self.assertRaises(ValueError):
            run.parse(raw, {"S20": spec["slug"]}, 3, (2, 1))

    def test_complete_inventory(self):
        from inventory.catalogue import catalogue, registrations, resolve_operation
        self.assertEqual(len(catalogue()), 100)
        self.assertEqual(len(registrations()), 394)
        self.assertEqual(len(resolve_operation("S16.grouped.sum.v1", "S16")), 1)

    def test_raw_samples_and_atomic_failure(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "report.json"
            command = [sys.executable, run.__file__, "--binary", BINARY, "--json", path,
                       "--precise", "--operation", "S16.grouped.sum.v1"]
            subprocess.run(command, check=True)
            original = path.read_bytes()
            report = json.loads(original)
            self.assertEqual(report["selection"]["rows"], {"S16": [0, 1, 2]})
            data = report["instrumentation"]
            self.assertTrue(data["clock"]["precise"])
            self.assertTrue(data["metrics"])
            self.assertTrue(all(len(m["iterations"]) == 7 for m in data["metrics"]))
            from compare import read_report
            from inventory.catalogue import catalogue
            families = catalogue()
            read_report(path, families)
            for field in ("contract", "selection", "peak", "mode", "iterations"):
                altered = json.loads(original)
                first = altered["specialists"]["S16"]["cases"][0]
                metric = altered["instrumentation"]["metrics"][0]
                if field == "contract":
                    altered["contracts"]["S16"][0]["references"][0]["scope"] = "invalid"
                elif field == "selection":
                    altered["selection"]["rows"]["S16"].pop()
                elif field == "peak":
                    first["direct_peak_bytes"] = first["byte_cap"] + 1
                elif field == "mode":
                    metric["mode"] = "phase" if metric["mode"] == "batched" else "batched"
                else:
                    metric["iterations"][0] = 3
                path.write_text(json.dumps(altered))
                with self.subTest(field=field), self.assertRaises(ValueError):
                    read_report(path, families)
            path.write_bytes(original)
            raw = Path(directory) / "bad.jsonl"
            for mutation in (data["metrics"][:-1], data["metrics"] + data["metrics"][:1]):
                raw.write_text("".join(json.dumps(m) + "\n" for m in [data["clock"], *mutation]))
                with self.assertRaises(ValueError):
                    run.measurements(raw, report["specialists"], True)
            self.assertNotEqual(subprocess.run(command[:-1] + ["missing.pin"], stderr=subprocess.PIPE).returncode, 0)
            self.assertEqual(path.read_bytes(), original)

    def test_workflow_and_stress_oracles(self):
        from workflows.report import validate as workflow
        from stress.report import validate as stress
        for flag, validate in (("--workflows", workflow), ("--stress", stress)):
            raw = subprocess.check_output([BINARY, flag], text=True)
            self.assertTrue(validate(raw))
            with self.assertRaises(ValueError):
                validate("\n".join(raw.splitlines()[:-1]))


if __name__ == "__main__":
    unittest.main()
