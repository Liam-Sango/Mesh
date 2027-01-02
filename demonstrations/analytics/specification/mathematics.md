# Mathematical specification · Exact analytics

Can a grouped representation answer the same queries after the same
edits? Start with the records, their identities and the sequence of
requests. A single matching checksum is insufficient. The fixed
[query algebra](relations.md) and [scenario calculus](scenarios.md) are
part of this specification. All AN-M statements use zero-based indices.
[Proofs](proofs.md) and [operations](operations.md) give the derivations,
witnesses, executable routes and costs.

## M01–M03 · Objects, entry and queries

**M01.** A snapshot is an ordered vector of slots, each deleted or
containing an entire typed row. A null field differs from a deleted row.
The slot number is the ID. The conventional engine visits every live
occurrence. The stored state has a dictionary, a count per key and an
ID directory or validated generator plus overrides. For each live slot
the reference must decode to precisely its original current row. For
each key the count must equal its live preimage size. Discarding unused
slots in the dictionary requires remapping references. Never compact IDs.

**M02.** Intern the full typed payload by equality, comparing all
fields including null tags after any hash match. Reuse the existing
index or insert the new tuple, then credit one occurrence. Restore by
replaying slots including tombstones into a fresh dictionary. Thus
bag expansion is a permutation of the live rows. Equivalently encode
each slot by the index of its key and decode at that index. The
stored invariant `State.Valid` requires **both** the bag permutation
and a retained reference per original slot, including tombstones.
Reversing two unequal rows preserves the bag and violates the second
condition. The abstract step decodes that directory, applies the edit,
updates counts and re-encodes. In-place code touches the affected
slot and counts instead. Verify the same relation by examining each
reference after edits. The
dictionary order is immaterial provided every reference follows it.
This construction works on arbitrary finite admitted inputs. Its
worst case is one key per row. A pure function can use a smaller key
only when it factors through that key on the entire admitted domain.
Track its typed field dependencies by union over child expressions.
Include ID, predicate, later join and ordering dependencies. A projected
cache can never replace the full store.

**M03.** Use the six direct and weighted laws and their complete report
in [relations](relations.md). An ordinary join matches non-null equal
keys. Grouping compares complete tagged keys. Nullable expressions
propagate the missing tag, with explicit IS NULL and SQL three-valued
logic. Only TRUE survives. The report on [sales](../datasets/sales.csv)
multiplies units by integer cents, filters active days in [0,365),
joins the dimension, then groups, filters, orders and limits as in
G6-REL-07. There are two input records at IDs 0 and 4 with identical
payloads. Selecting ID 0 must return one. A coarser key with no
membership information cannot do this. Refine using the directory.

## M04–M06 · Retail320

**M04.** Fix $N=320000000$ and $G=100000$. These synthetic sales model
repeated line types in a bounded catalog, without an individual timestamp
or receipt number in the payload. For group $g$ in $[0,G)$ define

$$
x_g=(g\bmod400-20,\ g\bmod20,\ \lfloor g/20\rfloor\bmod25,\ g,\
1+g\bmod7,\ 100+g\bmod400,\ 100(g\bmod9),\ \lfloor g/20\rfloor\bmod8).
$$

The coordinates are day from 2025-01-01, region, category, item, units,
cents per unit, discount in basis points and tariff band. Item makes
all groups distinct. Write $s_g=0$ on even items and 1600 on odd ones.
The counts are 1,600 and 4,800 respectively. For $0\le t<m_g$,

$$
i=(t+s_g)50000+\lfloor g/2\rfloor,\qquad
g(i)=2(i\bmod50000)+[\lfloor i/50000\rfloor\ge1600].
$$

Recover $t=\lfloor i/50000\rfloor-s_{g(i)}$. The bijection covers each
ID exactly once. The raw stream has four 1,600-round epochs, first
even items and then three odd epochs. The grouped builder may use this
supplied structure. Never assume an arbitrary file follows this mapping.

**M05.** A flat payload contains eight signed 64-bit slots, 64 bytes.
At the same width a dictionary uses $64G$ bytes versus $64N$. The
counted layout also uses 64 bytes by coding region and band into
$8r+b$ and putting multiplicity into the vacated slot. Quotient and
remainder recover both fields. The C builder checks both layouts.
The exact positive ratio $N/G=3200$ establishes AN-C01. The plain
dictionary with separate eight-byte counts uses 7,200,000 bytes.
Applying the same region packing to the flat side gives 56 bytes per
row and **2,800×** versus counted groups. An ordinary four-byte
membership vector alone would add 1,280,000,000 bytes. This fixture
uses the formula instead. Neither individual codes nor the synthetic
generator establish a storage lower bound for an optimized database.

