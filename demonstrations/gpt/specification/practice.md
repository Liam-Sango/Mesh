# Practical language modelling with compact operators

[Product](product.md) · [Combined](combined.md) · [Refinement](refinement.md) · [Lifetime](lifetime.md) · [Costs](operations.md) · [Reproduction](../README.md) · [Decision](record.md)

**G5-P0–P10 demonstrated compact training and inference end to end.**
Expanded and Combined learned in factor coordinates, resumed training
and generated from saved weights. The [reference results](record.md#same-model-preservation)
show which observations were paired with explicit evaluation and which
were checked by fresh compact recomputation. GPT-A08–12 extend this
work to a longer application campaign.

## P0. A fixed language problem

Use the original byte file from
[char-rnn, Tiny Shakespeare](https://github.com/karpathy/char-rnn/tree/master/data/tinyshakespeare).
The [nanoGPT data recipe](https://github.com/karpathy/nanoGPT/blob/master/data/shakespeare_char/prepare.py)
also identifies this input. Use the raw input, before converting characters
to vocabulary IDs. The included excerpts contain dialogue by William
Shakespeare. Credit the transcription source above when copying them.
The full compilation is acquired separately. No third-party code or
full dataset is bundled. The project MIT notice covers the project code
and original documentation. It does not grant rights to third-party
materials. Keep any additional corpus's provenance and redistribution
terms with that run. Never include a user's text in shared reports by default.

| Fixture | SHA-256 over unmodified octets | Boundaries |
| --- | --- | --- |
| Full | `86c4e6aa9db7c042ec79f339dcb96d42b0075e16b8fc2e86bf0ca57e2dc565ed` | 1,115,394 bytes. Train [0,1003854), hold out [1003854,1115394) |
| [Scene](../datasets/scene.txt) | `3b677230d8c52bfd8928fb4a52eaa76e44a6a07c0d08fb447f45bb7206c70fab` | Concatenate full [0,1068) and [1003854,1004918) without a separator. Split at 1068 |

Keep line endings, punctuation, case and all original bytes. A target and
its input must be in the same split. The short epoch fixture takes its first
35 bytes for training and uses validation offset 1033 relative to that
boundary. No omitted bytes are scored in the short fixture. The full-width
scene test uses all 1,068 training bytes as the split. The external test
uses the same actual first batch and prompt at the full split. The two
resulting inference images must be byte-identical. Their training cursors
must differ. A changed file fails the pinned experiment before initialization.
An alternate, identified user corpus is a separate study.

## P1–P8. Required computations

The [operation index](operations.md) connects these requirements to
M15–22, O21–28 and C08–15. The original O01–20 remain applicable when
their model and input preconditions hold. Reproduce a stored trajectory
using the same elementary functions, precision and iteration order.
Require cryptographic digests only for corpus and file identity. Compare
all live observations directly when two reference lanes run together.

| Stage | Required implementation decision | Reference |
| --- | --- | --- |
| P1 | Apply [M17](lifetime.md) to a complete batch, accumulate its global mean gradient in order, clip once, advance AdamW and epoch atomically. | T29 |
| P2 | Use [M16](refinement.md) at every specialised store on training, replay and decoding. Keep the incurred cost and origin of each certificate. | T31 |
| P3 | Use the [M18 history invariant](lifetime.md) through success, refusal, validation and restore. Explicit expansion stays in separate comparisons. | T29–30, T33 |
| P4 | Use [prepared public plans](specialists.md), persistent weight handles, a reusable layer pool, retained products, and incremental causal state with position-aware eviction. | T30, T32–33 |
| P5 | Save a [training image or inference image](architecture.md). Load the latter with no optimizer or training data. | T29, T33 |
| P6 | Record work and high-water memory [with all scopes](operations.md), including refusals and output. Never hide a full operator, feature lift or refinement in the compact totals. | T28, T34 |
| P7 | Compare held-out loss with Standard. Separately perturb one learned component and train a control with its attention factors frozen. Retain the sign of every effect. | T35 |
| P8 | Execute [Combined](combined.md) with all nine score operators, ordinary heads and the structured up/down maps in one graph. | T29–35 |

## P9. Bounded correspondence checks

From a clean project follow the [README](../README.md). E11 is the
offline `practice` capture. E12 is the `shakespeare` capture with the
external data. Record the external condition separately if input is missing.
Each target runs fixed jobs, no user-defined training. All addresses below
are zero based.

| Test | Witness and required result |
| --- | --- |
| T28 | `read_input` verifies size and digest. `addresses` independently checks the incremental and division-based window addresses for all 8,192 updates, without doing those updates. Check 980 batches per pass, 333 unused tail targets, final epoch 8, cursor 360448. The external job also checks both byte slices. |
| T29 | `exercise` uses Expanded and Combined, seed 17, raw M02/M15 initialization, four updates of four windows of four targets each. Reject a missing held-out split and a short start at 19 without any forward work. Save and reload after steps 1 and 2 with prefix 00 ff 20. Refuse truncation, wrong data, changed payload and stale bindings. Check against uninterrupted updates through epoch 2. |
| T30 | `advance_checked` compares every ordered rewritten store, boundary, probability row, window loss and accumulated gradient at each four-token window. Compare each window’s final-row logits and specialised attention probabilities, norm, parameters, moments, counters and stream. Full explicit features use a streamed wider key per edge. Compact reverse replays blocks in descending order. Match four frozen validation reads and greedy and sampled decisions. |
| T31 | `refine_checks` and `check_refinement` test direct, wider and exact paths, positive and negative midpoints, sticky bits, zero, subnormal and range cases. Three public tile results must straddle and resolve to even. All nonfinite or incompatible requests in the negative tests must be refused. |
| T32 | `planned` verifies the compiled implementation ID. Reuse four row plans, plus two for Combined maps, after updating and rebinding coefficients. At full length require 256 or 258 distinct plans. Validate the revision before consuming a prefix. An equal-step restore must invalidate the prior binding. |
| T33 | `generate` resumes after one generated byte and checks four more under each policy against the explicit lane. `context_case` exports weights with a 256-byte held-out prefix after one real full batch. A fresh `restore` process receives only the two images. Feed back one top-eight draw, evict, compare all 256 rebuilt rows against a fresh layer-order evaluation of the shifted bytes and compare the next distribution. |
| T34 | `context_case` uses seed 17, one four-window batch of 256 targets per window. Check nonzero squared gradient in all four or 36 attention factors. Require 131,584 or 1,184,256 specialised scores and 0 or 491,520 structured outputs respectively, zero explicit lifts on this path and a complete count of certified stores. Clear each Mesh context down to its registration baseline. |
| T35 | `controls` runs two length-four updates, batch one, from aligned seed 17. Compare the raw gradient, masked step and frozen suffix to the separate explicit calculation. Score four held-out targets after each intervention described below. Compare every row’s logits, distributions and changed stores against the corresponding explicit model. Report excess loss, changes, gradient activity and adjacent repeats. A four-target screen is diagnostic only. |

### How to read the completed tests

The model dimensions stay fixed as the window length changes.

* **T29–30 and T33.** Each model completed four optimizer updates on
  short windows. The explicit calculation continued uninterrupted
  while the compact route saved and restored training state. The two
  routes matched through the updates and validation. After an inference
  checkpoint, the explicit route reproduced the compact continuation
  under both decoding policies.
* **T32–34.** At context 256 each model completed a full batch and
  exported compact weights. A fresh process loaded only the inference
  images and reproduced the shifted-prefix result by recomputation.
  This tests actual full-context execution. T25 retains the separate
  full-context explicit comparisons on the guide.
* **T35.** For each checkpoint, compare the two evaluations of every
  held-out row first. Then compare the trained architecture with
  Standard, and separately measure each intervention. The [record](record.md#standard-gpt-comparison)
  gives the three outcomes. The 0.02 margin has no role in the
  equality check.

## Application campaign after owner approval

### GPT-A08. Sustained training

Use byte vocabulary 256, four layers, four heads per layer, 96 channels,
hidden width 384, fixed absolute positions 0–255. Use Expanded at n=16
as the primary case and Combined as a separately reported case. Train
Standard alongside each using shared-coordinate initialization from M22.
Keep the original guide panel and the standalone Structured case in A04.
No architecture or seed can substitute for a failed one.

Use the full P0 split. Take four consecutive 256-target windows per
update, the M09 global norm and fixed AdamW parameters, no dropout,
reshuffling, fitting or early stopping. Repeat for exactly 8,192 updates.
Use seeds 17, 29 and 43 on each architecture. Seed 17 is the published
example regardless of outcome. The three seeds describe this panel only.
Never carry an attention cache between training windows. Serialize the
next state every 512 updates. Keep the best measured checkpoint only
as an additional result. Use step 8192 for all final decisions.

| Derived training count | Expanded | Combined |
| --- | ---: | ---: |
| Input windows | 32,768 | 32,768 |
| Targets | 8,388,608 | 8,388,608 |
| Specialised scores before replay | 1,077,936,128 | 9,701,425,152 |
| Structured FFN outputs before replay | 0 | 4,026,531,840 |
| Attention coefficient slots at every step | 1,024 | 9,216 |
| Logical attention entries | 4,294,967,296 | 38,654,705,664 |
| Coefficient ratio | 4,194,304× | 4,194,304× |

The table counts the specialised part only. Count replay, validation
and sampling separately. An incomplete run reports its actual committed
updates. Never multiply the table by a pilot timing to claim measured
application throughput.

### GPT-A09. Preservation and restart

Certify every specialised store, including each recomputation, before
use. Reject any unavailable certificate without advancing the state.
Give each operator, gradient and moment its own fixed slot count at
initialization and after every commit. Hold only factor coordinates.
Reject a compact allocation for a logical W, a W-sized gradient or
moment, or an explicit 65,536-coordinate feature. Inspect host and
Mesh allocation traces and the actual registered routes to verify this.
Charge the signed dyadic slow path and every wider retry. A store that
needs refinement may still pass if it has one certified result.

At steps 0, 1, 979, 980, 981, 4096 and 8191, clone the state and shadow
the complete next update with the conventional feature and dense-map
reference. Compare all ordered stores, gradients, decisions and state
before discarding the clones. At 980 and 4096 restore into a new
process and compare a continued step with uninterrupted execution,
including moments, pending bytes and counters. Validate compact replay
against full tape at the same points. On the final state compare a full
256-position prefill and the first four sampled decisions against the
explicit route. Keep shadow costs separate. This is sampled validation.
Only a separate complete, successfully paired replay can support a claim
of full observed conventional trajectory equality.

### GPT-A10. Learning and contribution

**Learning curves.** Record each model's absolute loss over time.
Use A09 for preservation of the same model.

At step zero and every 512 updates evaluate all 435 complete disjoint
windows of 256 targets in the held-out portion. Reset positions at each
window, always score the next byte, drop the last 179 targets. Visit
one complete window at a time by increasing offset. Sum the window
means in that order, divide by 435 and convert the resulting mean once
for the derived metrics. Record mean nats per byte, bits per byte,
perplexity and first observed time
at or below 4.0 nats per byte, censored if absent. Include evaluation time.
Keep the full curve.

**Standard GPT comparison.** For each paired seed, require a strict
improvement on initialization and final excess over Standard of at most
0.02 nats per byte to claim comparable learning on this panel. A missing seed makes
the panel incomplete. Preserve the independently trained controls
even when compact execution exactly matches its own expansion.

**Factor contribution.** For each model with expanded heads and for
each seed, train an additional copy with all its expanded attention
factors frozen at initialization.
Exclude frozen coordinates from clipping and every optimizer operation.
Keep Q/K projections, ordinary heads and FFN training enabled. For the
following other comparisons start each time with a fresh clone of the
unmodified final checkpoint, without further optimization.

* Restore the attention matrix factors of all specialised heads to
  initialization, keeping all other parameters trained.
* For each specialised head separately, zero its 24 mixed-value channels
  before the output projection. Keep all attention probabilities.
* For every head and axis independently, set that axis matrix to zero.
  The resulting product score is zero, giving uniform visible attention.
  This differs from muting the head's output.

Evaluate each requested change on the first 16 full validation windows
with identical prefixes and positions. Report mean loss difference
(control minus intact), sums of absolute probability changes on all
specialised causal edges, and sums of absolute logit changes over all
rows. Report per-head, per-axis squared gradient norms before clipping
at the saved steps, excluding step zero. A nonzero change establishes
influence. Claim beneficial learning of the factors on this panel only
when both resetting and separately freezing them increase that
model's validation loss on every seed. Keep mixed effects visible.

### GPT-A11. Inference without training state

Export a weights-only image at the final step. Test an empty prefix (supply a prompt before any prediction)
and a continued prompt. Start a separate process from this image without
the corpus. Supply the ASCII prompts `First Citizen:`, `ROMEO:` and
`KING RICHARD III:` in separate sessions. For each, generate 1,024
bytes greedily and 4,096 bytes at temperature 0.8 and k=8. Reset the
stream to the trial seed per sequence. Export and restore after bytes
1 and 257. Compare every following byte, next-token distribution and
stream to uninterrupted inference. Validate eviction against fresh
prefix computation. Report all sequences as raw and escaped bytes,
invalid UTF-8 and the fraction of adjacent equal bytes. The continuation
state is the last 256 bytes in order. Never skip a token to save work.
An imported inference image cannot resume training.

### GPT-A12. Practical measurement and delivery

Use A06–07 for the added profiles and both image types. Run the full
training, checkpoint, validation and inference stages on one pinned CPU
per run. Target 512 MiB peak resident memory per compact process and
record any excess. Use the same cap for its conventional capacity trial.
Set a seven-day CPU ceiling per long training trajectory and 24 CPU
hours per generation session, with resumable accounting across restarts.
These are experimental budgets. Publish time to solution and missing
results. Exceeding a budget fails that workload. A timeout is not a
throughput ratio. Allow up to 8 GiB for separate validation oracles
outside the measured process.

Extend [A02](verification.md) with Combined at context 32 and 256,
identical budgets and observations including prepared runs, adding
a matched 8 GiB comparison if the explicit features exceed the original
budget. Report the original capacity result either way. Include the
cached explicit-feature conventional path, streamed features and
pre-expanded rank-two maps, with precision checks, equal preparation
rights and the original calibration rule. Break equal medians in order of cached
features, streamed features, then materialized W. Apply the original paired
time and throughput gates to each required comparable size. Do not use
the deliberately low-storage streamed P9 oracle as the sole comparator.
Test the original scale ladder of contexts on both models and preserve
any nonmonotonic failures. Keep all A01–07 gates in force.

For each stage report seed, split, offsets, committed token and replay
counts, verification status, implementation ID, actual computational
path, allocation traffic, host and Mesh peaks, exported bytes, wall and
CPU time, tokens or generated bytes per second. Report slow-path counts
by operator and precision, clipped norm, validation loss, checkpoint
sizes and interruption points. Include setup and cleanup. Record
counter widths and refusal causes. Exhausted context budgets require
an explicit new context at a committed boundary, with all work, copies
and plan rebuilds charged. Never reset a trial's aggregate counters.

## P10. Independent acceptance

An independent reviewer reproduces the clean Lean build, reads the full
trust report, verifies the input hashes, runs T28–35 and checks the
retained output against the [record](record.md). Challenge the rounding
seams, active gradient addresses, epoch boundary, equal-step reload,
inference-only restart, weak and negative learning effects and both
operator ratios. Keep the original guide regressions. Recheck every
correction. Project approval, training the full campaign and implementing
the application are separate decisions.
