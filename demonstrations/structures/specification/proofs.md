# Structural proof index

[Mechanics](mathematics.md) · [Entry module](../formal/Structures.lean) · [Trust checks](../formal/Audit.lean) · [Capture](evidence/axioms.txt)

Every declaration below has the namespace prefix `Structures.`. Use
the [README](../README.md) for a standalone build. No sibling package
or additional axioms. T01 audits every named theorem, including helper
lemmas. Every theorem applies to its formal premises. The mapping below
identifies where the implementation has to establish those premises.

## From members to observations

1. Use ordered finite coordinate types and lists covering the complete
   basis exactly once. A `V` is indexed by those coordinates. `mat`
   and `dot` give row application and scalar observation. A packed or
   sparse record must map to those functions with the original labels.
2. A bar's projected extension determines a stiffness outer product.
   Scatter each contribution once. Use the prescribed lift for supports.
   For beams the two polynomial coefficients determine every bending
   row by virtual work. Axial, torsional and orthogonal bending terms
   compose additively with the transpose scatter. Shape functions use
   normalized stations. Restore physical units by M02.
3. Validate inverse columns against the original equations. Use the
   positive-definite case for uniqueness. `condense` constructs an
   exact reduction with both directions. `nest` composes reductions.
   `rank_reduction` supplies an actual rank-one instance. A multi-column
   solution checked by `woodbury` and uniqueness supplies the same
   recovery contract. Recompute the constrained RHS separately.
4. `pipeline` preserves the model and ordered results on committed
   actions. Use `partition_cover` for the T08 split and `refresh_all`
   for complete keys and dirty sets at each level, including the load
   and any order-dependent interpretation. Recompute all parents whose inputs have changed.
   The cache stores local responses, never an unchanged global answer
   inferred solely from locality.
5. For Bridge512, use all x and y coordinates after restraints. T02
   checks exact unit response, positive pivots, load sign, 12 switches,
   support count, matrix count and changed equilibrium. `read_bridge`
   connects those inputs to the solution of the original edited system.
   `certified_read` additionally counts the fold that produces that
   very value and proves the strict 601× inequality against the specified
   substitution schedule. `sweep` discharges the aggregate bound.
   `retained` checks the sharper count. No precomputed output is used
   by S27.

## Module obligations

### [Linear](../formal/Structures/Linear.lean) · M01–03 · F01–12 · R01–05

Imports `Std`.

Finite dot products are linear. A checked positive form ensures uniqueness. Correct forward, diagonal, backward and permutation equations imply original equilibrium. Runtime supplies pivot and permutation checks.

`total_ax`, `total_ext`, `scaled`, `dot_ax`, `dot_sym`, `matrix_lin`, `chain`, `zero_image`, `unique`, `compose_factor`.

### [Assembly](../formal/Structures/Assembly.lean) · M02–03, M07 · F01–14 · R01–05, R13

Imports `Structures.Updates`.

Assembly equals element application, including identical coordinates in multiple elements. Exact zeros may be omitted. Work is preserved under a dual rotation and injection. Prescribed lifts give the correct effective RHS. Verify coordinate axes, actual row ordering, constitutive constants and coverage in T03, T06–08. A rigid translation or rotation in the unconstrained null space checks the corresponding sum of forces or moments. T07 checks both for a rotated frame.

`swap`, `assemble`, `reorder`, `omit_zero`, `truss_apply`, `modify`, `rank_work`, `prescribed`, `balance`, `superpose`, `constitutive`, `frame_recovery`, `work_transform`, `plane_rotation`, `assembled_work`, `project3`, `dual_matrix`, `global_balance`, `moment_work`.

### [Beam](../formal/Structures/Beam.lean) · M02–03, M07 · F03–06, F09, F13, F18 · R01, R05

Imports `Structures.Linear`.

Hermite interpolation, polynomial shifts, integrated curvature work, endpoint forces, bending energy, uniform-load coefficients, torsion and section identities. M02 defines the signs and scaling for both planes. T07 checks uniform forces, frame assembly and physical tip responses with signed rotation scaling at two lengths.

`interpolation`, `shift_section`, `virtual_bending`, `end_recovery`, `uniform_load`, `beam_energy`, `frame_strain`, `torsion`, `tip_load`, `tip_scaling`.

### [Condensation](../formal/Structures/Condensation.lean) · M04 · F07, F11, F14 · R06

Imports `Structures.Linear`.

For independently invertible private blocks and valid response columns, reduction and lifting give equivalent systems. Index types may differ across children. Repeated application covers nested partitions. Recheck separability after edits in T04, T08.

`local_balance`, `local_unique`, `schur`, `nested_recovery`.

### [Updates](../formal/Structures/Updates.lean) · M05–06 · F11–16 · R05, R07–13

