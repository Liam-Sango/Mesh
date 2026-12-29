# Mesh

Mesh is an embeddable C11 library for computation on data with known
mathematical structure. Supply factors, sparse terms, repeated groups, or
another supported representation. Ask for an operator action, a statistic,
a witness, or a small slice. Mesh selects a compatible implementation under
the requested precision and resource limits, and returns a status if it
cannot satisfy the request. Compile reusable plans for repeated queries.

The [field example](examples/workflows/large_field.c) represents an
8192 × 8192 × 2048 field with 18,432 factor coefficients. It filters the
field, projects one axis, and reads four output cells. A dense array of
64-bit cells for the same input would occupy 1 TiB.

**Private prerelease · 1.0.0-rc.1 candidate.** See the
[release notes](RELEASE_NOTES.md), [changelog](CHANGELOG.md), and
[rights notice](LICENSE). All rights are reserved for this prerelease.
An open-source release is planned once a license has been selected.

## Run a calculation

Save this as `build/make/dot.c` after running `make -j1` from the source root
with a C11 compiler. Each vector is the product of two factors. The first
represents `[3, 4, 6, 8]` and the second is all ones.

```c
#include <mesh/adapters/vector.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>

int main(void)
{
    const uint64_t axes[] = {0, 1}, lengths[] = {2, 2};
    const int64_t factors[] = {1, 2, 3, 4}, ones[] = {1, 1, 1, 1};
    const MeshCpI64Input a = {axes, lengths, 2, 1, factors, 4};
    const MeshCpI64Input b = {axes, lengths, 2, 1, ones, 4};
    MeshContext *ctx = NULL;
    MeshValue *x = NULL, *y = NULL, *result = NULL;
    int64_t dot = 0;

    MeshApiStatus status = mesh_context_create(NULL, &ctx);
    if (status == MESH_OK)
        status = mesh_vector_factors(ctx, &a, &x);
    if (status == MESH_OK)
        status = mesh_vector_factors(ctx, &b, &y);
    if (status == MESH_OK)
        status = mesh_vector_dot(ctx, x, y, NULL, &result);
    if (status == MESH_OK)
        status = mesh_value_get_i64(ctx, result, &dot);

    mesh_value_release(result);
    mesh_value_release(y);
    mesh_value_release(x);
    if (ctx && mesh_context_destroy(ctx) != MESH_OK)
        return EXIT_FAILURE;
    if (status != MESH_OK) {
        fprintf(stderr, "Mesh: %s\n", mesh_status_string(status));
        return EXIT_FAILURE;
    }
    printf("dot = %" PRId64 "\n", dot);
    return dot == 21 ? EXIT_SUCCESS : EXIT_FAILURE;
}
```

```sh
cc -std=c11 -Iinclude build/make/dot.c build/make/lib/libmesh.a -lm -o build/make/dot
./build/make/dot
```

Expected output is `dot = 21`. Mesh can compute the dot product as
`(1 + 2) × (3 + 4)` using the factors. The
[first calculation guide](docs/getting-started/first-calculation.md) walks
through the data and handle lifetimes. Run `make -j1 test` with Python 3.10 or later to
check the library and [runnable examples](examples/README.md).

## Install with CMake

CMake 3.20 or later builds a static library by default. Use
`-DBUILD_SHARED_LIBS=ON` for a shared library or `-DBUILD_TESTING=OFF` for
a library-only build in a fresh build directory.

```sh
cmake -S . -B build/cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build/cmake --parallel 1
ctest --test-dir build/cmake -j1 --output-on-failure
cmake --install build/cmake --prefix "$PWD/build/mesh-install"
```

Set the consuming project's `CMAKE_PREFIX_PATH` to the install prefix and
link an existing application target.

```cmake
find_package(Mesh 1 CONFIG REQUIRED)
target_link_libraries(my_app PRIVATE Mesh::mesh)
```

See the [build guide](docs/getting-started/installation.md) and
[integration guide](docs/getting-started/integration.md) for manual linking,
shared library setup, and embedding with `add_subdirectory`. The
[platform guide](docs/getting-started/platforms.md) covers toolchains and
platform-specific build choices.

## Find a specialist

The built-in registry has 100 specialists and 394 implementations for 252
operation names. Start with the structure you already have and the result
you need.

| Area | Example tasks |
| --- | --- |
| [Linear algebra](docs/tutorials/linear-algebra.md) and [tensors](docs/specialists/index.md#tensor) | Apply factored operators, prepare reusable solves, and contract tensor representations. |
| [Discrete search](docs/tutorials/search.md) and [graphs](docs/specialists/index.md#graphs) | Count feasible assignments, find witnesses, and query paths and reachability. |
| [Probability](docs/tutorials/probability.md) and [factor inference](docs/mathematics/inference.md) | Compute moments and probabilities and reuse a checked model for marginal queries. |
| [Fields](docs/tutorials/fields.md), [simulation](docs/tutorials/simulation.md), and [spectral methods](docs/specialists/index.md#spectral) | Filter and sample grid data, advance dynamics, and apply transforms. |
| [Algebra](docs/specialists/index.md#algebra), [calculus](docs/specialists/index.md#calculus), and [optimization](docs/specialists/index.md#optimization) | Interpolate polynomials, differentiate expressions, and check optimality. |

The [specialist index](docs/specialists/index.md) covers the full catalogue.
The [operation reference](docs/reference/operations/index.md) lists
contracts and implementation IDs. An application can let the planner select
a route or explicitly pin an implementation. See how to
[combine specialists](docs/guides/combining-specialists.md) in a workflow.

## Evaluate and integrate

Mesh works with structure supplied by the caller. Rank, coefficient growth,
intermediate sizes, and the requested output can dominate a calculation.
Include input preparation and output materialization in
[performance comparisons](docs/performance/index.md). Charged work is an
internal accounting measure. Measure elapsed time separately.

- [Library manual](docs/index.md) and [C API](docs/reference/api/index.md)
- [Precision](docs/guides/precision.md), [resource limits](docs/guides/resource-budgets.md), and [failure recovery](docs/guides/error-recovery.md)
- [Runnable examples by task](docs/tutorials/examples.md) and [benchmarks](docs/performance/benchmarking.md)
- [Contributor guide](CONTRIBUTING.md), [developer manual](docs/development/index.md), and [security reporting](SECURITY.md)
