"""Build and run a serial, registration-checked developer test profile."""

import argparse
import json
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


def source_counts(report):
    """Read gcov source rows only, excluding branch, call and header rows."""
    lines = executed = 0
    for row in report.splitlines():
        fields = row.split(":", 2)
        if len(fields) != 3 or not fields[1].strip().isdigit():
            continue
        count = fields[0].strip().rstrip("*")
        if count == "-":
            continue
        if count.isdigit():
            executed += int(count) > 0
        elif count not in ("#####", "====="):
            raise ValueError(f"Unexpected gcov counter {count!r}")
        lines += 1
    return {"executable_lines": lines, "executed_lines": executed}


def specialist_coverage(build, directory):
    """Join primary translation units to registry owners, without assigning
    shared module execution to individual pins."""
    from mesh_inventory import catalogue_entries

    matrix = json.loads((build / "matrix.json").read_text(encoding="utf-8"))
    owners = matrix["specialist_memory_coverage"]
    records = {}
    for entry in catalogue_entries():
        ident = entry["id"]
        source = Path("src/specialists") / entry["kernel"]
        reports = list((directory / source).glob("*" + source.name + ".gcov"))
        if len(reports) != 1:
            raise ValueError(f"Expected one primary coverage report for {source}")
        counts = source_counts(reports[0].read_text(encoding="utf-8"))
        pins = owners[ident]["verified"]
        if pins and not counts["executed_lines"]:
            raise ValueError(f"{ident} has registration receipts but no primary source execution")
        records[ident] = dict(source=source.as_posix(), **counts, **owners[ident])
    if set(records) != set(owners):
        raise ValueError("Specialist source and replay inventories disagree")
    report = {"schema_version": 1, "specialists": records, "core": matrix["core_memory_coverage"]}
    (build / "specialist-coverage.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(f"Matched {len(records)} specialist sources to registration coverage.")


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
    specialist_coverage(build, directory)
    print("Line and branch reports:", directory, build / "coverage.txt")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("profile", choices=("inputs", "full", "sanitize", "optimized", "coverage"))
    parser.add_argument("build", type=Path)
    args = parser.parse_args()
    build = args.build.resolve()
    instrumented = args.profile in ("sanitize", "optimized")
    config = {"full": "Release", "optimized": "RelWithDebInfo"}.get(args.profile, "Debug")
    options = ["-DBUILD_TESTING=ON", "-DMESH_CHECK_REGISTRATIONS=ON", "-DMESH_WARNINGS_AS_ERRORS=ON",
               "-DMESH_BUILD_BENCHMARKS=" + ("OFF" if args.profile == "optimized" else "ON"),
               f"-DCMAKE_BUILD_TYPE={config}",
               "-DMESH_SANITIZE=" + ("ON" if instrumented else "OFF"),
               "-DMESH_COVERAGE=" + ("ON" if args.profile == "coverage" else "OFF")]
    if instrumented:
        # Retain local diagnostic preferences but keep failures fatal even
        # when the caller already supplied sanitizer options.
        for key, required in (("ASAN_OPTIONS", "detect_leaks=1:halt_on_error=1"),
                              ("UBSAN_OPTIONS", "halt_on_error=1")):
            os.environ[key] = ":".join(filter(None, (os.environ.get(key), required)))
        if sys.platform.startswith("linux"):
            options.extend(["-DCMAKE_C_FLAGS=-fno-pie", "-DCMAKE_CXX_FLAGS=-fno-pie",
                            "-DCMAKE_EXE_LINKER_FLAGS=-no-pie"])
    # Never leave a previous profile's receipts beside a newer replay log.
    for name in ("input-coverage.json", "input-coverage.md", "input-grids.json",
                 "matrix.json", "specialist-coverage.json", "memory-coverage.json", "memory-coverage.md"):
        (build / name).unlink(missing_ok=True)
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
    checks = ["--require-oracles", "--require-inputs"]
    if instrumented:
        checks.append("--require-sanitizers")
    run(sys.executable, "tools/mesh_registration_checks.py", registry, replay,
        *checks, "--matrix", build / "matrix.json")
    if args.profile == "inputs":
        run("cmake", "--build", build, "--config", config, "-j1", "--target", "mesh_functional_grids")
        run(sys.executable, "tools/mesh_functional_grids.py", build, "--config", config)
    if args.profile == "coverage":
        coverage(build)


if __name__ == "__main__":
    main()
