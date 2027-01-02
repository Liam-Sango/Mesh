# Price schedules, targets and transaction summaries

Which integer price tick attains a margin target? How does a price change affect a volume-linked tariff? Which transactions can be served with a given set of options, and how do their quantity and cost vary together? SC1–SC6 specify the complete-case transaction cohort, with the option question evaluated for each of four availability masks. These are small exact functional cases, independent of the flagship storage comparison.

## Inputs and contract

The deterministic fixture is in [reference/scenarios.c](../reference/scenarios.c), executable `scenarios`. Each entry represents `copies` identical records with the same positive integer exposure weight. Quantity is in units, total line cost in cents. Bit zero means option A is required and bit one means B is required. Indexing starts at zero. Missing quantity or cost excludes the record from this entire analysis. A missing quantity's C placeholder is zero and the complete flag is false. An empty cohort has zero additive totals and NULL moments.

| Row | Units | Cost | Weight | Copies | Mask | Partition |
|---|---:|---:|---:|---:|---:|---|
| 0 | 4 | 10 | 1 | 2 | 0 | left |
| 1 | 8 | 14 | 2 | 1 | 1 | left |
| 2 | NULL | 99 | 1 | 1 | 2 | middle |
| 3 | 12 | 12 | 2 | 2 | 3 | right |

The supplied groups are exact. No group discovery or fitted curve is assumed. For record group $i$, write $q_i,c_i,w_i,n_i,k_i$ for these columns and $m_i=w_i n_i$ if complete, zero otherwise. Let $S(f)=\sum_i m_i f_i$, $W=S(1)$, $Q=S(q)$, $C=S(c)$. Each output cent is exposure weighted. Price $p$ is a dimensionless tick. The two tariffs in cents per unit are $p(p+1)$ and $p$. The sensitivity unit is weighted cents per tick. This is a specified price rule, with fixed demand and membership.

The C witness uses four row slots, complete quantities and costs in $[0,16]$, positive weights and copies at most two and masks 0 through 3. SC5's first readout requires integral observations. S39 computes rationals internally. SC5b retains exact ratios by scaling before export. The fixture uses a 64-bit size type, a 12 billion work-unit limit and otherwise default Mesh settings. A failed Mesh call or unequal observation terminates with failure. These limits apply to the witness. The algebraic identities below use mathematical integers without width restrictions.

## Equations and executable evidence

**SC1 · Compile once.** Conventionally, repeat each complete line $n_i$ times, multiply each line margin by its weight and add it to the answer. For any common multiplier $k$, the scan is

$$
\sum_i m_i(q_i p k-c_i)=Qp k-C.
$$

Host `compile_sales` builds $Q,C$ in one pass, here $(72,96)$. The two stored integers represent this entire family of totals. Preserve source data for other questions. A change in cost, units, multiplicity, exposure, completeness or cohort requires fresh coefficients and dependent handles. Mask-only edits affect SC6. Reordering alone does not change these exact sums. Reuse across prices requires the same model and snapshot. This projection cannot reconstruct individual lines.

**SC2 · Price and sensitivity.** `pricing` evaluates every integer from 0 through 999 in ascending order. Put $V(p)=Qp^2+Qp-C$ and $D(p)=2Qp+Q$. The exact polynomial identity

$$
V(p+h)=V(p)+hD(p)+Qh^2
$$

identifies the formal derivative, including both uses of the shared product $t=Qp$. At each tick `direct` scans the records for $p,p+1,p-1$ with $k$ equal to the evaluation point plus one. The two extra scans are an independent exact oracle for $2D(p)=V(p+1)-V(p-1)$, including at the endpoints. Compare all values and derivatives by integer equality. The checksums of values and derivatives are 23,999,880,000 and 72,000,000. For example, tick 3 gives 768 and 504.

