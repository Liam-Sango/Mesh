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

Configure the consumer with `cmake -S . -B build -DCMAKE_PREFIX_PATH=/path/to/mesh-prefix`, then build it with `cmake --build build`. Native builds without sanitizers include the `installed_consumer` test. It builds the entire [C example catalogue](../tutorials/examples.md) against the installed package and adds the C++17 public-header consumer when a C++ compiler is available.

## Embed a source checkout

If Mesh is vendored under `external/Mesh`, link the same target directly.
Define your application target before linking. The subdirectory adds the
library target without registering Mesh tests or install rules in your project.

```cmake
add_subdirectory(external/Mesh EXCLUDE_FROM_ALL)
target_link_libraries(my_app PRIVATE Mesh::mesh)
```

For a plain Make integration, `make install PREFIX="$PWD/build/prefix"`
installs the archive, public headers, notice and example sources. A Unix
application can compile directly against that prefix.

```sh
cc -std=c11 -Ibuild/prefix/include examples/integration/application.c examples/integration/vector_adapter.c \
    build/prefix/lib/libmesh.a -lm -o build/application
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
