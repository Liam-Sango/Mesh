# Tensor identities, reverse passes and counted schedules

This index covers the mathematical kernels in [operators.c](../reference/operators.c),
[head.c](../reference/head.c), [feed.c](../reference/feed.c),
[checks.c](../reference/checks.c) and [routes.c](../reference/routes.c).
The [alternative routes](routes.md) give the public registration names
and separate the experiments on the tied projection from ordinary scores.
[Rewrite.lean](../formal/GPT/Rewrite.lean) composes the corresponding
scalar graph rewrites with the network.

## Domain and proof dependencies

All indices start at zero. Use positive dimensions, finite tuples with the
last axis varying fastest, and row-major matrices. All values are
dimensionless rationals in these proofs. The shape types enforce the
domains of factors, vectors and directions. Sums and products traverse
every index, with empty identities zero and one. There is no invertibility,
sign, sparsity or nonvanishing premise on a factor. A checkpoint supplies
its trainable coordinates. Reading an arbitrary dense array as these
coordinates would change the domain.

The package import chain below runs from the basic operations to the
cost statements. Each file imports its predecessor. The first imports
only Std. Each table identifies the relevant source and dependencies.
The arithmetic proofs concern the underlying polynomial kernels.
Numerical enclosure, finite precision at a store, the chosen derivative
of a rounded operation, allocation success and C correspondence require
their separate checks. A proof of an identity below gives no bound on
reassociation error by itself.

| Source | Contents |
| --- | --- |
| [Tensor](../formal/GPT/Tensor.lean) | Finite sums, products, Cartesian tuples and operators. Expansion uses `sum_congr`, `sum_add`, `sum_zero`, `sum_scale`, `sum_right`, `sum_swap` and `cube_congr`. |
| [TensorFFN](../formal/GPT/TensorFFN.lean) | Rectangular products and their transpose rules. `inner_tr` preserves the pairing when both matrices are transposed. |
| [TensorGrad](../formal/GPT/TensorGrad.lean) | Polynomial variation, score gradients and shared keys. `dot_scale` and `inner_scale` move scalar factors through the pairings. |
| [TensorFFNGrad](../formal/GPT/TensorFFNGrad.lean) | Feed-forward and thin-factor pullbacks. `inner_add` and `inner_symm` distribute and exchange the paired arguments. |
| [TensorReverse](../formal/GPT/TensorReverse.lean) | Reverse over retained mode stages. `cube_add`, `pair_step` and `pair_add` split and accumulate the tensor pairing. |
| [TensorRank](../formal/GPT/TensorRank.lean) | Basis rows, CP, diagonal train conversion and composition |
| [TensorHead](../formal/GPT/TensorHead.lean) | Scaled scores, scans, shared transformed keys and expansion order |
| [TensorWitness](../formal/GPT/TensorWitness.lean) | Two-key instance and a forbidden update |
| [TensorExact](../formal/GPT/TensorExact.lean) | Uniqueness of the derivative, independent dense reverse and probe. `cube_zero` discharges the all-zero sum. |
| [TensorCosts](../formal/GPT/TensorCosts.lean) | Symbolic counts, ratios and crossovers |

## T01–T04. Cartesian expansion and evaluators

For $d$ axes of size $n$, take $N=n^d$, $u,v\in[0,n)^d$,
$A_i\in\mathbb Q^{n\times n}$ and $X\in\mathbb Q^N$. Define

$$
W_{uv}=\prod_i A_i[u_i,v_i],\qquad
P(k)_v=\prod_i k_i[v_i],\qquad
Y_u=\sum_v W_{uv}X_v .
$$

The ordinary matrix definition takes the complete Cartesian sum, even
when its storage would exceed the application budget. A mode sweep applies
one factor to every fiber along its axis. For product input $P(k)$ set
$z_i=A_i k_i$ and $b_i=q_i^T z_i$. Cache $z$ only while the key, factors
and their upstream state agree with the corresponding recomputation.