* `expression` builds Q `expression.dag@1` nodes in order $p,Q,t,t p,t p+t,C,t p+t-C$. The root is node 6. `S45.expression.evaluate.v1` takes this DAG and a length-one Q `vector.number@1` point with label 0 and returns a scalar. `S45.expression.forward.v1` additionally takes the direction vector $(1)$ and returns (value, tangent). The dual rule on a product is $(uv)'=u'v+uv'$ with zero tangent on constants.
* `polynomial` independently maps the same coefficients to Q `polynomial.univariate@1`, in increasing exponent order with zero terms omitted. `S25.poly.derivative.v1` maps $(-C,Q,Q)$ to $(Q,2Q)$. `S25.poly.evaluate.v1` evaluates both polynomials on each `scalar.rational@1` tick. Both routes must agree with the scans. A policy change involving a tick-dependent filter, rounding, or an unmodelled price rule invalidates this compilation. Recompute the original lines for such values and withhold this derivative.

The host `differentiate` admits only the fixed polynomial at unchanged membership. A per-line rounding node yields a line-rounding refusal, rank and Boolean predicate nodes yield a discrete refusal, and variable membership requires a new cohort. All four tests require an absent tuple. Each refusal uses a bounded rule test on both schedules, with no polynomial work and no derivative output. A successful request passes the actual DAG, point and direction to S45.

**SC3 · Ordered grid.** `grid` imports Q points $(3,0,7,3)$ as a canonical vector. `S76.tree.build.v1` produces a `polynomial.tree@1` of monic factors. `S76.tree.evaluate.v1` takes the retained tree and the three ascending Q coefficients from SC1. For a sibling pair $a,b$, subtract $Q(z-a)(z-b)$, leaving $(Q+Q(a+b))z-C-Qab$. The linear remainder has the same two observations. Leaf reduction gives its value at the leaf point. Apply to both consecutive pairs, without a distinctness assumption. The Q result vector must equal four independent scans, $(768,-96,3936,768)$, in that order. Rebuild the tree if point values or order change.

**SC4 · Target and refusals.** `target` is the host inverse only for the affine tariff $Qp-C$. For integer target $T$, return the unique integer $(T+C)/Q$ exactly when rounding is disabled, $Q\ne0$ and $Q$ divides $T+C$. Signed ticks are permitted in this inverse. Otherwise refuse, including when every tick would solve a flat equation. The zero-remainder predicate agrees for Euclidean and C truncating division and the quotients agree on accepted inputs. `decisions` checks target 264 gives tick 5 via a direct affine scan. It rejects a rounded rule, zero slope at target $-C$, and 265. In the rounded rule, truncating three positive lines of four tenths of a cent separately gives zero cents, while truncating their sum gives one cent. This discontinuity invalidates moving the truncation across aggregation.

**SC5 · Mergeable statistics.** For $x=(q,c)$ let $A_j=S(x_j)$ and $B_{jl}=S(x_jx_l)$ for both feature indices 0 and 1. `partition` packs complete rows in group-major order and separate weight and repeat arrays. `stats.weighted_summary@1` import constructs $(W,A,B)$ and `S39.stats.summarize.v1` retains it. `combine` uses `S39.stats.merge.v1` for disjoint partitions with the same axes, adding each component. The empty partition is represented by a null handle and contributes the identity. `statistics` tests the empty plus all-null case separately and combines left, middle and right. Never request normalization at zero mass. For positive mass `S39.stats.moments12.v1` returns two Q vectors in a tuple, mean $A/W$ and row-major population covariance $B/W-(A/W)(A/W)^\top$. No sample correction is applied. The conventional oracle repeats each line $m_i$ times and checks each mean by multiplication, then each covariance entry $v$ by

$$
vW^3=\sum_i m_i(Wx_{ij}-A_j)(Wx_{il}-A_l)=W(WB_{jl}-A_jA_l).
$$

Expected mass 8, means $(9,12)$ and covariance $(11,2,2,2)$ have units of quantity and cost and their pairwise products. Merging overlapping partitions would count their intersection twice.

