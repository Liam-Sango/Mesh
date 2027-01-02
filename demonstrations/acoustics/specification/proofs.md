# G2 proof index

[Operations](operations.md) · [Mathematics](mathematics.md) · [Entry module](../formal/Acoustics.lean) · [Audit](../formal/Audit.lean) · [Trust report](evidence/axioms.txt)

Prefix every name below with `Acoustics.`. All modules are local to the
pinned Lean 4.36.0 package. Follow the [clean commands](../README.md)
and T01. Each row names declarations, the hypotheses that matter and
the next use. The AC2 profile and the physical ACP profile have distinct
energy definitions. Neither theorem about energy assumes the correctness
of a pressure reading from Mesh.

## Spatial representation and steps

| Operation | Formal dependency and use |
| --- | --- |
| O01–04 | [Wave](../formal/Acoustics/Wave.lean) defines `Cell`, `advance`, `step` and `evolve`. `balance` proves M01. `inside`, `entry` and `seam` take positive dividing lengths and a full rectangular equality check for each field. `commute` substitutes all four neighbors. `propagation` inducts over arbitrary horizons. `observations` covers ordered lists. `restart` factors at every step. `defect` rules out inconsistent gain or history. [Example](../formal/Acoustics/Example.lean) discharges entry for the translated pulse with `example_tiles`, `pulse_result`, `seam_receiver` and the negative `single_source`. |
| O02–04 | [Operator](../formal/Acoustics/Operator.lean) `coalesce`, `scaled_row`, `scaled_step`, `factor_pos`, `scaled_run`, `finite_tape`, `recover` connect additive duplicate columns, two layers and a zero-extended tape to the exact denominator and decoded pressure. This model tolerates arbitrary rational pressure. The chosen integer coefficients and accepted entries establish integrality. |
| O06–10 | [Physical](../formal/Acoustics/Physical.lean) defines `Grid`, `Material`, `Signal`, `extend` and `physicalStep`. `grid_entry` lifts each checked primitive field. `grid_seam` handles every signed offset and `grid_links` every tap list. `physical_commute` and `physical_run` preserve the whole field including oriented velocities and clock. `physical_observe` maps ordered point/time pairs, hence also a flattened box or duplicate probes. `physical_resume` composes all splits. `room_grid` and `flagship_grid` check concrete periods. |
| O06–08 | [Construction](../formal/Acoustics/Construction.lean) `silent_tail`, `phase_wrap` and `inject_step` justify finite or repeated tables, silence before zero and first differences of weighted sums. Validate nonempty tables and phase range. `face` maps each boundary type to a tap, wall, loss and velocity pair. `face_impulse`, `link_impulse`, `ghost_impulse`, `flux_change` recover the signed momentum and pressure terms for positive densities. `assemble` includes bulk damping, density and speed. `law_projection` proves formation from primitive records commutes with projection even at interfaces. |
| O07–10 | [Analysis](../formal/Acoustics/Analysis.lean) `eliminate` obtains M07 by subtraction. `pressure_balance` requires nonzero mass plus loss. Construction `preserve_balance` restores the first-order equation. [Balance](../formal/Acoustics/Balance.lean) `difference`, `assembled_change`, `rest_compatible` and `staggered_run` prove this equation from rest through every pressure advance with the actual assembled velocity updates. Keep exactly the active directions in the face list. At a cut mark both exposed sides, even if their boundary laws differ. |
| O09–10 | Analysis `gather_links` and `strip_row` turn the preceding law into a scaled dot product. [Banks](../formal/Acoustics/Banks.lean) `scaled_lanes`, `bank_step`, `bank_run`, `bank_read` prove rescale, rotation and logical readout using positive common scales. Construction `constructed_read` composes the **primitive** full scene, formation, simulation and all-time observation. Analysis `room_seam` instantiates six coupled faces and a nonzero reading in 3D. |
| O06, O15 | Construction `slit_repeats` applies on each active aperture axis for dividing pitches. Intersect the two Boolean decisions in 3D. `edited_slit` checks T27 parameters including four boundary types. `edit_conflict` applies to **any** changed primitive record across equal representatives. Each accepted change re-enters via `grid_entry` and `law_projection` with fresh state. A refused change leaves the previous state and traces unchanged. The full period satisfies divisibility by reflexivity. |

