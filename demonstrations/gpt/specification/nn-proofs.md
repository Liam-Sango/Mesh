# Transformer calculus and training proofs

[Lean entry point](../formal/GPT/NN.lean) · [Forward and reverse loops](../reference/model.c) · [Primitives and optimizer](../reference/numeric.c) · [Batching and validation](../reference/run.c) · [Independent directional checks](../reference/checks.c)

## Scope and interpretation

The ordinary graph covers any positive channel, head, head-width, hidden
and vocabulary sizes and any finite block list. For the reference use
96 channels, four heads of width 24, 384 hidden units, 256 labels and four
blocks. Number positions from zero, pair each input byte with the next
byte and score only records with a present target. Use the same token
table for both lookup and readout. A head's channel `(h,r)` is physical
channel `24*h+r`. A matrix stores one row per output. The discrete choice
of labels, visible positions and parameter addresses is fixed during a
differentiation.

`GPT.NN.Axis` gives a nonempty ordered list of every index exactly once.
Use the active trainable parameter addresses as one axis. Construct its
leaves with `GPT.NN.Node.param`, reusing the address at every occurrence.
Use `GPT.NN.Node.const` for frozen scalars. In particular, the derivative
of an expanded weight must follow its factor nodes. Giving each expanded
entry a fresh parameter would differentiate a different objective.
General position lists and microbatch lists may repeat entries. The
shape and address correspondence with C must be checked when laying out
each family. Restrict C positions to the configured context and restore
the corresponding position indices when replaying.

### What the scalar proof assumes

The package imports Lean 4.36 Std. The scalar field here is `Rat`.
`GPT.NN.J` represents a value and a directional change. Exact addition,
product, reciprocal, sum and the local rules below specify the first-order
calculation. `GPT.NN.MathOps` supplies the primitive values. The following
table states the external interpretation at every real argument reached
by the ideal calculation.

| Primitive | Value supplied | Directional change for input change \(u\) | Domain |
| --- | --- | --- | --- |
| `J.exponential` | \(e^x\) | \(e^x u\) | finite score difference |
| `J.logarithm` | natural logarithm | \(u/x\) | \(x>0\) |
| `J.th` | \(h=\tanh x\) | \((1-h^2)u\) | finite input |
| `J.root` | positive square root \(r\) | \(u/(2r)\) | \(x>0\) |
| `J.recip` | \(1/x\) | \(-u/x^2\) | \(x\ne0\) |

The proof checks algebra over those local values and first-order rules.
It does not construct real transcendental functions or prove their
derivatives. Most actual primitive outputs are irrational. The rational
lemmas alone give no error estimate for their approximations.
`GPT.NN.Signs` requires positive exponentials and positive roots at
positive inputs. This suffices for the graph's divisions. Further
identities, such as exponential rebasing on one row, are local hypotheses
identified below. No global exponential addition law on rationals is
postulated. For clipping and AdamW the root at zero is zero. Neither
operation differentiates through that root.

The proof concerns the smooth objective at the current stored parameters.
The derivative of a cast, rounding, maximum tie breaker or optimizer
step is outside this objective. In particular, the reference rounds the
updated weight to `float` in `step`. `GPT.NN.adam` returns the value before
that cast. Numerical enclosure, state persistence, replay and decisions
are separate obligations. No theorem below verifies a C compiler, libm
or the memory safety of the reference.

## How to read the derivative evidence

A node stores a value, a forward differential `push d`, and a reverse
function `back g` that returns a vector indexed by parameter address.
The constructor has to prove, for every scalar seed \(g\) and direction
\(d\),

\[
g\,\mathrm{push}(d)=\sum_k \mathrm{back}(g)_k d_k.
\]

The constructors in `NNBase` implement the chain rule. For example the
product's forward change is \(\dot a b+a\dot b\), while its reverse
branches receive \(g b\) and \(g a\). Their contributions add. Each
specialized node in `NNGraph` forms a forward change from the first-order
expressions and discharges this same identity using the layer theorems.
A derivative interpretation requires these constructors or independently
verified replacements. An arbitrary pair of functions satisfying a
pairing identity would establish transposition alone.

