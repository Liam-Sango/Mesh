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
4. R15 `oracle` cuts the structure without constructing a matrix. Under
   this loading $m=rA/40$, thrust $t=6+m$, shortening $s=2000t/(EA)$,
   $x=1-s$, $y=-1/2-s$, stresses $-t/A,-3/20$ and compliance
   $3-2m+ts$. These check every solved row, including both capped rows,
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

With ceilings 0 kg and 1 cost unit, only N remains for raw compliance.
Its gain is zero, so automatic acceptance must fail without commitment.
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
order, using ASCII ordinals for unique IDs. `accept_spec`,
`stale_ranking` and `resume_ranking` govern selection and recomputation.
M09 `checkpoint` and `rejected` cover the suffix and preserved model.
Runtime checks bind revisions, domains and physical inputs to those laws.

The study makes 11 cold factorizations and one fresh application, then
repeats after resume. Each solved model has two elements, two load
vectors of length three, six multiplies and three adds for combination,
one multiply and add for the lift, four CSR coefficients, three offsets,
four column indices, two pivots and one strict factor entry. The mathematical
right-looking two-row LDLᵀ factor costs one division, one multiply and
one subtraction. S67 uses a left-looking factorization. It also forms
the strict multiplier times its pivot, costing one more multiply for
the single strict entry here. Count four scalar operations per S67
factorization, or 96 over all 24 solves including application and replay.
Substitution costs two multiply-subtracts and two divisions. One two-entry
RHS and one two-entry answer coexist with the matrix, pattern and factor.
Release those handles before the next trial. Count R14 exports, exact
number widths and accounting overhead separately. The direct cut solve
given $p,q,k,h,d$ uses two divisions and three additions with no matrix.
This small Mesh solve has **no arithmetic or storage advantage** over
the cuts. A conventional sparse factorization can match the factor work.

Each backend pays for physical construction and full requested outputs.
For $k$ eligible scores per list there are $k$ signed differences,
up to $k$ normalizations and at most $k(k-1)/2$ insertion comparisons.
Keep twelve physical alternatives, one result per row and linear order
buffers. Save and live model records coexist. Resume earns no cache hit.
E06 records actual context counters and exact checks separately. T22
does not support a timing or capacity claim.