Imports `Structures.Linear`.

Exact correction, direct observation, singular direction and the positive denominator criterion. The latter uses symmetry, a positive definite base and positive directional flexibility. Multiple directions use the solved small equation and supplied W, allowing a singular middle coefficient matrix. T05–06 and T08.

`division`, `coeff`, `rank_one`, `direct_probe`, `observable`, `loss_mode`, `split_form`, `stability`, `woodbury`.

### [Analysis](../formal/Structures/Analysis.lean) · M03, M07–08 · F09–10, F12–17 · R01, R05, R12

Imports `Structures.Assembly`.

First-order balance including the changed load and explicit quadratic remainder, adjoint equality, compliance, switch derivative, finite changes, fibre stress, work and ordering. The coefficient, prescribed lift and finite solve identities apply to every single-parameter change in M08. T05, T07–08. Rank only eligible rows in ID order. Filtering preserves eligibility and all exact maximizers. Apply the maximum operation to the negated score for minima and remove winners to rank the remaining rows.

`differentiated`, `variation`, `compliance`, `derivative`, `finite_difference`, `per_mass`, `best`, `tie`, `envelope`, `distributed`, `self_weight`, `adjoint`, `adjoint_symmetric`, `energies`, `fibre`, `coefficient`, `lift_change`, `finite_solve`, `linear_read_change`, `tied_maxima`, `eligible`.

### [Session](../formal/Structures/Session.lean) · M04–09 · F11–20 · R01, R05–12

Imports `Structures.Condensation`, `Structures.Analysis`.

The physical model is retained in each job. Only solutions certified against that job may enter. The trace and restored suffix agree for arbitrary reads and complete valid action streams. Rejections preserve state. Matching component inputs justify a cache hit. T04–09 check concrete changes.

For T08 take `PartitionKeys.cross` to contain both private off-diagonal
entries. `coupled_spec` detects any nonzero entry. `partition_cover`
derives the premise of `reuse` from the dirty test on the previous and
next partitions, including the local keys. `partition_refresh` equates
the new table with a fresh build. `retire_partition` marks both
directions of a crossing dirty and removes all private values upon
coupling. For the fixed right stiffness and load the two local keys are
$p,q$. The C scatter must supply the complete cross list and the keys
must include every variable dependency. `guide_cuts` equates assembled
balance and independent cuts, `link_field` proves the unique linked
field and `link_witness` checks the old residual before and after insertion.

`recover_all`, `reuse`, `same_block`, `step`, `pipeline`, `checkpoint`, `rejected`, `unchanged`, `refresh_all`, `damage_response`.

### [Numerics](../formal/Structures/Numerics.lean) · M10 · F01–17, F21 · R01, R07–11

Imports `Structures.Linear`.

The order cut uses rational tests for a nonnegative square root, including the irrational T09 witness. Signed four-corner products, both denominator signs, residual and row bounds, the inverse-contraction bound and separation justify interval tests. The C witness checks signed stress contributions through force recovery. Actual rounding still requires a runtime check.

`residual`, `enclosure`, `row_error`, `separation`, `add_bounds`, `positive_ratio`, `root_bracket`, `root_cut`, `root_two`, `sub_bounds`, `segment`, `corners`, `negative_ratio`, `oblique_pair`, `signed_quotient`.

### [Flagship](../formal/Structures/Flagship.lean) · M05, M11 · F11, F14–15 · R07, R10–11

Imports `Structures.Updates`.

Equality of the full solution projection, exact reconstruction, reciprocal port evaluation, affine sign encoding, distinct settings and denominator positivity on the declared grid. Verify the model, signed weights, factor and probe in T02. Guided end values are checked in T04–05.

`reciprocal`, `bridge`, `same_as_full`, `fold_value`, `encoded`, `safe_grid`, `grid_unique`, `station_counts`, `guided_fixture`, `sign_bits`, `coded`, `read_bridge`.

### [Costs](../formal/Structures/Costs.lean) · M12 · F21 · R05, R07, R10–11, R15

Imports `Structures.Flagship`.

Visited column work, evaluated probe and count, 601× gate, repeated setup arithmetic, block storage and peak over a complete ledger. T02 supplies strict positions and the actual operation sequence. Memory bounds assume every live extent has been included.

`visit_count`, `solve_count`, `probe_count`, `reduction`, `sweep`, `retained`, `amortize`, `storage`, `live`, `pick_width`, `certified_read`.

### [Witness](../formal/Structures/Witness.lean) · M02–05, M11 · F04, F08, F12, F16 · R01–05

Imports `Structures.Costs`, `Structures.Session`.

The beamless bridge's diagonal constraint propagates each step, and its pin and first roller kill the remaining rigid motion. Positive bar work plus the absence of neutral motions gives positive definiteness. A coupled two-coordinate instance discharges the rank-update premises. T02 independently checks positive pivots.

