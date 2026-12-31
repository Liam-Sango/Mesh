# G2 product specification

[Home](../README.md) · [Design](architecture.md) · [Acceptance](verification.md)

A simulation engineer wants to examine the arrival of a pressure pulse,
reflections, damping and interference in a repeating array. They need to
change the drive, place receivers across seams, inspect the field at any
saved step and export results for another calculation. The comparison
must answer whether the **same** simulation fits a smaller resource
budget and whether it finishes without a performance penalty.

## Scope

| ID | Required behavior |
| --- | --- |
| AC-F01 | Load or generate a 2D medium with reciprocal face couplings, physical spacing, time step, loss, wall terms, two initial pressure layers, source gains and a finite signed drive. Validate the entire job before advancing. |
| AC-F02 | Simulate the full discrete equation [M01](mathematics.md) for exactly the requested number of steps. Offer periodic axes, rigid cut faces, fixed-zero exterior terms and spatial damping. Keep material interfaces and interfaces between tiles coupled. |
| AC-F03 | Accept supplied repeating tiles or a full input with a proposed period. Check divisibility and every relevant value before reuse. Report the chosen period, repeat counts and cause of any refusal. |
| AC-F04 | Return pressure traces at specified grid coordinates from step zero, an ordered set of rectangular frames including full fields, and a restartable final state. Retain duplicate receivers and the order in the request. |
| AC-F05 | Pause at complete steps, save, reopen and resume with identical samples. Allow a fresh run from the original initial state with a changed drive or medium. Discard invalid reuse. |
| AC-F06 | Compare Mesh with the conventional full-grid stencil on the same job. Report logical size, retained pressures, pressure updates over the run, numerical agreement, actual backend, setup, stepping, extraction, total time, memory, output and any limit hit. |
| AC-F07 | Supply a reusable C library, thin example driver, offline fixtures, CMake and Make builds, tests, portable data and a short tutorial for an independent consumer. |
| AC-F08 | Validate sizes, enforce budgets, support cancellation and recover cleanly. A failed run cannot appear as a completed trace or a successful comparison. |

A default offline comparison must show the first arrival at a receiver
across a seam and the field at the source, with an exact reference
check and the cost breakdown. Provide a generated channel with a rigid
edge, a fixed-zero exterior and a lossy region. Users must be able to
choose the full domain as a single tile for an arbitrary admissible
source or a defect. A failed smaller period returns a diagnostic identifying
the first mismatched field and coordinate. Retrying with the full domain
is an explicit new choice with a new resource estimate.

### Planned driver examples

These commands describe the application to be built after approval.

```sh
acoustics compare --case quick
acoustics generate --case channel --out channel.ac2
acoustics run --job channel.ac2 --backend mesh --out run --stop 8
acoustics resume --job channel.ac2 --backend mesh --checkpoint run/state.ac2 --out tail
acoustics run --job channel.ac2 --backend full --out direct
acoustics run --job channel.ac2 --backend tile --out native
acoustics compare --job channel.ac2 --out comparison
acoustics report --input comparison/results.jsonl
```

Use T09 for `quick` and the 32-step T10 channel for `channel`.
The default comparison directory is `quick-results/` for the quick action.
It must be absent before the run. An explicit `--out` overrides it.
Resume requires a backend because a valid common checkpoint can serve
all three. See [the cases](verification.md).

On success print the physical dimensions, steps, probes, a short pressure
trace, and locations of data files. For comparisons also print the
validated result, raw totals, scoped ratios and performance verdict
against the full grid. The separate `tile` run checks the same spatial
reduction in native C. Label its results as diagnostics. Produce a
portable graymap preview with a shared fixed
signed scale documented in the manifest. Exact frame data remains the
authority. A user can inspect frames or make a later animation without
using an external viewer during the comparison.

## Invariants and limits

Both time layers are part of the state. Every possible future pressure
depends on the same material, history and source schedule. All paths
preserve the complete field, including points without receivers, in
addition to the requested observations. There is no subsampling, source
replication to force a fit, replacement of open boundaries by periodic
ones, reduction of propagation distance, precision change or output
omission. Equal phase, amplitude and arrival samples follow from exact
field equality. No claim is made about arbitrary continuous geometries,
3D radiation, nonlinear shocks, fluid flow, a perfectly matched layer
or a solution free of the common grid's numerical dispersion.

**AC-C01** counts the spatial pressure updates across the simulation
and the pressure values retained at each step. **AC-C02** measures
end-to-end costs and throughput, both during propagation and including
output. **AC-C03** compares the largest tested logical domains under
a shared budget. All three use the conventional full grid as their
baseline. Application acceptance requires exact results and the
full-grid performance checks in [verification](verification.md).
