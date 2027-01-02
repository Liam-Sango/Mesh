# G5 retained contractions and full-context equivalence

[Product F28](product.md) · [Mathematics M13](mathematics.md) · [Operation O20](operations.md) · [T23–27](verification.md) · [Raw E10](evidence/schedules.txt)

## M14. What must agree

Take a legal M01–13 checkpoint, bytes and command stream. Compare
the same Expanded or Structured model under three evaluation orders.

1. Use the ordinary scalar evaluation of the represented operator. E10
   explicitly lifts all 65,536 features of each query and transformed
   key in Expanded. It evaluates each dense coefficient from both
   learned factors in Structured. E2–3 and E5 also check explicit
   matrices where they fit. E10 never allocates a 65,536-square matrix.
2. Keep the [MESH-1–5](specialists.md) built-in implementation as an
   independent execution path, including its interval checks.
3. Use MESH-6 below. Compute the whole causal row or the complete
   projection per call and retain exactly the data the reverse pass needs.

These paths use the same positions, tied embeddings, ordinary heads,
activation functions, precision boundaries, parameter coordinates,
optimizer, targets, selection and stream. Compare every exposed store
before its consumer can hide a difference. Require loss, tape, gradients,
weights, moments, step, cursor, random state and subsequent decisions
to agree. The proof applies to admitted widths and ranks. The C tile
has four axes of width 16, context at most 256 and FFN rank 1–8.
Use the existing [controls](record.md) for independent Standard GPT
training and [application tests](verification.md) for performance claims.

## Attention with a causal row per call

Use zero-based positions $s\le t$, axis $h<4$, projected and squashed
vectors $q,k$, and $A_h\in\mathbb R^{16\times16}$. The invariant on
entry is that exactly keys $0,\ldots,t-1$ are available at the present
revision and positions. Compute $z_{th}=A_h k_{th}$ once. Append it
and return the row of products and scores

$$
d_{tsh}=q_{th}^{T}z_{sh},\qquad
y_{ts}=\rho\left(2^{-8}\prod_h d_{tsh}\right).
$$

M05 distributes the finite Cartesian sum to give the same score as
$(\bigotimes_h q_{th})^T(\bigotimes_h A_h)(\bigotimes_h k_{sh})/256$
before the shared store. Keep all four dots, including zeros, in order
at edge $t(t+1)/2+s$. For incoming $\bar y_{ts}$ form

$$
g_{tsh}=(\bar y_{ts}/256)\left(\prod_{i<h} d_{tsi}\right)
                       \left(\prod_{i>h} d_{tsi}\right).
$$

Two scans avoid division by a zero dot. Add $g_{tsh}z_{sh}$ to
$\bar q_{th}$ and $g_{tsh}q_{th}$ to $\bar z_{sh}$. After the final
consumer of key $s$ add $A_h^T\bar z_{sh}$ to $\bar k_{sh}$ and
$\bar z_{sh}k_{sh}^T$ to $\bar A_h$. Apply the unchanged tanh and
projection pullbacks. Preserve the original host accumulation order.

## Feed-forward pair with retained intermediates

One term has $X:a\times b$, $A:c\times a$, $B:e\times b$.
The dense coefficient at $(u,v),(i,j)$ is
$\sum_r A_{r,ui} B_{r,vj}$. Use independent up and down weights.

| Path | Shape $(a,b,c,e)$ | Save per term | Before store | Pullback per term for incoming G |
| --- | --- | --- | --- | --- |
| Up | 8,12,16,24 | $Z=XB^T$ | $\sum_r A_r Z_r$ | $\bar A=GZ^T$, $U=A^TG$, $\bar X\mathrel{+}=UB$, $\bar B=U^TX$ |
| Down | 16,24,8,12 | $Z=AX$ | $\sum_r Z_r B_r^T$ | $\bar B=G^TZ$, $U=GB$, $\bar X\mathrel{+}=A^TU$, $\bar A=UX^T$ |

Both save 192 values per term. Use the complete sum, store, apply GELU
once to each up output, then use the down weights, store and add the
residual. Apply the GELU derivative between the two reverse maps.
There is no truncation or new precision store inside a term.

## MESH-6 and H7. Execution, lifetime and precision

