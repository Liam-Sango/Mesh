"""Exercise the native physical controls without making performance assertions."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "benchmarks"))
from registrations import physical
from registrations.isolation import read_timed_windows
from reporting.evidence import native_environment

BINARY = Path(sys.argv.pop(1)).resolve() if len(sys.argv) > 1 and not sys.argv[1].startswith("-") else None


@unittest.skipIf(BINARY is None, "native paired control path not supplied")
class NativePhysicalTest(unittest.TestCase):
    def test_diagnostic_receipts_and_windows(self):
        with tempfile.TemporaryDirectory() as directory:
            for workload in physical.WORKLOADS:
                for factor in physical.FACTORS:
                    with self.subTest(workload=workload, factor=factor):
                        windows = Path(directory) / f"{workload}-{factor}.windows"
                        result = subprocess.run(
                            physical.command(BINARY, workload, factor, "diagnostic"),
                            env=native_environment(MESH_BENCH_WINDOWS=str(windows)),
                            capture_output=True, text=True, timeout=30)
                        self.assertEqual(result.returncode, 0, result.stderr)
                        raw = json.loads(result.stdout)
                        physical.validate_capture(raw, workload, factor, "diagnostic")
                        record = {}
                        read_timed_windows(windows, record)
                        self.assertEqual(record.get("timed_windows"), physical.timed_windows(raw))

    def test_invalid_design_rejected_before_capture(self):
        for arguments in (
            ("unknown", "1000000", "32", "100"),
            ("arithmetic", "1000001", "32", "100"),
            ("arithmetic", "1000000", "31", "100"),
            ("arithmetic", "1000000", "258", "100"),
            ("arithmetic", "1000000", "32", "101"),
            ("arithmetic", "1000000", "32", "105", "105"),
        ):
            with self.subTest(arguments=arguments):
                result = subprocess.run([BINARY, "--series", *arguments], env=native_environment(),
                                        capture_output=True, text=True, timeout=5)
                self.assertEqual(result.returncode, 2, result.stderr)
                self.assertEqual(result.stdout, "")
                self.assertIn("paired control:", result.stderr)


if __name__ == "__main__":
    unittest.main()
