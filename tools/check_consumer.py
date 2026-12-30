#!/usr/bin/env python3
"""Run a consumer linked to the RC1 shared library against RC1 and a candidate."""

import argparse
import os
from pathlib import Path
import shlex
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parents[1]
TAG = "v1.0.0-rc.1"
RC1 = "88bfa78bb8c8383449b572c5ae69deedebfd527b"
SONAME = "libmesh.so.1"


def run(*args, **kwargs):
    return subprocess.run(args, check=True, **kwargs)


def build_rc1(work: Path) -> tuple[Path, Path]:
    try:
        tag_commit = run("git", "rev-parse", "--verify", f"{TAG}^{{commit}}",
                         cwd=ROOT, capture_output=True, text=True).stdout.strip()
    except subprocess.CalledProcessError as error:
        raise ValueError(f"Local tag {TAG} is required. Use a checkout with release tags.") from error
    if tag_commit != RC1:
        raise ValueError(f"Local tag {TAG} resolves to {tag_commit}, expected {RC1}")

    source = work / "rc1-source"
    source.mkdir()
    archive = work / "rc1.tar"
    run("git", "archive", "--format=tar", "-o", archive, RC1, cwd=ROOT)
    run("tar", "-xf", archive, "-C", source)

    build = work / "rc1-build"
    run("cmake", "-S", source, "-B", build, "-DBUILD_SHARED_LIBS=ON",
        "-DBUILD_TESTING=OFF", "-DMESH_BUILD_EXAMPLES=OFF")
    run("cmake", "--build", build, "--target", "mesh", "--parallel", "1")
    return source, build


def run_consumer(executable: Path, library_dir: Path, description: str) -> None:
    env = os.environ.copy()
    for key in ("LD_AUDIT", "LD_PRELOAD", "LD_TRACE_LOADED_OBJECTS"):
        env.pop(key, None)
    env["LD_LIBRARY_PATH"] = str(library_dir)
    trace = run(executable, env={**env, "LD_TRACE_LOADED_OBJECTS": "1"},
                capture_output=True, text=True).stdout
    expected = (library_dir / SONAME).resolve(strict=True)
    for line in trace.splitlines():
        name, _, location = line.strip().partition(" => ")
        resolved, _, _ = location.rpartition(" (")
        if name == SONAME and Path(resolved).is_absolute() and Path(resolved).resolve() == expected:
            break
    else:
        raise ValueError(f"The loader did not select {expected}:\n{trace}")

    print(f"Running the RC1-linked consumer against {description} ({expected})", flush=True)
    run(executable, env=env)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--current-build-dir", type=Path, required=True,
                        help=f"current non-sanitized shared CMake build directory containing {SONAME}")
    args = parser.parse_args()
    if not sys.platform.startswith("linux"):
        parser.error("this consumer check requires Linux")
    current = args.current_build_dir.resolve()
    if not (current / SONAME).is_file():
        parser.error(f"missing {current / SONAME}; build Mesh with BUILD_SHARED_LIBS=ON")

    with tempfile.TemporaryDirectory(prefix="mesh-rc1-consumer-") as directory:
        work = Path(directory)
        source, build = build_rc1(work)
        executable = work / "consumer"
        compiler = shlex.split(os.environ.get("CC", "cc"))
        run(*compiler, "-std=c11", "-Wall", "-Wextra", "-Werror", "-pedantic",
            "-DMESH_SHARED", "-I", source / "include",
            ROOT / "tests" / "compatibility" / "consumer_rc1.c",
            build / SONAME, "-Wl,-z,now", "-o", executable)
        run_consumer(executable, build, TAG)
        run_consumer(executable, current, "the candidate")


if __name__ == "__main__":
    try:
        main()
    except (OSError, subprocess.CalledProcessError, ValueError) as error:
        sys.exit(f"RC1 consumer check failed: {error}")