| ID | Result and use | Exact Lean declarations and dependencies |
| --- | --- | --- |
| T01 | The recursive product entries equal the coordinate formulas above. The tail-first mode schedule computes $Y$ for **every** $X$. The leading-first schedule computes the same $Y$. | TensorRank `GPT.Tensor.kron_prod`, `GPT.Tensor.cp_prod`. Tensor `GPT.Tensor.modes_eq` uses `GPT.Tensor.cube_scale`. TensorExact `GPT.Tensor.front_eq` uses `GPT.Tensor.cube_sum`. |
| T02 | Transpose every local factor. This gives $W^T$ entrywise and $Q^TWX=(W^TQ)^TX$ for arbitrary $Q,X$. | Tensor `GPT.Tensor.kron_transpose`, `GPT.Tensor.modes_transpose` via T01 and `GPT.Tensor.cube_swap`. |
| T03 | $WP(k)=P(z)$ for all coordinates. Contracting the cache gives $P(q)^TP(z)=\prod_i b_i$. Thus the entire image can feed later operations. | Tensor `GPT.Tensor.dense_cp`, `GPT.Tensor.cp_dot` by Cartesian induction, then `GPT.Tensor.score_eq` at $1/256$. TensorHead `GPT.Tensor.scaled_score` takes an arbitrary external scalar. |
| T04 | `head.c` uses $1/n^2$ at $d=4$, hence $1/256$ at $n=16$. R1/R2 use $1/2$ on two binary axes. The exact integer witness gives raw scores $9,-6$, one output $-15$ and an unscaled derivative $9$. | T03 and TensorWitness `GPT.Tensor.witness` with `GPT.Tensor.fixtureA`, `GPT.Tensor.fixtureQ`, `GPT.Tensor.fixtureK`. |

A necessary family constraint is the vanishing of every two-by-two minor
when the first axis pair $(u_0,v_0)$ indexes rows and the remaining pairs
index columns of the rearranged weights. TensorWitness
`GPT.Tensor.minor` proves the two products equal. In
`GPT.Tensor.admissible` all four $16\times16$ factors are ones.
The free update $W_{0,0}\gets W_{0,0}+1$ makes the selected minor
$2\cdot1-1\cdot1=1$, as checked in [inspect.c](../reference/inspect.c).
`GPT.Tensor.outside` rules out **every** single-product representation
of the edited matrix. The reference demonstrates mathematical exclusion.
The application must refuse such a checkpoint on import. A zero minor
alone is only a necessary condition.

## T05–T09. Derivatives and shared uses

For a scalar polynomial path $f$ the statement
`GPT.Tensor.HasD f x v` requires a polynomial $p$ such that for **every**
rational $t$, $f(t)=x+tv+t^2p(t)$. Each input can move along an independent
direction with the same $t$. Inner products on arrays sum the products of
matching coordinates. Equality of the resulting linear forms for arbitrary
directions tests every coordinate, including shared ones.

| ID | Result | Exact Lean declarations and dependencies |
| --- | --- | --- |
| T05 | Construct the polynomial remainder for affine, sum, product and contraction operations. A polynomial is bounded on $[0,1]$. Two different first-order coefficients would contradict those bounds at a small positive rational $t$. | TensorGrad `GPT.Tensor.HasD.line`, `GPT.Tensor.HasD.const`, `GPT.Tensor.HasD.add`, `GPT.Tensor.HasD.mul`, `GPT.Tensor.HasD.scale`, `GPT.Tensor.HasD.total`, `GPT.Tensor.HasD.cartesian`, `GPT.Tensor.HasD.dotD`. TensorExact `GPT.Tensor.Polynomial.bounded`, `GPT.Tensor.HasD.le`, `GPT.Tensor.HasD.unique`. |
| T06 | The product derivative is $\sum_i \dot b_i\prod_{j\ne i}b_j$. Prefix and suffix scans compute the omitted products without division. One zero can leave a nonzero derivative. | TensorGrad `GPT.Tensor.product_slope`, `GPT.Tensor.HasD.product`, `GPT.Tensor.zero_safe`. TensorHead `GPT.Tensor.two_scans` with seed one. |
| T07 | The ordinary expanded score has the three factor-coordinate adjoints below. | Tensor `GPT.Tensor.transpose`, TensorGrad `GPT.Tensor.outer_dual`, `GPT.Tensor.bilinear_grad`, `GPT.Tensor.score_grad` from T03, T05 and T06. |
| T08 | Accumulate all users of each transformed key before a single matrix pullback. Sum the contributions to shared matrices across keys. | TensorGrad `GPT.Tensor.accumulate`, `GPT.Tensor.shared_key`. TensorHead `GPT.Tensor.score_pull`, `GPT.Tensor.transform_pull`, `GPT.Tensor.users_grad`, `GPT.Tensor.shared_factors` using T05–T07. |
| T09 | Arbitrary dense input, both input and factor derivatives. The complete dense expression and the recursive reverse agree for simultaneous directions. | TensorReverse `GPT.Tensor.mode_step`, `GPT.Tensor.sweep_dual`, `GPT.Tensor.sweep_transpose`, `GPT.Tensor.reverse_input`, `GPT.Tensor.direction_eq`, `GPT.Tensor.pull_split`, `GPT.Tensor.direction_dual`, `GPT.Tensor.dense_grad`. TensorExact `GPT.Tensor.entry_grad`, `GPT.Tensor.direct_grad`, `GPT.Tensor.gradients_equal` via T05. |

