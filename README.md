# Mesh

Mesh is a C11 library for calculating with structured mathematical inputs.
An application supplies factors, sparse terms, repeated groups or other known
structure. Mesh selects compatible operations and checks whether the requested
result fits the application's precision and resource limits.

For example, the [field workflow](examples/workflows/large_field.c) describes an
8192 × 8192 × 2048 field with 18,432 factor coefficients. It filters the
field, projects an axis and reads four output cells. Storing every input cell
as a 64-bit number would take 1 TiB. The application can work directly from
the factors because both the input and the requested operations support them.

**Private prerelease.** All rights reserved. An open-source release is planned
once a license has been selected. The [current notice](LICENSE) applies in the
meantime.

## Run a calculation

From the source directory, use Make and a C11 compiler on a Unix-like system.

```sh
make -j1
cc -std=c11 -Iinclude examples/getting_started/vector_quickstart.c build/make/lib/libmesh.a -lm -o build/make/mesh-quickstart
./build/make/mesh-quickstart
```

Expected output is `dot = 21`. The [program](examples/getting_started/vector_quickstart.c)
supplies the factors `[1, 2]` and `[3, 4]` for the first vector and two
all-ones factors for the second. The first vector represents `[3, 4, 6, 8]`.
Its dot product with the all-ones vector can be computed locally on each axis
as `(1 + 2) × (3 + 4) = 21`.

The default Make target builds only `build/make/lib/libmesh.a`. Run
`make -j1 test` with Python 3 to run the test corpus described in `tests/README.md` and examples.
The [library guide](docs/index.md) covers integration and the
[specialist index](docs/specialists/index.md) groups all 100 specialists by task.

## Install with CMake

Use CMake 3.20 or later. This installs a static library, headers, examples,
documentation and a CMake package under a local prefix.

```sh
cmake -S . -B build/cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build/cmake --parallel 1
ctest --test-dir build/cmake --output-on-failure -j1
cmake --install build/cmake --prefix "$PWD/build/mesh-install"
```

Use `-DBUILD_TESTING=OFF` to omit test programs in a standalone build.
Embedding Mesh with `add_subdirectory` already skips its tests and install rules.
Pass `-DBUILD_SHARED_LIBS=ON` at configuration time for a shared library.
Set the consuming project's `CMAKE_PREFIX_PATH` to the install prefix and
link an existing application target with the exported package.

```cmake
find_package(Mesh 1 CONFIG REQUIRED)
target_link_libraries(my_app PRIVATE Mesh::mesh)
```

## Choose an entry point

Use the [selection guide](docs/getting-started/selecting-a-specialist.md)
to start from a data structure and a requested result. The built-in
[operation directory](docs/reference/operations/index.md) lists 252 requests
and 394 implementations. An application can let the planner choose among
eligible implementations or restrict the choice for a controlled comparison.

| Task | Start here |
| --- | --- |
| Integrate a C application and manage handle lifetimes | [Integration guide](docs/getting-started/integration.md) and [application adapter](examples/integration/application.c) |
| Request an interval for a mean and variance | [Grouped moments](examples/getting_started/probability_request.c) |
| Compile once and run with new values | [Reusable graph](examples/execution/reusable_graph.c) |
| Combine operations across specialists | [Workflow guide](docs/guides/combining-specialists.md) |
| Reuse a factor model for several queries | [Checked trees and messages](docs/guides/combining-specialists.md#reuse-a-checked-factor-model) |
| Find a function, status or conversion | [API reference](docs/reference/api/index.md) and [registry index](docs/reference/operations/index.md) |
| Run a calculation or combine specialists | [Examples by task](docs/tutorials/examples.md) and [build instructions](examples/README.md) |
| Choose a representation and check the mathematics | [Worked examples](docs/tutorials/index.md) and [mathematics notes](docs/mathematics/index.md) |
| Set lifetime limits and diagnose refusals | [Work policies](docs/guides/work-accounting.md) and [recovery](docs/guides/error-recovery.md) |
| Evaluate performance for a workload | [Benchmarks and comparison methods](docs/performance/index.md) |
| Maintain and test the library | [Developer guide](docs/development/index.md) and [release notes](RELEASE_NOTES.md) |

## Where Mesh fits

Start with the representation your application already has. Mesh does not
automatically discover a low-rank decomposition of arbitrary dense data.
Rank, coefficient growth, intermediate sizes and the amount of output requested
can dominate the calculation. Include the cost of preparing the inputs when
comparing approaches.

The default policy asks for exact, compact results. Request enclosed results
explicitly when intervals are suitable. If a route cannot satisfy a request,
check the returned status and context diagnostic before reading any outputs.
Charged work is an internal accounting measure. Measure elapsed time separately.