Evaluating on each coordinate direction recovers every gradient entry.
This is why matching a node's value and all its directional changes
permits substitution in later forward and reverse computations. The
executable can sum the cotangents of a shared node first. The proof
interpreter can instead traverse each use separately. This equivalence
is over exact sums and does not license a floating-point reassociation
without the numerical contract.

## Declaration index

Each table gives the fully qualified name of the result, its prerequisites
and the corresponding calculation. The links name the file and its direct
imports. The Lean statements give the precise quantifiers.

### [NNBase](../formal/GPT/NNBase.lean) imports Std

| Results | Premises and use |
| --- | --- |
| `GPT.NN.total_nil`, `GPT.NN.total_cons`, `GPT.NN.total_eq`, `GPT.NN.total_add`, `GPT.NN.total_sub`, `GPT.NN.total_left`, `GPT.NN.total_right`, `GPT.NN.total_const`, `GPT.NN.exchange` | Finite ordered sums, including multiplicity. Linearity and exchange follow by list induction. |
| `GPT.NN.total_nonneg`, `GPT.NN.total_pos`, `GPT.NN.width_pos`, `GPT.NN.nz`, `GPT.NN.square_nonneg` | Sign and denominator checks. Strict positivity of a sum uses a nonempty list of positive entries. |
| `GPT.NN.dot_add`, `GPT.NN.dot_smul`, `GPT.NN.dot_vsum`, `GPT.NN.dot_hot` | Pair a sum of contributions with the common direction. A unit vector selects its entry on a duplicate-free list containing the address. |
| `GPT.NN.mat_adj`, `GPT.NN.dense_adj` | Apply sum exchange to `linear` and `linear_back`. For \(y=Wx\), pull \(W^T g\) into \(x\) and \(g x^T\) into \(W\). Both arguments may vary. |
| `GPT.NN.gather_adj` | Apply `dot_hot` to every valid lookup. Scatter onto the unique row list and sum repeated uses, including duplicate bytes. |
| `GPT.NN.Node.paired`, `GPT.NN.Node.pull_paired`, `GPT.NN.Node.shared`, `GPT.NN.Node.shared_component` | Constructor proof field, vector extension by sum exchange, and fan-out by adding cotangents. The component statement needs the address on a duplicate-free axis. Addition sends the entire input seed down each residual branch. |

### [NNLayers](../formal/GPT/NNLayers.lean) imports GPT.NNBase

| Results | Premises and use |
| --- | --- |
| `GPT.NN.gelu_jet` | Multiply three copies of the input, apply the local tanh rule and the remaining product. The result is the slope in `dgelu`. Constants are the exact decimals 0.7978845608028654 and 0.044715. |
| `GPT.NN.center_zero`, `GPT.NN.variance_domain`, `GPT.NN.center_adj`, `GPT.NN.variance_jet` | Use the population mean and divide by channel count. Nonempty rows have zero centered sum and strictly positive variance plus \(10^{-5}\), including constant rows. Centering equals its transpose. |
| `GPT.NN.norm_value`, `GPT.NN.norm_adj` | Differentiate centering, variance, root and reciprocal before affine gain and bias. The previous results and distributivity give the input, gain and bias pulls together. |
| `GPT.NN.attend_eq_mix` | Ordinary scaled dot attention is the visible weighted sum, for the given score scale and shift. The head width and the value width agree in this definition. |
| `GPT.NN.partition_pos`, `GPT.NN.prob_mass`, `GPT.NN.prob_pos` | A nonempty visible row of positive exponentials yields positive denominator, unit mass and positive probabilities on that row. All uses of the probability vector are restricted to the specified list. |
| `GPT.NN.shift_stable`, `GPT.NN.loss_stable` | If \(\exp x_i=c\exp(x_i-a)\) with \(c>0\) on this row, normalization cancels the scale. If \(\log(cZ)=a+\log Z\), the shifted loss equals the conventional log-sum-exp minus the target logit. Take \(a=\max x\), \(c=\exp a\) in the real interpretation. |
| `GPT.NN.log_partition_jet`, `GPT.NN.softmax_jet`, `GPT.NN.softmax_adj`, `GPT.NN.loss_jet` | Positive partition implies \(\dot p_i=p_i(\dot x_i-p^T\dot x)\). The shift tangent cancels for every value, so detaching the maximum handles ties. Reverse a row with \(p_i(g_i-p^T g)\). For a unique vocabulary containing the target, cross entropy gives \(p-e_{target}\). |

