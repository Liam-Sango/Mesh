# Training, reload and generation over a checkpoint's lifetime

[Mathematics](mathematics.md) · [Operations](operations.md) · [Protocol](practice.md) · [Proof index](proofs.md)

How many next-byte targets did the model actually use? Can a caller resume
the same optimizer and random stream, or discard the optimizer and still get
the same continuation? These are statements about the entire history of
one checkpoint. Comparisons with a separately trained Standard model answer
a different question.

M17–M22 extend M01–M10. The main witnesses are
[E11](evidence/practice.txt) on a two-part Shakespeare extract and
[E12](evidence/shakespeare.txt) at the start of the full split. The
8,192-update counts below are derived. The finite witnesses exercise
the transitions and do not establish a full training run or its performance.

## M17 · Ordered updates and epoch boundaries

Let $N$ be the number of training bytes in a fixed raw byte sequence
$X$ with $N<|X|$. Use $X[0:N]$ for learning and $X[N:|X|]$ for
validation. A validation offset is relative to the latter span. Bytes
are unsigned and indices start at zero. The input identity includes
the ordered contents and split. Neither interpreter shuffles or inserts
a delimiter. Write $l$ for predictions per window, $B$ for windows per
update, $s=Bl$ for targets per update and $K=\lfloor(N-1)/s\rfloor$.
Require $1\le l\le256$, $1\le B\le64$ and $s<N$. At an update with
cursor $c$, check $c<N$ and $B\le\lfloor(N-1-c)/l\rfloor$ before
forming a possibly unsafe address. For $b=0,\dots,B-1$, window $b$
starts at $c+bl$ and consumes $l+1$ consecutive bytes. Position $t$
predicts byte $c+bl+t+1$ from inputs through $c+bl+t$.

With $j$ committed updates the epoch and cursor must be

$$
e=\lfloor j/K\rfloor,\qquad c=(j\bmod K)s.
$$

Initialize all three counters to zero. After a commit advance $j$ once.
If $c+2s<N$, advance $c$ by $s$. Otherwise advance $e$ once and set
$c=0$ immediately. The ordered target indices of one pass are exactly
$1,\dots,Ks$. Only $(N-1)\bmod s$ end targets are dropped. No partial
update or label crossing is allowed. For $N=35,B=l=4$ there are two
updates per pass. The cursors after four commits are 16, 0, 16, 0 and
the epoch numbers are 0, 1, 1, 2. E11 uses training bytes 0–34 here
and validates from absolute byte 1,068, hence held-out offset 1,033.
For its context test the split itself is 1,068.

All windows in one transaction use the original weights. For token loss
$L_{bt}$ in nats, form $J=\sum_{bt}L_{bt}/s$ and add the reverse
contributions with seed $1/s$ per token. The C forward reports the mean
of equal-length window means. Its reverse takes the reciprocal of the
full token count once. The exact mean agrees with the flattened mean.
Floating order is a separate contract. No clipping or optimizer step
occurs between windows.

## M18 · State and reads

Use the same model, graph addresses, arithmetic operations, store rule,
corpus, initialization seed, batch geometry and freeze flag throughout
a history. Model identifiers fix $n=16$ and the structured pair in
Combined has $R=2$. The complete trainable state consists of $P$ learned
coordinates, two $P$-entry moment arrays, $j,e,c$, a 32-bit sample
stream and up to 256 retained bytes. All second moments are nonnegative.
Start with zero moments and a separate stream initialized to the seed.
Use global norm clipping at one and the M09 AdamW rule with count $j+1$.
Invalidate the old prompt on a training commit. Failed preflight preserves
every committed field.

Validation reads a complete batch at the requested held-out offset. Return
$J,J/\log 2,\exp J$ without advancing training or generation. Prefill
accepts 1–256 bytes. Sampling uses all 256 ordered logits and probabilities,
$1\le k\le256$ and nonnegative temperature. Zero temperature takes the
first ranked byte and consumes no draw. Positive temperature consumes
one M10 draw. The new byte becomes input, with eviction as in M19. The
trace includes the logit row used to choose each byte. C also compares
the row computed after feeding that byte back.

