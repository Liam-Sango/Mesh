# Application design and interfaces

[Product](product.md) · [Public Mesh operations](specialists.md) · [Verification](verification.md)

This document defines the future implementation contract. The files
under [reference](../reference/) are independent checks, not production
modules. A project owner may choose internal algorithms within the frozen
contracts. Changes to semantics, output, baselines or acceptance criteria
require a new decision.

## Module boundaries

| Directory | Responsibility |
| --- | --- |
| `include/volume/` | Public C11 interface, names prefixed `volume_`. No exposure of internal Mesh payloads. |
| `include/internal/` | Private interfaces divided by owning module. Never install these. |
| `src/core/` | Validate job descriptors, budgets and index calculations. Own immutable inputs, histories, states and observations. |
| `src/conventional/` | Independent dense sweeps and native factored implementation. Neither calls a Mesh transformation. |
| `src/mesh/` | Typed imports, public operations, status translation, numeric extraction, Mesh lifetime and accounting. |
| `src/io/` | Strict job reader, deterministic replay writer, tiled numeric exports and reports. |
| `src/application/` | Thin executable, job selection, comparison workers, text preview, command help and exit codes. |
| `tests/`, `benchmarks/` | Functional, integration, configuration and regression tests. Separate reproducible measurement driver consuming the same public interface. |
| `examples/`, `configurations/`, `datasets/`, `docs/` | External consumer, presets, small reproducible fixtures with provenance, API and user documentation. |
| `formal/`, `reference/`, `specification/` | Preserve the approved proof package, independent C check and design evidence. |

Remove each directory marker when its first implementation file arrives.
Use four spaces for indentation, Linux-style function braces and a
110-column target. Reserve `volume_` for public symbols and `VOLUME_`
for their constants. Give cross-file private functions a
`volume_internal_` prefix. Keep translation-unit helpers static and
private declarations under `include/internal/`. Public headers must
document arguments, units, invalid inputs, ownership, lifetimes, failure
behavior and output state. Comment sign conventions, numerical invariants,
exceptional branches and non-obvious bounds where implemented. Keep
application and library entry points separate. No mutable global runtime
state. Compile project sources without warnings at
`-Wall -Wextra -Wpedantic -Werror` or MSVC `/W4 /WX`. Group tests by
module under `tests/`, with separate public consumer, end-to-end and
failure tests identified by T number. Keep mathematical regressions in
`reference/` independently runnable.

## Library contract

Use opaque state and result types, typed caller descriptors, explicit
lengths and versioned options. Provide the following operations. Spell
out their signatures, status set, ownership and units in the installed
headers. The operation names below describe required roles.

| Operation | Contract |
| --- | --- |
| Validate and estimate | Check all lengths and limits without materializing the grid. Return sizes by component, unknowns and an admissibility diagnostic. |
| Create | Validate and copy factors or generate profiles. Select one backend for this session and create an independent execution context. Return an owned state. |
| Advance or filter | Borrow a state and operation. Stage a successor. On success publish the new state and update history. On failure leave the last complete state available. |
| Observe | Borrow a state and request. Return an owned scalar or bounded result, or emit declared chunks to a caller sink. Never advance the state. |
| Inspect | Return shape, physical metadata, history, accuracy, selected backend, actual operations and budget snapshots without transferring handles. |
| Save and restore | Serialize the original input and operation history. Revalidate and replay under caller limits. Expose replay time and rebuilt state. |
| Release | Document release for every acquired result and state, including the effect of retained references. All allocations must have a single defined owner on every exit path. |

A session is serial. Concurrent consumers use independent contexts.
No hidden thread pool. Borrowed buffers expire at call return except
explicitly registered callbacks, whose lifetime ends before context
destruction. Owned output must remain valid for its documented lifetime.
Capture Mesh diagnostics before another mutating call. Reject reuse of an
incompatible value. No explicit graph plan reuse is required in G1.
If introduced, verify signature changes, handle identity, stale-plan
recovery and rebuild charges.

States progress from validated to ready, then through a sequence of
committed operations to released. A failed operation returns to the
last completed state, with spent work and emitted bytes still accounted.
Reject bad input, unavailable route, numerical failure, limit, allocation
failure, I/O failure and sink cancellation distinctly. A sink can receive
a prefix. Identify its length and signal abort rather than treating that
prefix as a complete result.

