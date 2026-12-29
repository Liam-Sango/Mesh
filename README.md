# Mesh

[![Build and verification](https://github.com/Liam-Sango/Mesh/actions/workflows/ci.yml/badge.svg?branch=master)](https://github.com/Liam-Sango/Mesh/actions/workflows/ci.yml)
[![License MIT](https://img.shields.io/badge/license-MIT-blue)](LICENSE)
[![Prerelease v1.0.0-rc.1](https://img.shields.io/badge/prerelease-v1.0.0--rc.1-orange)](https://github.com/Liam-Sango/Mesh/releases/tag/v1.0.0-rc.1)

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

This checkout prepares **v1.0.0-rc.2**. Builds use `1.0.0-rc.2` as the full
package version. The C library, headers and CMake package report the numeric
version `1.0.0`. See the [release notes](RELEASE_NOTES.md) and [changelog](CHANGELOG.md).

The published [v1.0.0-rc.1 release](https://github.com/Liam-Sango/Mesh/releases/tag/v1.0.0-rc.1)
is available at commit `88bfa78`.

[Read the published Mesh manual](https://liam-sango.github.io/Mesh/).

## Three calculations to try

The examples check their answers and return a nonzero exit code on failure.
Build these three from the source root with GNU Make.

```sh
make -j1 build/make/examples/workflows/large_field \
         build/make/examples/workflows/constraint_search \
         build/make/examples/discrete/event_horizons
./build/make/examples/workflows/large_field
./build/make/examples/workflows/constraint_search
./build/make/examples/discrete/event_horizons
```

| Input structure | What Mesh computes | Why the representation matters |
| --- | --- | --- |
| [A rank-one 3D field](examples/workflows/large_field.c) | A checked 2 × 2 tile after filtering and projection | Three one-dimensional factors describe 137,438,953,472 cells. The example prints the peak bytes charged by Mesh. |
| [128 binary variables](examples/workflows/constraint_search.c) | Exactly 2¹²⁷ solutions and a witness checked against the equation | One constraint fixes one bit. The other 127 stay free, so the count fits in a symbolic term. |
| [Eight transition contexts](examples/discrete/event_horizons.c) | First-hit counts at zero, one and three steps | Each context represents `2^1000000` states. A single summary answers all three queries. Seven contexts hit by step three. |

The field calculation combines [tensor operations](docs/specialists/S18.md),
[filtering](docs/specialists/S48.md) and [projection](docs/specialists/S49.md).
[Follow the calculation](docs/tutorials/fields.md) or explore the
[68 checked examples](docs/tutorials/examples.md).

## How Mesh runs a calculation

```text
Structured inputs      Precision and resource limits
        │                          │
        └──────────┐    ┌──────────┘
                   ▼    ▼
             Operation or graph
                      │
              Select specialists
                      │
             Execute a checked plan
                      │
              Result or diagnostic
```

## When to use Mesh

Mesh is useful when the input already has a compact description and the
answer can stay small. For example, a matrix supplied as two thin factors
can act on a vector by applying the factors in sequence. Writing every
matrix entry would lose that storage advantage.

| If your application needs to… | Start with |
| --- | --- |
| Apply a rank-one matrix under a 4 MiB budget | [Low-rank application](examples/workflows/low_rank_apply.c) |
| Filter and project a factored 3D field, then read a 2 × 2 tile | [Large field](examples/workflows/large_field.c) |
| Count feasible bit assignments and check a witness against parity constraints | [Constraint search](examples/workflows/constraint_search.c) |
| Check a reduced two-step linear trajectory against the full model and an error bound | [Reduced dynamics](examples/reduction/trajectory_defect.c) |
| Compose a rational ridge solve with loss evaluation using the returned weights | [Ridge regression](examples/workflows/ridge_fit.c) |
| Run the same calculation on compatible replacement inputs | [Reusable graph](examples/execution/reusable_graph.c) |

If you start with arbitrary dense data, account for the cost of obtaining
a suitable representation. Mesh does not automatically factor arbitrary
arrays. If you need every output entry, include that cost too.

## Build requirements

A C11 compiler and GNU Make or CMake 3.20 or later are enough to build the
library. The installed C library has no Python dependency. Use Python
3.10 or later for the full test suite, benchmarks, and documentation tools.
The [offline manual](docs/development/documentation.md) also needs a Markdown
renderer. The commands below assume a Unix-like shell at the source root.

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

For [relocatable archives, pkg-config, vcpkg and Conan](docs/getting-started/installation.md)
or [embedding with FetchContent](docs/getting-started/integration.md), see the
installation and integration guides. The package manager recipes build this
checkout locally.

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

## From one call to a reusable plan

1. **Choose an input format.** An adapter such as `mesh_vector_factors`
   accepts a typed descriptor. The [import reference](docs/reference/formats/imports.md)
   lists the descriptors available through `mesh_value_import`.
2. **Choose a result.** Use a direct call for a single operation. For a
   sequence, connect operations in a [graph](docs/guides/graphs-and-plans.md)
   and compile it against representative inputs. Inspect the selected
   route with `mesh_plan_explain`.
3. **Check the budget.** Work and emitted bytes accumulate across calls
   in a context. Compare `mesh_context_usage` before and after a batch.
   If a request fails, inspect the diagnostic before issuing another call.
4. **Release owned results.** Release values, plans, graphs, and exported
   blobs before destroying the context. The [integration guide](docs/getting-started/integration.md)
   covers ownership and linking.

## Evaluate and integrate

Mesh works with structure supplied by the caller. Rank, coefficient growth,
intermediate sizes, and the requested output can dominate a calculation.
Include input preparation and output materialization in
[performance comparisons](docs/performance/index.md). Charged work is an
internal accounting measure. Measure elapsed time separately.

- [Manual source](docs/index.md), [C API](docs/reference/api/index.md) and [developer manual](docs/development/index.md)
- [Precision](docs/guides/precision.md), [resource limits](docs/guides/resource-budgets.md), and [failure recovery](docs/guides/error-recovery.md)
- [Runnable examples by task](docs/tutorials/examples.md) and [benchmarks](docs/performance/benchmarking.md)
- [Citation metadata](CITATION.cff), [authors](AUTHORS.md) and [contributors](CONTRIBUTORS.md)

## Contribute and report issues

Open ordinary issues in [GitHub Issues](https://github.com/Liam-Sango/Mesh/issues)
and target pull requests at `development`. See the [contributor guide](CONTRIBUTING.md),
[support guide](SUPPORT.md), [code of conduct](CODE_OF_CONDUCT.md),
[governance](GOVERNANCE.md) and [maintainers](MAINTAINERS.md).

Report suspected vulnerabilities using [GitHub private vulnerability reporting](https://github.com/Liam-Sango/Mesh/security/advisories/new).
See the [security policy](SECURITY.md) for what to include.
