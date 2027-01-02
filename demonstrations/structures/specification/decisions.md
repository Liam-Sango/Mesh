# ST-M14 · From material edits to a replayable ranking

[Operation index](operations.md) · [Mechanics](mathematics.md) · [Engineering](architecture.md) · [Proofs](proofs.md) · [Verification](verification.md) · [Evidence](record.md)

**ST-O16 · ST-T22 · ST-E06.** [decision.c](../reference/decision.c)
connects O01, O03, O10, O12 and O14 for a finite independent study.
It covers ST-F02–04, F08–14, F17 and F19 on a prescribed axial guide.
The [A02–04](architecture.md) public lifecycle, persistence formats,
command parser and interchange tests remain application work. T22 saves
and resumes in memory from physical records. It uses no serialized
factor or supplied solution.

## Construction and checks

Two collinear planar trusses run along +x between 0, 2,000 and 4,000 mm.
Restrain every y translation. Prescribe $d=+1$ mm at the left and retain
$x,y$ as the **axial** translations of the middle and right nodes, in
that order. All rotations are absent. The left and right areas start at
20 and 40 mm². Initially $E=200$ kN/mm², $\nu=3/10$ and
$G=E/[2(1+\nu)]=1000/13$ kN/mm² on both. Check the M01 domain including
$-1<\nu<1/2$. The axial law uses E. The right material is massless.
For the left, let $r$ be density in units of $1/80000$ kg/mm³ and start
with $r=2$. Recompute each element on every trial.

1. R01 constructs volume $AL$, mass $m=\rho AL$ and stiffness $k=EA/L$,
   giving 40,000 mm³, 1 kg and 2 kN/mm for the initial left bar.
   The right stiffness $h=4$ kN/mm is unchanged. Include simultaneous
   density and area changes in the mass difference.
2. Combine weight 1 on gravity $a=-2\cdot10^6$ mm/s² along x with
   weight $3/2$ on a tip force of −4 kN. Compute each physical gravity
   share as $(\rho A a/10^6)L/2$ kN. The left shares are $p=-m$ kN
   and the combined tip force is $q=-6$ kN. Apply the support lift once
   **after** combination, since the weights sum to $5/2$. The two rows are

   $$
   \begin{bmatrix} k+h & -h \\ -h & h \end{bmatrix}
   \binom{x}{y}=\binom{p+kd}{q}.
   $$

3. Import four exact CSR cells and a two-entry vector through
   [public.c](../reference/public.c). Use R03–05 with permutation [1,0]
   and read both R14 entries through [exact.c](../reference/exact.c).
   The [route table](specialists.md) specifies the full S66, S67 and
   core registration IDs. Recover forces $k(x-d)$ and $h(y-x)$, check
   both equilibrium rows and divide forces by current areas for stresses.
   Compression is negative. Use $pd+px+qy$ for compliance in kN mm,
   $|y|$ in mm and the larger absolute axial stress in kN/mm². The
   support term belongs to applied load work. Each axial stress is
   constant along its member.
4. R15 `oracle` cuts the structure without constructing a matrix. With
   gravity weight $g=1$ (also $g=0$ in the invalidation control),
   $m=rA/40$, thrust $t=6+gm$, shortening $s=2000t/(EA)$,
   $x=1-s$, $y=-1/2-s$, stresses $-t/A,-3/20$ and compliance
   $3-2gm+ts$. These check every solved row, including both capped rows,
   application and replay. For invalid I reject $\nu=1/2$. Removing the
   left bar (U) leaves a rigid unit translation of both free coordinates.
   Neither failure produces a numerical score.

| ID | E | A | r | Cost | Added kg | Compliance | Absolute tip | Peak absolute stress |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Base | 200 | 20 | 2 | — | 0 | 51/2 | 4 | 7/20 |
| D | 400 | 20 | 2 | 2 | 0 | 53/4 | 9/4 | 7/20 |
| B | 200 | 40 | 2 | 1 | 1 | 15 | 5/2 | 1/5 |
| N | 100 | 40 | 1 | 1 | 0 | 51/2 | 4 | 7/40 |
| W | 100 | 20 | 4 | 1 | 1 | 63 | 17/2 | 2/5 |
| T | 250 | 40 | 3 | 2 | 2 | 66/5 | 23/10 | 9/40 |
| C | 200 | 60 | 2 | 3 | 2 | 21/2 | 2 | 3/20 |
| A | 200 | 40 | 2 | 1 | 1 | 15 | 5/2 | 1/5 |
| L | 200 | 20 | 0 | 2 | −1 | 21 | 7/2 | 3/10 |
| H | 200 | 80 | 2 | 1 | 3 | 15/2 | 7/4 | 3/20 |
| K | 400 | 40 | 2 | 5 | 1 | 7 | 3/2 | 1/5 |

