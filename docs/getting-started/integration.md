# Link Mesh to an application

## Install and use with CMake

Build and install from the source tree. Choose an install prefix writable by your user.

```sh
cmake -S . -B build/cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build/cmake
ctest --test-dir build/cmake --output-on-failure
cmake --install build/cmake --prefix /path/to/mesh-prefix
```

For a library-only build, configure with `-DBUILD_TESTING=OFF -DMESH_BUILD_EXAMPLES=OFF`. For a shared
library, add `-DBUILD_SHARED_LIBS=ON` and arrange for the host to find the
installed runtime library. Keep the public include root at `<prefix>/include`.
The application does not need the Mesh source tree or Python.

Copy [application.c](../../examples/integration/application.c), [vector_adapter.c](../../examples/integration/vector_adapter.c) and [vector_adapter.h](../../examples/integration/vector_adapter.h) alongside the consuming project’s `CMakeLists.txt`. The installed package supplies Mesh's headers and link requirements.

```cmake
cmake_minimum_required(VERSION 3.16)
project(consumer C)
find_package(Mesh 1 CONFIG REQUIRED)
add_executable(consumer application.c vector_adapter.c)
target_link_libraries(consumer PRIVATE Mesh::mesh)
```

Configure the consumer with `cmake -S . -B build -DCMAKE_PREFIX_PATH=/path/to/mesh-prefix`, then build it with `cmake --build build`. Native CMake test builds with `MESH_SANITIZE` and `MESH_COVERAGE` both disabled include the `installed_consumer` test. It builds the entire [C example catalogue](../tutorials/examples.md) against the installed package and adds the C++17 public-header consumer when a C++ compiler is available.

The same `find_package` and `target_link_libraries` calls work with the vcpkg and Conan toolchains. [Set up a binary archive or a local package manager recipe](installation.md).

## Embed a source checkout

If Mesh is vendored under `external/Mesh`, link the same target directly.
Define your application target before linking. The subdirectory adds the
library target without registering Mesh tests or install rules in your project.

```cmake
add_subdirectory(external/Mesh EXCLUDE_FROM_ALL)
target_link_libraries(my_app PRIVATE Mesh::mesh)
```

CMake FetchContent can also attach a local checkout. Set the source directory to your checkout or to the root of an extracted Mesh source archive.

```cmake
include(FetchContent)
FetchContent_Declare(Mesh SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/external/Mesh")
FetchContent_MakeAvailable(Mesh)
target_link_libraries(my_app PRIVATE Mesh::mesh)
```

## Link with pkg-config

Both CMake installation and `make install PREFIX="$PWD/build/prefix"` provide the `mesh` module. Add its directory to `PKG_CONFIG_PATH`. For a CMake multiarch installation, use the actual library directory that contains `pkgconfig/mesh.pc`.

```sh
export PKG_CONFIG_PATH="$PWD/build/prefix/lib/pkgconfig${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"
cc -std=c11 $(pkg-config --cflags mesh) \
    examples/integration/application.c examples/integration/vector_adapter.c \
    $(pkg-config --libs mesh) -o build/application
./build/application
```

[Connect host data](../guides/application-adapter.md) · [First calculation](first-calculation.md)

## Shared library declarations

The CMake target `Mesh::mesh` supplies `MESH_SHARED` when linking the shared
library. When linking a Windows DLL manually, define `MESH_SHARED` before
including Mesh headers and link the import library. Leave it undefined for
static linking. Only the library build defines `MESH_BUILDING_LIBRARY`.
Use the installed public headers for declarations. Private implementation
symbols are hidden in the shared build.