[tiles.c](../reference/tiles.c) registers `gpt.tile@1` and one primitive
`gpt.schedule.contract.v1` for `gpt.contract` via the installed public
`mesh_extension.h` API in the E10 and [practice](practice.md) contexts only. This reference
extension exposes multiple enclosed results and a nominal reverse
tape in one native payload. The existing public CP path observes one
enclosed scalar per contraction or evaluation. MESH-6 supplements it.
It changes no Mesh source, built-in registration, interchange format or
library dependency. Keep the two paths separately selectable and
report which ran. No automatic fallback on refusal.

[Schedule owner](../reference/schedule.c) sends two immutable imported
values per operation, WEIGHTS and INPUT, no attributes. Pin the
implementation with the [public path policy](specialists.md), check the interval domain, enclosed
guarantee, result format, exact byte count and finite ordered triples.
The native cell is three binary64 values (nominal, lower, upper), 24
bytes on this ABI. The metadata tags are operation, role and extent.
A causal weight has extent one. The causal input extent $m=t+1$
includes the present key. The FFN extent is R on both inputs.

| Operation | Prepared cells | Imported cells per call | Exported RESULT cells per call, in order |
| --- | ---: | ---: | --- |
| Causal row | 1,024 | $64(m+1)$ | 64 transformed values, $4m$ local dots, $m$ unscaled scores |
| Up | $416R$ | 96 | $192R$ intermediates, 384 outputs |
| Down | $416R$ | 384 | $192R$ intermediates, 96 outputs |

The causal input order is query, new projected key, then older
transformed keys with their enclosures, earliest first. Only the new
key is transformed. Weights are copied once per run. Scratch belongs
to the run and the import copies it before reuse. Release the input
after dispatch and the result after byte export. Release the blob
after copying needed values. Dispose of both weights, scratch and tape
when the run closes. No schedule is serialized. The fixture requires
immutable model contents during an open run, checks owner, revision,
family, width and rank, and visits positions in order. Restart from
position zero on recomputation. M11 requires rebuilding after edits,
eviction, updates and restore. The reference has no concurrent mutator.
The step check alone could not detect an unannounced in-place edit.

**Numerics.** M13 still governs the output. Propagate point inputs and
all endpoint products, with one outward `nextafter` on each extreme
and on each sum. A known zero product has exact zero enclosure.
Check exponent scaling by exact reversal. Keep only a common finite
binary32 cell, canonicalizing signed zero. The nominal binary64
intermediates use the same loop order as [head.c](../reference/head.c)
and [feed.c](../reference/feed.c) use to reconstruct them in reverse.
They supply the smooth local adjoint under the M13 training convention.
The nominal centre alone never resolves a straddle.

For an ambiguous FFN output use the M13 exact grid rule where applicable.
Otherwise replay just that cell, in term, input-row, input-column order.
Require binary32 factors, binary64 input, round-to-nearest and wider
arithmetic with at least 64 significant bits and adequate exponent range.
The product of two binary32 factors needs at most 48 bits. Enclose its
product with X on both sides with `nextafterl` and round both partial
sums outward at every addition. Intersect with the original enclosure.
Require a nonempty finite intersection with the same binary32 rounding
at both ends. Convert directly from the wider type. Unresolved
observations fail before an update. There is no tolerance on decisions.

The full Expanded comparison forms the explicit features in wider
arithmetic using a fresh key transform from the original projections,
then accumulates the 65,536 products in order. Its result must match
both independently enclosed Mesh stores. At zero-based (98,36) the
binary64 feature calculation gives `0x1.ac7224p-27`. Retain that
failure. [edge_check](../reference/schedule_check.c) independently
bounds the four sums of $q_i A_{ij}k_j$ in wider arithmetic, allowing
both signs at each multiplication. The enclosure lies strictly between
$28078629/2^{51}$ and $28078631/2^{51}$. The correct store is
$14039315/2^{50}$, or `0x1.ac7226p-27`. The old value is one binary32
step low. These values describe the recorded arithmetic profile.
Wider evaluation by itself supplies no certificate.

## Proof and case map

Use [E1](evidence/axioms.txt) with the following declarations under
`GPT`. The exact tensor calculus uses rationals, the graph uses the
original scalar and derivative contracts. The numerical lifting uses
monotone rounding and enclosure premises. A proof that a C compiler,
processor or elementary library satisfies them is outside these claims.