Both lanes perform the same $O(P)$ gradient and optimizer scans and
keep one gradient buffer across the $B$ windows. Pushing one more
byte adds one row below capacity and 256 rebuilt rows at eviction.
Ranking by insertion takes at most $256\cdot255/2$ comparisons.
A positive-temperature draw adds $k$ weights and at most $k$ cumulative
comparisons. These host costs are shared. The changed contractions
within a row have different costs on the two paths.

The formal command `train certified` takes the shared preflight and
numerical decision as an input. False models a refusal. This allows
arbitrary finite mixes of commits, checks, reloads, feedback and refusals.
Machine range checks include the C cap of 1,000,000 updates, the current
binding and available storage. A cap failure is a refused request. The
induction assumes a valid starting header and state. It does not turn
unresolved arithmetic or different admission outcomes into agreement.
Compare those separately and report a failed or inconclusive run. The
bounded C witness uses hard checks on unexpected failures.

## M19 · Prepared weights and causal rows

The relation requires identical complete logical state, any usable
prepared block to equal the ordered packing of the current weights, and
the retained rows to equal full-prefix replay. The owner identifies the
session and layout. A saved binding is usable only at the same owner and
revision. Use a fresh owner or a nonrepeating revision on every parameter
replacement, including a reload at the same update number or an
intervention. Never wrap a live revision. Discard the old binding and
rows, then prepare the new weights and reconstruct any retained prefix.
The proof permits preparation at first use. C prepares eagerly at bind.

Expanded prepares the last 1,024 weights. Combined prepares the last
9,216 and the 1,664 coordinates at offsets 109,440–111,103 for the two
structured maps. All other reads remain at their original addresses.
There are 1 and 11 prepared imports per complete bind, respectively.
An unchanged checkpoint can reuse each packed block across windows.
Shape plans are independent of learned values. A causal plan is keyed
by visible length 1–256 and the map plans by direction at fixed $R=2$.
Full context needs 256 or 258 plans per compact engine. Do not reuse a
result row merely because its plan is valid.

For a retained byte span $p$, row $i$ depends on the prefix through
$i$. Below capacity append just one row, computed on the prefix including
the new byte. At capacity discard the first byte and recompute **all** retained
rows from position zero. The proof represents a row by its mathematical
contents, including the block intermediates needed to identify the KV
projections. It need not store the whole proof object in C. The transition
compares the incremental row list to replay. Logical logit reads use the
replay interpretation. The physical C indexing and use of retained rows
are checked separately against fresh computation.

## M20 · Two persistence contracts

The training image stores model identity, ordered weights and moments,
initial seed, stream, prompt, corpus identity, split, geometry, freeze
flag and the three counters. On load check the family, shape, image kind,
integrity, byte bounds, finite values, nonnegative second moments and
the M17 counter equations. Restore into fresh state before replacing
the destination. A changed input or malformed image must fail without
publishing a partial replacement.

An inference image contains the family, weights, prompt and current
stream. The read interpreter has no access to gradients, moments, cursor
or step count. It can validate supplied held-out bytes, prefill and
sample. A read history on this projection agrees with the corresponding
read history on a training state, including future stream and prompt.
No inverse from the inference image to a training state is specified.

With $r$ retained bytes the training and inference image lengths are
$128+r+20P$ and $56+r+4P$ bytes. Their difference is $72+16P$ bytes.
Weights occupy four bytes each on disk and each moment eight. Headers
and the 32-byte integrity field are included. In addition to scanning the image, the training codec hashes the whole
corpus once per save or load. Charge that input work and the digest
scratch space on both routes. The Lean images model
typed content after parsing. Byte order, digest checks, binary packing
and C allocation behavior are separate [format checks](architecture.md).
The logical data identity is the byte sequence itself. Using a digest
as a practical identity requires the input integrity assumption.