### O08–10, O12–13 · Source tables through response

[Exact](../formal/Acoustics/Exact.lean) joins Construction, Balance,
Bounds and Certificate for rational tables.

1. `weightedTable` lists the mask times each sample divided by the
   local mass plus total loss. Concatenate these lists over the
   representatives, extending the scene periodically when applying
   the full-point quantifier. This discharges the membership premise
   `cover` even for points outside the fundamental rectangle.
   Bounds `clears` and Exact `clearing_least` establish both divisibility
   directions for the LCM. T27 computes the same fold incrementally.
2. `sample_member`, `weighted_integer` and `drive_integer` handle
   arbitrary selection, the silent tail and first differences of
   several signed sources after scaling by $KD^t$. `weighted_examples`
   checks the pulse-off reduced denominators and both signs of the
   fractional drive at the active slit source.
3. `cleared_read` starts at rest and uses `bank_run` and
   `constructed_read` under positive $D$, nonzero local denominators
   and the division and coverage premises above. It proves integrality
   of the actual drive lane at the simulated clock and equality of
   decoded pressure. `cleared_window` then applies `root_dft` to these
   bank pressures and the unweighted input shifted by one interval.
   Instantiate the same root and checked operands in
   `certified_response`, and `division_check` at the quarter bin.
   The T27 C case compares both inputs and outputs with first-order
   quadratures, including the scale change from one to fifteen.

### O07, O09–10, O16 · Wide arithmetic

[Limbs](../formal/Acoustics/Limbs.lean) models R12 decimal readback
and R10 signed import. For multiplier $f$ and incoming carry $c$,
`carry_exact` splits $fX+c$ into normalized low limbs and final
carry at unchanged width. `carry_fits` proves no carry escapes an
adequate bank. `decimal_prefix` and `decimal_exact` lift this fact
through decimal Horner evaluation. `trim_high` permits dropping high
zero limbs. `signed_reimport` gives the signed current and its
history multiple $D$ under the stronger bound for that product.
Substitute the first value into the center and shifted taps of
`rowUpdate` and the second into history on the next rotation.
`bank_step` and `bank_run` then apply at every R11 call.
The zero fast path denotes the empty magnitude. T28 checks the
canonical grammar, signs, carry rejection and library representation.

`plane_impulse` and `plane_balance` specialize the independent
first-order equations to the actual T28 SI constants and scale.
`balanced_split` verifies the signed low digit and exact carry used
by this separate oracle. `wide_cost` checks the scale, pressure bound,
input lanes, update counts and maximum export bytes. Apply Bounds
`dot_bound` and `growth` with $U_0=1,R=64$ for S21. M12 separately
bounds all staggered temporaries. The C checks cover indexing and
finite arithmetic, including the absence of any nonzero final carry.

## Global energy and stability

[Energy](../formal/Acoustics/Energy.lean) gives the AC2 local identities
`work`, `face_pair`, `split_product` and `face_bound`. Analysis supplies
`site_energy`, `edge_energy`, `edge_storage`, `repeat_sum`. The finite
argument is in [Ledger](../formal/Acoustics/Ledger.lean).

1. O05 and O11 use a duplicate-free list of site labels and an ordered
   list of bonds. Every bond has both endpoints in the list. Parallel
   and self bonds are legal. Use one auxiliary fixed-zero site per
   ghost or AC2 wall bond. The artificial mass there may be any value
   at least one quarter of the incident charge. Its pressure, forcing
   and energy vanish. No exterior pressure equation is required.
   `total_add`, `total_sub`, `total_scale`, `total_zero`, `total_le`,
   `deposit_total` and `incidence` turn endpoint scattering into an
   exact finite sum, including opposite velocity signs.
