# Mesh examples

Each program is a C11 application with a fixed input and an expected
result. Run it without arguments. A nonzero exit means the computation,
a result check or cleanup failed. The library has no command-line runtime.

Start with [a dot product](getting_started/vector_quickstart.c). Compare
[a generic request](getting_started/probability_request.c) with the
[probability adapter](getting_started/probability_adapter.c) on the same
trials. [The host adapter](integration/application.c) keeps Mesh handles
inside the application boundary. Its second source file is
[vector_adapter.c](integration/vector_adapter.c).

## From a source checkout

Run these commands from the repository root. The default Make target
builds the library alone.

```sh
make -j1 build/make/examples/execution/recompile
./build/make/examples/execution/recompile
make -j1 check-examples
```

The single program and `make -j1 examples` need a C11 compiler.
`check-examples` uses Python 3.10 or later to validate the catalogue and its
generated manual page, then runs every example. With CMake, examples follow
`BUILD_TESTING` by default. Enable testing to run the clients with CTest.

```sh
cmake -S . -B build/clients -DBUILD_TESTING=ON -DMESH_BUILD_EXAMPLES=ON
cmake --build build/clients --target mesh_examples --parallel 1
ctest --test-dir build/clients -L '^examples$' --output-on-failure --no-tests=error
```

Use `-DBUILD_TESTING=OFF -DMESH_BUILD_EXAMPLES=ON` to build the clients alone.
For contributions, keep `catalogue.tsv` in sync with changed example sources
and follow the [contributor guide](https://github.com/Liam-Sango/Mesh/blob/development/CONTRIBUTING.md). The
[published example catalogue](https://liam-sango.github.io/Mesh/tutorials/examples.html)
groups the clients by application task.

## From an installed package

Copy the entire examples directory from the installation. Run the following
from that copy with an absolute install prefix. The [CMake project](CMakeLists.txt)
uses the exported target and needs no source checkout or Python.

```sh
cmake -S . -B build/client -DCMAKE_PREFIX_PATH=/path/to/prefix
cmake --build build/client --parallel 1
ctest --test-dir build/client --output-on-failure
```

For a static Make installation on a Unix-like host, use
`make -j1 check PREFIX=/path/to/prefix` with the [standalone Makefile](Makefile).
The worker example requires POSIX threads or Windows threads. Use the
[application adapter header](integration/vector_adapter.h) with its two
sources when embedding the vector example separately.

## Choose a calculation

The [catalogue](catalogue.tsv) lists the source, participating specialist IDs,
task and check. Start from the result you need. The IDs include conversions
observed with the supplied inputs. For example, the reusable sum imports CP
factors and the planner can convert them to a tensor train for S18. Choices
can change with the work policy, input shape or build. Use
`mesh_plan_explain` to inspect your plan.

- [Reuse a plan](execution/reusable_graph.c), [recompile after a shape change](execution/recompile.c)
  or [compare fused and exposed intermediates](execution/plan_outputs.c).
- [Compare work policies](resources/work_policies.c) or [observe an output refusal](resources/output_refusal.c).
  The two v2 modes are experimental. Limits set by a client apply to its own inputs.
- [Filter a logical 1 TiB field](workflows/large_field.c) or [apply a matrix from thin factors](workflows/low_rank_apply.c).
  These start with known structure. Include the cost of obtaining it in your application.
- [Track allocation lifetime](integration/allocator.c), [isolate worker contexts](integration/workers.c)
  or [register a format and operation](integration/extension.c).

## Follow a result across specialists

| Task | What crosses the boundary |
| --- | --- |
| [Reduce a Markov chain](probability/markov_quotient.c) | S62 produces a quotient chain. S37 evolves it and the original chain so the program can compare block masses. |
| [Sample a valid schedule](inference/weighted_schedules.c) | S57 compiles constraints into a circuit. S56 totals its weights and S59 prepares it for sampling. |
| [Transform correlated counts](models/finite_population_transfer.c) | S65 computes joint moments without replacement. S91 applies a scoring rule to that table. |
| [Evaluate a truncated series](polynomials/reciprocal_sampling.c) | S77 produces reciprocal coefficients. S76 evaluates and interpolates the polynomial on a point tree. |
| [Differentiate a root](validated/implicit_sensitivity.c) | S97 supplies a certified point to the S87 directional calculation. |
| [Verify a banded solve](tensors/tridiagonal_load.c) | S22 solves for a rational vector. S21 multiplies it by the sparse matrix to recover the original load. |

Other programs compare methods. For example, the [search client](workflows/constraint_search.c)
checks two encodings against enumeration. Neither solver takes the other’s
count as input. A shared task alone does not imply compatible handles.

The [shared helpers](common/example.h) keep checks active in release builds.
They use the default policy for ordinary calls, and transfer control to a
local cleanup label on errors. A failed check is a disagreement with the
example's reference. The helper uses `MESH_INTERNAL` locally to propagate
that disagreement. Keep application errors distinct from API statuses in a
service. The examples use small reproducible checks. Use the benchmark
suite for measurements on representative workloads.
