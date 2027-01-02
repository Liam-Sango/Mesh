# G5-P8 · Combined NanoGPT

[Product](product.md) · [Mathematics](mathematics.md) · [Retained contractions](schedules.md) · [Proofs](../formal/GPT/Combined.lean) · [Reference](../reference/ensemble.c)

## F29. What must agree

Can nine independent expanded heads and a structured feed-forward pair
learn together while preserving the complete next-byte calculation?
Fix one valid Combined checkpoint, a byte sequence, a split, an action
sequence and a random stream. Compare the conventional mathematical
graph with the scheduled graph at the same coordinates. Require every
changed store, all logits, loss, all parameter gradients, optimizer and
session state, and each decision to agree. This comparison includes the
heads in later blocks, whose inputs depend on the earlier heads and on
the structured pair. A comparison with independently trained Standard or
Expanded is a separate quality experiment.

Use [M01–13](mathematics.md) for the byte, loss, unit, normalization,
optimizer, sampling and precision conventions. In particular, one window
has $1\le l\le256$ inputs and one extra target byte. The batch has
$1\le B\le64$ windows of equal length with a complete set of labels.
Positions reset for each window. A short split, invalid shape, stale
binding, failed range check or uncertifiable store cannot supply a
successful update. The C fixtures abort on an unexpected internal
failure. A recoverable application interface remains outside this test.

## M15. Combined NanoGPT

### Construction and validity

Write $b=0,1,2,3$ for block and $h=0,1,2,3$ for head. Set
$m=(3,2,2,2)$ and $q_b=64m_b+24(4-m_b)$. These counts are fixed.
The $m_b$ heads starting at zero use four axes of width 16 each.
Every head keeps its 24 ordinary value channels. Concatenate the mixed
Q and K rows in head order and the value and output rows in the
unchanged 96-channel order. All offsets below count scalar slots,
starting at zero, with the last index fastest.

| Block | Expanded operator IDs | Ordinary heads | Rows in each Q and K | Slots in each up and down | First slot | Exclusive end |
| --- | --- | --- | ---: | ---: | ---: | ---: |
| 0 | 0, 1, 2 | 3 | 216 | 832 | 49,152 | 111,104 |
| 1 | 3, 4 | 2, 3 | 176 | 36,864 | 111,104 | 237,440 |
| 2 | 5, 6 | 2, 3 | 176 | 36,864 | 237,440 | 363,776 |
| 3 | 7, 8 | 2, 3 | 176 | 36,864 | 363,776 | 490,112 |

The 256 by 96 tied token table and the 256 by 96 position table come
first. Each block allocates norm gain and shift, Q, K, V, O, second
norm gain and shift, up and down, in that order. Block zero alone has
rank-two maps. Each term has a row-major 128-slot left factor followed
by a 288-slot right factor. The final norm takes 192 slots. The last
9,216 slots hold the nine independent operators. For an expanded head
use $j=h$ in block zero and $j=1+2b+h$ otherwise. The matrix entry
on axis $a<4$, row $u<16$, column $v<16$ has address

$$
\operatorname{slot}(j,a,u,v)=490304+1024j+256a+16u+v .
$$

Its Q and K row for coordinate $(a,u)$ is $64h+16a+u$ within the
respective projection. An ordinary row $r<24$ uses
$64m_b+24(h-m_b)+r$. Every V row uses $24h+r$. These addresses
partition each mixed projection and cover the operator suffix exactly.
For example, block two head one owns operator six. Its last matrix
entry is at slot 497,471. Its last Q row is 127, immediately followed
by row 128 of the first ordinary head. Block three head one uses slot
499,519 for its last matrix entry.

Use the [M02 initializer](../reference/numeric.c) with radius .175 for
**all** Q and K rows in each mixed block, .24 and .18 for the first
up and down, and .125 for the final suffix. Add the identity to each
axis after the first round, then round again. All other radii, the
zero-radius draws and the separate decoding stream follow M02. For
example, for any seed the exact unrounded diagonal perturbation is at
least $-1/8$. A monotone store fixing $-1/8$ and $7/8$ therefore
leaves every initialized local diagonal at least $7/8$. A learned
checkpoint need not retain that bound.

The [aligned control](../reference/interventions.c) starts with the
same initializer, then copies shared rows from Standard before fitting.
This includes ordinary Q and K rows at the offsets above, all value
and output rows, norms, embeddings and the three ordinary map pairs.
Only expanded Q and K, the nine operators and the two structured maps
keep their model-specific draws. This changes the input to both
interpreters in the same way.

