# Structures operation coverage and costs

[Requirements](product.md) · [Equations and units](mathematics.md) · [Proof index](proofs.md) · [Public registrations](specialists.md) · [Tests](verification.md) · [Captures](record.md)

Read every ID below with the ST prefix. Equations M01–14 define the
admissible data, signs and observation order. R01 is the host, R15 the
independent calculation. Other R numbers name the public registrations
in the linked table. Every row has passed the stated **specification**
checks. T01/E01 is the common Lean replay. T02/E02, T03–09/E03 and
T21/E05 plus T22/E06 are the executable checks. These results do not certify a future
application.

## From user requests to operations

| Features | Required paths | Engineering tests |
| --- | --- | --- |
| F01–03 | O01–03, O13–14. Model, units, properties, axes, mass, edits. | T11–13, T19 |
| F04–06 | O01–06, O10–11. Axial, beam and frame solutions. | T10–13 |
| F07–08 | O03–09, O13–14. Assembly, constraints, ordering, reduction and stability. | T10–15 |
| F09–10 | O03–05, O08–12, O14. Loads, positions, combinations and governing indices. | T10–12, T14–16 |
| F11–13 | O04–11, O13. Every coordinate, reaction, balance and section response. | T10–14, T16 |
| F14–16 | O01–14. Independent and coupled changes, derivatives, failure and recovery. | T10–17, T19 |
| F17 | O09–14, O16. Exact candidate answers, screens and rankings. | T11, T14–16, T19 |
| F18–20 | O01, O03, O10–14. Geometry, sampled fields, ordered values and resume. | T11–12, T15–16, T19 for rendering, serialization and interchange |
| F21 | O01–15. Work, peak, outputs, advantage and boundaries. | T11, T13–19 for measurements, limits and paired comparisons |
| F22 | Same calculations through the host API. Packaging has no additional mathematical operation. | T10, T19–20 for embedding and builds |

O16 links F02–04, F08–14, F17 and F19 in one study. Its
[complete trace](decisions.md) includes the units, applied loads,
scores, replay checks and costs.

## Constructions, proofs and checks