## M21 · Count work and live storage separately

Let $a$ be the number of successful updates in the chosen history and
$H_e$ the expanded-head count. For each forward without replay,
$E(l)=l(l+1)/2$. Count $aB$ training windows, $aBl$ target bytes,
$aBH_e E(l)$ changed scores and, only in Combined, $480aBl$ stored
map outputs. These are logical training counts. The meter adds every
physical replay, validation, prefix rebuild, held-out or control pass
in its measured phase. Record failures separately. A refused attempt
contributes no training targets. Count each compact head row and each
structured map as a public call. Ordinary layers remain host work on
both paths. Use [the contraction account](combined.md) and
[the schedule account](schedules.md) for operation counts within a row.

At $|X|=1,115,394$, $N=1,003,854$, $l=256$, $B=4$, there are 980
updates per epoch and 333 unused targets per epoch. After 8,192
updates $e=8$ and $c=360,448$. At full length $E=32,896$.

| Derived training quantity, without replay | Expanded | Combined |
| --- | ---: | ---: |
| Windows | 32,768 | 32,768 |
| Targets | 8,388,608 | 8,388,608 |
| Changed scores | 1,077,936,128 | 9,701,425,152 |
| Changed map outputs | 0 | 4,026,531,840 |
| Public row and map calls | 8,388,608 | 92,274,688 |

Use at least 64-bit counters here. In the small two-pass E11 exercise
the four batches have 160 causal scores per expanded head. A forward
replay doubles that to 320 and four validation windows add 40. The
full-window single update has 131,584 per expanded head before any
other work. Each operator always occupies $4\cdot16^2=1,024$ learned
coefficients, versus $65,536^2=4,294,967,296$ entries of the exact
expanded matrix. The 4,194,304× factor counts coefficients
per operator. Reuse, training time, checkpoints and application memory
have different denominators. No count assumes the explicit matrix was
allocated.

For additive work sum the ordered contributions at the selected boundary.
For peak live bytes take $\max_t\sum_{x\in A(t)} b_x$, with each
simultaneously live allocation in $A(t)$ counted once, including overlaps
during replacement. Consecutive phases combine by maximum. Engines alive
together must enter the same sample. For the in-memory C trainer add
$8(3P+P)$ bytes of active weight, moment and scratch gradient payload.
A fixed-capacity C model can allocate beyond this payload. Charge
padding, excess capacity, caller, input, output, checkpoint and runtime
storage separately. An imported inference view needs $8P$ active weight
bytes and no moment arrays. A compact engine's extra factor imports
carry 24-byte cells for 1,024 or 10,880 slots. The oracle
streams full lifted vectors and direct map entries. Add the engines,
row buffers, counters, retained products, refinements and native Mesh
allocations at their actual lifetimes. A work counter or a sampled
subtotal alone cannot establish an application peak.

## M22 · Aligned controls and diagnostics

Copy common initialization by logical address before fitting. In block
$b$ let $m_b$ count special heads. The Standard, Expanded and Combined
vectors of counts are $(0,0,0,0)$, $(1,0,0,0)$ and $(3,2,2,2)$.
Each mixed Q or K has $96+40m_b$ rows, each of width 96. Its first
$64m_b$ rows retain their draws. Copy the remaining $24(4-m_b)$ rows
from Standard starting at row $24m_b$. Copy both tables, all norms,
V and O, and every ordinary up and down map at the corresponding
block. Keep the structured pair and the operator suffix unchanged.
The alignment scan is linear in the copied slots and needs the input
checkpoints concurrently. There is no requirement that two different
architectures agree after training.

Within each paired comparison fix every held-out token, reset positions,
keep the stream fixed and evaluate separate copies. Use the following
controls on that same family.

* **Freeze.** In training mask all $1,024H_e$ factor gradients to zero
  **before** the global norm. On these indices leave weights and both
  moments untouched and skip weight decay. The equivalent active-prefix
  implementation clips and updates only $P-1,024H_e$ entries. Backward
  propagation through the fixed matrices into Q and K remains active.
  The E11 comparator can restore weights after a masked full update
  because its frozen moments start at zero and remain zero.