2. O05 uses `calibration_work` with the single-site M01 balance,
   mass eight minus loss, source eight times gain times drive, and
   diagonal wall as an extra bond. It returns twice the energy change.
   O11 uses `global_work` with `staggered_run` and the two successive
   impulses from `link_impulse` or `ghost_impulse`. The next impulse
   needs only a preview. Multiply by half the cell volume for joules.
   Apply `total_add` to the two loss components and `repeat_sum` to
   the complete repeated lists of stored, source and loss terms. A
   seam bond belongs to its starting site in each copy.
3. `square_pos` and `stiffness_bound` allocate twice each open
   conductance per endpoint and once each wall conductance at its
   active site. `impulse_square` relates the velocity difference to
   that allocation. `calibration_stability` and `pressure_stability`
   give nonnegativity under the weak bound. M05 and M07 require
   strict inequality on physical sites, leaving a positive margin.
   `passive` proves nonincrease for zero work and nonnegative losses.
   This is a discrete energy result. It supplies no arbitrary driven
   amplitude limit or continuum guarantee.

## Observation arithmetic and cost

| Operation | Formal dependency and use |
| --- | --- |
| O12–14 | [Spectrum](../formal/Acoustics/Spectrum.lean) uses half-window $n=W/2$. `root_power` proves the signed exponent rule for every root with $x^n=-1$. `collected` equates coefficient scattering to direct evaluation against any rational basis probe. `bin_correct` specializes it to the conventional window sum for any input. `silent_iff` characterizes the exact zero vector by all linear probes, including coordinate projections. `undefined_iff` and `zero_phase` check the two ratio branches. `norm_correct` proves the entire folded double sum for multiplication by the conjugate. Apply separately to numerator and denominator. `division_check` proves the two rational quadratures and squared modulus at the quarter bin. `bin_example` checks the T27 excitation and silent bins. Analysis `analysis_equal` transports the original ordered samples and therefore the constructed polynomials across backends. |
| O14 | [Interval](../formal/Acoustics/Interval.lean) treats the component in a linearly ordered field, allowing irrational values. `root_lower`, `bisect_root` give both bisection branches and width halving for a nonnegative square root. `positive_product`, `enclosure` propagate sign-split products, sums and negatives. `divide_enclosure` certifies a quotient by positive-denominator endpoint tests. Use the refinement and refusal rule in M11. Spectrum `clipped` proves range and both defining inequalities for the clamped floor. |
| O02, O09, O16 | [Bounds](../formal/Acoustics/Bounds.lean) `clearing_pos`, `clears`, `scaled_integer`, `integer_dot` take the finite lists of normalized row coefficients and weighted table entries, producing integer-scaled terms and closing each dot product in the integers. Differences and rescaling use signed integer sums and products. `mag_product`, `dot_bound` apply to each partial row as well as the final result. `growth` iterates the largest row/shift multiplier. `flagship_width` checks numerical specializations and cumulative export. T27 checks each row and forcing bound and guards the separate rational arithmetic. |
| O16 | Example `state_count`, `storage`, `sparse_bound` give two-layer and sparse AC2 counts with the three block bounds in M06. Bounds `layout`, `saving`, `strip_peak` give exact matched-layout factors and strict savings when multiplicity exceeds one and work is positive, plus the nine-lane descriptor and live vector bound. Physical `flagship_cost` checks both full and representative counts and bytes. No inference about process peaks or throughput. |

## Single-root decisions and preview composition

[Certificate](../formal/Acoustics/Certificate.lean) uses ascending
coefficient arrays and an arbitrary field with a unital embedding of
rational coefficients. Substitute the complex numbers and the single
forward root $z$ satisfying $z^n=-1$. No assumption about vanishing of
polynomials at that root is a premise of the decision proof.