| Operation | Construction and Lean justification | C evidence and control |
| --- | --- | --- |
| O01 · physical records | M01–03. R01 computes lengths, projects the reference off the chord and normalizes. `normalize_axis`, `orthogonal_part`, `spatial_frame`, `plane_rotation`, `project3`, `dual_matrix`. Compute positive stiffness and mass in the declared units. `constitutive`, `coefficient`, `self_weight`. | [T21 orientation](../reference/pipeline.c) checks against the T07 rotation and rejects zero and parallel directions. [T07](../reference/sensitivity.c) varies material, section and mass. T09 covers irrational lengths. |
| O02 · elements | M02. R01 scatters the axial outer product, twist and each scaled Hermite plane. `truss_apply`, `rank_work`, `virtual_bending`, `beam_energy`, `torsion` and `work_transform` preserve local and global work. | [T07 truss, frame and rotated](../reference/mechanics.c) check 2D and 3D analytic joint, tip and energy values. T21 doubles first-span bending stiffness. |
| O03 · loads and restraints | M03. Integrate or lump loads once. Apply the prescribed lift once per combined load. `uniform_load`, `distributed`, `superpose`, `prescribed`, `lift_change`. | [T08 campaign](../reference/campaign.c) moves loads and changes gravity. T03 checks combined RHS. T21 compares the new clamp and self-weight terms with the physical beam. |
| O04 · assembly and apply | M03. R01 → R02. Sum shared entries, retain order maps, omit only zero. `assemble`, `reorder`, `omit_zero`, `assembled_work`. | [T03 sparse](../reference/corrections.c) multiplies each solution by the original CSR. T21 checks element forces without reading back the assembled operator. |
| O05 · structural solve | M03, M13. R03–05 and R14. Check permutation, pivots, forward, diagonal and backward equations. `pivot_pd`, `factor_answer`, `bar_pd`, `panel`, `stationary`, `rollers`. | T03 four loads reuse a single factor. [T02](../reference/bridge.c) checks all edited band pivots against [exact base elimination](../reference/bridge.py). T21 rejects a zero trailing pivot. `rank_split` and `pivot_kernel` justify the host diagnostic in `rank_check`, including pivot swaps, mode lifting and a nonphysical matrix. |
| O06 · private interiors | M04. R06 or R05 on local columns. Feed each reduced system to its parent and recover in reverse. `local_balance`, `local_unique`, `schur`, `nested_recovery`. M11 coupled fallback uses `guide_cuts`, `link_field`, `link_witness`. | T04 condensed boundary and both private fields against exact values, including singular removal. [T08 hierarchy](../reference/studies.c) compares nested series equivalents. [T08 insert_link](../reference/mechanics.c) retires a cached split and checks fresh R03–05 against R15 cuts. |
| O07 · one direction | M05. R05 builds the direction. R07, R10–11 evaluate with the correct load and probe. `rank_one`, `observable`, `rank_reduction`, `split_form`, `stability`, `loss_mode`. | T05 removal and reinforcement against guided equilibrium. T08 checks 36 full responses against determinants. T09 checks singular and near-zero denominators. |
| O08 · port sweep | M11–13. R01 or R05 → R07 → R10 → R11 → R14. `reciprocal`, `bridge`, `encoded`, `coded`, `read_bridge` and `certified_read`. Use the M13 weights in `encoded` for the small example. | T21 port derives H via R05, recovers every field from the public scalar and checks physical balance. T02 checks every exact value and all 8,134,656 coordinates against direct band solves. |
| O09 · coupled changes | M06, M13. Contract U and V using R13 or R01. Use R05 columns with the new lifted force. R08 verifies the dense descriptor. R09 solves the host-constructed small system. `modify`, `matrix_lin`, `woodbury`, `coupled_lift`. | T06 reinforcement, direct low-rank action and singular loss. T21 coupled uses actual R05 outputs for both routes. Check all four coordinates against the changed beam and analytic solution. |
| O10 · recovery and readout | M02, M07. R01 restores supports, reactions, strain, torque, shear, moments, fibres, energy and interpolated displacement. `frame_recovery`, `interpolation`, `shift_section`, `end_recovery`, `fibre`, `energies`, `global_balance`, `moment_work` and `field_count`. | T07 rotated frame checks force, moment, work and signed midspan values. T08 checks nonzero prescribed motion. T09 propagates bounds to stress and force. T21 compares every lifted coordinate. |
| O11 · sensitivity | M08. R12 → R11 for switches. R01 and R05 for tangent, adjoint and actual finite solve. `differentiated`, `adjoint_symmetric`, `derivative`, `compliance`, `finite_solve`, `linear_read_change`. | T05 signed derivatives. [T07 sensitivity](../reference/sensitivity.c) compares direct and adjoint answers for seven parameter changes against physical laws and independent finite changes. |
| O12 · decisions | M08. R01 scans cases in order and filters failed or ineligible rows before division. `per_mass`, `eligible`, `tied_maxima`, `envelope`, `separation`. | T08 campaign and hierarchy check both extrema, all ties, reversed choices, costs, caps and invalid denominators. T21 withholds an overlapping decision. |
| O13 · certification | M10, M13. R01 plus interval R07, R10–11. `root_cut`, `oblique_pair`, `corners`, `signed_quotient`, `two_pivots`, `peak_coord`, `two_sided_row`, `error_box`. | T09 uses `root_step` and `ticks` to refine an undecided comparison, then computes force enclosures. T21 pivot_interval and enclosure check both extrema against determinants, the contraction radius against R05 and reject an invalid bound. |
| O14 · edits and replay | M09. R01 checks the new cross entries before any local reuse. `coupled_spec`, `partition_cover`, `partition_refresh`, `retire_partition`, `same_block`, `refresh_all`, `pipeline`, `checkpoint`, `rejected`. | T08 edits and hierarchy compare each changed field against independent equilibrium and count actual cache hits. Linking and unlinking at fixed keys must both miss. T09 verifies refusal and subsequent success. File encoding is tested in T19. |
| O15 · work and storage | M12. R01, R15. `trailing`, `column_work`, `shared_loads`, `storage`, `adjoint_count`, `field_comparison`, `sweep`, `retained`, `live`. See cost schedules below. | T02 checks actual strict positions and the count per prepared probe. T21 gives a small unfavorable comparison. All C captures report Mesh accounting separately. |
| ST-O16 · staged ranking | [M14](decisions.md). Compute mass, loads, stresses and ordered gains. Bind scoring to the study and both choices to the full order key. `one_lift`, `ranking_spec`, `stale_study`, `accept_spec`, `stale_ranking`, `changed_selection`, `named_scan`, `named_match`, `named_eligible`, `current_winner`, `resume_ranking`. | [T22](../reference/decision.c) checks all nine lists against cuts. Apply B, W and N by ID. Reject missing and excluded IDs, stale selections at 7 and 8, and neutral automatic winners. Replay A from a snapshot. |

