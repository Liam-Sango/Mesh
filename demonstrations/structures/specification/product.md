# G4 product specification

[Project](../README.md) · [Mechanics](mathematics.md) · [Interface](architecture.md) · [Cases](verification.md)

Mesh Structures will support linear static structural studies from a
C11 host or a small offline driver. A user supplies or generates a model,
solves it, inspects load paths and tests modifications. The same input
and action stream drive both backends. These interfaces are requirements
for the future application. Today only the fixed references run.

## A bridge investigation

A designer wants the deflection of the upper chord above a pier, the
response to losing a diagonal, and the best place to add material.
Provide this complete example after installation.

```sh
structures compare --case quick --out quick
structures generate --case bridge512 --out bridge.stm
structures solve bridge.stm --backend conventional --out initial
structures investigate bridge.stm --backend mesh --out study
```

```text
case port
solve full
probe top256 y down
sweep v256 12 1/512
remove diagUp3
solve full
render damaged.svg 20
restore base
case gravity
study remove-each
study reinforce-each
rank compliance mass
accept best
solve full
save strengthened.sts
quit
```

Start on the generated model with the default positive properties in
[M11](mathematics.md). A sweep is a family of independent alternatives.
Report all 4,096 ordered readings and the range. The subsequent removal
edits the original bridge. The two studies evaluate alternatives of the
restored structure. Use the latest study for ranking. After applying
its first eligible improvement, rerun the entire solution, report the
actual change and save the revised model. If there is no eligible
improvement report that status and leave the base unchanged. Ship the
script as `study.txt` and provide a smaller frame with user-editable
material, section and load records. Support the same actions via the API.

```sh
structures run bridge.stm --script study.txt --backend conventional --out direct
structures compare bridge.stm --script study.txt --out paired
structures resume study/strengthened.sts --backend conventional --out replay
structures report paired/results.jsonl
```

## Mandatory features

Every row is required. Use [A02–04](architecture.md) statuses, units,
transaction and ordering rules. No user needs to edit source code.

| ID | Action and acceptance result |
| --- | --- |
| ST-F01 | Generate or import a planar or spatial model. Inspect node coordinates, member endpoints, releases supported by the element type, local axes, spans and connectivity. Reject duplicate IDs, zero lengths, ambiguous orientation or unknown endpoints. |
| ST-F02 | Assign named material records including elastic modulus, density, Poisson ratio and derived shear modulus. Validate ranges, units and ownership. Editing one material invalidates every dependent member. |
| ST-F03 | Apply named sections with area, two second moments, torsion constant and recovery points. Report volume and mass. Reject missing properties used by the element. |
| ST-F04 | Solve pin-jointed axial bars in either dimension. Preserve direction, extension, signed force, strain and stress. |
| ST-F05 | Solve constant-section Euler–Bernoulli beams under endpoint forces, end moments and constant line loads. Recover translations, rotations, section forces and fibre response. |
| ST-F06 | Connect planar and spatial frame elements. Include axial extension, two bending planes where applicable, rigid joint rotation and spatial torsion. Join trusses to frames through translations. |
| ST-F07 | Assemble and inspect the exact element maps, global sparse system, constrained system and selected reduction. List counts, order, rank and validation failures. |
| ST-F08 | Apply pins, global-axis rollers, clamps and nonzero prescribed components. Preserve prescribed motion when updating a member. Reject contradictory restraints. |
| ST-F09 | Add nodal forces and moments, uniform frame loads and gravity. Recompute dependent loads after changes. No bending transfer through a truss joint. |
| ST-F10 | Solve multiple load cases, linear combinations and moving nodal loads. Return the complete ordered response envelope, including its governing case. |
| ST-F11 | Recover the complete displacement and rotation field or user-selected probes. A request for all coordinates always includes the constrained coordinates. |
| ST-F12 | Return reactions, free-coordinate residuals, whole-structure force and moment checks and work balance. Identify instability, uncertainty and resource refusal separately. |
| ST-F13 | Return per-member axial strain, stress and force, bending moments, transverse shear, torque, energy and interpolated observations where defined. Use member-local signs and label absent quantities. |
| ST-F14 | Add, replace, resize, remove or restore members, change supports, materials and connectivity. Validate changes atomically, expose invalidated regions, and preserve the prior session on rejection. |
| ST-F15 | Evaluate direct and adjoint scalar sensitivities for fixed geometry under parameter changes to E, A, I, J, density and load scale. Return both a derivative and a finite alternative with units. |
| ST-F16 | Examine every single removal, selected simultaneous losses and cumulative edits. Report stable, mechanism, uncertain and invalid cases, including the identity of failed alternatives. |
| ST-F17 | Rank reinforcement and replacement by compliance, displacement or stress improvement, optionally per added mass or cost. Apply cost and mass ceilings. Report ties, ineligible and infeasible proposals. Apply a positive winner with `accept best` or choose any current eligible proposal with `accept id <id>`. |
| ST-F18 | Display the original and deformed model, support and load symbols, member forces and stresses, signed differences and critical locations. Export SVG and ordered moving-load frames with a manifest. |
| ST-F19 | Save and restore models, named configurations, investigations and ordered results. Resume on either backend. Recompute caches after restore. |
| ST-F20 | Export machine-readable reports, node, section and reaction tables, failed cases, rankings and a reproducible study bundle. Keep absolute measurements available without a renderer. |
| ST-F21 | Report actual route, time, arithmetic, coefficient widths, storage, preparation, invalidation, recovery, refusals and largest verified workload under matched budgets. |
| ST-F22 | Supply an embeddable library, offline driver, checkout, standalone and installed-consumer builds, tutorials and test data. Preserve the default Mesh build. |

## Decisions that must survive a change of representation

Use the complete physical model even for a single probe. Reduce only
the algebra. Axial directions, rotational coordinates, load paths, material
and member laws, constraints, solution criteria, requested quantities
and their ordering remain identical. The conventional implementation
may use its ordinary optimizations. A calculation that cannot return a
required result reports a reason. Never silently drop an unstable case,
change precision, suppress reactions or replace a changed model by the
last stable result.

**ST-C01 is mandatory at specification and application review.** Prove
and execute at least 601× fewer repeated scalar operations for the M11
bridge probe relative to the M12 sparse substitution baseline. Keep
ST-C02 whole-workflow performance, ST-C03 matched capacity and ST-C04
local reuse as distinct decisions. Application acceptance requires the
paired gates in [verification](verification.md) as well as C01.

The physical scope is small-displacement, linearly elastic static analysis
of straight, prismatic members with ideal connections. Moving loads are
successive static events. No dynamics, contact, yielding, geometric
instability analysis, fatigue, buckling resistance, solid or shell
elements, design-code approval or prediction of material fracture.
Removal represents an explicitly prescribed loss of a component. A loss
of rank reports a mechanism in this linear model. An optimal row is
optimal only among the evaluated candidates.