Only B changes Poisson ratio to $1/4$ among solved rows. Its shear
modulus differs from A's even though their response ties. C attains
the same stress magnitude on both members. H's right bar governs.

## Decisions and replay

Use the M08 signed gain, base minus actual alternative. Screen against
**both** ceilings, added mass ≤ 2 kg and cost ≤ 3 study units. H and K
fail separate ceilings. Rank by descending gain or by gain over a positive
denominator, excluding D, N and L only in mass mode. Keep all eligible
ties, zero and negative gains. Order ties by ASCII ID, independent of
declaration order. The expected full lists follow from the table.

| Objective | Raw | Per added kg | Per cost |
| --- | --- | --- | --- |
| Compliance | CTDABLNW | ABCTW | ABTDCLNW |
| Absolute tip translation | CDTABLNW | ABCTW | ABDTCLNW |
| Maximum absolute stress | CNABTLDW | ABCTW | NABCTLDW |

In T22 `Study.source` records the [A03](architecture.md) study inputs
by value. The canonical model includes both bars, supports, loads and
their two weights. The positive tip probe and station list $[0,1]$
belong to the observation even though axial stress is constant. The
study includes all twelve ordered edit IDs, records, costs and ceilings.
`same_study` compares those fields and the model and observation revisions
before scoring. The fixed geometry, load IDs, units, exact policy and
generator are common constants. `same_order` also checks objective and
basis before accepting a row. Neither key uses the action cursor.

Start each challenge at model revision 7 and cursor 4. Use independent
branches for successful named applications. Each success goes to
revision 8 and cursor 5 after a fresh solve.

- On the original per-mass compliance order ABCTW, `accept id B`
  selects the second of two tied rows. Check the committed $\nu=1/4$,
  tip $-5/2$ and compliance 15. The automatic winner A would retain
  $\nu=3/10$. Refuse the previous B order after this commit.
  On another branch `accept id W` commits the last eligible row.
  Its tip is $-17/2$ and compliance 63, so the gain is $-75/2$.
- On that same initial order reject missing X, invalid I, unstable U,
  over-mass H, over-cost K and zero-added-mass N. Search only eligible
  rows, even when the requested ID exists in the physical recipe.
- Change just one ceiling, both ceilings, the probe, one station,
  observation revision, base modulus, tip weight, one candidate cost,
  area, ID or the declaration order. Reject scoring the stale study and
  applying its A. Force equal observation revisions in the content
  tests so equality of counters alone cannot pass. Changing objective
  or basis alone permits fresh ranking but refuses the old order.
  Reject the stale named choice as well as automatic selection,
  including B after tightening the mass ceiling or changing the basis.
- With ceilings 0 kg and 1 cost unit, rebuild for raw compliance.
  Only N remains. Reject A and refuse `accept best` at zero gain.
  On a separate branch `accept id N` must commit the physical edit
  with $E=100$, area 40 and density code 1. Verify compliance $51/2$
  and peak stress $7/40$ from the new field.
- Keep the zero mass ceiling, set cost ceiling 2 and raise D's cost to
  3. With $g=1$ the new raw compliance list is L,N. L removes the
  weight at unchanged stiffness, gaining $51/2-21=9/2$. Change only
  $g$ to 0. Refuse both the prior study and its order. Rebuild and
  require compliance 21 for the base, L and N. Their gains now tie
  at zero, so refuse automatic acceptance again. Every refusal leaves
  the complete snapshot, cursor, output sentinel and Mesh charged
  work unchanged. The old L must also fail by ID.

