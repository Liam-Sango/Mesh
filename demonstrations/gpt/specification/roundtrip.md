# A Shakespeare checkpoint that travels between two runtimes

[Run the reference](../README.md#run-the-checkpoint-round-trip) · [Product](product.md) · [Maths](mathematics.md) · [Evidence](record.md#g5-r6--checkpoint-interoperability)

## R0 · What travels

A developer trains a byte-level, causal NanoGPT decoder in a standalone
C process, gives **only its ordinary weights file** to a converter, runs the
model through Mesh, makes eight further learning updates, and exports a
new file for the original dense reader. The two comparisons each start
from a single learned checkpoint. After adaptation the correct comparator
is the **updated** model. Predictions should be able to change across
learning and must agree across representations at the same revision.

This is a fixed reference within G5. It exercises the existing M06
calculation on a new set of inputs. Its attention is ordinary scaled
dot product throughout. All **493,248** coordinates are independently
trainable. No template of training-time factors, search, fitting,
approximation or change to the learned function is required at import.
The four selector terms below keep all the degrees of freedom. There is
no weight-count reduction in this case. M05's **4,194,304×** reduction
belongs to the separate Expanded and Combined attention experiments.

## R1 · Conventional pretraining

[train.c](../reference/roundtrip/train.c) and [decoder.c](../reference/roundtrip/decoder.c)
run without Mesh. Use the exact [P0 input, digest and split](practice.md#p0-a-fixed-language-problem),
M01 byte order, M02 Standard initialization at seed 17, four blocks,
four heads of width 24, model width 96, hidden width 384, context and
vocabulary 256. Use M03–04 pre-normalization, affine gain and shift,
bias-free linear maps, residuals, tanh-GELU, tied token/readout weights
and mean next-byte cross entropy. Apply M07–09 and use no dropout,
shuffle, regularization change, data augmentation or early stopping.

Declare the execution profile **before training**. Use nearest-even.
Each checkpoint scalar is binary32 exactly widened into binary64.
Use binary64 host arithmetic and single-worker LP64 CBLAS for batched
products. Only the block-zero up and down projections have the M13
binary32 stores before GELU and before residual addition. They apply
to the dense trainer and both consumers. The original scalar Standard
control has its own arithmetic schedule. C source uses disabled
contraction and no fast math. The linked BLAS may internally use FMA
and CPU-specific reductions. Pin that implementation for strict
reproduction. The common host operations have identical shapes and
call order in each comparison. Keep exactly the same prefill length and
append partition on both arms. Replacing a batch with individual calls
can change the BLAS reduction order even at an earlier position. This
experiment tests equality across routes for the declared actions.
It makes no bitwise claim across batch schedules.

For a full window compute all queries, keys and values, form the square
score array, softmax over the visible prefix only and explicitly zero
the future portion before mixing. The reverse pass uses those same
masked probabilities. Backpropagate through both uses of the token
table and both residual branches. The dense pretrainer uses GEMM for
both map adjoints. The paired post-training case uses the common M07
order on these two maps as described under R4.

| Quantity | Fixed address schedule |
| --- | --- |
| Pretraining | One complete 256-target window per update, starting at offsets 0, 256, …, 1,001,472. Four sequential passes of 3,913 updates. Reset positions every window. Carry moments and step across passes. |
| Learned artifact | Use the final update 15,652 after 4,006,912 target presentations. Do not select a checkpoint by validation loss. |
| Full validation | At initialization and after each pass, score all 435 complete windows starting at 1,003,854, advancing by 256. Average their means in order, 111,360 targets per read, 179 trailing targets unused. Require improvement from initialization. |
| Adaptation | Begin with input byte 1,001,728, the last pretraining label. New labels occupy 1,001,729 through 1,003,776 inclusive. Eight more complete windows. Leave 77 training targets unused. |
| Paired validation | Score the first four complete validation windows, 1,024 targets, before and after adaptation. These comparisons are narrower than full validation. |

For [Lifetime.Window](../formal/GPT/Lifetime.lean) take length 256 and
count one. Use a pretraining slice of length 1,001,729 and an adaptation
slice of length 2,049 beginning at 1,001,728. Each size includes its
initial input byte. The 3,913-window pass excludes the adaptation labels.

Earlier training establishes the checkpoint. Only the subsequent paired
actions carry a claim of certified agreement with Mesh. This case has
its own horizon and leaves the [A08–12 campaign](practice.md#application-campaign-after-owner-approval)
and the separately trained architecture controls unchanged.

## R2 · Image and coordinate contract

[images.c](../reference/roundtrip/images.c) reads exactly 1,973,032 bytes.
The first eight ASCII bytes are `GPTDEN01` for dense or `GPTKRO01` for
Mesh panel order. They identify the entire fixed profile in this document.
Next come 493,248 finite IEEE binary32 numbers in little-endian order.
The last 32 bytes are the raw SHA-256 digest of tag and payload. Check
length, tag, digest and finiteness before using any loaded model. The
digest checks file identity. The receiver must trust the fixture source.
This is a project-local C format. A framework-specific state dictionary
would require a separate reader. Use separate local input and output
files. The driver checks for aliased artifacts before the first conversion.
Run one writer per output directory.

Both formats follow [layout_for](../reference/numeric.c) in Standard mode.
All dense linear weights are output by input in row-major order.

| Section in order | Rows × columns or sequence | Slots |
| --- | --- | ---: |
| Token table, then position table | 256 × 96 each. No duplicate readout | 49,152 |
| Each block, four in order | Norm gain and shift, Q, K, V, O, second gain and shift, up, down. Each norm vector has 96 entries. Q/K/V/O are 96 × 96. Up is 384 × 96, down is 96 × 384 | 110,976 per block |
| Final norm | Gain, shift | 192 |

Only the first up and down matrices change order. For each map let the
input and output widths be 2b and 2e. Up has (b,e) = (48,192), down
has (192,48). Write a dense row as eI+j and a column as bU+v, where
I,U are zero or one. The packed address within that map is

    (2I + U) · 9,216 + j · b + v.

Use these exact weights in the M06 sum. Term 2I+U has the fixed 2×2
matrix A with its sole unit at (I,U) and an e×b matrix B copied from
that quadrant. At a requested entry only that selector contributes, so

    W[eI+j, bU+v] = B[2I+U][j,v].
    Y[I,j] = ρ(Σ_U Σ_v B[2I+U][j,v] X[U,v]).

Here ρ is the shared store. This works for every finite coefficient
array of the declared shape, including an independent edit to one
entry. The remaining 419,520 slots are unchanged. [convert.c](../reference/roundtrip/convert.c)
packs by dense row and column and unpacks in term order. Compare the
entire original file with its reconstruction. Require the same checks
in reverse on the updated files. Optimizer state, corpus, generation
seed and prompt are absent from both images.

## R3 · Paired inference

[ordinary.c](../reference/roundtrip/ordinary.c) links the conventional
decoder without Mesh. [structured.c](../reference/roundtrip/structured.c)
imports the two panel arrays and fixed selectors as interval Kronecker
sums, once per revision in a process. For every input X, import both
basis rows as a CP value. Use public `S17.kronecker.apply.v1` followed
by `S15.cp.evaluate.v1` for **each** output. Check the actual formats,
interval guarantee and registration status through [public.c](../reference/public.c).
There is no dense fallback. For a straddling cell enclose just that dot
from the original panel operands using wider outward products and sums,
intersect with the original interval and require a single common finite
binary32 result. Abort on disagreement, failure or remaining ambiguity.
Count every such retry. A dense BLAS result qualifies only after its
store has matched the certified result.

Run each reader as a fresh process with its own weights file and no
corpus argument. [experiment.c](../reference/roundtrip/experiment.c)
starts a new prefix and resets the stream to 17 for every prompt and
policy. Prefill the prompt, then append one generated byte at a time
using the saved per-layer K and V rows. Each new position overwrites
its own rows before use. Use `First Citizen:`, `ROMEO:` and
`KING RICHARD III:` with greedy and temperature 0.8 top-eight M10
decoding, 160 generated bytes per sequence. Rank ties by smaller ID,
consume no random draw for greedy, and take one shared integer draw
per sampled decision. Feed back each route's **own** selection. These
lengths fit the context. Eviction is covered separately by T33.

The [driver](../reference/roundtrip/compare.sh) uses bytewise comparison
of the complete temporary streams. At every computed row record both
changed stores, each block output, all 256 logits and all 256 probabilities.
Also record each selected byte and successor stream state. For validation
and training include each window mean. The files use the same host
binary64 and uint32 representations. No tolerance, averaging of discrepancies
or checksum substitution is permitted. Identical finite traces imply
maximum absolute logit, probability and loss differences of zero.
Retained hashes let a later run identify its streams. Escaped samples
use printable ASCII, doubled backslashes, `\n` and `\xHH` for other bytes.

## R4 · New learning and conventional restoration

Both arms begin a **new AdamW phase** with weights only, step zero and
zero moments. This is post-training. A continuation of the original
optimizer would require its moments and count. On both arms, process the
reserved windows once. Use the M13 smooth differential at the stored
values. In the packed arm the fixed selectors have zero tangent and
no optimizer slots. M08 reduces to

    dX[U,v] += Σ_j dY[I,j] B[2I+U][j,v]
    dB[2I+U][j,v] += dY[I,j] X[U,v].

The input adjoint visits output rows in ascending order for each input.
Parameter contributions visit tokens chronologically. Compare against
one dense M07 pull on each full map. Keep gradient, weights and both
moments in their own physical order. [panels.c](../reference/roundtrip/panels.c)
gives a dense-order traversal of packed coordinates for the global
norm and comparison. Clip once at one. Apply the same M09 updates and
rounding. Drop the public handles after reverse before committing any
new weights. Subsequent windows start with fresh positions.

Require positive gradient energy on **both** changed maps at every step.
Compare all gradient entries, norm, all updated weights and both moments
for every update. Check the successive step count in both processes.
Restore the Mesh-trained file to ordinary order, require byte equality
with the independently updated dense file, and independently repack.
[changes.c](../reference/roundtrip/changes.c) must see changed weights
in both projections and elsewhere, plus changed logits and probabilities
on `ROMEO:`. Repeat R3 and paired validation on the updated files.
Post-training need not improve held-out loss to demonstrate preservation.

### Offline check

Use the retained ordinary checkpoint with one `ROMEO:` sequence per
revision, 48 generated bytes at temperature 0.8 and k=8. Adapt on the
eight next-byte targets in `First Cit`, the beginning of the included
[scene](../datasets/scene.txt). Only this quick check reuses training
text. It is a wiring and regression check, separate from the reserved
suffix and paired held-out experiments.

## R5 · Existing proof coverage and executable checks

Use [the unchanged proof index](proofs.md), with the following explicit
substitutions. These are applications of the existing results. The C
implementation, I/O, BLAS, compiler, transcendental operations and
outward rounding premises remain subject to executable checks.

| Job and test | Existing mathematical basis | Required observation |
| --- | --- | --- |
| R1 · T36 | M01–04, M07–09, M17, Session.split, NN graph and training results, Window.pass_order and labels | Verify the complete input, ordered passes and final dense artifact. No label crosses a split. |
| R2 · T37 | M06, [Tensor.sum_pick, basis_read](../formal/GPT/TensorRank.lean), [Rewrite.map_eq](../formal/GPT/Rewrite.lean) | Read every slot and compare both file inverses. Refuse wrong kind, truncation, trailing data and a corrupted full-length file. |
| R3 · T38 | Tensor.cp_rows, rows_eq, [ffn_eq, up_down](../formal/GPT/TensorFFN.lean), Numerics.certify, [Retained.replay_store](../formal/GPT/Retained.lean), NNPrefix, Decoding.greedy, top_k and select | Match complete finite streams and decisions at each revision. Check every changed store using public Mesh values. |
| R4 · T39 | [Tensor.ffn_grad](../formal/GPT/TensorFFNGrad.lean), NN.dense_adj, train_history, Rewrite.train_graph and Session.pipeline | Match every update in a common coordinate system. Restore in a separate process, check changed predictions and compare T38 again. |
| R5 · T40 | [Tensor.ffn_count](../formal/GPT/TensorCosts.lean), Accounting.standard_mac, peak | Recount physical and logical work separately. Record timing, memory, full text and actual public operation counts. |

**From the local map to the graph.** The general map and tangent lemmas
apply at a=c=2, r=4, with b and e as above. The concrete
[Rewrite.Special](../formal/GPT/Rewrite.lean) graph uses the fixed
8×12 and 16×24 channel axes. For that statement, reindex the same
dense entries into 128 one-hot terms in each direction.

* For up, term 8P+Q selects (P,Q) in a 16×8 matrix and supplies
  `W[24P+j,12Q+v]` in its 24×12 block.
* For down, term 16P+Q selects (P,Q) in an 8×16 matrix and supplies
  `W[12P+j,24Q+v]` in its 12×24 block.

Use constant selector nodes and the original parameter node for each
weight. At every output row and input column the selector sum picks
exactly the same scalar as the four-term indexing. The same argument
picks its tangent. The existing map and node extensionality results
therefore apply with unchanged addresses for every free variable.
Use the structured branch with ordinary attention, the same store
function, the other three layers, tied readout and ordered parameter
axis for Rewrite.logits, train_graph and the session result. This
index substitution is a mathematical argument written here. The 128
terms are a way to instantiate the existing graph theorem. C executes
four terms. Neither the reindexing code nor floating-point BLAS was
verified by the Lean kernel.

## Costs and limits

For both files, 8 + 4 × 493,248 + 32 = **1,973,032 bytes**. Each
conversion scans and writes one whole file, checks and generates its
digest, and permutes 73,728 slots with one 36,864-double scratch map.
The fixed C Model reserves MAXP entries for each of three binary64 arrays
even when loading only weights. Peak RSS measures resident pages. Unused
zero-filled moment pages need not become resident during inference. Each route has an ordinary full tape of
23,199,744 bytes on the recorded ABI. The Model occupies 12,047,032
bytes. Reverse adds a 2,293,760-byte adjoint and a 3,945,984-byte
gradient vector.
The comparison writer needs at most 384 additional binary64 entries for
an ordered parameter row. The verification files are separate.

| First-block work per token | Dense | Four selectors through Mesh |
| --- | ---: | ---: |
| Free weights over both maps | 73,728 | 73,728 |
| Extra imported selector scalars | 0 | 32 |
| Up, forward scalar products / accumulations | 36,864 / 36,864 | 79,904 / 76,832 |
| Down, forward scalar products / accumulations | 36,864 / 36,864 | 75,296 / 74,528 |
| Both pulls, weight and input MACs | 147,456 | 147,456 |

Mesh counts are Tensor.rowWork with two CP basis rows and four terms.
Each public input has 100 or 388 interval scalars and each result
has 1,552 or 400 across eight CP terms. Charge 480 scalar evaluations
and two applications per token. A wider retry uses one extra dot of
96 or 384 terms with outward rounding and intersection. The table
excludes the extra endpoint arithmetic, import validation, readout
and dispatch costs. Every output scalar is required. The experiment
establishes interoperability, with additional work on this public
interval route. No speedup or memory advantage is claimed.

The common dense forward has 466,944 matrix MACs per token before
attention mixing and score formation. At length 256 the logical causal
count is 144,801,792 MACs. The batched implementation actually visits
the square score and mixing grids, **169,869,312 MACs** in total.
For incremental decoding replace the two square grids by one row over
the visible prefix per new byte. On the Mesh route replace the first
73,728 dense MACs per row with the public costs above. Count two
adjoint GEMMs per dense forward product for training, with the two
first-block pulls as listed above. The four dense passes and five full
validation reads use 8,345,849,167,872 nominal matrix MACs in all.
Common elementwise and optimizer
costs are in [O01–16](operations.md).

Each full paired readout visits 1,028 rows and makes 960 decisions.
Across two readouts, two validations and eight updates, each arm visits
6,152 rows. The Mesh arm must therefore perform 12,304 applications
and certify 2,952,960 scalars. Each arm writes 11,321,024 bytes per
inference trace, 11,272,224 per validation and 148,816,000 for adaptation.
Both traces temporarily coexist during comparison. The driver keeps
the checkpoints and deletes only its private comparison files.

Use one CPU worker and 512 MiB resident per executable, the existing
128 MiB live and 256 MiB output limits per Mesh context and a 64 KiB
console budget per job. Allow 512 MiB scratch space. The quick run
uses the ordinary reference envelope. Full pretraining and replay are
explicit, longer supplemental runs. Allow two CPU hours for pretraining
and 15 CPU minutes per replay process. Report CPU, elapsed time and
Linux peak RSS separately. Measurements include trace writing and
ordinary model loading in each consumer. Training includes full
validation. Process setup and external file comparisons have separate
costs. These single runs under shared host load are diagnostic.