Check every multiply and addition used for sizes, strides, offsets and
resource counters before narrowing or allocating. A logical dense size
may exceed the address space even when the CP path fits. Report a wide
derived count or “outside counter range” separately from checks on
actual allocations. Reject non-finite coefficients, invalid denominators,
zero dimensions, zero terms, zero spacing, invalid observation times and
out-of-range integer regions. Preserve signed arithmetic for boundary
mapping, including extreme offsets. Reject unsupported ranges explicitly.

## Portable input and replay

### Minimum supported envelope

The 1.0 reader must handle these limits before applying the selected
execution budget. A configuration outside them may be refused as
unsupported with a named limit. Check products independently, since
individual maxima do not imply that every combination fits.

| Field | Inclusive supported values |
| --- | --- |
| File and tokens | Up to 64 MiB per job and 64 bytes per token, at most 1,048,576 input coefficients |
| Grid and resampling shape | 1–8192 per axis, 1–512 CP terms for the source. Apply the total coefficient limit independently. Reject more terms as unsupported on every backend. |
| Numeric tokens | Signed numerator of magnitude at most 2²⁴ and denominator 1, 2, 4, …, 2¹⁶, integers treated as denominator one |
| Kernel | 1–31 taps per axis, signed integer offsets from −2048 through 2048 inclusive |
| History and queries | 0–256 operations, at most 256 expanded passes and 1–4096 queries per job |

Use the same checks for caller descriptors and parsed files where
applicable. Limits on tokens concern input only. Results may need
more precision. Spacings, diffusivity and any supplied volumetric
heat capacity must be strictly positive. Use at least 64-bit counts for
voxel totals, payloads, output offsets and the capacity comparison.
A representable input can still exceed a work, intermediate range,
accuracy or output limit. Report the limiting stage and resource.
Do not reject an otherwise feasible job merely because a hypothetical
dense representation exceeds the cap.

### File grammar

Use a text format named `VOL1` for this project. UTF-8, ASCII tokens,
whitespace separation, dot decimal convention, no implicit comments.
Reject unknown versions, trailing tokens and inconsistent counts. Declare
a bounded input size and token length in each preset. Counts are unsigned
decimal integers. Signed offsets are decimal integers. Numeric values
are signed integers or `p/q` with positive denominator and exact dyadic
value. Reject values not representable by the selected input profile.
The file consists of these records in order.

1. `VOL1`, then `grid a b c`, `origin ox oy oz` and `spacing hx hy hz`.
2. `boundary zero` or `boundary periodic`. Then `units scalar` or
   `units thermal diffusivity` with a positive scalar in m²/s. Thermal
   jobs may append `capacity C` here, once, in J/(m³ K). Preserve this
   value in the public job descriptor, inspection, replay and reports.
   Without C the other queries remain available, including the
   temperature integral. Never infer a default heat capacity.
3. `terms R`, followed by R repetitions of `x` then a values, `y`
   then b values and `z` then c values. Factor order follows M01.
   Generator output must be expressible as these records.
4. `history L` followed by L ordered operations. `heat t` applies t
   steps. `filter` is followed for each of x, y, z by its axis name,
   a positive tap count and that many signed offset and weight pairs.
   Require distinct offsets per axis, allow duplicate mapped indices.
5. `queries J` followed by J observations. Each starts with a heat-step
   or filter **sequence position** in the expanded history, from 0 to
   the total number of passes. A zero-step action adds no pass. Finish
   with `end`. All coordinate triples are in x, y, z order.

| Query tokens after position | Interpretation |
| --- | --- |
| `point i j k` | One stored-grid coordinate. |
| `box i j k a b c` | Start and positive extents in index units. Any extent of one gives a section. |
| `gradient`, `second`, `laplacian` or `integral` followed by the same six integers | Diagnostic over the box. Integral returns both sum and volume integral. |
| `energy i j k a b c` | One signed excess energy in J for the box. Require thermal units, capacity and a history containing only heat steps through this query's position. Position zero is valid. |
| `depth i j a b` | Depth sum and line integral over a window on the xy plane. |
| `sample x y z` | Trilinear interpolation in physical coordinates. |
| `resample ox oy oz hx hy hz a b c` | New physical origin, positive spacings and dimensions for sampled output. |