`panel`, `stationary`, `rollers`, `sum_pos`, `bar_pd`, `example_lin`, `example_edit`, `assembled_pd`.

### [Certification](../formal/Structures/Certification.lean) · M02–03, M06, M10, M12–13 · F07–16, F21 · R01, R03–05, R07–11, R14–15

Imports `Structures.Witness`, `Structures.Numerics`.

Recompose the positive-pivot factors, check a left inverse for the transformed rows and use uniqueness for the original-order solve. In T21 the new beam load includes the changed support lift and line load. The coupled correction agrees with fresh equilibrium. The attained coordinate argument bounds both signs of every displacement error from the measured residual and defect rows. Factor, solve, direct versus adjoint RHS and scaled-field counts apply to the specified schedules, with the actual scalar probe checked separately by T02. Projection, normalization and the oriented cross product construct the T07 basis. Two-pivot substitution checks the interval elimination step.

`pivot_pd`, `peak_coord`, `two_sided_row`, `error_box`, `factor_answer`, `coupled_lift`, `trailing`, `column_work`, `shared_loads`, `field_count`, `field_comparison`, `adjoint_count`, `orthogonal_part`, `normalize_axis`, `spatial_frame`, `two_pivots`.

### [Checks](../formal/Structures/Checks.lean) · M03–06, M09–10, M12–14 · F07–08, F12, F16–17, F21 · R01, R03–11

Imports `Structures.Certification`.

Lattice bisection retains a bracket with a decreasing width above one tick. In rank determination, two reversible maps isolate each nonzero pivot. The kernel corresponds to the trailing problem with one dependent leading coordinate. Verify every trailing zero before declaring free coordinates. T09 constructs the bracket and T21 checks the rank and signed interval paths. The guided schedules count preparation, repeated condensation, retained columns and the two-level rebuild log.

`root_step`, `ticks`, `shear_inverse`, `shift_inverse`, `rank_split`, `pivot_kernel`, `rank_tail`, `s67_work`, `guided_work`, `leaf_work`, `coupled_storage`, `guided_comparison`, `connected_count`.

`link_work` counts key changes on the eight-state T08 trace and the
fresh full solve with three strict entries. `decision_work` uses the
two-row T22 pattern and all five study builds plus two automatic and
three named applications.

### [Decisions](../formal/Structures/Decisions.lean) · M01–03, M08–09, M14 · F02–03, F10, F14, F17, F19 · R01, R03–05, R14

Imports `Structures.Session`.

Derive shear, mass, gravity units and the single support lift. Recover actual objectives, order the full eligible list including ties and reject stale results. T22 reconstructs after a saved prefix. See the [decision study](decisions.md) for instances and controls.

`StudyKey` uses exact canonical records including both revisions, load
weights, probe, stations, candidate records and ceilings. `RankKey`
adds the objective and basis. T22 checks explicit fields in the fixed
recipe. The physical and candidate encodings must retain all varying
inputs and depend on the same ordered IDs as the rows. `stale_study`
characterizes refusal before ranking. `changed_selection` rules out
stale ranking and either choice on any changed study field. `current_winner` uses the actual
ranking permutation and pairwise order to show that automatic selection
returns a positive eligible maximum for the current key.

`named_scan` proves the first exact ID match with at most one comparison
per row. `named_match` gives row membership, ID equality and full key
agreement on success. `named_eligible` uses the ranking permutation to
prove success iff both keys match and the current input contains a
screened row with that ID. Gain may have either sign or be zero. The
unique IDs required by A03 bind that row to the chosen physical edit.

`shear_law`, `mass_change`, `gravity_units`, `one_lift`, `guided_equilibrium`, `guided_compliance`, `magnitude_spec`, `stress_peak`, `screen_spec`, `benefit_order`, `insert_permutation`, `insert_ordered`, `ranking_spec`, `accept_spec`, `stale_ranking`, `resume_ranking`.

## Trust and evidence boundary

The formal development proves identities over exact rationals, finite
operators and lists. It models an admissible input by its physical
operators and verified certificates. It does not verify a mesh generator,
a C parser, floating-point unit, allocator, factorization implementation,
root extractor, report, renderer or clock. For non-rational geometry M10
uses certified rational bounds. The polynomial derivations are supplied
in M02 and M10. The Lean package checks the rational identities and
error implications, without constructing a continuum mechanics model
or proving correctness of a real-number runtime.

T02–09 and T21–22 must already demonstrate the chosen actual operations and failure
branches on fixed data. T10–20 are separate obligations for the future
general implementation. The arithmetic theorem cannot establish elapsed
time, machine-level operation counts, peak memory, stability of a
different structure or suitability for engineering approval.