For T07, write $g$ for the upstream derivative **including** the external
scale. In `score_grad` the caller passes the upstream derivative before
the fixed $1/256$ and the theorem incorporates that scale. Define
$h_i=g\prod_{j\ne i}b_j$. Then

$$
\bar q_i=h_i z_i,\qquad
\bar z_i=h_i q_i,\qquad
\bar k_i=A_i^T\bar z_i,\qquad
\bar A_i=\bar z_i k_i^T.
$$

In T08 use one $g$ per query. Sum $\bar z_i$ into the key's slot,
then run the last two equations. A masked use can be omitted or assigned
zero. This is the split between `pull_scores` and `pull_key`.

For T09 save the input $T$ to each sweep. On a fiber with other indices
$w$, the incoming cotangent $G$ contributes
$G_{i,w}T_{j,w}$ to $\bar A_{ij}$ and
$A_{ij}G_{i,w}$ to $\bar T_{j,w}$. Sum over $w$ in the first case
and $i$ in the second, and visit the saved stages in reverse.
The separate direct derivative uses
$\dot W_{uv}=\sum_i \dot A_i[u_i,v_i]\prod_{j\ne i} A_j[u_j,v_j]$.
TensorExact `GPT.Tensor.replace_prod` and `GPT.Tensor.single_variation`
specialize to the one-axis direction $H$. With T01 and T09,
`GPT.Tensor.direction_probe` equates $\langle H,\bar A_i\rangle$
to the readout after substituting $H$ for that axis in the leading-first
schedule. This is the independent direction test in `operators.c`.

## T10–T13. Rectangular maps, train conversion and composition

For $X$ of shape $a\times b$, each term has $A_t$ of shape
$c\times a$ and $B_t$ of shape $e\times b$. Flatten input $(i,j)$ as
$bi+j$ and output $(u,v)$ as $eu+v$. The form used in `feed.c` is

$$
Y=\sum_{t<R} A_t X B_t^T,\qquad
W_{eu+v,bi+j}=\sum_{t<R} A_t[u,i] B_t[v,j].
$$

| ID | Result | Exact Lean declarations and dependencies |
| --- | --- | --- |
| T10 | Equality at every output, then composition across an arbitrary common pointwise activation. Use $(a,b,c,e)=(8,12,16,24)$ up, reverse the shape down and provide independent down factors. | TensorFFN `GPT.Tensor.term_eq`, `GPT.Tensor.ffn_eq`, `GPT.Tensor.up_down`, `GPT.Tensor.ffn_layout` by finite summation. |
| T11 | Each input row gives one CP term $e_i X_{i,:}$. Apply both factors and retain all $Ra$ terms, even if a row vanishes. Evaluating these terms at all coordinates yields T10. | TensorRank `GPT.Tensor.sum_pick`, `GPT.Tensor.basis_read`, `GPT.Tensor.cp_rows`, `GPT.Tensor.rows_eq`. |
| T12 | Every term has the same incoming $G$. All term contributions to $\bar X$ add. Both parenthesizations below give the same derivative of the ordinary expansion. | TensorFFN `GPT.Tensor.mm_assoc`, `GPT.Tensor.tr_mm`, `GPT.Tensor.mm_pullX`, `GPT.Tensor.mm_pullA`, `GPT.Tensor.inner_sum`. TensorFFNGrad `GPT.Tensor.HasD.mmD`, `GPT.Tensor.HasD.innerD`, `GPT.Tensor.term_grad`, `GPT.Tensor.ffn_grad`. TensorHead `GPT.Tensor.expansion_order`, `GPT.Tensor.expansion_grad` via T05 and T10. |
| T13 | Supplied thin factors satisfy $(UV^T)x=U(V^Tx)$, $\bar U=GV$, $\bar V=G^TU$. The user must supply or certify that factorization. | TensorFFN `GPT.Tensor.low_rank`, TensorFFNGrad `GPT.Tensor.uv_grad` using T12's matrix identities. |

