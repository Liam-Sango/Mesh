"""Regression checks for the functional test evidence independent of timing."""

import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
from mesh_input_coverage import generated_checks, layouts, replay_order, transfer_signatures
from mesh_functional_grids import check_grid


class InputEvidenceTest(unittest.TestCase):
    def test_prioritization(self):
        features = {"b": {1, 2}, "a": {2, 3}, "c": {3}}
        self.assertEqual(replay_order(features), [{"ctest": "a", "additional": 2},
                                                  {"ctest": "b", "additional": 1}])

    def test_transfer_domains_and_witnesses(self):
        row = {"ctest": "test_a", "domain": 3, "extra_live_bytes": 32}
        memory = {"imports": {"selector": {"format": "fmt", "fixtures": [row]}},
                  "exports": {"target": {"fmt": [row]}}}
        before = transfer_signatures(memory)
        row["extra_live_bytes"] += 1
        self.assertEqual(before, transfer_signatures(memory))
        row["domain"] = 4
        for section in ("imports", "exports"):
            self.assertNotEqual(before[section], transfer_signatures(memory)[section])
        row.update(domain=3, ctest="test_b")
        self.assertNotEqual(before, transfer_signatures(memory))

    def test_layout_attribution(self):
        selectors = {"sample": {"descriptors": {"A": "a.h", "B": "b.h"}}}
        passed = {("7", "vt_layouts_test")}
        log = "7: mesh_layout sample A\n7: mesh_layout sample B\n"
        self.assertEqual(len(layouts(log, passed, selectors)), 2)
        for wrong in ("", log + log, log.replace("7:", "8:"), log.replace("B", "C")):
            with self.assertRaises(ValueError):
                layouts(wrong, passed, selectors)

    def test_layout_alias(self):
        key = "field.cp_or_tt@1"
        selectors = {key: {"descriptors": ["MeshStructuredFieldInput", "MeshStructuredVectorFieldInput"]}}
        passed = {("1", "vt_layouts_test")}
        log = (f"1: mesh_layout {key} MeshStructuredFieldInput\n"
               f"1: mesh_layout_alias {key} MeshStructuredVectorFieldInput {key}/vector-input")
        self.assertEqual(layouts(log, passed, selectors)[1]["via"], key + "/vector-input")
        with self.assertRaisesRegex(ValueError, "alias"):
            layouts(log.replace("/vector-input", "/other"), passed, selectors)

    def test_generated_minimums(self):
        def record(case, count):
            return {"oracle_receipts": [{"ctest": "vt_representations_test", "case": case, "checks": count}]}

        records = {"S42.piecewise.integral.q.v1": record("oriented-trapezoids", 60),
                   "S91.moments.get.v1": record("enumerated-affine-population", 180),
                   "S80.haar.point.v1": record("enumerated-subset-haar", 315)}
        self.assertEqual(sum(generated_checks(records).values()), 555)
        row = records["S80.haar.point.v1"]["oracle_receipts"][0]
        row["checks"] -= 1
        with self.assertRaisesRegex(ValueError, "reduced"):
            generated_checks(records)
        row.update(checks=315, ctest="other")
        with self.assertRaisesRegex(ValueError, "missing"):
            generated_checks(records)

    def test_report_path_collision_preserves_input(self):
        checker = Path(__file__).resolve().parents[2] / "tools/mesh_registration_checks.py"
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "input-coverage.json"
            path.write_text("preserve", encoding="utf-8")
            result = subprocess.run([sys.executable, checker, path, Path(tmp) / "log", "--require-inputs",
                                     "--require-oracles", "--matrix", Path(tmp) / "matrix.json"],
                                    capture_output=True, text=True)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("distinct paths", result.stderr)
            self.assertEqual(path.read_text(encoding="utf-8"), "preserve")

    def test_scale_and_call_pairing(self):
        routes = {"pin": {"operation": "op", "guarantee": "exact", "output": "result", "inputs": ["operand"]}}
        design = dict(axis="length", sizes=[1, 2, 4], method="sum", scope="all")
        lines = []
        for size, scale in zip(design["sizes"], ("small", "medium", "large")):
            ref = dict(pin="pin", scale=scale, size=size, method="sum", axis="length", scope="all")
            lines += [f"mesh_functional pin {scale} op result 3 0 operand 4", "mesh_reference " + json.dumps(ref)]
        log = "\n".join(lines)
        self.assertEqual(check_grid(log, routes, {"pin": design})["pin"]["sizes"], [1, 2, 4])
        with self.assertRaisesRegex(ValueError, "incorrect result format"):
            check_grid(log.replace("result", "wrong"), routes, {"pin": design})
        for wrong in (lines[:-1], lines[1:], lines * 2, lines[::-1]):
            with self.assertRaises(ValueError):
                check_grid("\n".join(wrong), routes, {"pin": design})
        for previous, replacement in (("op result", "other result"), ("3 0", "3 1"),
                                      ("result", "other"), ("operand", "another"), ('"size": 2', '"size": 3')):
            with self.assertRaises(ValueError):
                check_grid(log.replace(previous, replacement, 1), routes, {"pin": design})


if __name__ == "__main__":
    unittest.main()