For the main request rank compliance per added kg. Save after cursor 4,
retaining revision 7, canonical model, the ordered edit recipe, costs,
limits and combination. The fixed T22 recipe sets the probe, objectives
and ranking request. Apply A and solve fresh. Verify mass 2 kg, share
−2 kN, $(x,y)=(-1,-5/2)$ mm and compliance gain $21/2$ kN mm.
The old ranking must be rejected at revision 8 with cursor still 6.
Resume after the save from its original revision, rebuild the base and
all ten solved alternatives, recheck all nine orders and repeat the same
suffix. The repeated A must retain its own Poisson ratio.

## Formal and resource correspondence

[Decisions.lean](../formal/Structures/Decisions.lean) imports
`Structures.Session`. In namespace `Structures`, `shear_law`,
`mass_change`, `gravity_units` and `one_lift` give the physical identities.
`guided_equilibrium` proves the two-row solution iff the section cuts
hold for positive stiffnesses. `guided_compliance` equates applied and
cut work. `magnitude_spec` and `stress_peak` establish the absolute
readout and attainment over nonempty station lists. `screen_spec` and
`benefit_order` cover eligibility and signed comparisons.
`insert_permutation`, `insert_ordered` and `ranking_spec` certify that
every eligible row occurs with its multiplicity and in the required
order, using ASCII ordinals for unique IDs. `stale_study` distinguishes
a stale input from an empty eligible list. `accept_spec` and
`stale_ranking` compare the entire `RankKey`. Apply `changed_selection`
to any projection such as `StudyKey.loads` or `StudyKey.massCap` to
rule out scoring and either form of acceptance on stale inputs.
`named_scan` proves that the counted search returns the first exact
match. `named_match` identifies the actual returned row and key.
`named_eligible` composes the search with screening and sorting to
characterize success exactly. `current_winner` composes the checks
with the ordered permutation to prove a positive eligible maximum for
the current request. `resume_ranking` covers restored observations.
M09 `checkpoint` and `rejected` cover the suffix and preserved model.
Runtime checks bind revisions, domains and physical inputs to those laws.

The main study makes 11 cold factorizations and one fresh application,
then repeats after resume. Three extra cold studies cover the tight
ceilings and the two gravity weights. B, W and N add three named
applications. There are $2(11+1)+3(11)+3=60$ solves. Each solved
model has two elements, two load
vectors of length three, six multiplies and three adds for combination,
one multiply and add for the lift, four CSR coefficients, three offsets,
four column indices, two pivots and one strict factor entry. The mathematical
right-looking two-row LDLᵀ factor costs one division, one multiply and
one subtraction. S67 uses a left-looking factorization. It also forms
the strict multiplier times its pivot, costing one more multiply for
the single strict entry here. Count four scalar operations per S67
factorization, or 240 over all 60 solves. Substitution costs two
multiply-subtracts and two divisions, or 360 operations in total
(`Checks.lean`, `decision_work`). One two-entry
RHS and one two-entry answer coexist with the matrix, pattern and factor.
Release those handles before the next trial. Count R14 exports, exact
number widths and accounting overhead separately. The direct cut solve
given $p,q,k,h,d$ uses two divisions and three additions with no matrix.
This small Mesh solve has **no arithmetic or storage advantage** over
the cuts. A conventional sparse factorization can match the factor work.

Each backend pays for physical construction and full requested outputs.
For $k$ eligible scores per list there are $k$ signed differences,
up to $k$ normalizations and at most $k(k-1)/2$ insertion comparisons.
Each exact key comparison or copy visits at most the canonical input
length, including all candidate data, plus two selectors for orders.
A rejected stale request incurs this check and no solve. For a current
order the automatic test inspects only its head. A named search uses
one index and at most $k$ ID comparisons on either backend. The six
misses in ABCTW use 30 comparisons, B and W take two and five, and
the single-row A miss and N hit take one each, totaling 39. The named
branches copy the starting snapshot and keep one fresh field each.
Keep twelve physical alternatives, one result per row and linear order buffers.
T22 stores a snapshot copy with each study and order. The three
control studies and orders may coexist with the main pair. Save and
live model records coexist. Resume earns no cache hit.
E06 records actual context counters and exact checks separately. T22
does not support a timing or capacity claim.