## Comparative work and intermediate storage

Count M12 arithmetic and scalar slots. Include all required inputs and
outputs on both schedules. Account for labels, indices, allocator peaks,
coefficient bits, precision retries, validation and file bytes separately
in T17–19. With $c_i$ later neighbors in column $i$, define

$$
d=\sum_i c_i,\quad S=n+4d,\quad
F=\sum_i(c_i+c_i(c_i+1)).
$$

$S$ counts substitution. $F$ counts a specified right-looking numeric
factorization, dividing each multiplier once, retaining the unscaled
column and updating each lower trailing pair once. The triangle identity
in `trailing` yields $F$. It excludes symbolic planning, which both
routes charge on pattern changes. This schedule gives a comparison
unit independent of implementation. For example, the exact T02 Python
check repeats divisions inside the trailing loop. Report that work on
the verification side. Never infer exact specialist internals or elapsed
time from $F$.

| Operations | Conventional calculation | Compact calculation, storage and crossover |
| --- | --- | --- |
| O01–03 | Build all $m$ elements, fixed-size rotations and constitutive terms. For local width $h_e$ visit $h_e^2$ stiffness and $h_e$ load slots per element. | Same initial work and model records. With fixed axes replace only affected terms, subtracting old and adding new, plus every incident load and lift. Full invalidation can cost more. A basis or support change can require fresh planning. |
| O04–05 | Scatter into both CSR triangles with $z$ stored entries, apply with at most $2z$ scalar operations. Factor and solve at cost $F+S$ and $n+d$ factor slots. | Same cold assembly. R04 costs $F+d$ for its left-looking schedule. For $p$ loads on fixed A use $F+d+pS$. A retained factor on the same schedule has the same cost. Relative to $p$ fresh R04 factorizations save $(p-1)(F+d)$. Store one RHS and solution at a time or charge all $pn$ outputs. T03 has $p=4$. |
| O06 | Solve the global system for $F+S$. A fully populated partition has $(b+\sum_i k_i)^2$ input slots. | Boundary width $b$, private sizes $k_i$. Store $b^2+\sum_i(k_i^2+2k_i b)$ coefficients plus $\sum_i k_i(b+1)$ responses. For a fresh block using R04 pay $F_i+d_i+(b+1)S_i+2b k_i(b+1)$ for factor, columns and scatter using dense products. Add boundary $F_b+d_b+S_b$ and $2k_i b$ per recovered interior. T04 stores 7 instead of 9 matrix slots before responses. Every R06 call recondenses. Retention across edits is explicit host work. Large interfaces and repeated calls can lose. |
| O07–08 | For each new stiffness repeat at least the specified triangular substitutions $S$ and normally also the changed factorization. | For a fixed port and load solve once for $w$ and extract H, then prepare the scalar family and retain its $k$ signed coefficients plus a constant number of scalars. For a distinct fixed force add its solve and contractions of up to $2n$ each. Count changed RHS solves whenever the force changes. Read one prepared linear probe in $k+2$ operations. Retain $n$ extra values to restore the field. A general R07 input requires $n(n+1)/2$ base entries and dense setup. Only the reduced port avoids that input. |
| O09 | Reassemble, factor and solve the new A. Applying a dense change alone uses up to $2n^2$ work and $n^2$ slots. | Rank $r$. R13 applies $UV^\top$ in $4nr$ multiply/add work with $2nr+r$ data and temporary slots. Include $2r^2$ for a separate dense middle product. For R09 with an old factor, spend $(r+1)S$ to obtain W and x. Dense $V^\top[W,x]$ and C products take $2(nr+r^2)(r+1)$ plus at most $r$ diagonal increments. Add an $r$-row solve, $2nr$ lift and the new stability check. Store W, the directions, small arrays and loads. R08 also stores $n^2$ and validates the base. T21 with $n=4,r=2$ is a correctness case with no promised saving. |
| O10 | Recover $n$ free and all prescribed entries, apply original rows, then visit the requested members and sample stations. | T02 field reconstruction from a port adds one scalar for the shared scale and $n$ multiplies. Recovery, reaction checks, section sampling, projection and physical exports then cost the same as direct for identical output. An output of $p$ fields contains at least $pn$ free entries. Streaming saves retained copies only. |
| O11 | For $p$ parameters and a single linear probe, reuse the primal factor. After assembling each derivative load, direct differentiation costs $pS$ and $p$ contractions. | One adjoint costs $S$ and the same $p$ contractions and derivative loads. T07 uses seven separate trials with different readouts. Reuse across parameters requires a common readout. Retain one $n$-vector per simultaneous adjoint. R12 uses the prepared denominator and its squared value with linear work in switch count plus returned coordinates. A finite alternative always pays for its actual solve. |
| O12–14 | Scan all scenarios and outputs for extrema, signed differences and validity. Check residuals against the original rows. Rebuild local contributions on each fresh model. | Same scans and all tied IDs. Exact comparison costs linear work per selection round. For a diagonal preconditioner use $O(z+n)$ row work and $O(n)$ temporary slots. Dense defect assembly can take $O(n^3)$ work and $n^2$ slots. Each interval product checks four corners. Recalculate on refinement. T08 saves six of sixteen local builds and constructs eight of sixteen nested leaf contributions. Rebuild every affected ancestor and charge storage for keys, responses and resumed state. No reuse across invalid keys. |
| O15 | T02 assembled substitution floor $95{,}150{,}080$ for 4,096 separate solutions. Budget all setup, checks, outputs and retained memory separately. | T02 prepared readings cost $57{,}344$, over 1,659× fewer arithmetic operations. Recovering all free coordinates with a shared scale per case gives $8{,}196{,}096$ including readings, about 11.61× against that floor before common reporting. This is a derived schedule. The T02 control computes the shared scale from each exported scalar. T21 has $n=3,d=2$ in leaf-first order, giving 11 substitution operations versus 14 for the prepared reading alone. |
| O16 | Independent two-cut solution. Both routes check complete keys and scan at most one eligible list per named choice. | [T22 work and storage](decisions.md) includes every rebuilt factor, score calculation, comparison and retained study. `decision_work` counts 60 solves including three named applications. |