### [NNAttention](../formal/GPT/NNAttention.lean) imports GPT.NNLayers

| Results | Premises and use |
| --- | --- |
| `GPT.NN.norm_back_loop` | Apply zero centered sum to `normGrad`. With inverse standard deviation \(r\), normalized activation \(z\), and \(w=g\gamma\), the C loop computes \(r(w-\bar w-z\overline{wz})\). Requires positive width. |
| `GPT.NN.softmax_zero` | The unit-mass condition proves the sum of score cotangents is zero. |
| `GPT.NN.mix_adj`, `GPT.NN.score_adj`, `GPT.NN.attend_adj` | Exchange channel and visible-row sums. Each value receives \(p_t g\), the probability receives \(g^T v_t\), then `softmax_adj` supplies the score cotangent. Scale and distribute it to both query and key. The partition must be positive. |
| `GPT.NN.visible_iff`, `GPT.NN.visible_nonempty`, `GPT.NN.causal_mix`, `GPT.NN.causal_back` | At position \(t\), include precisely \(0\le u\le t\). Equality of visible scores and values suffices for the output at a common shift. Exchange the lower-triangle sums to accumulate contributions to earlier keys and values before reversing their projections. No exponentials on masked entries. |

### [NNTrain](../formal/GPT/NNTrain.lean) imports GPT.NNLayers

| Results | Premises and use |
| --- | --- |
| `GPT.NN.norm2_domain`, `GPT.NN.clip_small`, `GPT.NN.clip_large`, `GPT.NN.clip_bound` | Sum squares over all active parameter addresses. For limit 1 and a nonnegative root squaring to the sum, keep norms at most 1 unchanged, including zero. Otherwise multiply every entry by the same positive factor below 1 and obtain squared norm 1. |
| `GPT.NN.correction_pos`, `GPT.NN.corrections`, `GPT.NN.second_domain`, `GPT.NN.adam_den` | With \(t\) completed steps, use exponent \(t+1\). Both \(1-\beta^{t+1}\) are positive for \(\beta_1=0.9,\beta_2=0.999\). A nonnegative previous second moment gives a nonnegative corrected one. Add \(10^{-8}\) after its nonnegative root. |
| `GPT.NN.geometric_mass`, `GPT.NN.adam_history`, `GPT.NN.first_step`, `GPT.NN.train_history` | Starting from zero moments, newest observation first, the recurrence equals normalized exponentially weighted gradients and squares. First corrected values are \(g,g^2\). Apply \((1-0.001\cdot0.01)x\) separately from the adaptive part, on every parameter. The history statement uses earlier **clipped** gradients, all with the same count. |
| `GPT.NN.batch_mean_adj`, `GPT.NN.total_flatten`, `GPT.NN.accumulate` | A nonempty flat list gives a positive count. Split it into any ordered chunks while retaining the reciprocal of the full token count at each loss. In `train` this is `1.0/(len*batch)`. |
| `GPT.NN.scaled_nll`, `GPT.NN.validation` | Local log-of-exp and log-of-quotient identities recover weighted negative log likelihood. Use equal weights \(1/N\) for nonempty validation. Positive \(\log 2\) and \(\log(\exp \bar L)=\bar L\) imply bits per byte \(\bar L/\log 2\) and log perplexity times byte count equal to total loss. |

### [NNGraph](../formal/GPT/NNGraph.lean) imports GPT.NNAttention and GPT.NNTrain

