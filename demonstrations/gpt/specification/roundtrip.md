# Combined Shakespeare round trip

[Run it](../README.md#run-the-shakespeare-round-trip) · [Graph](combined.md) · [Maths](mathematics.md) · [Verification](verification.md) · [Results](record.md#combined-shakespeare-round-trip)

## One learned model

Train the 499,520-coordinate [Combined graph](../formal/GPT/Combined.lean)
in a CPU process, export its weights, import them into Mesh and evaluate
the same conditional next-byte distributions. Then train the imported
model for eight updates, export back to the CPU format and repeat the
comparison in fresh processes. A separate CPU run performs the same
updates from the original CPU file. All comparisons are at matching
revisions. The change in the distribution after learning is itself
observable on a fixed input.

The representation is determined **before the first optimizer step**.
The conventional reader evaluates the expanded function of the learned
factors. Conversion needs no fitting, factor discovery or auxiliary
model. Independent training of [Standard GPT](practice.md) answers
a separate question about architecture choice.

### Restoring the original computation

The comparison point is the Combined practice reference at `d636a41`.
The superseded Shakespeare path diverged at initialization. Once the
trainer allocated independent attention and feed-forward weights, a
file converter could no longer recover the original parameter axis by
a change of layout. This reference replaces that path at its source.

| Obligation and Lean anchor | Original working code and corrected path | Consequence |
| --- | --- | --- |
| M02, M15. `initial`, `q_partition`, `slot_coverage`, `Cost.sizes` | Original `model.c` initializer, now [numeric.c](../reference/numeric.c). [train.c](../reference/roundtrip/train.c) initializes Combined at n=16, rank 2. [images.c](../reference/roundtrip/images.c) requires that exact layout. | Nine sets of four 16×16 factors occupy slots [490304,499520). The first up/down pair occupies [109440,111104). All moments use these coordinates. |
| M05. `scores_eq`, `dense_score`, `scheduled_row` | [ensemble.c](../reference/ensemble.c) uses the original `compact_row` and [tiles.c](../reference/tiles.c) causal operation. [expanded.c](../reference/roundtrip/expanded.c) evaluates every lifted coordinate independently. | Cache each transformed key as four length-16 vectors per head and token. Reuse across queries. No 65,536-wide lift in Mesh. |
| M06. `pair_eq`, `dense_map` | Original `project` and rectangular tiles implement the two rank-two maps. CPU builds each matrix coefficient from its two products before multiplying by the activation. | Two plan runs per row replace output-cell queries. Each map has 832 weights and two retained middles of 192 cells each. |
| M07–09. `gradient`, `trajectory`, [Retained](../formal/GPT/Retained.lean) | `pull_edge`, `backward_layer` and the original `ff_back` from feed.c, now in numeric.c. The explicit reader recomputes local dots and middles. Mesh reuses the four nominal dots for each edge and the retained map middles. | Differentiate a product by prefix and suffix, including at zero. Complete key cotangents before pulling them through the four matrices. Both routes optimize the same parameters. |
| M10–11. `cache_rows`, `append`, `trajectory` | `feedback`, `engine_bind` and [experiment.c](../reference/roundtrip/experiment.c). Reset the prefix at each prompt. Advance the revision at each update. Reimport changed coefficients before the next window. | One plan per encountered prefix length plus two projection plans per process. Eleven coefficient imports per bound revision. No cross-revision cache reuse. |
| M13, M16. [Refinement](../formal/GPT/Refinement.lean) `selected`, `signed_nearest` and [Numerics](../formal/GPT/Numerics.lean) `Replay.shared`, `zero_drift` | The Mesh reader uses the original [refine.c](../reference/refine.c) enclosures and exact fallback. Certify stores before use, including the one-key row. Compare the two traces after the jobs finish. | A common certified binary32 result is required. A refusal, different store or different decision fails the comparison. |

## Addresses and training

Use the [P0 byte file and digest](practice.md#p0-a-fixed-language-problem).
Use seed 17, the M02 initializer and all M09 AdamW constants. Keep
the four blocks, four heads per block, width 96, 24 value channels per
head, feed-forward width 384 and 256 byte IDs. Expanded heads per
block are 3, 2, 2 and 2. Q and K widths are 216, 176, 176 and 176.
All other heads use ordinary causal attention. Embedding and readout
share the same table. The first feed-forward pair has two Kronecker
terms per direction. The other three pairs are conventional.

| Phase | Fixed workload |
| --- | --- |
| Pretraining | Four passes over 3,913 consecutive windows of 256 targets. One AdamW update per window. Offsets 0 through 1,001,472 in increments of 256. Restart positions in each window and cursor at each pass. Carry moments and step. No shuffling, dropout or early stopping. |
| Model choice | The terminal 15,652nd update, after 4,006,912 targets. Save the restart record every 128 steps and at each epoch boundary. The terminal record includes both moments and the data identity. |
| Full validation | At initialization and after each pass, start at 1,003,854 and average 435 complete windows of 256 next-byte losses. Require improvement from initialization. Leave the last 179 possible targets unused. |
| Generation | Start each sequence from its prompt and seed 17. Use `First Citizen:`, `ROMEO:` and `KING RICHARD III:` with greedy and temperature 0.8, top 8. Emit 160 bytes each. Retain the final sample without computing a further distribution. |
| Paired validation | First four 256-target validation windows at each revision. Compare every logit and probability, the target losses and four means. |
| Adaptation | Use the 2,049 bytes beginning at 1,001,728. Its first byte is the last pretraining target. The 2,048 new targets precede validation, leaving 77 training bytes unused. Both readers start at step and cursor zero with fresh zero moments, as only weights were exchanged. Compare eight successive mean-gradient, clipped AdamW updates. |
| Offline smoke test | Sample 48 bytes after `ROMEO:`, use one eight-target update on `First Cit`, then sample again. Keep smoke-test outputs separate from the full model. |

The [batched trainer](../reference/roundtrip/decoder.c) uses the same
factors, causal mask and smooth pullback convention as the scalar
engine. It forms full 256-square arrays for batched dot products, masks
future positions before mixing and retains the per-axis dots and map
middles. LP64 CBLAS may use its own reduction order and FMA. Its score
and structured projection stores round nominal host calculations to
binary32. This is a conventional checkpoint producer. Only the
subsequent two-reader comparison requires identical scalar traces and
certified stores. A [separate parity check](../tests/combined_train.c)
bounds differences from the original token-wise schedule at four and
256 targets for both the seed and trained model. It tests every active
coordinate on those steps. It does not certify all 15,652 BLAS updates.

### Numerical profile

Use round-to-nearest-even, binary32 weights and shared stores, binary64
host arithmetic, no fast math, disabled C contraction and the same
libm for both consumers. The ordinary reader materializes the lifted
query, streams every lifted key coordinate through 16 accumulation
lanes and divides by 256. It first tries a binary64 enclosure with
separate transform and lifted-dot error bounds. For an ambiguous cell
it recomputes the four sums of 256 triples in wider arithmetic and then
uses exact dyadic arithmetic if necessary. Each conventional map output
uses wider coefficient expansion and can fall back to an exact sum.
[Independent rational tests](../tests/combined_expanded.py) cover score
and projection cases including rounding seams. The Mesh side follows
the [original tile and refinement protocol](refinement.md).

The original single-double attention softmax refused the window at
offset 355,584 after 1,389 completed updates. A shifted exponential
rounded to zero. The [extended probability representation](../reference/roundtrip/mass.c)
keeps M10's positivity requirement for this run. Training restarted from
seed 17 with this same host primitive in the trainer and both readers.
The original practice profile retains its strict range refusal.

For each visible attention entry with shifted score below −700,
halve the shifted argument until its magnitude is at most 350.
Evaluate a positive exponential, then square once per halving,
renormalizing a binary64 mantissa and a separate signed exponent at
each step. Refuse a nonfinite shift or a shift below −2²⁹. Normalize
both ordinary and scaled entries by the same partition computed from
the high terms. The excluded contribution to that partition is at
most 255 exp(−700) with a unit term present. The high array has a zero
placeholder for each scaled entry. Its positive component is kept in
the corresponding tail list. Consume these components in the value
mixture, cotangent mean, value gradient and score gradient. A final
weighted contribution can round to zero. No score is clipped or
removed from the visible prefix. The readout and top-k checks are
unchanged.

Lean establishes equality of the mathematical graph and its pullbacks
under the [stated hypotheses](combined.md#machine-checked-correspondence).
The finite replay argument uses common deterministic host steps and
matching certified stores. The C loop bounds, enclosures, BLAS rounding,
scaled exponential implementation, system libraries and measurements
are engineering obligations. The proofs do not verify compiled code
or provide an accuracy bound for the extended exponential schedule.

## Files and acceptance

Each image has a SHA-256 digest over its preceding bytes. Scalar fields
are little endian. The same 499,520 binary32 words appear in order
without conversion loss. `GPTCMB01` fixes the layout by its tag.
`MGPTIN02` adds four 32-bit fields for family 3, count 499520,
empty prompt and stream 17. It must match [snapshots.c](../reference/snapshots.c)
byte for byte. The original `MGPTTR02` training state also stores the
optimizer, address and data digest. The pretraining restart is kept
separate from the two inference views.

| Path relative to datasets/ | Meaning | Bytes |
| --- | --- | ---: |
| `shakespeare.cpu` | Conventional model before conversion | 1,998,120 |
| `shakespeare.mesh` | Combined inference image before further learning | 1,998,136 |
| `roundtrip/trained.state` | Final training state | 9,990,528 |
| `roundtrip/after.mesh` | Mesh image after update eight | 1,998,136 |
| `roundtrip/restored.cpu` | Conventional export, identical to the independently updated control | 1,998,120 |

[Replay](../tests/combined_replay.py) runs each consumer separately.
It compares the raw finite observations in order, checks their expected
length and records SHA-256 after byte comparison. Temporary traces contain
all nine score tapes, 480 map outputs per row, embeddings, every residual
boundary, final norm, logits, next-byte probabilities, losses, all 16
attention distributions including scaled components, generated bytes
and stream states. Adaptation adds mean loss, raw gradient, norm, weights,
both moments, step and cursor at each update. Require nonzero gradients
and changed coefficients in each of 36 attention and eight map matrices.
Compare the pre-sampling logits and probabilities after `ROMEO:` at
the two revisions to verify that learning changed the predictions.
Exports must survive both conversion directions and fresh readout.
Only the paired outputs, summaries and trace digests persist.

## Recount and measurement boundary

Write n for processed rows and E for the sum of their visible prefix
lengths. [Combined.Cost.products](../formal/GPT/Combined.lean) gives
30,720n + 612E changed forward products and 92,160n + 1,908E for
forward plus reverse. Its original streamed oracle uses three products
per lifted coordinate. This CPU reader factors each lift into two
256-element pair tables and their 65,536 products. Use the **lower**
cost of this implementation in the comparison.

| Schedule | Nominal changed products |
| --- | --- |
| Explicit forward, W = 65,536 and J = 2 × 256 + W | 9 × ((1,024 + J)n + (1,024 + J + W)E) + 221,184n |
| Explicit pullback added on update windows | 9 × (2,048n + 208E) + 53,760n |
| All five recordings | n = 6,152 and E = 703,624, including 2,048 update rows and 263,168 update edges |
| Explicit, original three-product lift | 1,679,485,599,744 |
| Explicit, implemented pair tables | 845,470,408,704 |
| Mesh, using stored dots and map middles | 1,086,502,176 |
| Shared projections and mixing, both routes | 5,416,957,248 |

These are source-level mathematical products. The counts exclude scalar
scales, sums, nonlinearities, interval corners, checks, refinement,
optimizer, transfers, diagnostics and compiler effects. The square-grid
trainer uses a different schedule. At 256 targets it has 154,533,888
common forward and 46,501,248 changed forward products. With two
common pullbacks and 98,304,000 changed reverse products this gives
608,406,912 per training window, before those same exclusions.
No expanded training matrix is allocated.

For each of nine attention operators compare 16⁸ logical coefficients
with 4 × 16² learned factor entries. At the same four bytes per slot
this corresponds to 144 GiB versus 36 KiB across the nine. Both files
carry the short parameterization. The physical 11 imported weight tiles
use 261,120 payload bytes for 10,880 nominal values plus interval endpoints.
Each inference process reads a weight vector without optimizer arrays.
The reference keeps the observation and reverse tapes even in inference.
Charge the original [simultaneously live arrays](combined.md), the
engine, dynamic tail capacity, caller, context, objects and stack.
The CPU reader uses one 524,800-byte prepared query plus streamed key
blocks. The Mesh path also retains the dot tape. Its peak RSS can be
larger even when its nominal work is lower.

Report each process's CPU seconds, elapsed time and Linux peak RSS.
Totals sum the five reader jobs and take the largest individual peak.
They include loading, verification and trace writes. Conversion and
external byte comparison are separate. The printed Mesh accounting
is context-local. The original S17/S15 counters track different
operators. Use `calls`, the three store rows and the retained-intermediate
counts for this project-local public extension. One extra, numerically
unused contraction must trip the [negative check](../tests/combined_repeat.c).
