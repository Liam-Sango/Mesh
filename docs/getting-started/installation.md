# Build and install Mesh

Mesh is a C11 library. The commands below assume a Unix-like shell and run from the source root. You need a C11 compiler and either Make with an archiver or CMake 3.20 or later. The Make test target requires Python 3.10 or later. CMake discovers Python and a C++ compiler for additional checks when available. A consumer linking the installed library does not need Python.

## Choose a build

Use **Make** for a local static archive. The default target builds the library alone.

```sh
make -j1
make -j1 test
make install PREFIX="$PWD/build/mesh-prefix"
```

The archive is `build/make/lib/libmesh.a`. The prefix receives `include/mesh/`, `lib/libmesh.a`, example sources and the notice. Use a new `BUILD_DIR` when changing compiler flags. Keep the strict floating-point options in the Makefile.

Use **CMake** for an installed package, a shared library or integration into a larger build.

```sh
cmake -S . -B build/cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build/cmake --parallel 1
ctest --test-dir build/cmake -j1 --output-on-failure
cmake --install build/cmake --prefix "$PWD/build/mesh-prefix"
```

For a multi-configuration generator, select `--config Release` when building and installing, and `-C Release` when testing. Install into a fresh prefix when switching between static and shared builds.

| CMake setting | Effect |
| --- | --- |
| `BUILD_SHARED_LIBS=ON` | Build the shared library. Arrange runtime loader paths on the host. |
| `BUILD_TESTING=OFF` | Omit tests. Example builds default to off in a new configuration. |
| `MESH_BUILD_EXAMPLES=ON` | Build the [runnable clients](../tutorials/examples.md) independently of the test setting. The initial default follows `BUILD_TESTING`. |
| `MESH_BUILD_BENCHMARKS=ON` | Build the optional comparative runner. |
| `MESH_CHECK_REGISTRATIONS=ON` | Replay registrations in the test build. |
| `MESH_WARNINGS_AS_ERRORS=ON` | Reject compiler warnings. |
| `MESH_SANITIZE=ON` | Enable address and undefined behavior checks on supported toolchains. |

CMake installs the C headers, exported `Mesh::mesh` target, example sources and Markdown manual. [Build an offline HTML edition](../development/documentation.md) separately.

[Run the first calculation](first-calculation.md) · [Link an existing project](integration.md)

Check [platforms and toolchains](platforms.md) for the verification scope and floating-point requirements.