| Results | Premises and use |
| --- | --- |
| `GPT.NN.peak_max`, `GPT.NN.stable_arguments` | On a nonempty row the selected value is attained and bounds every entry. The largest exponent argument is zero. |
| `GPT.NN.Node.back_component`, `GPT.NN.Node.extensional` | Pair with a coordinate direction. On a full unique parameter axis, equal values and forward changes imply equality of the entire node, including every reverse seed. |
| `GPT.NN.Node.linear_value`, `GPT.NN.Node.linear_push`, `GPT.NN.Node.activation_eval`, `GPT.NN.Node.squash_eval` | The graph computes the finite contraction, two product-rule terms, GELU and tanh first-order values. Uses sum linearity and `gelu_jet`. |
| `GPT.NN.Node.normalize_domain`, `GPT.NN.Shape.scale_domain` | `Signs` and positive widths justify reciprocal square roots for normalization and head scale. |
| `GPT.NN.Node.normalize`, `GPT.NN.Node.aggregate`, `GPT.NN.Node.nll` | Constructors provide checked pullbacks via `norm_adj`, `softmax_adj` and `loss_jet`. The aggregator accepts a score-generating node for each visible position. Its upstream differential may include shared projections or factors. |
| `GPT.NN.Graph.block_value`, `GPT.NN.Graph.stack_value`, `GPT.NN.Graph.logits_value` | The graph equals the separate plain-row specification for a pre-normalized attention block, a fold over any number of blocks, and the final affine normalization with tied readout. Both residual additions are explicit. |
| `GPT.NN.Graph.transformer` | With `Signs`, complete shape axes and a nonempty scored list, the objective equals mean cross entropy of the plain forward logits. The composed reverse pass pairs with every forward change. |

### [NN](../formal/GPT/NN.lean) imports GPT.NNGraph

| Results | Premises and use |
| --- | --- |
| `GPT.NN.tied_adj` | Combines `gather_adj` and `dense_adj` on the same varying table. Sum this result over readouts, using one copy of each input lookup contribution. Positions receive the input residual seed. |
| `GPT.NN.gradient_components`, `GPT.NN.reverse_transformer`, `GPT.NN.grouped_step` | Recover each unit-seed gradient from directional changes on a complete parameter axis. Accumulating globally scaled chunks before clipping and AdamW yields the step on the full mean gradient. |
| `GPT.NN.total_ge`, `GPT.NN.stable_denominator` | A positive exponential at each entry and \(\exp(0)=1\) give \(Z\ge1\) for a max-shifted nonempty row. This accounts for the denominator check in `softmax`. |
| `GPT.NN.aged_sum`, `GPT.NN.adam_expanded` | Expand the previous moment recurrence to the list of terms \((1-\beta)\beta^j g_j\), with age zero most recent. The corresponding second moment uses \(g_j^2\). |

## Worked instances and limits

* `GPT.NN.Worked.signs` constructs a sign-compatible value table.
  `GPT.NN.Worked.one_block` instantiates a two-channel, two-position
  graph with a shared trainable table and one head. The non-residual
  projections are zero in this instance.
* `GPT.NN.Worked.shared_table` evaluates \(w(w+p)\) at \((2,1)\).
  The value is 6 and the two derivatives are 5 and 2. A repeated
  lookup scatters twice to the same row.
* `GPT.NN.Worked.normalized` uses inputs \(\pm 9/2000\). The root is
  \(11/2000\) and the normalized pair is \(\pm9/11\). It also checks the
  GELU derivative \(1/2\) at zero.
* `GPT.NN.Worked.tied_scores` checks a two-value mixture yielding
  \((5,5)\), a nonzero derivative \(1/2\) at a score tie and cancellation
  of shift tangent 7. `GPT.NN.Worked.validation_pair` checks one bit per
  byte and perplexity two for two equally likely bytes. The positive
  symbol \(l\) stands for \(\log 2\) in the finite identity table.
* `GPT.NN.Worked.optimizer` checks both zero and \((3,4)\) gradients,
  yielding \((3/5,4/5)\) for the latter. For a separate first AdamW step
  at weight zero and gradient 1, the new weight is
  \(-100000/100000001\), with moments \(1/10\) and \(1/1000\).

The finite tables establish attainable algebraic premises only. They
do not model libm away from the listed points. A negative second moment,
an empty loss list, an out-of-range label, a missing parameter address
or a nonfinite score invalidates the corresponding interpretation.
Enforce those checks before using these results. Independent finite
differences in `checks.c` exercise the smooth objective on real reference
dimensions. Such checks are empirical and do not differentiate through
rounding or replace the identities above.