The logical input consists of these learned weights and their
interpreted operators. For each $j$, define
$W_j[\alpha,\beta]=\prod_{a=0}^3 A_{ja}[\alpha_a,\beta_a]$ on
lexicographic tuples. Each map coefficient is the sum of the two
products in M06. This defines the conventional matrices directly
from supplied factors. These are exact model constraints. An arbitrary
free dense edit can violate them, as in the minor counterexample in
M13. It cannot be loaded through this layout.

### Forward and reverse

1. Embed at the current position. In each block normalize the complete
   current row once, then compute Q, K and V. Apply tanh only to the
   first $64m_b$ entries of Q and K. For $0\le s\le t<l$, conventional
   expanded attention uses the scalar
   $\rho((\bigotimes_a q_{tha})^T W_j(\bigotimes_a k_{sha})/256)$,
   with the block index suppressed. The ordinary heads use the
   24-channel unexpanded dot divided by $\sqrt{24}$.
2. The scheduled route transforms each new key as
   $z_{sha}=A_{ja}k_{sha}$. Finite distributivity first gives
   $W_j(\bigotimes_a k_{sha})=\bigotimes_a z_{sha}$, then gives
   the score $\rho(\prod_a(q_{tha}^Tz_{sha})/256)$. No division by a
   dot occurs. The conventional C witness uses the first identity,
   lifts all 65,536 query coordinates once per row and all transformed
   key coordinates afresh per edge, then computes the full dot.
3. Use the same causal softmax, value mixture, output projection and
   first residual. Normalize again. For block zero, reshape the input
   as $8\times12$. With independent up factors $(U_r,V_r)$ and down
   factors $(Y_r,Z_r)$, use
   $P_u=\rho(\sum_r U_r(XV_r^T))$ and
   $D'=\rho(\sum_r (Y_r\,G(P_u))Z_r^T)$.
   Each term index runs over $0,1$. The direct comparator builds each
   coefficient from both terms and applies it to the input. Distribute
   the finite sums to recover the two matrix products. Store **after**
   each full sum. GELU $G$ sees the complete $16\times24$ up output.
   The remaining three blocks use ordinary 384-channel feed-forward
   maps. Add the second residual, then pass all 96 channels onward.
4. Apply the final norm and the original token table. Use all 256
   logits for M04 loss and M10 sampling. For training use the mean of
   the $Bl$ losses. Start reverse with $(p-\mathrm{onehot})/(Bl)$.
   Apply the adjoints in reverse block order. M07 handles the residuals,
   normalizations, softmax, value mixtures, ordinary layers and both uses
   of the tied table. In block zero use both map pullbacks with the
   GELU derivative between them. For each $j$, retain four dots per
   edge. Multiply prefix and suffix products to omit exactly the
   differentiated axis. Sum **all** later queries into $\bar z_{sha}$
   before applying $A_{ja}^T$ to it and adding
   $\bar z_{sha}k_{sha}^T$ to that operator's factor gradient.
   Apply tanh slopes only on the expanded rows. No operator has a
   free dense gradient in the optimizer.
5. Accumulate the full batch before clipping and AdamW. On commit,
   invalidate weight payloads and all derived rows. The active model
   updates 499,520 coordinates. A frozen-operator control excludes
   the entire final suffix from clipping, decay and both moment updates.
   It is a different training protocol.

**Two visible keys.** For a local score check take all four matrices
equal to identity and each query and second key factor equal to
$e_0/2$ after tanh. Use the same first key except for a minus sign on
axis zero. The four dots all have magnitude $1/4$. Both the full
feature dot and its factored form give the exactly representable
scores $-1/65536$ and $1/65536$ after scaling. For a value channel
with entries zero and one, the mixed output in that channel is
$1/(1+\exp(-1/32768))$. At the previous position the only visible
value is zero. The one-entry softmax would hide an incorrect first
score, which is why the check observes scores before normalization.

### O21. Execution order and checks

[ensemble.c](../reference/ensemble.c) uses `engine_bind` to import nine
weight values and the two structured maps. `planned` reuses the
[MESH-6](schedules.md) public plans by shape. The plan for prefix length
$t+1$ can process different operator values. Reuse of **results** also
requires matching weights, revision, position and prefix. Replace the
bindings after restore even if the step is unchanged. A valid append
adds one row. Eviction renumbers positions and rebuilds all retained
rows. The proof uses a serial owner with immutable weights during a
window. A hidden mutation would break that premise.

With $E(c)=c(c+1)/2$ and allocated context $l\le c\le256$, identify each
changed score by $jE(c)+E(t)+s$. Use
$9E(c)+480t+i$ for the up stores $i<384$ and the down stores
$i=384,\ldots,479$. At $c=l=256$ this gives 296,064 scores plus
122,880 map outputs. A four-window batch observes 1,675,776 changed
stores before replay, with one window's buffer reused.

