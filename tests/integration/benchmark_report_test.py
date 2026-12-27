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
