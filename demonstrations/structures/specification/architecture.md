# Structures application contract

[Product](product.md) · [Physical definitions](mathematics.md) · [Routes](specialists.md) · [Tests](verification.md)

This is the implementation handoff. The [C references](../reference/Makefile)
are fixed checks and have no application ABI.

## ST-A01 · Separation

| Location | Ownership |
| --- | --- |
| `include/structures/` | Installed versioned, size-tagged C11 views, opaque handles, statuses, units and callbacks |
| `include/internal/` | Project-private assembly, checked storage, exact numbers, backend and file contracts |
| `src/core/` | Physical model, edit transactions, dependency revisions, load descriptions, ordering and units |
| `src/conventional/` | Independent element scatter, sparse analysis, symbolic and numerical factorization, solves, reference recovery |
| `src/mesh/` | Public descriptors, reduction construction, specialist execution, cache validity, host reconstruction and accounting |
| `src/analysis/` | Case management, investigations, verification, sensitivity, ranking and envelope generation |
| `src/io/` | Bounded records, checkpoint and replay, SVG, CSV and JSON |
| `src/application/` | Thin terminal driver and isolated benchmark supervisor and workers |
| `configurations/`, `datasets/` | Versioned original bridge and frame generators, models, load scripts and hand results |
| `docs/`, `examples/`, `tests/`, `benchmarks/` | Guides, installed consumers, regression tests, comparison recipes and report regeneration |

Share raw model validation, command semantics, checked number primitives,
output formatting and the paired harness. Require separate physical scatter,
linear algebra, invalidation and solution checks. Do not give either
backend the other one's assembled system or response. Keep the small oracle
independent. Both may use a trusted common immutable input. The registered
Mesh path must exercise the applicable substantive R02–13 calls. Report
every host-only operation and the exact backend actually used.

Use four spaces per level and the library's C11 warning set. Treat
warnings as errors in the verification builds. Prefix exported functions
with `st_`, public types with `St` and constants with `ST_`. Use
`st_internal_` for cross-file private names. Prefer file-local helpers.
Only install `include/structures/`. Document arguments, units, ownership,
lifetime, admissibility, errors and failure outputs in each public header.
Comment sign conventions, numerical invariants, exceptional branches
and non-obvious bounds at their implementation. Separate unit, physical
regression, backend comparison, resource and installed-consumer tests.

## ST-A02 · C interface and limits

Use a version 1 configuration containing backend, policy, limits, case,
output selection, allocator, diagnostic sink and cancellation token.
Lengths count elements except explicit byte spans. Indices start at zero.
All model arrays use declaration order. Write a separate embedding example
that does not construct command strings.

| Function group | Contract |
| --- | --- |
| `st_model_create`, `st_model_read`, `st_model_write` | Deep-copy records or read bounded bytes, validate M01–03 and return an immutable owned `StModel`. Writing emits canonical records. |
| `st_open`, `st_inspect` | Retain the model and create a private serial `StSession` with the caller's limits. Return active DOFs, free dimension, rank, nullity or M03 diagnostic, revision, loads, selected method and preparation counters. Support independent sessions. |
| `st_apply`, `st_restore` | Validate one transaction of typed edits against a copy. Recompute all dependent data, then atomically publish the model, load and revision. Restore a named state without borrowing its handles. |
| `st_solve`, `st_probe`, `st_sensitivity` | Solve full fields, scalar observations or derivatives for the selected case. Stream typed ordered records with IDs, units and precision. Always include a status. |
| `st_study`, `st_rank`, `st_accept` | Evaluate isolated candidates or ordered load positions and return a versioned immutable result set. Check the A03 study key before ranking. Require the full current ranking key before applying a named eligible row or the positive best row. |
| `st_snapshot`, `st_resume`, `st_render`, `st_report` | Persist the state, rebuild on the selected backend, export a view or regenerate a report from recorded results. |
| `st_close`, `st_model_release`, `st_study_release`, `st_snapshot_release` | Release once via the creating allocator. Null is allowed. Closing a session releases all owned handles. No other session is invalidated. |

Callbacks borrow views until return. The caller copies retained values.
No application-global state, terminal, implicit paths or process exits in
library routines. Reject reentry. Check cancellation between members,
partitions, solves, cases and output blocks. Bound each blocking Mesh call
by the configured context. Return null on failed construction. On failure
discard staged changes and incomplete output, return delivered prefix
counts and leave the last committed session usable. A stable base with an
unstable candidate yields a completed study row with no solution. A
direct edit creating a mechanism is rejected with the same diagnosis.

Statuses distinguish success, malformed input, version, invalid geometry,
material, restraint, load, decomposition, incompatible revision, mechanism,
unresolved accuracy, uncertified sign, budget, size, allocation, cancellation,
I/O, backend failure, no eligible candidate and mismatch. Return 0 on
complete driver runs including expected failed study rows, 2 for invalid
inputs, 3 for a resource or accuracy refusal, 4 for a mismatch, 5 for
other failures. Capture the failing stage, ID, counter and reason.

