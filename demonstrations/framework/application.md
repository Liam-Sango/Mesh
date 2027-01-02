# Product and engineering specification

[Stage G](../README.md) · [Mathematics](mathematics.md) · [Measurement](measurement.md)

The deliverable is an application someone can use and extend. Design the
smallest complete user workflow first. Apply the [preservation contract](preservation.md)
to both the quick comparison and the full workload. The [operation inventory](operations.md)
must cover every core calculation, including analysis and recovery.

## Specification package

Each project owns the following documents. Use paths relative to the
project directory. Give each decision one authoritative home and link to
it by requirement ID from the other documents.

| Path | The reader should be able to determine |
| --- | --- |
| `README.md` | What a person can do, the project's status, supported builds, reproduction steps, limitations and license. Label planned commands until verified. |
| `specification/product.md` | Who uses the product, the complete workflow, required features, examples of useful results, configurable inputs, defaults, non-goals and failure behavior. |
| `specification/mathematics.md` | What the application computes and under which assumptions, including the conventional and structured formulations. |
| `specification/operations.md` | Which operations realize each required action, how the C fixtures exercise them and what each one costs on both paths. |
| `specification/proofs.md` | Which Lean declarations establish each operation, its assumptions, valid composition, numerical contract and resource bounds. |
| `specification/specialists.md` | Which stages run through Mesh, the public contracts used, how stages connect and what remains in host code. |
| `specification/architecture.md` | Modules, interfaces, state transitions, ownership, storage, build modes, data formats, dependencies and portability. |
| `specification/verification.md` | Reference methods, datasets, acceptance tests, tolerances, resource envelopes and comparative experiments. |
| `specification/record.md` | [Requirement and evidence index](record.md), revisions, outstanding issues, reviews and decisions. |

Write the product requirements as observable behavior. For each, name the
actor, starting state, input, action, output, error response and measurable
acceptance condition. Show one complete session from input to a saved or
consumed result. Include an alternate input a user can supply without
editing C. Identify which features must work independently of presentation
tools. Any advertised training, editing, reuse or restart workflow needs
its own end-to-end check.

## Map the computation to Mesh

Start from the installed 1.x API. Record the exact Mesh revision, build
options and available registrations. The [operation index](../../docs/reference/operations/index.md),
[format tables](../../docs/reference/formats/index.md) and
[conversions](../../docs/reference/conversions.md) are starting points.
Check the public declarations and runtime behavior for the chosen build.
A specialist name alone does not establish a callable route.

For every stage, including transitions and work performed outside Mesh,
record the following in `specialists.md`.

| Field | Required detail |
| --- | --- |
| Role | Stage ID, equation, incoming and outgoing edges, purpose and owner (host, conventional backend or Mesh). |
| Inputs | Ordered operands, selectors, descriptor types, stored formats, domains, dimensions, layouts, precision, validity and who constructs them. |
| Operation | Public call or graph node, request string, typed attributes, candidate specialist and full implementation IDs, required guarantee and allowed alternatives. |
| Transition | Output format, domain, shape, guarantee, next operand slot, conversions, fusions, reconstruction and any dense allocation. |
| Execution | Work model, policy, budgets, plan signature, reuse conditions, lifetime, failure handling and observation method. |
| Evidence | Reference case, mathematical check, actual route and result metadata, observed conversions and source of the evidence. Label unknowns explicitly. |

For instance, the existing [composition test](../../tests/composition/vt_plan_composition_test.c)
interprets four coefficients of a truncated product as weights on subsets.
[`series.multiply`](../../docs/reference/operations/series.multiply.md)
and [`subset.zeta`](../../docs/reference/operations/subset.zeta.md)
share a vector format. The specification must also explain why coefficient
index *i* denotes mask *i*, why four entries suffice and why the chosen
domain is accepted. Reordering those entries could preserve the format
while changing the answer.

Inspect the compiled plan and the actual results where applicable. Keep
diagnostic requests separate if they change the graph or budget. Document
how the recorded route was matched to the measured execution. Never
credit an unobserved route as executed. Identify the substantive operation
Mesh performs and test it against the independent reference. If host
code performs it instead, expose that variant separately.

If the public API cannot supply an essential operation, document the
smallest reproducer and its status. Distinguish a budget refusal from a
domain mismatch or missing capability. Bring any proposed library change
or change of mathematics back for a separate decision.

## Minimal C reference before application handoff