**SC5b · Fractional readout.** The two unit-weight rows (1,3) and (2,2) give means (3,5)/2 and population covariance (1,−1,−1,1)/4. Apply a Q diagonal with entries W to the mean vector and W² to covariance before exporting numerators. Check both directly by pair sums and products of coordinate differences. At two points the covariance numerator is $(x_0-x_1)(y_0-y_1)$. No integer rounding is permitted.

**SC6 · Available options.** `rollups` bins complete mass at each exact mask in canonical Q vector order 0,1,2,3. `S94.subset.zeta.v1` adds the bit-clear entry to each bit-set entry, in one pass per bit. The output for availability $a$ is $\sum_{k_i\,\&\,a=k_i}m_i$. Check every entry against direct per-copy filtering. Here $(2,2,0,4)$ becomes $(2,4,2,8)$. This proof covers two bits only.

### Width and comparison limits

With the witness bounds $W\le16$, $Q,C\le256$, $B_{jl}\le4096$. For the extended price range $[-1,1000]$, $|V|\le256(1000\cdot1001+1)$ and $|D|\le256\cdot2001$. Even the sum of 1,000 absolute values fits signed 64 bits. The centered sum is bounded by $16\cdot256^2$ since both terms of each centered difference lie in $[0,256]$. Target tests use $|T|\le265$. Imported magnitudes fit one 32-bit limb. Grid factors have absolute coefficient sum bounded by $8^4$ and pair remainders by $256(1+14+1+49)$ in the same norm. All comparisons are exact, with no floating-point tolerance. Mesh arithmetic admission and exported widths are checked at runtime.

## Comparative resource account

Count one scalar addition, subtraction, multiplication, division or remainder as one mathematical arithmetic operation. These counts describe named schedules without compiler simplifications. They exclude dispatch, allocation, index arithmetic, predicates and rational bit costs. Mesh context charges are a separate implementation measure. Let $g=3$ complete groups, $n=5$ complete copies, $W=8$ expanded mass and $s=1000$ ticks. Every source pass inspects all four completeness flags. Both schedules retain the source, four `Sale` objects including padding. The C cross-check runs several alternative routes and streams comparisons. Do not add their alternative savings.

| ID | Conventional calculation | Compiled calculation | Observation and tradeoff |
|---|---|---|---|
| SC1 | No preprocessing, stream lines | $5g$ operations for mass and two multiply-adds, retain two integers | Extra setup, beneficial only with reuse |
| SC2 | Three scans and one subtraction per tick for the doubled tangent, $(3\cdot6n+1)s=91000$ operations. One line costs six including $p+1$ and accumulation. | A value plus tangent with the written dual rules takes four primal and eight tangent operations per tick, $5g+12s=12015$ including SC1. Separate S45 scalar verification adds $4s$ in this model. Equivalent dense S25 Horner evaluation takes four and two per tick after one coefficient doubling. | Two scalars per tick, streamed. $3ns=15000$ line visits vs $g$ coefficient visits. The actual S25 sparse kernel and dispatch can cost more. A conventional backend can also compile this polynomial. |
| SC3 | Four direct scans, $24n$ operations | Four negations and $2(2\cdot2+2\cdot2+3\cdot3)$ product-accumulation operations to build, then 16 operations reducing two quadratics and four linears | Four scalar results. Building the tree costs more than four direct Horner evaluations of an already compiled quadratic. |
| SC4 | Re-evaluate an affine candidate at $5n$ operations. Solving directly can compute the same two totals at $5g$ cost. | Reuse SC1, up to two additions, one remainder and one division plus branch checks. | One optional tick. Equal inverse work once coefficients exist. Refusal requires no search. |
| SC5 | Two passes on unit mass. Three additions per occurrence then four entries at six operations each, $27W=216$ before readout. | $14g$ operations for seven mass and moment updates, seven additions per nonempty merge, two divisions and four division/product/difference triples. Here 63 operations. | Conventional normalization can add two mean divisions and four covariance divisions with a shared cubed denominator. Six outputs. Low multiplicity and many partitions can erase the arithmetic gain. |
| SC5b | Two additions and four products of two differences, 14 operations | Seven raw accumulators as in SC5, two rows, six rational readouts and six additional diagonal products. Store at most four diagonal entries, four column indices and five offsets. | Both deliver six numerators and two implicit denominators. Extra work buys exact rational output via the Mesh API. |
| SC6 | Four mask scans, $4g$ subset tests and $2+3+2+5=12$ per-copy additions | $2g$ operations for bins then four additions, here 10 operations | Four outputs. One queried mask alone may favor a single scan. |