| Obligation | Lean | Executable observation |
| --- | --- | --- |
| M05 and M08, one transformed key and retained dots | [Retained](../formal/GPT/Retained.lean) `extend`, `causal`, `cache_pull`, `cached_gradient` with Tensor.users_grad and shared_factors | T23–25, `attention`, `schedule_scores`, `pull_scores` and `pull_key`. Signed basis, zero, one and two vanishing factors. All 32,896 edges at full context |
| M06 and M08, two independent maps | Retained `up`, `down`, `up_pull`, `down_pull` with Tensor.ffn_eq | T23–25, `rectangular`, `schedule_ff` and `ff_back`. Sparse X[2,3]=5, A=2, B=3, intermediate 15 and only Y[1,4]=30. Rank mismatch must refuse |
| M13 stores and ambiguous replay | Retained `join`, `straddle`, `replay_sound`, `replay_store`, `edge_gap`, `edge_midpoints` and `reject_neighbour` with Numerics.sound, cell and zero_drift | T23,25, opposing terms with nominal zero and unresolved coarse bounds, `ff_refine`, `edge_check` and ordered traces |
| M03–09, complete first block through tied output and optimizer | [Scheduled](../formal/GPT/ScheduledGraph.lean) `left_map`, `maps_eq`, `row_eq`, `block_eq`, `output_eq` and `update` | T24–26, [model.c](../reference/model.c) plus [session](../reference/schedule_check.c), every active gradient, parameter and moment |
| M10–11, replay and all finite command lists | Retained `reuse`, `invalidate`, Scheduled `sample_eq`, `command_eq`, `trajectory` and `reload` with Session.stepWith and Recompute.same | T26, stale revision rejected before reuse, full and replayed stores and gradients, conventional snapshot restored on the new schedule, greedy and stochastic feedback |
| C07 counts and offsets | [ScheduleCost](../formal/GPT/ScheduleCost.lean) `maps`, `rank_two`, `attention`, `packed`, `unique`, `calls`, `storage`, `limits`, `refinement`, `full_pair`, `conventional`, `conventional_full` and `guarded` | T27, fixed store counts, actual invocations, native payload sizes, registration and release checks |

## C07. Savings and their costs

Compare the changed calculations for one forward pass plus one reverse
pass without activation replay. Count nominal scalar multiplications
as in C03 and C05. Let $l$ denote token count and $E=l(l+1)/2$.
The [dense comparison and storage boundaries](operations.md) still
apply, including the 4,194,304× coefficient reduction for W alone.

| Changed calculation | Built-in route plus original host work | Batched route plus retained reverse | Difference |
| --- | ---: | ---: | ---: |
| Expanded key and score forward, including reverse preparation | $2048l+68E$ | $1024l+68E$ | $1024l$ |
| Expanded reverse | $2048l+208E$ | $2048l+144E$ | $64E$ |
| Expanded total at 256 | 10,127,872 | 7,760,384 | 2,367,488 |
| Both structured maps forward | $19200R$ per token | $10752R$ per token | $8448R$ |
| Both structured maps reverse | $26880R$ per token | $21504R$ per token | $5376R$ |
| Structured total at R=2 and 256 | 23,592,960 | 16,515,072 | 7,077,888 |

**Conventional comparison at the same 256 positions.** In WIDE the
binary64 reverse preparation and the independent wider transform
each take $1024l$ products. The two explicit lifts take $6Nl$, three
multiplications per feature on each side, with $N=65{,}536$. The dots
take $NE$. DENSE reconstructs R products per coefficient at each use
and multiplies by the input. Both conventional implementations use
the original factor-coordinate pullback in reverse.

| Same-model path in E10 | Nominal forward products | Nominal reverse products | Combined |
| --- | ---: | ---: | ---: |
| Explicit features, WIDE | 2,257,059,840 | 7,366,656 | 2,264,426,496 |
| Scheduled attention | 2,499,072 | 5,261,312 | 7,760,384 |
| Explicit FFN coefficients, DENSE R=2 | 56,623,104 | 13,762,560 | 70,385,664 |
| Scheduled FFN R=2 | 5,505,024 | 11,010,048 | 16,515,072 |

