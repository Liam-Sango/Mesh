"""Focused CTest runs for configurations with distinct platform requirements."""

import argparse
import os
from pathlib import Path
import re
import sys

from run_test_profile import ROOT, run

THREADS = ("portability_test", "plan_reuse_stress_test")
LIFECYCLE = ("registry_examples", "context_test", "adapters_test", "extension_test",
             "api_planner_test", "implicit_pipeline_test", "api_resource_test")
STRICT = LIFECYCLE + THREADS + ("core_test", "factor_graph_test", "dag_test", "circuit_test",
                                "vt_layouts_test", "vt_representations_test", "vt_plan_composition_test")
CASES = {"thread": THREADS, "memory": LIFECYCLE, "strict32": STRICT,
         "windows-address": LIFECYCLE + THREADS}


def settings(profile):
    if profile == "windows-address":
        if sys.platform != "win32":
            raise SystemExit("windows-address needs an x64 MSVC developer environment")
        # Release omits MSVC's incompatible debug runtime checks.
        return ["-DCMAKE_C_FLAGS=/fsanitize=address", "-DCMAKE_EXE_LINKER_FLAGS=/INCREMENTAL:NO"]
    if not sys.platform.startswith("linux"):
        raise SystemExit(f"{profile} needs Linux")
    if profile == "strict32":
        flags = "-m32 -msse2 -mfpmath=sse -malign-double -fsanitize=alignment -fsanitize-undefined-trap-on-error"
        return [f"-DCMAKE_C_FLAGS={flags}", "-DCMAKE_EXE_LINKER_FLAGS=-m32"]
    if profile == "thread":
        os.environ["TSAN_OPTIONS"] = "halt_on_error=1"
        flags = "-fsanitize=thread"
    else:
        os.environ["MSAN_OPTIONS"] = "halt_on_error=1"
        flags = "-fsanitize=memory -fsanitize-memory-track-origins=2"
    return [f"-DCMAKE_C_FLAGS={flags} -fno-omit-frame-pointer -fPIE",
            f"-DCMAKE_EXE_LINKER_FLAGS={flags} -pie"]


def verify_selection(log, cases):
    passed = re.findall(r"(?m)\bTest\s+#\s*\d+:\s+(\S+)\s+\.+\s+Passed\b", log)
    if sorted(passed) != sorted(cases):
        raise ValueError(f"Expected {cases}, observed passing tests {passed}")
    if "registry_examples" in cases and "100 specialist contracts passed independent checks" not in log:
        raise ValueError("Incomplete specialist reference corpus")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("profile", choices=CASES)
    parser.add_argument("build", type=Path)
    args = parser.parse_args()
    profile, build = args.profile, args.build.resolve()
    flags = settings(profile)
    build.mkdir(parents=True, exist_ok=True)
    marker = build / "mesh-verification-profile.txt"
    if marker.exists() and marker.read_text().strip() != profile:
        parser.error("use a separate build directory for each verification profile")
    if not marker.exists() and (build / "CMakeCache.txt").exists():
        parser.error("use a fresh verification build directory")
    marker.write_text(profile + "\n", encoding="utf-8")
    log = build / "verification.log"
    log.unlink(missing_ok=True)
    config = "Release" if profile == "windows-address" else "RelWithDebInfo"
    # These are C-only targets. In particular, the x86 job does not require
    # a second multilib toolchain just to probe optional C++ header tests.
    run("cmake", "-S", ROOT, "-B", build, "-DCMAKE_CXX_COMPILER=NOTFOUND",
        "-DBUILD_TESTING=ON", "-DBUILD_SHARED_LIBS=OFF",
        "-DMESH_BUILD_EXAMPLES=OFF", "-DMESH_CHECK_REGISTRATIONS=OFF",
        f"-DCMAKE_BUILD_TYPE={config}", *flags)
    cases = CASES[profile]
    targets = ["mesh_registry_examples" if case == "registry_examples" else case for case in cases]
    run("cmake", "--build", build, "--config", config, "-j1", "--target", *targets)
    run("ctest", "--test-dir", build, "-C", config, "-j1", "-V", "--no-tests=error",
        "-R", "^(" + "|".join(cases) + ")$", output=log)
    verify_selection(log.read_text(encoding="utf-8", errors="replace"), cases)
    print(f"{profile} passed {len(cases)} focused tests. Log at {log}")


if __name__ == "__main__":
    main()
