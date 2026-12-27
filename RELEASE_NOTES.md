# Mesh 1.0.0 (private prerelease)

Mesh is an embeddable C11 library for computation with structured mathematical
inputs. The default context exposes 50 specialists, including the seven
original families. Applications call these through the C API.

The default build produces a static library. CMake also supports a shared
library and installs the `Mesh::mesh` target for `find_package(Mesh 1 CONFIG
REQUIRED)`. The Make build provides a static archive and headers with
ordinary C toolchain linking. The [integration guide](docs/getting-started/integration.md) shows
the quickest way to use the installed package.

Applications can start with the nine adapter headers under `mesh/adapters/`
or supply typed inputs directly. The rendering, simulation, learning,
search, and general software examples use the same context and budget model.
The [operation reference](docs/reference/operations/index.md) combines compiled
signatures and request schemas. The optional HTML edition includes offline search.

An enclosed compact output accepts a requested width when Mesh can verify
that width. If the format has no width validator, the planner returns
`MESH_GUARANTEE`. For built-in routes, a graph can use the compact intermediate and
apply the width constraint to a supported final sample or aggregate.
Enclosed extension operations reject either enabled tolerance, even inside a graph.

## Changes for embedding

- The library is the only installed runtime target. The former demo executable
  has been removed. Runnable C examples live under `examples/`.
- Make places its archive at `build/make/lib/libmesh.a` by default. Consumers
  using the installed package can continue linking `Mesh::mesh`.
- All 50 specialists have named C implementations under `src/specialists/`.
  Public includes remain under `mesh/`. Private declarations live under `include/internal/` and are excluded from installation.

## Reading the revised contracts

- The [C reference](docs/reference/api/index.md) follows the installed header contracts. The [planner guide](docs/guides/graphs-and-plans.md) distinguishes pinned calls from automatic search and explains zero limits.
- [Operation pages](docs/reference/operations/index.md) distinguish registry defaults from observed result formats, domains and guarantees. The registry descriptions clarify existing operations, including scalar observation evaluation and vector response evaluation in S27.
- The [source guide](docs/development/architecture.md) follows graph compilation, execution and cleanup across the split planner and specialist modules. The [verification instructions](docs/development/testing.md) cover replay and comparison builds.

## Version and compatibility

`MESH_API_VERSION` identifies the C registration and configuration ABI.
`MESH_VERSION_STRING` identifies the headers, and `mesh_version()` identifies
the linked library. Versioned native format IDs identify typed input schemas
independently of the library version. Within a major release, public symbols
and published schema layouts retain their existing meaning. A breaking API
or ABI change requires a major version change. Private functions, internal
structs, in-memory handles, and raw native payload bytes have implementation-
or host-dependent layouts. Shared libraries use ABI major version 1.

## Boundary and resource changes

- S15 can export the last representable flat coordinate of a factored array.
  S16 accepts a consecutive group ending at the largest 64-bit axis ID.
  A range that extends past that ID remains invalid.
- The graph builder stores dependencies and requests separately from the
  compiled plan. Growing the graph now takes linear total node copying work.
  Recheck application limits against the [updated snapshot](docs/benchmark-results.md).
  Plan compilation still has a separate work estimate and search limits.
- Specialist fixtures exercise both published family IDs and exact pins.
  Benchmark reports must cover each declared size, seed and boundary probe.
  Release verification packages a committed Git snapshot.

## Verification scope

The [test guide](docs/development/testing.md) describes consumer checks,
registration replay and the independent mathematical fixtures. Follow the
[benchmark guide](docs/performance/benchmarking.md) for fresh comparisons.
Earlier acceptance reports have been archived separately from this manual.

The shared library exports the documented public functions and descriptors.
Applications that previously linked private helpers need to switch to public
entry points. The legacy family declarations now use C linkage in C++.
Manual Windows DLL consumers should define `MESH_SHARED`. CMake consumers
receive this definition through `Mesh::mesh`.