`append_byte` visits tokens, then blocks. `window` in checkpoint mode
visits blocks, then tokens. `backward_layer` recomputes each saved
block in reverse block order and ascending token order, using its
frozen boundary. `record` checks each recomputed value at its own
address. `same_stores` compares every active slice and the block
boundaries between engines. `same_output` checks the readout and the
expanded attention distributions presented to it. A single mismatched
store disqualifies the pair, including a first score whose softmax
must yield one. [trajectory.c](../reference/trajectory.c) exercises
the streamed oracle on four windows of four predictions per update.
Run `make -s -C reference practice` from the project directory. The
short comparison uses seed 17 and four updates, including restore
within a pass and at an epoch boundary. The separate full-context
case requires a nonzero gradient norm in each of the 36 local matrices
at the first update, then compares cached eviction with a fresh
scheduled evaluation. The full-context arithmetic comparison below
is derived.

Apply [the M13 refinement rules](refinement.md) and
[the code](../reference/refine.c) at the shared binary32 cells.
A certified interval must round to one cell, with
ambiguous cells replayed at greater precision or resolved on the exact
integer grid. Require resolution before any update. The nominal
binary64 intermediates supply the prescribed smooth local reverse
operation across each store. This is a training convention for a
rounded program. For the exact graph use identity stores. The rational
model treats the elementary functions and their slopes as the stated
scalar operations. The C initialization uses binary64 constants and
products before the final binary32 cast. The proof does not establish
a bitwise correspondence of C library functions or casts to real
arithmetic. A wider conventional calculation alone supplies no rounding
certificate. For a finite equivalence claim require the matched
stores, common host order and decision checks.

## C08. Coefficients, work and simultaneous storage

The two embeddings and final norm use 49,344 slots. Each block uses
$2\cdot96 q_b+2\cdot96^2+4\cdot96$ slots before its two feed-forward
maps. Adding the maps gives 61,952 slots for block zero and 126,336
each for the other three. That leaves 490,304 slots before the suffix.

| Scope | Explicit coefficients | Local coefficients |
| --- | ---: | ---: |
| Nine attention operators alone | 38,654,705,664 | 9,216 |
| Whole evaluation array replacing just those operators | 38,655,195,968 | 499,520 |

The first row gives **4,194,304×** exactly, since the numerator is
$9(16^4)^2$ and the positive denominator is $9\cdot4\cdot16^2$.
Equal four-byte storage would be 144 GiB versus 36 KiB. The second
ratio lies between 77,384 and 77,385 and assumes replacement. If
retaining both, add the expansion to the learned parameters.
Products can require more bits than a four-byte cell. Neither the
streamed oracle nor the compact engine allocates the nine explicit
matrices. There is no corresponding multiplier for process memory,
training parameters, fidelity or elapsed time.

Count nominal scalar multiplications per window, including every
zero-initialized product. Write $E=E(l)$ and $N=65{,}536$.
The shared forward matrix and dot work is
$462336l+552E$. Per token this includes 216,576 Q/K/V/O entries,
221,184 ordinary feed-forward entries and 24,576 tied output entries.
Per edge charge $7\cdot24$ ordinary score products and $16\cdot24$
value mixtures. Shared reverse matrix products and dot pullbacks,
normalization, nonlinearities, clipping and optimization use
[O03–04 and O08–12](operations.md) on these same shapes.

| Changed products | Formula | At 256 |
| --- | --- | ---: |
| Scheduled forward | $9(1024l+68E)+21504l$ | 27,996,672 |
| Scheduled forward and reverse | $9(3072l+212E)+64512l$ | 86,358,528 |
| Streamed conventional forward, $S$ | $9((1024+3N)l+(1024+4N)E)+221184l$ | 78,426,537,984 |
| Streamed conventional forward and reverse | $S+9(2048l+208E)+53760l$ | 78,506,600,448 |
| Conventional with each transformed feature lifted once, forward and reverse | Nine WIDE pairs plus one direct R=2 pair from [C07](schedules.md) | 20,450,224,128 |

The streamed oracle computes the reverse-ready transform and query
lift per token, then one wider transform, one key lift and the dot per
edge. Its direct maps take three products per matrix entry. Retaining
explicit keys across queries substantially reduces oracle work at a
storage cost. Charge a further changed forward pass for activation
replay, plus the shared block work. Multiply per-window work by $B$.
These counts exclude scalar divisions, additions, interval corners,
checks, refinement, transfers and plan management. A tile product may
add four corner products. Refinement of a single score visits four
sums of 256 triples. An up or down refinement visits 192 or 768 triples.
Measure these costs separately. If dense coefficients are already
available, or if few outputs amortize import and validation, conventional
execution can win. The local count alone cannot decide that comparison.