## Causal prefixes and cache updates

[NNPrefix](../formal/GPT/NNPrefix.lean) imports
[GPT.Rewrite](../formal/GPT/Rewrite.lean) and
[GPT.Session](../formal/GPT/Session.lean). It uses the actual first block,
remaining block list and logits of `GPT.Rewrite.model`. Use the first block
and three remaining blocks for the reference. The proofs apply to each
family, either route, fixed parameters, the same shape, primitive table
and rounding rule, and unchanged position indices. The scale of a tensor
head requires a positive axis length. Rows use the parameter axis and
`Signs` assumptions above.

`GPT.NN.Prefix.Through t x y` means equality of streams at every index
from zero through \(t\) inclusive. A cache entry consists of active
ordinary keys, all projected values, and for an expanded first head the
key factors after tanh together with their individual matrix images.
All are defined on the normalized inputs to their actual blocks.
The semantic cache uses entire nodes to prove equality including their
scalar values. The reference caches only the fields needed by its
chosen execution mode. Use the storage account for actual allocations.

| Results | Premises and use |
| --- | --- |
| `GPT.NN.Prefix.peak_on`, `GPT.NN.Prefix.aggregate_on` | Scores and values need only agree on the nonempty visible list. The on-list maximum and partition agree. Apply `GPT.NN.softmax_jet` and `GPT.NN.Node.extensional` to obtain equality of the complete `Node.aggregate`, even if the streams disagree on every later position. |
| `GPT.NN.Prefix.tensor_rows`, `GPT.NN.Prefix.heads_prefix` | The first head's tensor score takes its query from the current row and its key or transformed key from the earlier row. The causal mask restricts every pair of inputs to the shared prefix. The same argument applies to ordinary dot scores and projected values. |
| `GPT.NN.Prefix.first_prefix`, `GPT.NN.Prefix.block_prefix`, `GPT.NN.Prefix.stack_prefix` | Apply the head result, then the position-local output projection, residuals, normalization and either feed-forward map. Induct over the remaining `Graph.stack` blocks, collecting each block's K/V inputs before advancing. |
| `GPT.NN.Prefix.model_prefix` | Equal bytes through \(t\) give equal embeddings with the same positions. Compose the first and remaining block theorems with final normalization and the tied output table. Every logit and every active cache field through \(t\) agrees. |
| `GPT.NN.Prefix.fin_sum`, `GPT.NN.Prefix.key_image` | Relate finite list order to the tensor sum. By `GPT.Tensor.dense_cp`, expanding the transformed factors gives the full \(n^4\) coordinates of the dense matrix applied to the lifted key. This covers both forms of `transform` in [head.c](../reference/head.c). |
| `GPT.NN.Prefix.entry_eq`, `GPT.NN.Prefix.cache_routes` | `GPT.Rewrite.first_eq` gives equal inputs to each later block on the two routes. The complete semantic cache agrees position by position. |
| `GPT.NN.Prefix.byte_prefix`, `GPT.NN.Prefix.prompt_logits`, `GPT.NN.Prefix.cache_eq` | Restricting a real byte list to its first \(u+1\) entries leaves every valid earlier lookup intact. By `model_prefix`, logits at \(u\) equal the last logits of that prefix. Computing all contextual entries on the full prompt equals `GPT.Session.rows` with one last-row evaluation per prefix. |
| `GPT.NN.Prefix.cache_update` | Instantiate `GPT.Session.invalidate` with those concrete entries. Given the exact old cache and length at most capacity, appending one row below capacity or rebuilding from the shifted prompt at capacity equals full recomputation. The resulting length remains bounded. |

For [checks.c](../reference/checks.c) use the eight-position `prefix`
fixture and one-byte eviction. A shifted window resets the retained
bytes' position indices. Prefix equality gives no reuse guarantee for
that shift. Rebuild from position zero. A changed checkpoint also
requires fresh projections. The theorem assumes an exact semantic cache
at entry and does not justify reusing stale handles.
