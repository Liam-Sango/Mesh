"""Configure, build, run and install an application that embeds Mesh."""

import argparse
import json
from pathlib import Path
import shutil
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[2]
HOST = """\
cmake_minimum_required(VERSION 3.20)
project(MeshEmbeddingHost LANGUAGES C)
get_property(multi_config GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
if(multi_config)
    if(NOT host_config IN_LIST CMAKE_CONFIGURATION_TYPES)
        message(FATAL_ERROR "Unavailable build configuration: ${host_config}")
    endif()
else()
    set(CMAKE_BUILD_TYPE "${host_config}")
endif()
include(CTest)

# Keep both runtime targets together, including the DLL on Windows.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
set(MESH_BUILD_EXAMPLES ON)
set(MESH_BUILD_BENCHMARKS ON)
set(MESH_CHECK_REGISTRATIONS ON)
add_subdirectory("${mesh_source}" mesh)

get_property(mesh_targets DIRECTORY "${mesh_source}" PROPERTY BUILDSYSTEM_TARGETS)
if(NOT mesh_targets STREQUAL "mesh" OR TARGET mesh_examples)
    message(FATAL_ERROR "Embedding enabled Mesh development targets: ${mesh_targets}")
endif()
get_target_property(mesh_type Mesh::mesh TYPE)
if(NOT mesh_type STREQUAL expected_mesh_type)
    message(FATAL_ERROR "Embedded Mesh has type ${mesh_type}, expected ${expected_mesh_type}")
endif()

add_executable(host_app main.c)
target_link_libraries(host_app PRIVATE Mesh::mesh)
add_test(NAME host_example COMMAND host_app)
install(FILES main.c DESTINATION share RENAME host-marker)
"""


def verify(config, shared):
    with tempfile.TemporaryDirectory(prefix="mesh embedding ") as directory:
        workspace = Path(directory)
        source = workspace / "host"
        build = workspace / "build"
        prefix = workspace / "install"
        source.mkdir()
        (source / "CMakeLists.txt").write_text(HOST, encoding="utf-8")
        shutil.copyfile(ROOT / "examples/getting_started/vector_quickstart.c", source / "main.c")
        expected_type = "SHARED_LIBRARY" if shared == "ON" else "STATIC_LIBRARY"
        subprocess.run(
            ["cmake", "-S", source, "-B", build, "-DBUILD_TESTING=ON",
             f"-Dhost_config={config}", f"-DBUILD_SHARED_LIBS={shared}",
             f"-Dmesh_source={ROOT}", f"-Dexpected_mesh_type={expected_type}"],
            check=True,
        )
        subprocess.run(["cmake", "--build", build, "--config", config, "--parallel", "2"],
                       check=True)
        ctest = ["ctest", "--test-dir", build, "-C", config]
        graph = json.loads(subprocess.check_output([*ctest, "--show-only=json-v1"]))
        tests = [test["name"] for test in graph["tests"]]
        if tests != ["host_example"]:
            raise ValueError(f"Expected only the host test, found {tests}")
        subprocess.run([*ctest, "--output-on-failure"], check=True)
        subprocess.run(
            ["cmake", "--install", build, "--config", config, "--prefix", prefix],
            check=True,
        )
        installed = sorted(path.relative_to(prefix).as_posix()
                           for path in prefix.rglob("*") if not path.is_dir())
        if installed != ["share/host-marker"]:
            raise ValueError(f"Expected only the host install, found {installed}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--config", default="Release")
    parser.add_argument("--shared", choices=("OFF", "ON"), default="OFF")
    args = parser.parse_args()
    verify(args.config, args.shared)


if __name__ == "__main__":
    main()
