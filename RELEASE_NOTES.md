# Mesh v1.0.0-rc.1

This is a prerelease candidate. The C headers, linked library,
and CMake package retain version `1.0.0`. Record the candidate label and
source revision when reporting results. The [MIT License](LICENSE)
applies. See the [changelog](CHANGELOG.md) for a short summary.

Mesh is an embeddable C11 library for computation with structured mathematical
inputs. The default context exposes 100 specialists, including the seven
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

## Registry and execution

The [built-in registry](docs/reference/operations/index.md) has 394 implementations
for 252 request names, including three core vector implementations. Check the
actual build's availability and the operand order. An implementation ID's
version suffix is independent of the context's work model. Use the
[execution guide](docs/concepts/execution-model.md) to decide between a
single call and a reusable plan.

Existing `mesh_context_create` callers retain `mesh.work.v1`.
The experimental `mesh_context_create_v2` interface selects guaranteed
or incremental work admission. Its explicit work limit replaces the nested
work budget. A successful compilation under incremental admission can still
leave too little work for a later phase. Review [work policies](docs/guides/work-accounting.md)
and [callback requirements](docs/guides/extensions.md) before opting in.
Remeasure limits when changing policy. There is no universal conversion
between charges under different models.

Check [floating-point requirements](docs/guides/precision.md#floating-point-requirements)
on each worker. Pointer width and the representable range of `size_t`
can constrain admissible shapes even when the mathematical answer is small.
See [failure recovery](docs/guides/error-recovery.md) before retrying a request.

## Factor inference

S51–S55 add [checked trees, reusable messages and bounded traceback](docs/guides/combining-specialists.md#reuse-a-checked-factor-model).
Supply a decomposition with the descriptors in `mesh/formats/inference.h`.
The new descriptors use axis position lists. Existing S33 descriptors retain
their 63-axis mask limit, including when imported through the new bridge.
The caller chooses the decomposition and any cutset.

## Compiled constraints and decision diagrams

[S56–S60](docs/mathematics/compiled.md) support weighted circuits, frontier
compilation, set families, exact sampling and numeric decision diagrams.
Use `mesh/formats/circuit.h` and `mesh/formats/diagrams.h` for inputs.
The new `mesh_sampler_draw` callback interface draws from a prepared sampler.
On exhaustion, replay the consumed prefix and extend it with fresh fair bits.
Discarding incomplete draws can bias the distribution.

## Symmetry and moments

[S61, S62, S63, S65 and S91](docs/mathematics/symmetry.md) add histogram
aggregation, checked Markov quotients, permutation-group orbit counts,
finite-population observations and affine moment transfer. A quotient can
feed S37. The population constructor can supply the entire raw basis for
S91, including correlations. These use the existing import and call APIs.
Treat specialist IDs as identifiers. Enumerate the registry
with `mesh_registry_specialist_id` instead of deriving IDs from the count.

## Exact linear systems

[S64, S66, S67, S71 and S72](docs/mathematics/exact-systems.md) add verified
block operators, symbolic fill, reusable sparse and dense factors and Schur
condensation. The new input descriptors use the existing C API. A compiled
plan retains its Schur matrix by identity. Supply compatible loads to reuse it.

## Verified solves and network observations

[S68–S70, S74 and S75](docs/mathematics/verified-systems.md) add sparse
scaled QR, bounded CG and restarted GMRES, independent proposal verification
and grounded-network queries. For iterative solves, inspect the last report
entry to decide whether the certified error meets your tolerance.

## Polynomial transforms and dyadic fields

[S76–S80](docs/mathematics/transforms.md) use existing numeric vectors for
multipoint evaluation and interpolation, truncated series, signed integer
convolution, multivariate jets and Haar analysis. S41 retains its existing
single-prime contract. The signed convolution route refuses inputs beyond
its certified reconstruction range. Haar loss is a squared norm.

## Spectral solves and reduced models

[S73, S81–S83 and S85](docs/mathematics/reduction.md) add reusable
rational eigensystems for Sylvester solves, tensor-train rounding with an
exact squared loss check, hierarchical matrix arithmetic, projection
certificates and reduced trajectories with defect bounds. The new handles
are constructed through registered operations on existing inputs. Tensor
rounding is opt-in and leaves S18's exact operations unchanged.

## Optimization and convex support

[S86, S88–S90 and S99](docs/mathematics/optimization.md) add exact rational
Hessian-vector products, convex quadratic optimality checks, bounded linear
programming, separable proximal solutions with subgradients and composable
support observations. The support operations check direction compatibility
and reuse the bounded solver for half-space inputs with finite bounds.

## Changes for embedding

- Custom formats can no longer register the built-in import selectors
  `linear.csc@1`, `linear.dense_diagonal_certified@1`,
  `function.dense_constant_certified@1` and `function.dense_product_certified@1`.
  Previously registration could succeed even though the built-in importer
  handled the request first. Use a distinct ID. The extra name checks
  charge 160 additional work units for ordinary v1 format registration
  and four for a successful v2 registration. Built-in calls are unchanged.

- The library is the only installed runtime target. The former demo executable
  has been removed. The [runnable C examples](examples/README.md) now cover all 100 specialist families. The [index](docs/tutorials/examples.md) links each task to its source and result check.
- Make places its archive at `build/make/lib/libmesh.a` by default. Consumers
  using the installed package can continue linking `Mesh::mesh`.
- Each specialist has a named C implementation under `src/specialists/`.
  Public includes remain under `mesh/`. Private declarations live under `include/internal/` and are excluded from installation.

## Reading the revised contracts

- The [C reference](docs/reference/api/index.md) follows the installed header contracts. The [planner guide](docs/guides/graphs-and-plans.md) distinguishes pinned calls from automatic search and explains zero limits.
- [Operation pages](docs/reference/operations/index.md) distinguish registry defaults from observed result formats, domains and guarantees. The registry descriptions clarify existing operations, including scalar observation evaluation and vector response evaluation in S27.
- The [source guide](docs/development/architecture.md) follows graph compilation, execution and cleanup across the split planner and specialist modules. The [verification instructions](docs/development/testing.md) cover replay and comparison builds.

## Version and compatibility

`MESH_API_VERSION` identifies the C registration and configuration ABI.
`MESH_VERSION_STRING` identifies the headers, and `mesh_version()` identifies
the linked library. Versioned native format IDs identify typed input schemas
independently of the library version. Shared libraries use ABI major version 1.

Prerelease candidates may revise interfaces and behavior before a
stable release. Pin the revision you integrate and recheck numerical results,
resource ceilings, and installed consumers when updating. Experimental APIs
such as `mesh_context_create_v2` may change as their contracts mature. Private
functions, internal structs, in-memory handles, and raw native payload bytes
have implementation- or host-dependent layouts.

Within a stable major release, public symbols and published schema layouts
retain their existing meaning. A breaking stable API or ABI change requires
a new major version. Record deprecations in release notes and in the affected
public reference. Identify the affected symbol or selector, its replacement
where available, and any migration steps.

## Boundary and resource changes

- The planner uses indexes for built-in routes. Short conversion paths fit
  inside a plan node. Longer paths allocate shared storage as needed.
  Recheck tight work and live-byte ceilings when changing library versions.
- S15 can export the last representable flat coordinate of a factored array.
  S16 accepts a consecutive group ending at the largest 64-bit axis ID.
  A range that extends past that ID remains invalid.
- The graph builder stores dependencies and requests separately from the
  compiled plan. Growing the graph now takes linear total node copying work.
  Recheck application limits using [representative inputs](docs/performance/resource-measurement.md).
  Plan compilation still has a separate work estimate and search limits.
- Specialist fixtures exercise both published family IDs and exact pins.
  Benchmark reports must cover each declared size, seed and boundary probe.
  Release verification packages a committed Git snapshot.

## Verification scope

The published [v1.0.0-rc.1](https://github.com/Liam-Sango/Mesh/releases/tag/v1.0.0-rc.1)
points to `88bfa78`. All 11 jobs passed on [master](https://github.com/Liam-Sango/Mesh/actions/runs/52520398267)
and on the [release tag](https://github.com/Liam-Sango/Mesh/actions/runs/52523495879).
See the [platform matrix](docs/getting-started/platforms.md),
[CodeQL run](https://github.com/Liam-Sango/Mesh/actions/runs/52520396763)
and [package verification](https://github.com/Liam-Sango/Mesh/actions/runs/52520788100)
for that commit. Later development changes require their own verification.

The [test guide](docs/development/testing.md) describes consumer checks,
registration replay and the independent mathematical fixtures. Follow the
[benchmark guide](docs/performance/benchmarking.md) for fresh comparisons.
The operation tables identify independent test examples and prepared
benchmark examples separately. An observed signature does not certify all
input sizes or policies. The [historical resource sweep](docs/benchmark-results.md)
describes an earlier build. No suite-wide performance preservation or speedup
claim is made for this prerelease. See [qualification](docs/performance/qualification.md)
for what such a comparison requires.

The shared library exports the documented public functions and descriptors.
Applications that previously linked private helpers need to switch to public
entry points. The legacy family declarations now use C linkage in C++.
Manual Windows DLL consumers should define `MESH_SHARED`. CMake consumers
receive this definition through `Mesh::mesh`.
