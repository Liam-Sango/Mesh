# Build and install Mesh

Mesh is a C11 library. The commands below assume a Unix-like shell and run from the source root. You need a C11 compiler and either GNU Make with an archiver or CMake 3.20 or later. The Make test target requires Python 3.10 or later. CMake discovers Python and a C++ compiler for additional checks when available. A consumer linking the installed library does not need Python.

## Choose a build

Use **Make** for a local static archive. The default target builds the library alone.

```sh
make -j1
make -j1 test
make install PREFIX="$PWD/build/mesh-prefix"
```

The archive is `build/make/lib/libmesh.a`. The prefix receives `include/mesh/`, `lib/libmesh.a`, `lib/pkgconfig/mesh.pc`, example sources, the license and the full release identifier in `share/doc/Mesh/VERSION`. Use a new `BUILD_DIR` when changing compiler flags. Keep the strict floating-point options in the Makefile.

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

CMake installs the C headers, exported `Mesh::mesh` target, `mesh.pc` below the library directory, example sources and Markdown manual. [Build an offline HTML edition](../development/documentation.md) separately.

## Build or use a binary archive

Use the release archive for your platform, architecture and toolchain. Extract it and pass the directory inside the archive as `CMAKE_PREFIX_PATH` when configuring an application. The extract can be moved as a unit.

Build a static development archive from a checkout with CPack.

```sh
cmake -S . -B build/package -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF -DMESH_BUILD_EXAMPLES=OFF
cmake --build build/package --config Release --parallel 1
cpack --config build/package/CPackConfig.cmake -C Release -B build/packages
```

The local archive name uses the full version from `VERSION`. This checkout
produces `Mesh-1.0.0-rc.2-linux.tar.gz`, `Mesh-1.0.0-rc.2-macos.tar.gz`
or `Mesh-1.0.0-rc.2-windows.zip` by default. Select the archive format with
`-G TGZ` or `-G ZIP`. Add `-D CPACK_PACKAGE_FILE_NAME=Mesh-1.0.0-rc.2-linux-x86_64`
to the CPack invocation to name an architecture-specific archive. The CMake
package and pkg-config module report the numeric version `1.0.0`.
The published [RC.1 archives](https://github.com/Liam-Sango/Mesh/releases/tag/v1.0.0-rc.1)
come from the RC.1 tag.

## Use the local vcpkg overlay

Run the install from the Mesh checkout with vcpkg on your path.

```sh
vcpkg install mesh --binarysource=clear --overlay-ports="$PWD/packaging/vcpkg/ports"
```

Use a fresh vcpkg installation tree or remove the old Mesh package before rebuilding. The overlay builds sources outside the port directory, so changes in this checkout can leave cached or installed packages stale. The command disables binary cache reuse for this run. To choose a target architecture or linkage, specify a triplet, for example `mesh:x64-windows-static` in place of `mesh`. Configure your CMake application with `-DCMAKE_TOOLCHAIN_FILE=/path/to/vcpkg/scripts/buildsystems/vcpkg.cmake` and the matching `VCPKG_TARGET_TRIPLET`.

## Use the local Conan 2 recipe

With Conan 2 and a configured default profile, create the package from the Mesh checkout.

```sh
conan create packaging/conan -s build_type=Release
```

In a separate CMake application, add a `conanfile.txt` with the dependency and generators below. Use the full version from `VERSION` in the checkout you packaged.

```ini
[requires]
mesh/1.0.0-rc.2

[generators]
CMakeDeps
CMakeToolchain
```

```sh
conan install . -of build/conan -s build_type=Release
cmake -S . -B build/app -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE="$PWD/build/conan/conan_toolchain.cmake"
cmake --build build/app --config Release
```

Both commands use the current Conan profile. If you select a different profile or build type when creating Mesh, use matching settings when installing it for the application.

[Run the first calculation](first-calculation.md) · [Link an existing project](integration.md)

Check [platforms and toolchains](platforms.md) for the verification scope and floating-point requirements.
