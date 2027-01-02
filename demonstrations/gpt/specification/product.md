# Mesh GPT product contract

G5 is a CPU byte-language modelling laboratory for a C developer or
researcher who needs to train, inspect and ship a small generative model.
Its primary requirement is to preserve what a model learns and predicts
while operating directly on its compact parameters. The [C references](../README.md)
demonstrate that workflow through training, validation, checkpoint
recovery and generation. The application will extend the duration,
scale and measurement of those workflows.

## What the user can conclude

| Question | Comparison and decision |
| --- | --- |
| Does compact execution preserve the learned behavior? | Start from one checkpoint. Compare conventional evaluation of its expansion with Mesh under the same numerical contract. Require matching stores, gradients, optimizer state, validation results and decoding decisions. The [paired references](record.md#same-model-preservation) passed. |
| What stays compact as the model learns? | Compare the logical operator with the factors representing it at every accepted update and restart. Expanded and Combined retain **4,194,304×** fewer coefficient slots per expanded attention operator. Report arithmetic, whole-model storage, peak memory and elapsed time separately. |
| How does the architecture compare with Standard GPT? | Train Standard independently. Use the [architecture studies](verification.md#controlled-architecture-validation) to report held-out loss and generated text for each architecture. The result qualifies only the comparison with Standard. |

### R0–R6 · Moving one learned checkpoint

The [round-trip reference](roundtrip.md) adds an interoperability
experiment to G5. Run an ordinary decoder trained on Shakespeare, move
its weights to public Mesh operations, continue learning, then use the
ordinary reader on the updated result. The first-block stores are
fixed from initialization. This uses the Standard tensor dimensions
and ordinary attention. It has a separate numerical profile from
the scalar architecture control. The jobs are available in the
[reference Makefile](../reference/Makefile) before application work.

| Reference | What the developer must see |
| --- | --- |
| R0–R2 | The full training curve, ordinary weights file, independent conversion using that file alone and byte-exact recovery |
| R3 | The same logits, probabilities and decisions from fresh processes on matched prompts and streams |
| R4 | New learning that preserves all compared update state, with independently usable conventional weights after export |
| R5–R6 | Actual costs, adverse cases, raw observations and an independent review of the same revision |

## Models and controls

| User choice | Learned architecture | Stored parameters | Comparison |
| --- | --- | ---: | --- |
| Standard | Four-block decoder with ordinary multi-head attention and dense feed-forward maps | 493,248 | Train independently to compare learning curves, samples and costs across architectures |
| Structured | Replace only block zero's two feed-forward matrices by independent sums of R rectangular Kronecker terms | 421,184 at R=2 | Expand both matrices from its own factors and replay the same updates |
| Expanded | Replace block zero, head zero's score with a tensor-product bilinear score. Keep the 24-channel values | 501,952 at n=16 | Evaluate exactly the same model using explicit weights where feasible and explicit features at full scale |
| Combined | [Nine expanded heads with R=2 maps in block zero](combined.md) | 499,520 at n=16 | Expand the same scores and both maps, retain seven ordinary heads and the identical optimizer |

All four models are required. Every same-model comparison shares one
logical checkpoint, vocabulary, data stream, objective,
normalization, logit order, context convention, numerical stores and
factor-coordinate optimizer. A normal dense training step on the expanded
matrix could change the function. Reject that import or update. Do not infer
that arbitrary pretrained weights fit. No fitted compression, extra data,
pruning, quantization advantage, reduced context, token omission or relaxed
criterion is allowed. The primary benefit is a coefficient ratio for one
operator. [Costs](operations.md) also protect the cases where Mesh loses.

## First session

These are **future application commands**. They are local to this project.
Use the executable or the same operations from the embedded API. The library
itself must never require a terminal, renderer, network service or downloader.

```sh
mesh-gpt demo --report quick.jsonl
mesh-gpt diagnose --case schedules --report schedules.jsonl
mesh-gpt train --model expanded --n 16 --backend mesh --data datasets/guide.txt --split 4900 --length 8 --batch 1 --steps 8 --seed 17 --save run.gpt
mesh-gpt inspect --load run.gpt --operator 0,0 --rows 0,65535 --report rows.jsonl
mesh-gpt validate --load run.gpt --data datasets/guide.txt --split 4900 --backend features
mesh-gpt generate --load run.gpt --prompt 'Choose a ' --temperature 0.8 --top-k 8 --count 64 --output generated.bin
mesh-gpt train --load run.gpt --data datasets/guide.txt --steps 2 --save continued.gpt
mesh-gpt compare --load run.gpt --backend both --case representative --report study.jsonl
mesh-gpt train --model structured --rank 4 --data own.bin --split 8192 --length 32 --batch 2 --steps 16 --save alternate.gpt
```

For a [G5-P session](practice.md), the future equivalent commands are

```sh
mesh-gpt train --profile practice --model combined --backend scheduled --data input.txt --split 1003854 --length 256 --batch 4 --steps 8192 --seed 17 --save learned.gpt
mesh-gpt export-inference --load learned.gpt --save weights.gpt
mesh-gpt generate --load weights.gpt --prompt 'ROMEO:' --temperature 0.8 --top-k 8 --count 4096 --output sample.bin
```

The practice profile admits Standard, Expanded and Combined at fixed
n=16 and R=2 wherever those settings apply. Supply the same batch
geometry and split on restart or inherit them from a training image.
Only this profile repeats complete batches across epochs. At the end
of each pass discard the incomplete remainder. Never join bytes across
the wrap or split. Other sessions keep the single pass rule. An empty
saved prefix is valid. Require a nonempty prompt before predicting
the next byte. The scheduled path uses the public prepared plans.
Expose the same controls, interventions and observations to embedders.

For F28 select `diagnose` with case `schedules` from either interface.
Run the [T23–27 matrix](schedules.md) in isolated scratch sessions
using the included guide and seed 17. Return the three route IDs,
counts, bounds, replay counts and state and decision comparisons for
each case. Preserve the original binary64 disagreement as a negative
test. The caller's checkpoint and stream stay unchanged. This diagnostic
does not select a new default or replace any application benchmark.

The default demo builds the same n=4 Expanded checkpoint twice from seed
17, trains one eight-token window, validates, generates two bytes on each
route and reports their agreement, actual operator storage, full model
costs and timings. Also run the n=16 factor/feature probe, label the
unallocated W size as derived and show both shape and a score. Print an
escaped byte preview even if the output is invalid UTF-8. Allow standalone
`--backend dense`, `--backend features` and `--backend mesh` as applicable.
Accept a nonempty alternate file with enough training and held-out bytes.
The example `own.bin` needs at least 8,225 bytes. A short sample demonstrates
decoding, with no promise of coherent prose after eight steps.

## Required behavior

IDs below carry the GPT prefix. All rows are mandatory. Preconditions
are cumulative within a session. Any failed row returns the named
[status](architecture.md), leaves committed state unchanged, emits a tagged
failure and excludes the attempt from valid savings claims. A completed
experiment that reports an adverse architecture result satisfies the
reporting requirement. A failed execution or missing comparison leaves
the corresponding study incomplete. Acceptance uses
[the fixed tests](verification.md) and the [reverse mapping](operations.md).

| ID | Actor, starting point and action | Required result and adverse behavior |
| --- | --- | --- |
| F01 | Caller supplies a byte span including zero and 255 | One token per byte, reversible raw output, empty training input invalid |
| F02 | Trainer selects a corpus, split, windows and batch size | Disjoint train and validation segments, every target present, ordered offsets, stop before incomplete batch |
| F03 | Caller creates one of the four models | Report dimensions, R or n, active parameter count and admitted routes before allocation. Reject unsupported layouts |
| F04 | Trainer creates or imports the initial state | Deterministic seeded weights and separate sample stream, zero counters and moments. Reject a free dense replacement |
| F05 | Model looks up an input and its position | Elementwise sum, reset at window origin, same table at readout. Accumulate repeated token gradients |
| F06 | Ordinary block computes four causal heads | No future contribution, correct scaling, value concatenation and output projection. Preserve one-token case |
| F07 | Expanded runs a learned head on nonconstant projected inputs | All four factors affect scores, probabilities, response and gradients. Test zero, singular and tied cases |
| F08 | Structured or ordinary block applies feed-forward pair | Activate after the complete sum. Both independent up and down maps, R=1,2,4,6,8, expose crossover |
| F09 | Block normalizes and combines residuals | Pre-norm twice, post-stack norm once, positive epsilon, correct gradients even for constant rows |
| F10 | Trainer scores a labelled sequence | Stable softmax, tanh GELU, natural-log loss, finite output. Refuse nonfinite inputs and unresolved stores |
| F11 | Evaluator requests all next-byte outputs | All 256 ordered logits and probabilities per requested row, intermediate capture and independent readout |
| F12 | Trainer differentiates a batch | Return full parameter gradients in learned coordinates, including cross-token fan-out, tied weights and all factor entries |
| F13 | Trainer accumulates microbatches and clips | Global token mean, one global norm and clip, no change of effective batch under replay |
| F14 | Trainer advances AdamW | Both moments, bias correction, fixed learning rate and decoupled decay on every parameter, one counter advance |
| F15 | Researcher trains then evaluates a frozen checkpoint | Step loss, validation cross entropy, bits per byte, perplexity and tokens/s. Evaluation cannot change model or stream |
| F16 | Generator consumes a nonempty prompt | Sequential feedback for exact byte count including zero, return new stream and resumable prompt |
| F17 | Generator chooses temperature and top-k | Stable tie policy, greedy and fixed-tape stochastic results, boundary tests. Invalid k or temperature refused |
| F18 | Generator reuses context | Reuse valid projected keys and values, rebuild on eviction, parameter change, position shift or restore. Check every prefix |
| F19 | Operator saves and restarts training or generation | Versioned snapshot with data identity, next cursor, moments, prefix and random state. Reject truncated, inconsistent or unsupported data |
| F20 | Researcher inspects a checkpoint | Return explicit selected rows, columns, products, differences and adjoints in order. Full expansion requires preflight and explicit request |
| F21 | Developer inspects a run | Return logical weights, unique coefficients, gradient and moment bytes, activation and KV storage, largest intermediate, ownership and measured peaks |
| F22 | Developer runs comparisons | Quick, paired, scaling, reuse, capacity and time-to-quality protocols. Preserve failed and slow cases, prohibit unsupported speed claims |
| F23 | Researcher compares architectures | Independently train Standard on the same task. Report fixed prompts, sample bytes and the predefined noninferiority decision separately for each variant |
| F24 | Caller exceeds budget, changes inputs or loses structure | Explicit status, no stale observation. Retry after a compatible change or explicit rebuild. Never hide a host fallback |
| F25 | User requests a report or export | JSON Lines, raw samples, logits and checkpoint round trip without presentation tools. Include failed attempts |
| F26 | Integrator copies or embeds project | Opt-in checkout build, installed-only standalone and two independent consumer sessions with failure recovery |
| F27 | Researcher runs diagnostics | Exact CP/TT/MPO, thin and block factorizations, fused and separate plans, directional derivatives and curvature, hostile rank growth, five-axis stress and checkpoint recomputation |
| F28 | Developer compares evaluation orders on one checkpoint | [M14](schedules.md) compares the conventional expansion, built-in Mesh and batched Mesh through causal attention and both FFN maps. Include retained reverse data, certified refinement, replay, reload, invalidation, decisions and the complete cost boundary |
| F29 | Trainer selects Combined | Validate the fixed layout, train and decode through both rewrites together. Reject any free logical-matrix edit |
| F30 | A specialised store is ambiguous | Recompute only the affected scalar from the same operands, record precision and bound, refuse an unresolved result before consumption |
| F31 | Trainer repeats complete ordered batches | Report split, digest, pass, cursor and exact counts. Refuse a pass with no complete batch |
| F32 | Caller interleaves training, validation, restore and replay | Preserve the entire accepted history, including gradient accumulation, committed optimizer, read observations and decisions |
| F33 | Developer prepares a long session | Reuse plans by signature, rebind changed weights, reject stale caches and rebuild on eviction |
| F34 | Trainer exports a standalone generator | Distinguish typed training and inference images. Restart inference without training data or moments. Refuse incompatible loads |
| F35 | Researcher tracks sustained work | Report actual scores, certified stores, replay, chronological peaks, file sizes and attempted work separately from horizon estimates |
| F36 | Researcher tests learning and attribution | Align common coordinates. Report loss against Standard separately from frozen, reset, zero-axis and muted-head effects. Report repeated bytes for each continuation |

Defaults are four layers, four heads, context 256, width 96, hidden 384,
vocabulary 256, Expanded n=16, Structured R=2, one sequence, eight positions,
one step, 17, prompt from validation, eight candidates and temperature 0.8.
Lengths 1–256, batch 1–64, optimizer steps through 1,000,000, generation
0–65,536 bytes and one explicit validated split per data identity are
supported subject to preflight. The application handles larger files by
windowed reads. This scope excludes GPU execution, distributed training,
arbitrary model import, non-byte tokenization and open-ended optimization
search. Rank changes create a new model. Diagnostics never modify a checkpoint.
