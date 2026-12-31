# G3 product specification

[Project](../README.md) · [Operations](operations.md) · [Mathematics](mathematics.md) · [Public design](architecture.md) · [Acceptance](verification.md)

**Mesh Inference** will be an embeddable discrete probability and
reliability engine. The application must let an analyst build a model,
investigate a fault, compare changes and reproduce the entire session
on another machine. All commands and interfaces on this page are
planned. Only the [specification witnesses](../reference/Makefile)
are implemented.

## An investigation

A supply feeds eight branches. Each branch serves six loads. Two loads
on the first branch lose power. How likely is the feeder to be down?
Is the supply itself down? What happens to the diagnosis when a load
on another branch is confirmed live? What is the chance of losing any
of the 48 loads? Would an independent backup help if both paths still
share a common supply?

The [radial model](mathematics.md) gives an exact posterior of
$24320/26273$ for the first feeder being unavailable after the two
outages. Confirming an operational load on another branch changes it
to $256/287$. An operational load on the first branch instead rules
out that feeder outage. Both results must follow from the original
joint distribution. A diagnostic probability of an unavailable feeder
includes upstream outages. To diagnose a **local** feeder fault use the
joint event that the supply works and the feeder is unavailable.

The supplied network is a synthetic training example. A variable may
represent availability, a fault, a sensor reading or any other finite
state. The engine must accept models unrelated to electrical systems.
A paired experiment must use the same variables, states, dependencies,
exact coefficients, evidence history, requested outputs and decisions
on both backends.

## Mandatory behavior

| ID | Starting point and observable result |
| --- | --- |
| IN-F01 | Create a Bayesian network by naming finite variables, parent lists and conditional rows. Validate acyclicity, one mechanism per variable and exact unit row sums. Report the offending axis or row. |
| IN-F02 | Read or construct general discrete factor graphs including loops, disconnected regions and shared causes. Accept nonnegative rational potentials. Reject a model with zero total mass. |
| IN-F03 | Inspect and replace priors, conditional tables and local weights. Preserve explicit zeros, state labels, scope order and exact fractions. Reject malformed dimensions and negative probabilities. |
| IN-F04 | Mix binary and multivalued axes. Preserve distinct external IDs and the caller's axis and state order through internal reordering. |
| IN-F05 | Insert, replace and retract hard observations or rational likelihoods. Show the active evidence, its mass, the exact ratio to base mass and inconsistent evidence explicitly. Recovery must be possible by editing or clearing the evidence. |
| IN-F06 | Request singleton, joint or full tables, including observed variables. Return every cell in requested order, zeros included. A refused output must identify its size or limiting resource. |
| IN-F07 | Evaluate conditional probabilities of named events under the current observations and report the evidence weight. For impossible evidence return the zero mass and an undefined status for dependent quantities. |
| IN-F08 | Recover a globally most probable complete explanation with exact weight and posterior. Break ties by the first state tuple in declared variable and state order. |
| IN-F09 | Return reliability, outage probability, posterior local fault probabilities and expected counts or integer-weighted losses. Retain dependence through common causes and redundancy. |
| IN-F10 | Change a mechanism or dependency in a candidate copy, rerun the specified evidence and rank candidates by exact risk reduction, optionally per positive cost. Keep invalid and undefined candidates visible. |
| IN-F11 | Reuse prepared results on reads and recompute only invalidated regions on supported local edits. Report hits, rebuilds, reasons and actual route. Verify against a fresh calculation including after zero mass. |
| IN-F12 | Add or remove components, links and factors transactionally. Revalidate topology, evidence, queries and decomposition. Reject dangling references and keep the previous committed model on failure. |
| IN-F13 | Export a self-contained SVG and a machine-readable graph. Show labels, connectivity, observed states, selected posterior values, candidate changes and invalidated regions. Numeric data remains authoritative. |
| IN-F14 | Save a portable model, checkpoint and ordered investigation log. Restore on another backend, resume after the last acknowledged observation and reproduce the same scientific outputs. |
| IN-F15 | Compare the same workflow under the same budgets. Display validation, representation, setup, update and query costs, largest intermediate, memory, capacity and every failure. |
| IN-F16 | Provide a public C11 library, thin offline driver, Make and CMake builds, tutorials, local fixtures, tests, installed consumer and a standalone export. No change to the Mesh library or its default build. |

## Planned workflow

From a fresh directory after installation, `inference compare --case quick`
runs both methods, prints the exact diagnosis before and after evidence,
the numerical checks and measured resource totals, and writes
`quick-results/`. No plotter, network or external data is required.
Use an absent output path. See [T09–22](verification.md) for the jobs.

```sh
inference generate --case radial57 --out plant.inm
inference investigate --model plant.inm --backend mesh --out diagnosis
```

```text
observe load01 down
observe load02 down
joint supply feeder1
event local1
explain
observe load07 up
joint feeder1
render plant.svg
save branch.ins
retract load07
quit
```

The driver prints the mass and diagnosis after each relevant command.
A saved session records the model and observations at that point. A user
may supply their own [model file](architecture.md) or replay commands.

```sh
inference resume --state diagnosis/branch.ins --backend conventional --out resumed
inference run --model plant.inm --script investigation.txt --backend conventional --out direct
inference run --model plant.inm --script investigation.txt --backend mesh --out compact
inference compare --model plant.inm --script investigation.txt --out pair
inference compare --case diamond --out backup
inference compare --case capacity --out ladder
inference report --input pair/results.jsonl
```

Ship `investigation.txt` with the transcript and `diamond` with the
two-path comparison. Provide a second, non-electrical, multivalued
tutorial. Explain how to replace a mechanism while retaining its row
sums, distinguish diagnosis from a proposed change and interpret limits.

## What counts as success

- **IN-C01** compares coefficient slots with a fully materialized joint
  table, including the equal-width payload calculation. Report actual
  representation and intermediate storage separately.
- **IN-C02** measures complete elapsed time, peak memory, repeated
  investigation throughput and update work against a practical solver.
- **IN-C03** measures the largest validated logical job within each
  common resource envelope. State the structure, outputs and limits.
- **IN-C04** measures unchanged region results actually reused on an
  evidence stream. Record the extra storage and cost of that reuse.

The domain is finite discrete inference. No sampling, probability
rounding, independence assumption added for speed, loss of correlations,
loopy approximate iteration or reduced output is allowed. Continuous
variables, learned parameters, temporal forecasting and an unrestricted
causal interpretation of arbitrary factors are outside this version.
An explicit time-unrolled finite model is admissible like any other
graph. An input outside the chosen decomposition's capacity may require
a different exact schedule or a reported refusal.