Use `reference/` for small, independently runnable C11 programs with a
reproducible build. Keep a conventional calculation derived from the
mathematics independent of the Mesh path. Sharing input parsing and
result formatting is fine. Do not derive the expected answer using the
same transformation or Mesh call under test.

- Include a hand-checkable fixture and nontrivial cases covering every
  required mathematical operation and composition through to the requested
  observation. Verify each critical transition independently. A fixture
  can serve many operations if it runs and checks each one.
- For [plan reuse](../../docs/guides/graphs-and-plans.md), specify which
  inputs may change. Run again with a compatible change where allowed
  and compare with a fresh calculation. Test an incompatible change and
  the documented recovery from `MESH_STALE_PLAN` where applicable. Some
  formats, including `linear.schur@1`, require the original handle even
  for identical data. Count any recompilation in the workload.
- Set and document a modest time, memory and output envelope. Record seed,
  inputs, actual routes, accuracy, intermediate sizes, peak measurement
  scope, cleanup and build commands. Exercise a boundary where the
  structural assumption fails or a limit is reached.
- Keep the whole reference runnable locally without a large download,
  user interface or specialized machine. Retain it as a regression test.
  A small reference cannot establish a full-scale performance claim.

## Application architecture after approval

Keep the computational library separate from the executable. One shared
task description, input source and output contract drive interchangeable
backends. Specify which steps can be shared without invalidating the
independent oracle. Include backend selection and actual backend in the
result. A refused Mesh call must never be counted as a Mesh success
through a silent fallback.

- Use C11, public headers under `include/<project>/`, private headers
  in a separate project-local area and C sources grouped by responsibility
  under `src/`. Keep the entry point thin. Document public contracts,
  units, numerical guarantees, ownership and non-obvious invariants.
- Restate the coding contract in the export. Name the public symbol
  prefix, private naming and header boundaries, four-space indentation,
  warning policy and test organization. Document arguments, units,
  ownership, invalid inputs, result lifetime and error behavior in the
  public headers. Comment mathematical invariants, sign conventions,
  exceptional branches and non-obvious bounds at their implementation.
- Specify initialization, configuration, execution, reuse, cancellation
  where supported, result extraction and teardown. Define status values,
  output state on failure, cleanup of partial results, allocation limits
  and checked size arithmetic. Never require an embedding host to exit,
  use the terminal, load a fixed path or accept application-global state.
- Follow Mesh's [value and context lifetimes](../../docs/concepts/execution-model.md)
  and [ownership rules](../../docs/security/ownership.md). Keep each
  context serial. Use application data for persistence and version all
  saved formats. Document compatibility and the handling of unsupported
  versions. Identify any experimental [Mesh interfaces](../../docs/development/compatibility.md).
- Specify supported compilers and platforms, static and shared linkage,
  dependency versions and licenses. Supply tests for normal work,
  boundary conditions, refusals, cleanup, lifecycle, regression and
  complete user workflows. Include diagnostics appropriate to the
  supported platforms. Keep proof tools and media tools optional for users.

## Three build and use modes

| Mode | Acceptance check |
| --- | --- |
| In the Mesh checkout | An explicit opt-in build under `demonstrations/` can use the checkout's public target. Build the selected project and run the quick comparison. Normal Mesh library builds remain independent. |
| Standalone | Copy only this project to a clean location without the checkout, configure against an installed Mesh, build, test and run the same comparison. Check that resolved include, link, runtime and data paths do not point back into the checkout. |
| Embedded | Build a separate small C consumer of the project's library and public headers. Configure a new input, run, inspect and release results twice without the application entry point. Check a failure and subsequent recovery. |

Provide CMake and Make instructions, including the standalone paths.
Use [Mesh's consumer interfaces](../../docs/getting-started/integration.md)
such as `Mesh::mesh` from `find_package(Mesh 1 CONFIG REQUIRED)` or the
`mesh` pkg-config module. Record any stricter minimum version. No private
Mesh headers, source inclusion, sibling helpers or implicit downloads.
Test outside the author's build environment. Include the actual license
and notices for redistributed material in an exported project.

## First run

Define a single documented quick action after building. It must run
offline on the stated ordinary machine budget, execute both backends,
show a useful result, report correctness and present an immediate
resource comparison. Include exact commands for changing the workload,
running each backend alone, saving the result and reproducing a report.
Keep large runs explicitly selectable. The quick comparison must remain
useful without charts, video, a network connection or an oversized dataset.
