"""Release identity and the proposed 1.x interface inventory."""
from pathlib import Path
import shutil
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
sys.path.insert(0, str(ROOT / "tests/compatibility"))
from mesh_version import check_metadata, metadata, parse_version, read_version
from public_compatibility_test import check, frozen_contract


class ReleaseIdentity(unittest.TestCase):
    def test_current_tree(self):
        check_metadata(ROOT)

    def test_supported_releases(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            for name in metadata(ROOT):
                (root / name).parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(ROOT / name, root / name)
            for version in ("1.0.0-rc.1", "1.0.0-rc.2", "1.0.0", "1.0.1", "1.1.0"):
                with self.subTest(version=version):
                    (root / "VERSION").write_text(version + "\n", encoding="utf-8")
                    numeric, distribution = parse_version(read_version(root))
                    self.assertEqual(numeric, version.split("-")[0])
                    self.assertEqual(distribution, "prerelease" if "-" in version else "stable")
                    check_metadata(root, write=True)
                    check_metadata(root)
                    self.assertIn(f'version: {version}\n', (root / "CITATION.cff").read_text())
                    self.assertIn(f'MESH_VERSION_STRING "{numeric}"',
                                  (root / "include/mesh/mesh.h").read_text(encoding="utf-8"))
            for name in metadata(root):
                file = root / name
                text = file.read_text(encoding="utf-8")
                file.write_text(text.replace("1.1.0", "1.1.1"), encoding="utf-8")
                with self.assertRaises(ValueError):
                    check_metadata(root)
                file.write_text(text, encoding="utf-8")

    def test_invalid_versions(self):
        for version in ("v1.0.0", "1.0", "01.0.0", "1.0.0-rc.0", "1.0.0-rc.01",
                        "1.0.0-rc", "1.0.0\n1.0.1", "1.0.1+local"):
            with self.subTest(version=version), self.assertRaises(ValueError):
                parse_version(version)

    def test_unclassified_changes(self):
        expected = {"headers": {}, "routes": {}, "families": []}
        headers = {"mesh/new.h": "  MESH_PUBLIC int mesh_new(void);\n#define MESH_NEW(x) (x)"}
        dump = "@@ S101\nS101 S101.x.v1 x a -> b exact status=available contract=x"
        self.assertEqual(len(list(check(expected, headers, dump))), 4)
        frozen = frozen_contract()
        self.assertEqual(len(frozen["routes"]), 394)
        self.assertIn("mesh_context_create_v2", frozen["headers"]["mesh/mesh.h"])


if __name__ == "__main__":
    unittest.main()
