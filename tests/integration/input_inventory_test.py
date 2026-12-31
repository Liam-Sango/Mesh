"""Exercise the public-input crosswalk without assuming a specific build ABI."""
from pathlib import Path
import sys
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
import mesh_input_inventory as inventory
from mesh_manual import import_descriptors
from mesh_registration_checks import CANONICAL_IMPORT_FORMATS, REQUIRED_EXPORT_FORMATS


class InputInventoryTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.headers, cls.api = inventory.header_inventory()
        descriptors = import_descriptors(inventory.REFERENCE_CASES)
        cls.imports = {selector: {"format": CANONICAL_IMPORT_FORMATS.get(selector, selector.split("/")[0]),
                                  "fixtures": [{}]}
                       for selector in descriptors}

    def test_header_and_descriptor_baseline(self):
        self.assertEqual(len(self.headers), 51)
        self.assertEqual(len(self.api), 190)
        self.assertEqual(self.api["mesh_plan_run"]["section"], "facade")
        self.assertEqual(self.api["mesh_graph_dag"]["section"], "adapters")
        self.assertIn("MeshOperationRegistration", self.headers["mesh/mesh_extension.h"])
        selectors = inventory.selector_inventory(self.headers, self.imports)
        self.assertEqual(len(selectors), 97)
        self.assertEqual(sum(len(row["descriptors"]) for row in selectors.values()), 105)
        self.assertEqual(len({row["format"] for row in selectors.values()}), 82)
        self.assertEqual(selectors["linear.csc@1"]["format"], "linear.csr@1")
        self.assertEqual(selectors["scalar.i64@1"]["descriptors"], {"int64_t": "stdint.h"})
        cp = selectors["function.cp@1"]
        self.assertEqual(set(cp["descriptors"]), {"MeshCpInput", "MeshCpI64Input"})
        self.assertEqual(cp["fixtures"], 1)

    def test_selector_drift(self):
        key = "linear.csc@1"
        with self.assertRaisesRegex(ValueError, "selector mismatch"):
            inventory.selector_inventory(self.headers, {k: v for k, v in self.imports.items() if k != key})
        with self.assertRaisesRegex(ValueError, "Undeclared descriptor"):
            inventory.selector_inventory({}, self.imports)
        for change in ({"format": key}, {"fixtures": []}):
            with self.subTest(change=change), self.assertRaisesRegex(ValueError, "import replay"):
                inventory.selector_inventory(self.headers, {**self.imports, key: {**self.imports[key], **change}})

    def test_route_connections_and_availability(self):
        # Use all pins with synthetic links and example owners to isolate
        # the distinction between producer-only inputs and public imports.
        routes = {case["pin"]: owner for owner, case in inventory.REFERENCE_CASES.items()}
        keys = [*inventory.NO_ATTRIBUTES, *(pin for pins in inventory.ATTRIBUTE_ROUTES.values() for pin in pins)]
        records = {pin: {"specialist": routes.get(pin, "core"), "operation": "example",
                         "inputs": "vector.number@1", "output": "scalar.i64@1",
                         "status": "available", "reason": None, "guarantee": "exact"}
                   for pin in keys}
        producer, consumer = keys[:2]
        records[producer]["output"] = "intermediate@1"
        records[consumer].update(inputs="intermediate@1,vector.number@1,intermediate@1",
                                 status="unavailable", reason="fp-environment", guarantee="enclosed")
        exports = {key: {source: [{}] for source in sources} for key, sources in REQUIRED_EXPORT_FORMATS.items()}
        with patch.object(inventory, "header_inventory", return_value=(self.headers, self.api)):
            report = inventory.build_inventory(records, self.imports, exports)
            self.assertEqual(report["counts"]["registrations"], 394)
            self.assertEqual(report["counts"]["specialists"], 100)
            self.assertEqual(report["counts"]["request_schemas"], 106)
            self.assertEqual(report["formats"]["intermediate@1"], {
                "consumers": [consumer], "nominal_producers": [producer], "selectors": [], "export_targets": []})
            route = report["registrations"][consumer]
            self.assertEqual(route["inputs"], ["intermediate@1", "vector.number@1", "intermediate@1"])
            self.assertEqual(route["status"], "unavailable")
            self.assertEqual(route["reason"], "fp-environment")
            with self.assertRaisesRegex(ValueError, "Export targets"):
                inventory.build_inventory(records, self.imports, {})
            with self.assertRaisesRegex(ValueError, "Request schema"):
                inventory.build_inventory({}, self.imports, exports)
            records[producer]["output"] = "other@1"
            with self.assertRaisesRegex(ValueError, "No known input source"):
                inventory.build_inventory(records, self.imports, exports)


if __name__ == "__main__":
    unittest.main()