* **Reset.** On a trained copy replace the selected matrices with
  their initial values, leaving the other learned coordinates intact.
  E11 resets the whole suffix. This intervention does not replay
  training. Rebind before reading.
* **Zero.** On a separate copy set all 256 entries of one selected
  axis to zero. This zeros every expanded matrix entry and all scores
  for that head before the common store. With a zero-preserving store
  the visible logits of that head are equal. Restore before the next
  axis experiment.
* **Mute.** Compute the head probabilities normally. Set its 24
  attended channels to zero before the output projection, leaving
  the residual untouched. The immediate change, original minus muted,
  equals the contribution of exactly those 24 columns of O. Recompute
  later layers to obtain the final effect. Muting a last-layer head
  can leave every recorded attention probability unchanged.

Each full held-out scan charges its own forwards, including the oracle
pass. Copy/reset work scales with the selected coordinates. For $n$
held-out rows, report the sum of absolute changes over all $256n$
ordered logits and separately over the $H_e E(n)$ visible expanded
attention probabilities for one window. In E11 the inactive entries
of a fixed nine-head capture are zero on both sides. Accumulate scans
over separate windows with their respective lengths. Report each
intervention's mean loss minus the learned mean, in nats per target.
For a paired comparison against Standard report learned minus Standard
and test mean excess $\le 1/50$. The tiny control is a screen only.
A positive absolute change demonstrates dependence in that case and
alone says nothing about loss improvement.

For each axis report the sum of squares of its 256 pre-clipping
batch gradient entries. In exact arithmetic this is positive precisely
when at least one entry is nonzero. Count equal adjacent pairs in the
generated bytes alone, including overlapping matches. For $n\ge2$
report the count over $n-1$ comparisons. Below two bytes report no
fraction. The scan uses one previous byte and a counter.


## Proof and executable map

Prefix every theorem in the middle column by `GPT.Lifetime.`.
The source groups are [L](../formal/GPT/Lifetime.lean),
[K](../formal/GPT/LifetimeCache.lean) and
[A](../formal/GPT/LifetimeAudit.lean). The final column identifies
dependencies and the corresponding C operation. The
[audit](../formal/Audit.lean) checks the exact theorem names.
The operation index records the test decisions.