For expansion compute $Z=XB^T$, $\bar A=GZ^T$,
$\bar Z=A^TG$, $\bar B=\bar Z^TX$, $\bar X=\bar Z B$.
For contraction use $Z=AX$, $\bar B=G^TZ$, $\bar Z=GB$,
$\bar A=\bar Z X^T$, $\bar X=A^T\bar Z$. The activation consumes
the complete sum of terms. No low-rank constraint is imposed on its output.

For R1, R2 and R7, TensorRank `GPT.Tensor.diagonal_path` proves the
transition sum of a diagonal core keeps precisely the incoming term index.
Unit boundary vectors produce the term sum. Thus
`GPT.Tensor.tt_entry` and `GPT.Tensor.mpo_entry` decode the CP vector
and sum of Kronecker matrices at every tuple. At $d=2$ there is a single
internal bond and no interior core. `GPT.Tensor.mpo_transpose` uses T02.
`GPT.Tensor.kron_compose` proves local matrix multiplication decodes
composition. Distributing all terms in `GPT.Tensor.mpo_compose`,
`GPT.Tensor.rank_apply` and `GPT.Tensor.rank_contract` pairs the
respective indices. For $r,s,p$ input term counts the composed image
has $rsp$ scheduled terms. `GPT.Tensor.composed_read` takes a product
query and sums their scalar contributions directly. R7 uses $2,2,2$,
so a four-term cap can refuse an eight-term output while the direct
read remains meaningful. These are constructive rank bounds for the
converted family. They do not imply minimal ranks or admission on a device.

## T14–T17. Comparative counts

All declarations here are in [TensorCosts](../formal/GPT/TensorCosts.lean).
Count one logical scalar per entry, one multiplication per product and
one addition per accumulation from zero unless noted. The schedules
count visits with `GPT.Tensor.repeated` and
`GPT.Tensor.cartesian_count`. Ratios hold for the indicated mathematical
units. Variable-width rational arithmetic, interval endpoints, descriptors,
control flow, I/O and allocator overhead are outside those units.

### T14. Weight, image and cache payload

`GPT.Tensor.shapes` gives $N^2$, $dn^2$ and $dn$ for the ordinary matrix,
factor matrices and one product vector. A pre-expanded dense matvec uses
$N^2$ multiplies, one per coefficient. Transforming a product input
uses $dn^2$ multiplies with the image still factored. These boundaries
exclude lifting an input or expanding a checkpoint. Forming each dense
weight from scratch takes $d-1$ multiplies if initialized with its first
factor. Writing every image coordinate costs $N$ writes and a separate
product per coordinate. The test lift in `operators.c` starts at one
and multiplies $d$ times per coordinate.

| Axes × size | $N$ | Ordinary matrix | Factor matrices | One arbitrary-input sweep over all axes |
| --- | ---: | ---: | ---: | ---: |
| 4 × 2 | 16 | 256 | 16 | 128 |
| 4 × 4 | 256 | 65,536 | 64 | 4,096 |
| 4 × 8 | 4,096 | 16,777,216 | 256 | 131,072 |
| 4 × 16 | 65,536 | 4,294,967,296 | 1,024 | 4,194,304 |
| 5 × 16 | 1,048,576 | 1,099,511,627,776 | 1,280 | Product-input challenge only |

`GPT.Tensor.scaling_grid`, `GPT.Tensor.flagship` and
`GPT.Tensor.exact_target` combine the dimensions and the positive
**4,194,304×** operator ratio with the complete-image and score equalities.
For $L>0$ cached keys, `GPT.Tensor.cache` gives $65{,}536L$ versus
$64L$, a 1,024× transformed-key payload ratio. Count values, shared
training intermediates, imported copies and other model state separately.
`GPT.Tensor.chain_slots` gives $(2r+(d-2)r^2)m$ train slots at $d\ge2$,
with $m=n$ for TT and $m=n^2$ for MPO when dense cores are stored.

### T15. Arbitrary input and reverse