1. O01 `profile_bound` derives the AC2 stability margin and both
   forward pair equalities from checked ranges and pair tests at
   every cell. O08 `square_source` proves the edited sample rule,
   phase reset and in-band fundamental for even positive dividing
   lengths. O12 `source_window` uses the actual unweighted emitter
   with the one-interval offset. `source_certificate` instantiates
   the shifted four-sample drive and an eight-sample inverse.
2. O12 `value_append`, `value_zeros`, `value_deposit` and
   `value_pointwise` establish the evaluation of individual
   coefficient contributions. `root_collect` uses `root_power`
   for each. `root_dft` identifies the actual reduced array with
   the direct power sum at that same root.
3. O13 `value_add`, `value_scale`, `value_product`, `value_shift`
   interpret the ordinary polynomial identity. `value_lift`,
   `reduction_value` and `inverse_level` prove the recursive
   construction step given reduced products and the smaller inverse.
   The scalar base is reciprocal of a checked nonzero rational.
   `certified_inverse` checks the independent unreduced identity.
   `certified_silence` and `certified_response` prove the actual
   zero, undefined and phase decisions for any checked operand.
   Supply either all zero coefficients or the multiplication witness.
   A failed witness supplies no decision. Irreducibility in M11
   explains existence, separate from soundness of this checker.

[Preview](../formal/Acoustics/Preview.lean) treats real and imaginary
parts separately over an arbitrary linearly ordered field. Use
outward rounding that encloses the rounded point, including exact
endpoints as a special case.

For the implementation instantiate `Round.encloses` at $s=2^r>0$
with `rationalRound`. The lower endpoint is
$L(x)=\lfloor sx\rfloor/s$ and the upper endpoint is
$U(x)=-L(-x)=\lceil sx\rceil/s$. The theorem `grid_encloses`
uses `Rat.floor_le` at $sx$ and $-sx$ and cancellation by positive
$s$. These rational inequalities also hold under the real embedding.
All operands actually rounded are rational, including endpoints of
brackets for irrational components. In [preview.c](../reference/preview.c)
`rounded` increments the magnitude only on a nonzero remainder when
rounding a positive upper or a negative lower endpoint. Products
split at the binary point, and division appends $r$ quotient bits.

1. O14 `bisect_bracket` preserves the threshold inequalities and
   `half_angle` lifts a cosine interval to a new complex root using
   the two checked square-root brackets. Start at $(-1,0)$.
   For current cosine bounds $[l,h]$, `half_root` brackets
   $L((1+l)/2)$ from below by $c_l^2$ and $U((1+h)/2)$ from
   above by $c_h^2$. Thus $2c_l^2\le1+l$ and $1+h\le2c_h^2$.
   Repeat on $[-h,-l]$ for the positive sine, then negate its
   interval for the forward root. `root` compares $U(m^2)$ with
   a grid threshold $t$, equivalent to $m^2\le t$. Its output
   is an endpoint of the bracket after $r$ halvings or an exact
   endpoint at zero or one.
2. `hull_left`, `hull_right`, `four_corners`, `signed_line` and
   `signed_product` derive enclosure from the four endpoint products
   even across zero. `divide_line` and `positive_quotient` derive
   enclosure from four endpoint quotients and a strictly positive
   denominator interval. No test on the unknown exact quotient
   or denominator value is required.
3. `sum_holds`, `minus_holds`, `multiply_holds` and `horner_holds`
   compose complex multiplication over arbitrary coefficient lists.
   `conjugate_division` encloses both components and proves a positive
   squared modulus. `divides_back` recovers the original numerator.
   `attempt_holds` and `preview_holds` prove the width, containment
   and multiplication check after one or many attempts with enclosing
   roots. `unresolved_iff` characterizes exhaustion of every allowed
   attempt. T27 exercises both unsafe and too-wide failure modes.

Admissibility checks, input units, indexing in C, ownership,
serialization, machine widths, codec behavior and the actual public
library remain independently testable obligations. T01 uses only the
three named foundational axioms, with kernel evaluation for instances.