Use checked 64-bit indexing and preflight all products. Version 1 ceilings
are $2^{20}$ nodes, $2^{22}$ members, $2^{16}$ properties per kind,
4,096 load cases, $2^{20}$ actions per session, $2^{24}$ candidate/load
pairs and 1,024 recovery stations per member. Cap sweep bit counts at
20. Cap each input file at 256 MiB, each number at 4,096 input bits and
each intermediate integer at $2^{20}$ bits. Apply lower caller and worker
budgets before allocation. Stream large outputs. No guarantee all joint
maxima fit. Never silently replace exact values by machine floats.

## ST-A03 · Models and investigations

Canonical files are ASCII, LF, one record per line and one space per token.
Accept CRLF. Use unsigned decimal counts without leading zeros, signed
reduced rational `num/den` with positive denominator, or exact decimal
input without exponent. Emit rationals in reduced form. Names match
`[A-Za-z][A-Za-z0-9_]{0,62}`. Unique within type. Controls and IDs are
case sensitive. Use the M01 units. Coordinates always have three
components. In 2D use zero z and zero out-of-plane loads except moment z.

```text
STM 1
dimension <2|3>
nodes <count>
node <id> <x> <y> <z>
materials <count>
material <id> <E> <nu> <density>
sections <count>
section <id> <A> <Iy> <Iz> <J> <point-count>
fibre <y> <z>
members <count>
member <id> <bar|frame> <from> <to> <material> <section> <refX> <refY> <refZ>
restraints <count>
fix <node> <x|y|z|rx|ry|rz> <value>
cases <count>
case <id> <item-count>
point <node> <Fx> <Fy> <Fz> <Mx> <My> <Mz>
line <member> <qx> <qy> <qz>
gravity <ax> <ay> <az>
end
```

Repeat the corresponding record once per item. A section owns its immediate fibre
rows. A case contains exactly item-count records selected from point,
line and gravity, summed in declaration order. Allow at most one gravity
item per case. Point loads must name active DOFs for nonzero entries.
Lines are global uniform frame loads. Store zeros for unused bar section
entries, unused rotation references and planar-only absent axes. Require
at least one fibre per bending section. Bars share joint translations
and transmit no moments. Frames are rigidly connected. Reject partial
rotational releases, repeated restraints, dangling or ambiguous references,
contradictory dimensions and trailing content.

```text
case <id>
combine <count> <case> <scale> ...
solve full
probe <node> <axis> <up|down>
sweep <bar> <bits> <step>
stations <count> <s> ...
sensitivity <member> <E|A|Iy|Iz|J|density|load> <increment>
remove <member>
replace <member> <material> <section>
model <path>
mark <name>
restore <name>
study <remove-each|reinforce-each|material-each>
study candidates <path>
move <count> <node> ... <Fx> <Fy> <Fz>
rank <compliance|displacement|stress> <absolute|mass|cost>
accept best
accept id <id>
render <path> <scale>
save <path>
quit
```

Use the first load case initially. `combine` forms a weighted load sum
from distinct case IDs with one shared lift. `probe` selects x, y or z as the component
of translation, positive for up and negated for down. Default probe
is downward y at the first free y. If absent require an explicit valid
probe before using one. `sweep` uses the M11 signed binary code times
step, enumerates every alternative independently and changes E only,
holding mass fixed. Check positive resulting stiffness. `stations`
sets the ordered station list, including repeats. A sensitivity reads the signed active translation. The typed interface
also accepts a fixed linear functional on translations or rotations in
the declared basis, including twist about a member axis. Give its units.
A sensitivity parameter changes the specified member only by copy, or the whole load multiplier
from one for `load`. Return the M08 differential and change under the
supplied finite increment. Reject invalid increments.

`remove` also removes dependent member line loads and gravity shares.
`model` replaces all records atomically, permitting new nodes, restraints
and topology. Retain the case and probe by ID or reject incompatibility.
`mark` stores a named physical revision including the current case,
probe and stations. `base` is reserved for entry. Materialize candidate
edits as complete models to support multi-member losses. The typed API
also permits atomic lists of adds, removals, replacements and restraints.

Default independent studies iterate members in declaration order. Remove
one, double its area and all section inertias, or replace its material by
one with $5E/4$ at unchanged density and Poisson ratio. Doubling represents
two coincident sections with unchanged fibre positions. Record the
assumption. Default costs are one study unit. A `STC 1` file contains
`limits <mass|none> <cost|none>`, `candidates <count>`, then
`candidate <id> <positive-cost> <model-path>` rows and `end`. Compare
only jobs with matching observation and load definitions by ID, retaining
the defined effect of edits on gravity. Disallow a changed external
point load disguised as reinforcement. Return incompatible cases as
unranked. `move` adds the specified force to the active
load at one node at a time with no carryover and exports envelopes.