For a conservative scalar multiplication comparison, charge four
additional corner products per nominal scheduled forward product, and
two inverse-scale checks per output. Reverse consumes nominal values.
This gives at most **17,822,464** multiplications for attention when
all scores resolve directly as in E10. The explicit dot loops alone
require **2,155,872,256**, over 120 times that upper bound. This
bound needs no credit for lifting or building an explicit W.

For R=2 allow up to three refined cells in one forward and reverse
pair. Per cell add up to $2(416R+384)$ multiplications for the grid
test and $11R\cdot384$ for replay. This covers even the integer
branch's three scales per operand and two products per triple. The
resulting upper bound is **38,813,568**, below the executed DENSE
total. The comparison changes if the dense coefficients are available
at no setup cost. Two pre-expanded maps with the original reverse
would use 32,636,928 nominal products. The conservative scheduled
bound exceeds that count even with no replays, so it establishes
no strict advantage over that prepared alternative. Count rebuilding
after an update separately. The bounds concern scalar multiplications
in the named contractions, pullbacks and checks. They exclude divisions,
additions, other operations, address arithmetic, data movement, common
layers and verification-only probes. They are independent of the cost
of different scalar precisions on a processor.

The new FFN forward schedule beats the two pre-expanded dense maps
(73,728 multiplies per token) through R=6 and loses at R=8. C05
separates the extra work of reconstructing a dense coefficient.
For every ambiguous up or down cell add $2R\cdot96$ or $2R\cdot384$
mathematical products respectively and the corresponding accumulation.
Count the grid scan (at most $416R+ab$ tests), wider endpoint arithmetic,
casts and intersections separately. The learned replay does two rounded
sums and four outward steps per term. In E10 one built-in and three
tiled evaluations required wider replay, 192 terms each, including
the checkpointed forward and its recomputation.

Count one specialized dispatch per row versus $l+E$ total built-in
dispatches, 256 versus 33,152 at full context. For both maps count two
per token versus 482, or 512 versus 123,392 at full context. Include
input imports and one export per tile separately. Causal transport
imports $64(E+l)$ cells across a pass and exports $64l+5E$ cells.
FFN transport imports $480l$ and exports $(384R+480)l$ cells. Add
initial weight imports. For activation replay charge another forward
sweep, its checks and the extra transfers. Hold diagnostic traces
on both passes as specified by C06.

A tile product may evaluate four corner products, their extrema, two
outward steps and the nominal product. Each interval MAC also computes
the nominal sum and up to two endpoint sums with outward steps. The
extension declares a v1 probe bound of 128, payload of 24 bytes per
cell and import work of two cell visits per cell including validation.
For output, charge initialization and validation plus $1024+68m$ or
$5376R$ logical visits. These are local Mesh accounting units. Include
validation, export, allocation and host work in measured comparisons.

Additional host training tape costs $8\cdot4E$ bytes for dots or
$8\cdot384Rl$ bytes for middles, 1,052,672 or 1,572,864 at length 256
and R=2. At R=8 the latter is 6,291,456. The witness also allocates
this tape during generation. Input scratch is $24\cdot64(l+1)$ or
$24\cdot384$ bytes. Largest FFN result payload is 46,080 bytes. Add
weights, a transient upload copy, Mesh handles, simultaneous native
payloads and exported blobs. The wide oracle alone uses 256 MiB of
explicit keys plus 1 MiB query on this ABI. The peak in E10 covers
all three lanes, diagnostics and the oracle together. The multiplication
and dispatch reductions imply no particular wall time or process peak.

## Reproduction and application boundary

Run `make -s -C reference schedules` per the [README](../README.md).
The retained profile uses Linux x86-64, 16-byte `long double` with
64-bit significand, binary32/64 IEEE arithmetic, default rounding, no
fast math, no fused multiply-add and the same elementary functions.
Use seed 17, start at guide byte zero, one labelled window per update.
Run Expanded at length 16 for two updates and length 256 for one.
Run Structured R=2 at lengths 8 and 256 for two and one updates
respectively. Use length 3 and one update each for R=1,4,6,8.
After training each case, use five prompt bytes beginning at offset
4,900 and feed back four selected bytes, alternating greedy and
temperature 0.8 with k=8. Require the same final stream. Verify the
context returns to its registered baseline before destruction.

At application review require T23–27 again together with GPT-A01–07.
Report prepared and cold overhead, independent architecture quality,
capacity and equal-workload performance separately. The reference
provides functional evidence and operation counts only.