An explicit box covering the entire source counts as consent to export
the full field. Enforce the same byte and time limits as for any other
query. Query extents do not redefine the source dimensions. Emit in job order
or include a stable query ordinal if streamed out of order. A saved job
includes the original factors, full history, boundary and observations,
never serialized Mesh handles. No lossy rewriting. Replaying a saved job
must yield the same exact answers or validated enclosures of the same
observations. Document the replay cost. This is not a constant-time
checkpoint format.

### Example input for the future reader

```text
VOL1
grid 2 2 2
origin 0 0 0
spacing 1 1 1
boundary periodic
units thermal 1 capacity 16
terms 1
x 1 0
y 1 0
z 1 0
history 1
heat 1
queries 4
1 point 1 1 1
1 integral 0 0 0 2 2 2
1 depth 0 0 2 2
1 energy 0 0 0 2 2 2
end
```

The point is 1/8, the discrete total and integral are both 1, and the
four depth sums are all 1/4. The step label is 0.25 seconds and the
energy above ambient is 16 J. Removing the capacity and energy request
and restoring the query count to three preserves the original answers.

## Execution and export

The executable supports the [five product actions](product.md). Use
`--backend dense|factored|mesh` for single execution. Default to Mesh for
`run` and `inspect`. Compare dense and Mesh by default. The independent
`factored` method is available for correctness checks and optional
diagnostics. Use `--precision practical|exact` with practical
as the default. Practical means interval enclosures through Mesh and
binary64 for the conventional implementations. Record these distinct
guarantees. Never relax a requested exact job. Exact Q through Mesh
and exact dyadic conventional arithmetic are required on T02–T03 and
the VOL1 example, including both exterior rules. For other exact jobs
report unsupported or range refusal if necessary. A user can save the
example as `pulse.vol` and request `mesh-volume run pulse.vol --backend
mesh --precision exact --out exact-pulse`. The replay file describes
the task. To reproduce arithmetic settings use the recorded precision
and limits from its companion report.

`--steps t` appends
heat steps and adds final observations matching the previous end queries.
`inspect` replaces queries with the requested final observation. The
comparison replays a single job on independent workers. Expose explicit
memory, time, output, numeric and Mesh policy settings with documented
defaults. Fail before writing if the chosen output directory exists.
Console exit codes are 0 success, 2 input, 3 unsupported or refused,
4 numerical mismatch and 5 runtime or I/O error. Never report a partial
comparison as a complete pass.

Store `case.vol`, `state.vol`, `report.json` and query results in the
specified directory. Provide streamed CSV with query ordinal, time
position, indices, physical coordinates, channel, unit and numeric value
or lower and upper bounds. Use exact fractions or round-trippable numbers.
Provide a portable grayscale PGM section with the selected scale,
orientation, physical extents and units in the report. The image is a
preview and cannot replace numeric output. Stage files in the destination
filesystem and publish only complete results. Surface write errors and
remove temporary files on failure.

## Build and distribution

Support 64-bit Linux (GCC and Clang), macOS (Apple Clang) and Windows
(MSVC C11) with CMake 3.20 or later. Provide GNU Make on POSIX systems.
Use the C runtime, native platform measurement facilities, the math
library where needed and public Mesh 1.x. No required solver, graphics
or network dependency. Default to serial CPU work. Avoid fast-math.
External comparison tools can be optional and must be versioned.

Expose a `Volume::volume` target and the `mesh-volume` executable.
Use the existing `Mesh::mesh` target if supplied by a checkout build,
otherwise `find_package(Mesh 1 CONFIG REQUIRED)`. Make consumes the
installed `mesh` pkg-config module. Install the Volume library, public
headers, target export and dependency information. Exercise static and
shared builds. Neither application execution nor installation requires
Lean, a source checkout or a development agent's build cache.
The formal package and reference have separate reproduction instructions.
Ship the MIT notice and record the origin and redistribution status of
all added data and code.