Bind every study to the canonical model and revision, observation
revision, ordered load IDs and weights, probe with sign and units,
ordered stations, generator version or frozen input records, ordered
candidate IDs, edits and costs, and both optional ceilings. Include
relevant accuracy settings when results depend on them. Advance the
observation revision on a change of load, probe, stations or study
recipe including limits, even if a later action restores the old values.
Invalidate incompatible rows and orders. Rebuild before ranking from
changed study inputs. An objective or normalization change alone can
rerank the same complete observations. Bind the order to both selectors
and its entire study key. Compare exact content before any acceptance.
On mismatch return incompatible revision without solving, publishing
a row or changing session state. A save changes only the cursor for
these purposes. See [M14](decisions.md) for fixed-revision controls.

`accept best` takes the first ranked row only if its gain is positive.
`accept id <id>` selects the exact ID from the current eligible order,
including a tied, zero-gain or negative-gain row. Thus `accept id best`
refers to the candidate named `best`. The typed API distinguishes these
choices with a separate selector. Return no eligible candidate for
an absent or excluded ID, an empty order or a nonpositive automatic
winner. On success solve the chosen edit afresh and commit once.
Never replace the requested ID with the first tied row.

Use `STS 1` followed by `cursor <action-count> <revision>`, the original
and current STM blocks, canonical case or combination, probe, stations,
`marks <count>`, then each `mark <id>` with its STM and selections.
Include `study none` or the latest compatible study recipe, ranking
request and observation revision. For built-in studies save the
generator version, base revision, ordered member IDs, edit rule, load
selection, costs and limits. Regenerate each independent candidate
from that base. For external candidate paths freeze the exact model
bytes once per distinct input with a content-checked file index.
Never serialize thousands of generated copies of the base model. End
with `end`. Recover a study by deterministic replay before allowing
`accept`. Capture rejected requests as diagnostics, never as edits.
Cursor counts successful actions including save and excluding quit.
Bump the revision only on a committed model change. Restore reconstructs
the model at a new revision. Checkpoint resume retains its saved revision.
No serialized pointer, factor or plan. Require relative file tokens rooted
at the selected input/output directory. Freeze all referenced inputs
in the replay bundle. Reject overwrites and incomplete records.

## ST-A04 · Reporting and visualization

Write `model.stm`, `actions.txt`, `answers.jsonl`, `nodes.csv`,
`members.csv`, `reactions.csv`, `cases.csv`, `results.jsonl` and
`final.sts` where applicable. Preserve original IDs, sequence and case
indices, sign conventions, units, exact fractions or outward intervals
and status including null reason. Full output follows node, DOF, member,
station and fibre declaration order. A study stores per-case status,
probe, maximum requested absolute displacement and stress with governing
ID, compliance, energy, mass, cost and equilibrium diagnostic. Allow full
field retrieval by candidate ID. Keep a separate probe-only sweep with
one response per row. Designate one authoritative copy of each large
field. CSV tables may carry the field values with the JSON record
referring to the table and row range. For identical member values
across stations, reference one value by ID and retain every station
index. Save requested full solutions. Independent checks of other
fields can consume one deterministic replay at a time and store
the validation outcome and digest. Count the cost of all requested
recovery and all saved bytes, including the checkpoint. [T18](verification.md) fixes the comparison boundary.

A rendering uses physical coordinates plus scale times translation.
Sample frame centrelines by the M02 cubic. Overlay undeformed members,
labels, prescribed directions, reactions, deformed shapes and a legend
with physical units and scale. Supply xy, yz, xz or isometric projection
for spatial views. Distinguish missing and unstable results. Link each
visual value to authoritative output by ID. Write one numbered SVG per
moving position and a JSON manifest of case, position and file IDs.
Escape labels and use no external resources. Keep the same color limits
through a sequence. `report` reads raw results and emits a text summary
and derived JSON. A renderer is never required to use the library.

## ST-A05 · Deployment

Target 64-bit Linux GCC/Clang, Windows MSVC and macOS Apple Clang.
Use C11, project-local checked number helpers, OS measurement APIs
and public Mesh 1.0.0. Ship source, MIT license, dependencies and notices.
Python belongs to the fixed certificate generator only. No Lean, Python,
sibling project, plotting software or network dependency for end users.
Additional library dependencies require approval.

Provide static and shared targets `Structures::structures`, the thin
executable and an installed package. CMake 3.20+ defaults to
`find_package(Mesh 1 CONFIG REQUIRED)` and `Mesh::mesh`. Permit explicit
`-DSTRUCTURES_USE_CHECKOUT=ON`. POSIX GNU Make uses pkg-config `mesh`.
Keep the root build unchanged. Planned commands per linkage include

```sh
cmake -S . -B build/app -DCMAKE_BUILD_TYPE=Release
cmake --build build/app --config Release
ctest --test-dir build/app -C Release
cmake --install build/app --prefix "$PWD/build/install" --config Release
make check
make install PREFIX="$PWD/build/make-install"
structures compare --case quick --out quick
```

Test from the checkout, a clean standalone copy with an installed Mesh
and a separate installed C consumer with no project sources on its
include path. Set the runtime path and executable PATH explicitly.
Keep the opt-in driver outside Mesh. Export all project-local records
and the tutorial without any references to a parent's build directory.
