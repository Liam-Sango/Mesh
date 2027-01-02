# Mesh Volume product specification

[Project home](../README.md) · [Mathematics](mathematics.md) · [Requirements index](record.md) · [Operation coverage](operations.md)

**Status** — Specification, proofs and reference only. The commands
below describe the interface to implement. See the [review record](record.md).

## User outcome

A scientist with a field described by one-dimensional profiles wants
to see a cross-section, inspect local gradients and follow the spread
of heat over time. A simulation author wants the same operations in
an embedded C workflow. A performance engineer wants to reproduce the
comparison on another machine with an explicit memory ceiling.

The project must do all three. A fixed example that prints a storage
ratio, a standalone kernel benchmark or a viewer with precomputed frames
does not satisfy the product.

## First session

After building, run `mesh-volume demo`. No input file, network, display
server, proof tools or external numerical package is needed. The demo
generates the three-source case in [verification](verification.md), runs
the dense and Mesh methods, and displays the
following on one terminal screen.

- Physical extent, resolution, source, term count, boundary, step count
  and requested observations.
- Initial and final excess-temperature integrals and energy in joules,
  a probe history and a small text rendering of a section with its
  numeric range and scale.
- For each method, validation outcome, whole-run elapsed time, process
  peak when supported and coefficient count. Label the Mesh context
  peak separately. State the baseline and scope next to each ratio.
- The action for saving the same case, changing a parameter and trying
  the explicitly selected large example. Label the single run indicative.

A proposed complete session, using a writable directory, is

```sh
mesh-volume demo --out run
mesh-volume run run/case.vol --backend mesh --steps 8 --out later
mesh-volume inspect later/state.vol --point 16,16,16 --out probe
mesh-volume compare later/state.vol --out comparison
mesh-volume scale --profile capacity --out capacity
```

The first action writes a portable input and the original comparison.
The second replays that input with eight additional heat steps from
the input's recorded state. The third reads the final state and exports
one value without another heat step. The fourth replays the stored
history with the conventional dense and Mesh backends. The
last action is opt-in and honors a declared resource envelope. No action
implicitly overwrites earlier results.

## Mandatory behavior

Each requirement applies to both the application and its underlying
library unless it concerns presentation or orchestration. Test IDs and
decision rules are defined in [verification](verification.md).

| ID | Starting point and action | Required result and boundary |
| --- | --- | --- |
| F01 | Start the offline demo with default limits | Run dense and Mesh on the common task. Show the result, comparison and any failure. Return failure for a missing required answer. |
| F02 | Generate a field from specified point or plume sources, or load explicit factors | Accept unequal dimensions, signed coefficients, spacing, origin and boundary. Validate counts, order and units. A saved field reloads without a change to the source values. |
| F03 | Advance a thermal field for a chosen number of steps | Support zero steps, selected observation times, intermediate probes and restart. Report the thermal time where defined. Never reinterpret general filtering as elapsed time. |
| F04 | Apply the smoothing preset or a user separable filter | Accept distinct axis taps, signed offsets and weights, identity axes and a tabulated Gaussian kernel. Support zero exterior and periodic boundaries. Reject ambiguous or invalid kernels before execution. |
| F05 | Select a coordinate, axis-aligned region or section normal to any axis | Return numeric physical coordinates and values in documented order. Stream bounded tiles. An invalid or excessive request returns a diagnostic without a partial published result. |
| F06 | Request local differential measurements | Return first derivatives, individual second derivatives and their summed Laplacian on the selected region, with correct units. Repeated queries do not alter the state. |
| F07 | Measure a region or the entire field | Return the discrete sum and physical integral. Produce a depth-sum image over a requested window and distinguish it from a slice and a physical line integral. |
| F08 | Supply fractional coordinates or a new regular observation grid | Return trilinear values using the specified exterior rule. Accept coarser and finer grids, preserve aligned samples and enforce output limits. |
| F09 | Save, resume and consume results outside the application | Export replayable state, machine-readable measurements, scientific data and a viewable section. Verify a round trip in a fresh process. Preserve metadata, coordinate order and precision. |
| F10 | Select one backend or compare Mesh against optimized dense sweeps | Report requested and executed method, refusal reason, cost breakdown and correctness against a named reference or independent identity. Report any native factored diagnostics separately. Never substitute a different method silently. |
| F11 | Select resource limits, run the scale profile or request an oversized export | Estimate storage before allocation, respect limits, retain failed attempts and identify any unmeasured costs. No automatic escalation or unbounded full-volume export. |
| F12 | Link the library in another C project | Build, run two different inputs and recover from a rejected query without global configuration or console I/O. Provide one maintained consumer example. |
| F13 | Build from a checkout and from an exported project | Supply reproducible Make and CMake builds, tests, documented dependency versions, licenses and examples. No private Mesh headers or build-time dependency on a sibling project. |
| F14 | Supply uniform volumetric heat capacity and request energy above ambient | Report signed joules for a box or the whole volume. Allow changing capacity or diffusivity in a new job and preserve both on replay. Reject energy queries with missing or invalid physical metadata. |

## Scientific scope

Support positive rectangular three-dimensional grids, multiple independent
input terms and nonuniform **axis spacings** with constant spacing along
each axis. Preset thermal evolution uses uniform, constant diffusivity
and the discrete split step in M03. The application can be used simply
as a field processor without a physical clock. The supplied data and
reported observations determine the scientific interpretation.

The implementation must support both exact rational checks on small
integer/dyadic cases and enclosed numerical processing at useful scales
through the Mesh backend. Conventional comparators must meet the same
observation error requirement. The practical workload uses finite
dyadic inputs. Report unsupported precision combinations explicitly.

The initial scope excludes discovering a low-rank approximation of an
arbitrary scan, irregular meshes, spatially varying material coefficients,
a general PDE solver, volume rendering engines and claims of physical
validation against experiments. Never silently fit a dense scan or drop
small terms. A user needing every voxel may request streamed full output
with explicit consent and sufficient budget. Charge for all those bytes.

## Definition of done

F01–F14 and the tests linked in the record are mandatory. The 2048³,
4096³ and 8192³ two-step workloads must finish on the Mesh path under
the specified envelope and pass independent checks. Report the largest
validated voxel count under the same budget for each method, with
term counts and requested observations. It must remain possible to
run a genuine small comparison without a large allocation. No strict
speedup or process-memory factor is prescribed. T14 requires no
performance degradation against optimized dense sweeps at the
specified boundaries. T17 requires refusal outside the admitted field
family and a complete, checked full-volume export on a feasible case.
Failure, inconclusive evidence or a missing mandatory result blocks
acceptance even if the corresponding advantage claim is withdrawn.
Performance headlines require separate reproduction. Presentation
media follow acceptance.