`GPT.Tensor.mode_count` solves the recursive fiber count as $dnN$,
including the transpose. Two reverse accumulations give $2dnN$.
`GPT.Tensor.three_sweeps` gives $3dnN$ for forward plus reverse
and $3dn^2$ for the corresponding product-vector maps. At $4\times16$
each arbitrary-input forward or transpose costs 4,194,304 multiplies
versus 4,294,967,296 on the pre-expanded matrix, a 1,024× ratio.
The combined input-and-factor reverse costs 8,388,608 multiplies.
A dense input adjoint plus an outer product for the expanded weights
would cost $2N^2$ before returning to factor coordinates. The latter
conversion is required to train the same model. The mode total is
12,582,912 multiplies and as many zero-based accumulations.

`GPT.Tensor.retained_schedule` counts the two $d+1$ stage arrays,
the factors and their gradients in `operators.c`, totaling 657,408
scalar slots at $4\times16$. The independent directional checker adds
two $N$-entry arrays and one $16^2$ direction. A single stage is $N$
entries. An inference sweep can alternate two such arrays. The dense
materialization needs $N^2$ coefficient slots plus the input and output.
A streamed comparator can discard a row after use and recompute it on
the next use. That schedule has a different storage boundary.

### T16. Score arithmetic

`GPT.Tensor.dot_counts` and `GPT.Tensor.flagship_dot` separate
first-value initialization from the C implementation. The raw product
dot uses $dn+d-1$ multiplications and $d(n-1)$ additions when initialized
from first values. S15 starts the product at one and the sums at zero,
including the final term sum. It uses $dn+d$ multiplications and $dn+1$
additions. At $4\times16$ these counts are 67 and 60, or 68 and 65,
against the 65,536 products of a materialized dot. Apply the scale once
after that. The first S17 map plus one S15 dot uses 1,092 products.
The common host copy of $z$ in `head.c` is a separate $dn^2$ map.

`GPT.Tensor.reverse_counts` proves $3dn+4d$ products and $3dn$ additions
per query/key pair in `pull_scores` with the two scans of T06. Charge
$d$ scalar divisions for scaling inside the loop as written. Each
`pull_key` uses $2dn^2$ products and equally many additions after all
users contribute. The shared-key schedule charges that work once per key.

### T17. Rectangular costs and crossover

`GPT.Tensor.gemm_count`, `GPT.Tensor.ffn_count`,
`GPT.Tensor.ffn_sizes` and `GPT.Tensor.crossover` specialize the two
parenthesizations and the distinct row-CP schedule. Dense means the
pre-expanded matrix. Per call the ordinary reference loop in `feed.c`
also constructs each entry by summing $R$ products. Charge that preparation
as $R abce$ multiplies and as many additions when performed on demand.

| Schedule for both maps, same $R$ | Products | Additions or storage |
| --- | ---: | --- |
| Pre-expanded forward | 73,728 | 73,728 additions, 73,728 weight slots |
| Factor weights | — | $832R$ slots |
| Host matrix forward | $10{,}752R$ | One 192-entry intermediate per term, reusable. Add term outputs when accumulating the sum. |
| Host reverse including replay | $26{,}880R$ | Two reusable 192-entry buffers. Each product accumulates and each $\bar A$ dot adds once to its parameter slot. |
| Mesh row-CP forward | $19{,}200R$ | $14{,}592R$ additions, all output entries read |

Each host term uses $ae(b+c)$ multiplies up or $cb(a+e)$ down.
The reverse replays the first multiplication and charges two adjoint
multiplications for each forward multiplication. This gives $13{,}056R$
up and $13{,}824R$ down. The Mesh path stores $a(a+b)$ input CP entries
and $Ra(c+e)$ result entries, or $160+320R$ up and $640+320R$ down
during overlap. These are separate from input and output matrices, factors
and staging copies. Its S17 application costs $Ra(ca+eb)$ products and
the same number of additions. S15 evaluation uses two products and one
addition per term at each of $ce$ positions. Thus the up map costs
$9{,}472R$ products and $6{,}400R$ additions, the down map $9{,}728R$
and $8{,}192R$.

For positive integral $R$ the factor weight payload wins through $R=88$.
Host forward products win through $R=6$. Mesh forward products win
through $R=3$, and products plus additions at equal cost through $R=4$.
In the grid $1,2,4,6,8$, rank four therefore changes the arithmetic
verdict depending on the unit. At eight, both structured forward schedules
use more products than pre-expanded dense evaluation. No storage result
establishes a runtime or whole-model advantage.