These comparisons use the requested observation as the boundary. Do
not sum overlapping rows. For example, use O05 once inside O08 and
charge setup once before repeated reads. Never multiply a storage ratio
by an arithmetic ratio or extrapolate a probe result to an application.
T18 measures both practical baselines with preparation and outputs.

## Checkable schedules

**O04–05, O13.** R03 checks the requested permutation and makes two
passes over the $z$ entries. For a full symmetric pattern, each pass
also visits each strict filled position once via parent links. Budget
$O(n+z+d)$ index work and $O(n+d)$ index storage. In R04 each strict
factor entry contributes one multiplication by an earlier pivot and
one division. The updates cost $2\sum_i c_i(c_i+1)/2$. Thus the actual
left-looking scalar count is $F+d$ before checks (`s67_work`).
For a rank diagnostic on a failed factor the dense host fallback adds
$n^2$ coefficient slots and up to $\sum_{j=0}^{n-1}(j+2j^2)$ arithmetic
for multipliers and Schur updates. Charge swaps, remaining-block tests,
mode substitution and validation separately on either path.

**O06.** The retained schedule in the table uses R04 on local columns.
For $b=k_1=k_2=1$, forming two reduced sides costs twelve operations.
One boundary division and four recovery operations give 17
(`guided_work`). The R06 fixture deliberately exercises a different
schedule. Each of four states requests a condensation, a boundary solve
and each of two interior solves. These 16 complete condensations factor
32 private blocks and solve 64 private columns. They additionally
factor and solve 12 boundary systems and lift eight private answers.
Each column scatters one product and subtraction. Each lift does the
same. The public Bareiss solves include denominator clearing, row scales
and exact quotients even on scalar systems. Count these separately from
the 144 scatter and lift operations. Each selected recovery retains two
scalar responses. Count the singular control separately. In T08
`leaf_work` checks the rebuild masks against the changed springs.

