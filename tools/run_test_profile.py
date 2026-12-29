"""Build and run a serial, registration-checked developer test profile."""

import argparse
import os
from pathlib import Path
import subprocess
import sys

if sys.version_info < (3, 10):
    raise SystemExit("Mesh development tools require Python 3.10 or later.")

ROOT = Path(__file__).resolve().parents[1]


def run(*args, output=None):
    print("+", *args, flush=True)
    if output is None:
        subprocess.run(args, cwd=ROOT, check=True)
        return
    with output.open("wb") as log:
        result = subprocess.run(args, cwd=ROOT, stdout=log, stderr=subprocess.STDOUT)
    if result.returncode:
        print(output.read_text(errors="replace")[-4000:], file=sys.stderr)
        raise SystemExit(f"Failed, see {output}")


def coverage(build):
    # Keep reports for different translation units separate. gcov emits a
    # report for each included header, potentially sharing the same name.
    directory = build / "coverage"
    sources = (ROOT / "cmake/library.sources").read_text(encoding="utf-8").split()
    objects = [build / "CMakeFiles/mesh.dir" / (source + ".gcno") for source in sources]
    missing = [str(obj) for obj in objects if not obj.is_file()]
    if missing:
        raise SystemExit(f"Missing instrumented library objects. Use GCC and a single-config generator: {missing}")
    for old in directory.rglob("*.gcov"):
        old.unlink()
    with (build / "coverage.txt").open("w", encoding="utf-8") as summary:
        for obj in objects:
            dest = directory / obj.relative_to(build / "CMakeFiles/mesh.dir").with_suffix("")
            dest.mkdir(parents=True, exist_ok=True)
            subprocess.run(["gcov", "-b", "-c", "-p", obj], cwd=dest, stdout=summary, check=True)
    print("Line and branch reports:", directory, build / "coverage.txt")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("profile", choices=("full", "sanitize", "coverage"))
    parser.add_argument("build", type=Path)
    args = parser.parse_args()
    build = args.build.resolve()
    config = "Release" if args.profile == "full" else "Debug"
    options = ["-DBUILD_TESTING=ON", "-DMESH_CHECK_REGISTRATIONS=ON", "-DMESH_WARNINGS_AS_ERRORS=ON",
               "-DMESH_BUILD_BENCHMARKS=ON", f"-DCMAKE_BUILD_TYPE={config}",
               "-DMESH_SANITIZE=" + ("ON" if args.profile == "sanitize" else "OFF"),
               "-DMESH_COVERAGE=" + ("ON" if args.profile == "coverage" else "OFF")]
    if args.profile == "sanitize":
        os.environ.setdefault("ASAN_OPTIONS", "detect_leaks=1:halt_on_error=1")
        os.environ.setdefault("UBSAN_OPTIONS", "halt_on_error=1")
        if sys.platform.startswith("linux"):
            options.extend(["-DCMAKE_C_FLAGS=-fno-pie", "-DCMAKE_CXX_FLAGS=-fno-pie",
                            "-DCMAKE_EXE_LINKER_FLAGS=-no-pie"])
    run("cmake", "-S", ROOT, "-B", build, *options)
    run("cmake", "--build", build, "--config", config, "-j1")
    if args.profile == "coverage":
        # Rebuilt test executables also emit counters. A stale checksum
        # diagnostic can interrupt a replay receipt in CTest's merged output.
        for data in (build / "CMakeFiles").rglob("*.gcda"):
            data.unlink()
    registry = build / "registry.txt"
    replay = build / "replay.txt"
    binary = "mesh_registry_dump" + (".exe" if os.name == "nt" else "")
    dump = build / binary
    if not dump.exists():
        dump = build / config / binary
    run(dump, output=registry)
    run("ctest", "--test-dir", build, "-C", config, "-j1", "-V", "--no-tests=error", output=replay)
    run(sys.executable, "tools/mesh_registration_checks.py", registry, replay,
        "--require-oracles", "--matrix", build / "matrix.json")
    if args.profile == "coverage":
        coverage(build)


if __name__ == "__main__":
    main()