**M06.** The year predicate is $0\le d<365$ and the report key is
$k=25r+c$ with $c$ the category. With $u$ units, $v$ cents and $b$
discount basis points set $h=uv$ and $a_p=h(10000-b-p)$. One unit
of $a_p$ is $10^{-4}$ cent. Visit each eligible record and accumulate
$1,h,h^2,a_0$ per key. The outputs are count, average gross, second
raw gross moment and net. A zero count yields NULL ratios. The compact
matrix $A_{kg}$ is $m_g$ when the row qualifies and has key $k$, zero
otherwise. Its 500 rows have 91,250 initial nonzeros in total. Applying
it to the four columns gives $n,H,B,V$. Report the two exact ratios
$H/n,B/n$. Fixed arrays always carry all 500 cells. When a smaller
workload leaves a cell empty, store zeros internally and omit it from
the SQL group stream. A requested dense summary emits its zero count
and NULL measures. Calculate all net values at $p=0,\ldots,255$ by applying
the matrix with rows $(V-10000H,H)$ to $(1,10000-p)$.
This keeps the same parameter width throughout the sweep. Append each
nonzero coefficient in column order. An empty bin repeats its previous
row offset. A zero intercept alone leaves the gross column and does
not remove the group. Presence always comes from $n$, even at zero net.
The joined
tariff uses one right value $2+(k\bmod3)$ per bin. Multiply both count
and net by both one and this rate and sum across keys.

The T8 check cycles IDs through items 0–99 exactly 32,000 times.
Items 20–99 pass the year predicate and have distinct keys, inverted by
$g=20(k\bmod25)+\lfloor k/25\rfloor$. Gross is positive. Multiples of
nine in that range have zero original discount. The response therefore
has $80+71=151$ nonzeros, with 420 empty rows and nine singletons.
Use the S21 result in both readouts. At each setting return 80 rows in
ascending key order for SQL and 500 rows in dense mode. Check count,
gross, both exact ratios and net for every present key. A missing dense
cell has count zero and all measures NULL, including gross and net.

For the sales tax report select active rows before the requested day
inside the year. For present amounts use $h(10000+t)$ at rate $t$ in
basis points. The sum distributes over the fixed cohort. Recompute the
basis after a cutoff change. Keep the present count alongside sums for
a nullable cohort. Truncating separately per line changes the problem.

## M07–M11 · Five extensions

**M07 · A.** Inserting a record adds a new slot. To replace or delete
one live record debit its old count and credit the optional new row.
For each maintained component use $T'=T-f(old)+f(new)$, including
the indicator of the predicate and bin in $f$ and assigning zero to an
absent row. Debit first. Rebuild support-dependent quantities when their
witness disappears. On Retail320, correction $j=0,\ldots,9999$ changes
ID $31997j$ from $g$ to $(g+1)\bmod G$. Overrides are unique and sorted.
A lookup uses lower bound then equality, otherwise the base owner.
General edits replace the earlier value of the same override. Maintain
both sets of bins, invalidate plans and compare all net bins after every
correction. Verify the final membership counts by independent ID replay.

**M08 · B.** Use SC1–SC4 and SC6 in [scenarios](scenarios.md). Also
apply the price family to the retail year. Exposure is one, units $u$,
line cost $h$, $Q=\sum u$ and $C=\sum h$. For each integer tick
$p=0,\ldots,999$, the conventional line contribution is $up(p+1)-h$.
Evaluate value and tangent together with the two sparse rows
$(Q,-C,0),(0,0,Q)$ at $(p(p+1),1,2p+1)$. This uses the same year gross
total as M06. Outputs are cents and cents per tick. Gross here is a
fixed comparison cost, with no claim about real margins.

**M09 · C.** For each matched key $k$ let $X_k,Y_k$ be lists of
measures. Ordinary enumeration forms every pair. The four sums are

$$
\sum_k \begin{bmatrix} \#X_k \\ \sum X_k \end{bmatrix}
       \begin{bmatrix} \#Y_k & \sum Y_k \end{bmatrix}.
$$

Only use this form for separable outputs with the specified null policy.
An absent key has zero inner mass. Preserve the separate LEFT extension
and existence rules. When asked for tuples, emit every requested pair.
For a binary shop, class and channel, sum $A(x,y)B(y,z)$ by eliminating
both ends, by a rank-one product if separable or by multiplying decision
diagrams over shared labels. A skipped coordinate still has two values.