**O06, O14.** T08 `response` scatters two fixed-end diagonal entries
and three four-entry spring updates, including the optional link with
zero stiffness when absent. Test up to two cross entries before checking
the two local keys. The eight split states incur ten local builds
instead of sixteen (`link_work`), storing two keys, two doubled Schur
values and a validity flag. Form $4t/(t+2)$ in three operations per
miss. Add the two values and check for zero. On success divide 8 by
their sum and compute both private coordinates as $[2/(t+2)]y$.
Thus six hits save 18 local arithmetic operations before checks.

The link branch copies this split state and retains the prior field
for validation. Both routes now pay for a fresh three-coordinate solve.
The assembled matrix has nine coefficients, four CSR offsets and nine
column indices. With later counts $[2,1,0]$ retain three pivots, three
strict entries, a three-entry RHS and three outputs. `link_work` gives
$F=11$, $F+d=14$ and $S=15$, so R04–05 costs 29 versus 26 for the
right-looking schedule. R15 independently checks M11 by cuts. Count
that work, the old-field residual and R14 exports as validation. After
removal both local values must be built again. No reuse gain is
claimed on this branch.

**O08.** T21 uses two strict slots in a seven-entry CSR. One R04 plus
R05 costs $8+11$. Forming $1/H$ costs one division. At dimension one,
R07 uses two base divisions, two one-term dot products (four operations),
a ratio, two offset operations, two operations per positive weight for
coefficient and minimum denominator, and two response operations.
R10 uses two further one-term dot products. This adds 40 including the
reciprocal. The R07 input, response and observed function each contain
16 scalar entries. The input is released before observation. Retain
the three-component direction and one unit probe. Each case incurs
14 reading and four field operations. Factor, direction, setup and
all fields give $19+40+4096(14+4)=73{,}787$. The comparable right-looking
direct schedule adds the supplied change once and factors anew,
$4096(1+6+11)=73{,}728$. Take both the codes and the corresponding
changes as supplied case inputs here. This narrow arithmetic comparison
excludes common assembly, validation, integer operations and exports.
The small case loses even before charging adapters. T02 has a different
size and output. Only its prepared scalar read enters C01.

**O09.** R08's dense descriptor has $n^2+3nr+r^2+2n$ slots before
validation scratch. This gives 52 for the two-span case. The R09
alternative retains the 8 entries of W, four of x, four in the small
matrix, two each for RHS and z, plus factors, input and the restored
field. Since the injections are selectors, the two-by-three gathered
input costs six reads. Forming C times that input uses 24 multiply/add
operations, initializing the matrix accumulator with the identity needs copies,
and lifting costs 16. A separate identity addition would cost two.
`coupled_storage` and `connected_count` check the descriptor,
repeated-call and small-loop substitutions.