For the current [C engine](../reference/ensemble.c), count the arrays
alive simultaneously after setup, in bytes. Let $p=4$ for all block
rows or $p=1$ for checkpoint replay. A boundary holds 832 binary64
values, an adjoint 912, and a row 3,664 including padding to maximum
Q/K width, three transformed keys, the four 256-capacity probability
arrays and both structured intermediates. Keep the diagnostics even
during inference in this witness. With $M=9E(c)+480c$, both routes
hold $8[c(832+3664p+912)+M]$ bytes. The streamed oracle adds
$2N$ wide cells, 2,097,152 bytes at 16 bytes each. The scheduled
engine instead adds $8\cdot36E(c)$ for retained dots and
$24\cdot9\cdot64(c+1)$ for causal inputs. At 256 this totals
49,965,568 bytes for the full scheduled arrays and 27,453,952 for
replay. One pool saves $87936c$ bytes at the cost of recomputation.

Add `sizeof(Engine)`, the owning model, any gradients, snapshots and
other concurrently live engines. The active training arrays use
$24P+8P$ bytes at $P=499520$ with a separate full gradient. The C
`Model` reserves capacity for 501,952 slots in each of its three
arrays. Also charge 261,120 bytes of native weight cells, temporary
packing and input copies, output payloads and exported blobs, handles,
plan metadata, stack temporaries and allocator overhead. See
[MESH-6](schedules.md) for cell counts during a call. The simultaneous
array counts exclude these costs. Peak RSS requires separate measurement.

## Machine-checked correspondence

All declarations in the middle column are under `GPT.Combined` in
[Combined.lean](../formal/GPT/Combined.lean). Use `axis` and
`shapeSpec` for the concrete row orders. `Param` is `Fin 499520`.
The module imports [NNPrefix](../formal/GPT/NNPrefix.lean),
[ScheduledGraph](../formal/GPT/ScheduledGraph.lean) and
[ScheduleCost](../formal/GPT/ScheduleCost.lean). The
[axiom report](evidence/axioms.txt) and [trust policy](proofs.md)
cover the package. C indexing, finite arithmetic, memory ownership and
observed execution remain separate correspondence checks.

| Obligation | Declarations | Dependency and C check |
| --- | --- | --- |
| M02, M15 physical entry | `layout`, `block_room`, `q_partition`, `q_coverage`, `index_unique`, `index_coverage`, `slot_unique`, `slot_coverage`, `initial_factor`, `positive_diagonal` | `GPT.Session.init_bound`, representable endpoints for the diagonal bound. `initialize`, `special`, `ordinal`, `engine_bind` |
| M05–06 exact operators | `contraction`, `dense_score`, `dense_map`, `scheduled_row`, `scores_eq`, `pair_eq` | `GPT.NN.Prefix.key_image`, `GPT.Tensor.cp_dot`, `GPT.Rewrite.score`, `GPT.Rewrite.map_eq`, `GPT.Scheduled.left_map`. `explicit_row`, `compact_row`, `project` |
| M03–04, M07–09 compositions | `point_eq`, `stack_eq`, `forward_eq`, `logits_eq`, `gradient` | `GPT.NN.Node.extensional` and `GPT.NN.Node.paired` enforce equality of the reverse functions for every parameter. M14 retained pullbacks. `layer`, `readout`, `pull_edge`, `backward_layer`, `window`, `step_prefix` |
| M10–11 cache and trace | `point_prefix`, `stack_prefix`, `prefix_tape`, `causal`, `cache_rows`, `append`, `trajectory` | `GPT.NN.Prefix.heads_prefix`, `GPT.Session.invalidate` and `GPT.Session.stepWith`. [GPT.Lifetime.combined](../formal/GPT/LifetimeCache.lean) instantiates the graph with epoch, freeze and restore rules. `feedback`, `advance_checked`, `reload` |
| C08 and trace indices | `Cost.sizes`, `Cost.row_range`, `Cost.unique_score`, `Cost.map_range`, `Cost.products`, `Cost.context`, `Cost.live` | `GPT.Accounting.triangle`, `GPT.ScheduleCost.packed`, `GPT.ScheduleCost.unique`, `GPT.ScheduleCost.attention`, `GPT.ScheduleCost.maps` and `GPT.Tensor.flagship`. `edge`, `record`, `same_stores`, `engine_new` |

The graph proof needs a positive exponential and positive root for
positive inputs, complete finite axes, the model's derivative rules,
and the same deterministic store on both sides. It covers all finite
command lists admitted by the corresponding state rules. For an
independent test of a particular trained operator, check gradients or
interventions at its actual addresses. Equality of two interpreters
alone does not establish that an operator is useful on a corpus.