In SC2 the conventional oracle holds scalar scan results, and the compact validation holds the seven-node DAG, direction, three original and two differentiated polynomial terms, one active point, a two-element tuple and transient scalar handles. The forward sweep can be modelled with two scalar slots per node. The four-point tree has $4\cdot2+2\cdot3+5=19$ coefficient slots. S76 reserves a 12-slot scratch bound in addition to the tree, three input coefficients and four outputs. SC5 uses seven scalar accumulators on the direct path. The compact path packs at most four rows in 16 integer slots and can have three seven-entry summaries live at a merge. Summarize aliases its input. The six decoded entries can overlap the final summary. SC6 retains four input and four output bins versus a streamed direct accumulator. For all vector imports the helper provides four number descriptors and four limbs. Vector export creates a temporary blob of up to four 64-bit words alongside its destination. A materialized price table would require another $2s$ words for either method.

These payload counts exclude runtime metadata. `report` records work and emitted-byte differences and the running high-water mark for Mesh-managed allocations including temporaries. It does not measure total process memory, host stack frames or elapsed time. SC4 is host-only. SC2 emits five 64-bit numbers per tick across the validation routes, SC3 four, SC5 and SC5b six each and SC6 four. The complete fixture emits 40,160 bytes through Mesh. No measured speed or memory advantage is claimed.

## Proof and test index

Except for the explicitly qualified SC5b row, the following declarations are in [formal/Analytics/Scenarios.lean](../formal/Analytics/Scenarios.lean) under the exact prefix `Analytics.Scenarios.`, importing only `Std`. The proof concerns the integer model. The C source, Mesh arithmetic, live storage, charge counters and mapping of public descriptors to those equations are checked by inspection and execution. The tree proof specializes to the two pair reductions. The dual proof specializes to this DAG.

| Test | Theorems and dependencies | Acceptance |
|---|---|---|
| SC1 | `repeat_eq` → `scan_eq` → `compile_eq` for arbitrary lists, price and multiplier | Exact common-tariff coefficients |
| SC2 | `compile_eq` → `jet`, `sensitivity` → `settings`, `guarded` and `refused` for any ordered tick list | Every value and tangent |
| SC3 | `reduction` proves the pair identity. `grid` uses `compile_eq` and expands both pairs. | Every ordered grid value |
| SC4 | `target` uses `compile_eq` and integer divisibility. `truncation` evaluates the counterexample. | Solution iff eligible and exact |
| SC5 | `expanded` uses `repeat_eq`. `partition` applies to 1, both coordinates and all products. `allNull`, `positive` justify the guard for positive weights and copies. `mean` uses `scan_eq`. `centered` → `covariance` requires positive mass. | All six entries and NULL identity |
| SC5b | `Analytics.Logic.numerator`, `Analytics.Logic.two_points` and the SC5 partition law | All six exact fractional observations |
| SC6 | `rollup` uses `scan_eq` and induction over all four mask cases | Every availability total |
| Witness and counts | `instanceData`, `visits_eq` → `fixtureCosts` | Attainable cases, visit recurrence and numerical substitutions for the arithmetic schedules |

Run `lean Analytics/Scenarios.lean` in `formal/` and the built `scenarios` executable. All six cases passed locally. The named counts concern this fixture alone. The Lean numerical substitutions do not verify machine instruction counts or implementation memory use.