**M10 · D.** For the unfiltered tariff family a record contributes
$(r+1)(p+\mathrm{band})$ tariff units. The code $8r+\mathrm{band}$
is sufficient. All 160 keys occur, witnessed by item
$20\,\mathrm{band}+r$. A second incidence map accumulates multiplicity
before determining any setting. The average 2,000,000 records per class
concerns this expression alone. Even the original generator has
$g(0)=g(50000)$, so a predicate on one ID refutes whole-group selection.

**M11 · E.** The tangent $Q(2p+1)$ follows from exact integer polynomial
expansion, with remainder $Q\Delta^2$. Verify by exact symmetric
difference. Use the target law in SC4 for the separate affine rule.
A rounded margin, discrete rank, Boolean predicate or membership change
has no such derivative in this interface. Return an unsupported status
and allow an explicit new evaluation.

## M12–M16 · Readout, continuation and limits

**M12.** SC5 defines means and population covariance over disjoint
complete-case partitions. For nonzero mass $W$, retain numerators
$A_i$ and $WB_{ij}-A_iA_j$ with denominators $W,W^2$. The diagonal is
variance. Two rows (1,3) and (2,2) give means (3,5)/2 and covariance
(1,−1,−1,1)/4. Scale exact rational vectors before integer readout.

**M13.** Induct on the accepted transitions append, replacement,
deletion, restore, coalesce and no change. Each state satisfies M01–M02,
so any subsequent query can apply M03–M12. Preserve the current store
on refusal. An immutable snapshot identity plus a complete query
signature identifies cached results. Use the live store identity, local
incarnation, persisted edit age and query identity. Cache the pair
$(c,z)$ of present count and unscaled sum for a nullable tax basis.
A hit with $c=0$ gives NULL. A hit with $c>0,z=0$ gives numeric zero.
A miss supplies neither field. Rebuild both after an edit or reload.
Allocate a fresh incarnation even if the persisted version matches.
Prepared parameters may vary only
where a parametric identity holds. Discard stale outputs before retrying.

**M14.** Return exact typed ordered rows, tagged NULLs and fractions
with positive denominators. Preserve the original unreduced pair
$(a,m)$ for export. The query key is its rational value. For same-unit
present values $(a,m),(b,n)$, compare $an$ with $bm$ for equality
and order, without subtracting the products. Positive $mn$ preserves
the order. Use that equality for grouping, DISTINCT, COUNT(DISTINCT),
predicates and equijoins. No hash may separate equal values. A sorted
set with this comparator suffices. On a primary tie use the complete
secondary order, including on two NULLs. Grouping and DISTINCT retain
one NULL key. COUNT(DISTINCT) skips it. SQL equality with either NULL
is UNKNOWN. For example the averages of [1] and [1,1] form one distinct
value, join to one another and rank by secondary key. See
[the composition](relations.md#fraction-keys) for executable witnesses.

Formatting sign, quotient and
two decimal digits reversibly encodes cents. All algorithms terminate
after the listed finite ranges or earlier explicit failure. There is
no tolerated numerical drift at any prefix.

**M15.** Counts and indices use nonnegative integers. Reference host
scalars use signed 64 bits. Before accepting variable inputs, bound
every intermediate by absolute sums and products, including cardinality,
scales and cross products. Use checked extended arithmetic or reject
before execution on both paths. Never depend on cancellation or allow
one schedule to wrap. Retail magnitudes satisfy $h\le3500$, $b\le800$.
Even $4N(3500)(10000)$ and the sum over 1,000 price settings bounded by
$1000N(7\cdot1000\cdot1001+3500)$ fit. The joined pair sum is at most
$10^9\cdot23\cdot31$. The small sales tax check uses at most
$512\cdot10^{12}\cdot12000$. The left report uses at most three
matches per row without tax. Real data and application thresholds need
their own admission checks.

For a signed 64-bit numerator $a$ and positive signed 64-bit denominator
$n$, test $|a|\le\lfloor(2^{63}-[a\ge0])/n\rfloor$ before forming
$an$. Compute the magnitude in unsigned storage even at $-2^{63}$.
Check the other product independently. A nonpositive denominator on a
present value is invalid. An unrepresentable product requires wider
checked arithmetic or RANGE with no publication. Apply the same admission
rule to both paths before relying on any comparison order. The C fixture
guards each comparison on its fixed data. Crossing large retail moments
can need more width than returning the two original components.

**M16.** [Counts and liveness](operations.md) give both schedules.
Increasing distinctness, one-shot requests, expensive conversions or
a full export can remove the advantage. A changed value, slot, null,
decision, failure, ordered observation or missing output refutes
preservation even if a derived storage ratio survives.