| Obligation and source | Lean declarations | Dependencies and substitution |
| --- | --- | --- |
| F31 · O23 · M17 · C10 · L · T28 | `partition`, `Window.labels`, `Window.ordered`, `Window.cardinal`, `Window.pass_order` | `GPT.Session.split`, `GPT.Session.next_byte`, range concatenation. The [input reader](../reference/snapshots.c) and [training loop](../reference/trajectory.c) use unsigned byte spans, split and offsets. The [address exercise](../reference/practice.c) walks the complete target schedule without evaluating the model. |
| O23 · L · T29 | `Window.capacity`, `Window.offset`, `Window.next`, `Window.small_pass` | Euclidean division, positive stride and a complete batch. `advance_checked` and `position` compare cursor and epoch to quotient and remainder. |
| F32 · O24 · M18 · C11 · L · T30 | `multiwindow`, `entry`, `nonnegative`, `commit` | `GPT.NN.accumulate`, `GPT.NN.gradient_components`, `GPT.NN.second_domain`, M09, M17. Compare [window and reverse](../reference/ensemble.c) and [step_prefix](../reference/numeric.c). |
| O24 · L · T29, T33 | `validation`, `stream`, `read_law`, `law`, `trained`, `history` | `GPT.Decoding.top_k`, `GPT.Decoding.select`, `GPT.Session.invalidate`, `commit`, `roundtrip`. Induct over accepted and refused requests, comparing each prefix. `exercise`, `generate`, [choose](../reference/sampling.c). |
| F33 · O25 · M19 · C12 · K · T32 | `ownership`, `initial`, `invalidation`, `recover`, `retained` | `Packing.exactRead` proved at construction for suffix and first-layer map slots. `current`, `retire`, `engine_bind` and [tile imports](../reference/tiles.c). |
| O25 · K · T32, T33 | `preserves`, `action`, `trajectory` | M18 `law` plus `GPT.Session.invalidate`. Starting from `Related`, the entire ordered reply list agrees and the final relation holds for every finite list. `append_byte`, `feedback`, `context_case`, `restart_case`. |
| O24–25 · K · T30, T33 | `wide_eq`, `expanded`, `wide_cache`, `combined` | `GPT.Rewrite.logits`, `GPT.NN.Prefix.cache_eq`, `GPT.NN.Prefix.cache_routes`, `GPT.Combined.logits_eq`, `GPT.Combined.forward_eq`, `GPT.Combined.cache_rows`. Supply the M05 address map for Expanded. Combined uses the [M15 graph](combined.md). Compare `same_state`, `same_output` and `same_stores`. |
| F34 · O26 · M20 · C13 · L · T29, T33 | `checked`, `roundtrip`, `compose`, `resume` | `GPT.Session.restore`, full parameter axis, `history`. `save_training` and `load_training` at both an interior cursor and an epoch seam. The continuation can switch interpreters. |
| O26 · L · T33 | `inference`, `readback`, `inference_trace` | `GPT.Session.byte_roundtrip`, induction over read requests. `export_model`, `load_model` and continuations on a weights-only view in `generate` and the separate `restart_case` process. |
| F35 · O27 · M21 · C14 · A · T34 | `Cost.horizon`, `Cost.shakespeare`, `Cost.witness`, `Cost.files`, `Cost.boundary` | `history`, `GPT.Tensor.repeated`, `GPT.Accounting.triangle`, `GPT.Tensor.flagship`, `GPT.ScheduleCost.limits`. [Work counters](../reference/practice.c), image lengths and per-phase samples. A peak statement requires complete and nonduplicated samples. |
| F36 · O28 · M22 · C15 · A · T35 | `Alignment.bounds`, `Alignment.region`, `Alignment.dispatch`, `Alignment.ends`, `Alignment.safe` | Case analysis over the four physical block starts and mixed projection intervals. `layout_for` and [align](../reference/interventions.c) copy only matching addresses. |
| O28 · L, K, A · T30, T35 | `shape`, `active_norm`, `active`, `frozen`, `Control.masked_moments`, `Control.restore_only`, `Control.mixed_slots`, `Control.expanded_slots` | `GPT.NN.clip`, `GPT.NN.trainStep`, `GPT.Combined.slot`, `wideSlot`. Apply `history` with `mixedLock` or `wideLock`. `fit` compares active-prefix AdamW against the masked full update. |
| O28 · A · T35 | `Control.zero_product`, `Control.zero_axis`, `Control.mute_delta` | `GPT.Tensor.kron_prod`, `GPT.Tensor.exact_target`, `GPT.NN.total_sub`. `controls` and `layer` select one axis or one head before the output projection. |
| O28 · A · T33–35 | `activity`, `Control.compare`, `Control.paired`, `Control.repeats` | `GPT.NN.total_ge`, `GPT.NN.square_nonneg`, finite sums and adjacent byte pairs. Apply the generic list theorems to the exact indices above. `context_case`, `contrast`, `measure`, `generate`. |

The Lean model uses finite rational values, a shared store and primitive
operations satisfying the [network assumptions](nn-proofs.md). Graph
equality includes the reverse maps, including tied addresses. For
Expanded the nonfactor layout is supplied identically on both routes.
The instantiations require that the caller select the declared family,
its real layout and the corresponding graph. This is an input
correspondence check. The proofs do not verify C machine arithmetic,
allocator accounting, file parsing, cache pointers, hash equality or
the long-run success of numerical certification. See
[the store rules](refinement.md) for T31 and the explicit numerical
boundary. The two routes compare the same model. The Standard quality
control and the interventions deliberately change that model.
