# Trace from features to computations

[Requirements](product.md) · [Definitions](mathematics.md) · [Proof index](proofs.md) · [Host and public stages](specialists.md) · [Cases](verification.md) · [Results](record.md)

All rows are GPT operations. F and M refer to the product and equation
IDs, T to GPT tests in verification.md. For each operation the cited
test is the reference decision, including its adverse case. E1 is the
Lean audit, E2 the network check, E3 the scale sweep, E4 the exact
specialist comparison, E5–7 the training and paired probes, E8 their analysis,
E9 longer continuations, E10 the schedule comparison, E11 the offline
study and E12 the external data check. The proof and deterministic
correspondence checks passed on the candidate. O21–27 trace compact
training and inference. O18 and O28 separately report loss against
Standard and the effect of changing learned components.
The [record](record.md) distinguishes these outcomes from measured
performance. Application acceptance remains a later decision.

### Additional checkpoint experiment

[R0–R6](roundtrip.md) reuses the following operations. Its
[proof substitutions and costs](roundtrip.md#r5--existing-proof-coverage-and-executable-checks)
include the fixed selectors, square masked products and comparison files.
The R labels here refer to the checkpoint workflow, separate from the
[alternative composition cases](routes.md).

| Action | Existing operations and changed inputs | Executable checks |
| --- | --- | --- |
| R1 | O01–04, O07–09, O11–12, O23. Standard-shaped CBLAS training with two shared stores | T36, pinned corpus and final checkpoint |
| R2 | O02, O07, O26 (weight projection only). Exact selector address map, finite little-endian weight images and inverse | T37, both directions and rejected inputs |
| R3 | O03–04, O07–08, O13–14, O16. Two-row CP input, four terms, ordered evaluation and sampling | T38, every emitted row under the same call shapes |
| R4 | O09, O11–12, O24. M08 with fixed selectors, independent dense gradient and canonical norm traversal | T39, complete paired updates, conventional reload and T38 |
| R5–R6 | O18, O27. Physical work, image and trace volumes, time and memory accounting | T40, separate evidence for the small and full runs |

## Operation inventory

One MAC visit means a multiplication and an accumulation from zero.
Use scalar visits, not CPU instructions. Attribute shared work once.
All model observations are dimensionless except the units in M01–04.
Inputs and ordered shapes are fixed by M01–13. A common cost applies
equally to both routes. Include validation and output even at parity.

| ID | Product and equation | Construction, formal anchor and executable oracle | Work and retained state |
| --- | --- | --- | --- |
| O01 | F01–02 M01 | H1, Session.byte_roundtrip, split, next_byte, batch_room, short_batch, full_batch. T13–16,22 corpus, byte extremes, repeated lookups and cursor checks, E2 | Scan and copy B·l+1 bytes, score B·l targets, one cursor. Common |
| O02 | F03–04,24 M02 | H1, Session.init_bound, Accounting.models, Tensor.outside. T03,12,14,18 verify offsets, counts, same seed, changed layout and free edit, E2–3 | One draw per slot plus 4n diagonal adds, store P values and 2P zero moments. Dense expansion separate. Shared initialization |
| O03 | F05,09 M03 | H1, NN.gather_adj, tied_adj, norm_back_loop, variance_domain, Graph.block_value. T12–13, E2, sparse ordinary and full directional oracles | D embedding additions and two D gathers per token. For each of 2L+1 norms, two reductions, center, square, inverse root, scale, gain and bias. Two D-vector residual additions per block. Linear in D, common |
| O04 | F06,11 M03 | H1, NN.dense_adj, attend_adj, causal_mix, Graph.stack_value. T09,10,13 E2 | One D-by-output projection per Q,K,V and O. Two h-wide MAC loops per ordinary head and edge. Per layer retain keys and values; full softmax tape adds H·l² slots or HE packed. Common ordinary heads |
| O05 | F07,20 M05 | H2, MESH-1–4. Tensor.exact_target, Rewrite.score, tensor_eq and logits. T02–05,09,19 E2–3,6, full direct small and feature oracle | C01–04 below. Q,K require 2D·4n visits plus 8n tanh per token instead of 2Dh in Standard. Charge that difference only in architecture comparisons |
| O06 | F07,20,27 M05 | H6, Tensor.modes_eq, modes_transpose, dense_grad, direction_probe, column, row and difference. T04–07,09 E2–3 trained inspection, opposite-order probes | All N inputs and outputs retained on both sides, even when W is compact. C02. A complete W dump writes N² slots and needs row scratch N when streamed |
| O07 | F08,20 M06,13 | H3,H6, MESH-1–3,5. Tensor.ffn_eq, ffn_layout, term_order, term_exact, inspect_exact, inspect_transpose, inspect_deltas. T09 E2 ordered binary64 inspection and deltas. Rewrite.map_eq, structured_eq. T11 E2 conventional entry sums and optimal host reassociation | C05. GELU needs the entire up result for this schedule. Keep F preactivations and F activated values per token in the full tape |
| O08 | F09–11,15 M03–04 | H1,H5. NN.gelu_jet, stable_arguments, loss_stable, centered_loss, offset_loss, uniform_loss, loss_jet, validation. T12–13,15 E2,5,7 | Per logit list of length q, q−1 comparisons, q shifts, exponentials, additions and divisions, plus one shifted log partition, including attention. One DV readout, one target subtraction and one final add per token, final means, log 2 and exponential. Common |
| O09 | F12 M07 | H4. NN.reverse_transformer, gradient_components, causal_back, mat_adj, tied_adj. T07,12–13 E2 | Two reverse MAC sweeps per ordinary linear map, plus input scatter. Two h-wide loops for value mixture gradients and two for ordinary scores. Softmax reduces and applies over visible entries. Norm adjoint linear in D. Common |
| O10 | F07,12 M08 | H4. Tensor.score_pull, users_grad, shared_factors, two_scans. T06–09,19 E2,3,4,6, explicit derivative and zero checks | C03. Sum all query adjoints before key pullback. Carry 4n storage per projected vector, 4n² for accumulated factor adjoints. Both trainers use this coordinate system |
| O11 | F08,12 M08 | H4. Tensor.ffn_grad, expansion_grad. T11 E2 independent entrywise derivative for every slot | C05 reverse. Two temporaries of 192 entries reused across terms. Shared between the two training paths |
| O12 | F13–14 M09 | H4. NN.grouped_step, clip_bound, train_history, corrections. T13–16,22 E2,9 all entries, 3–4–5 norm, zero and moment oracle | One P-gradient array per accumulated batch. P squares and adds, root and decision, one scale per coordinate. Two powers per update, then constant work per coordinate for moments, corrections, root, decay and commit. C06 |
| O13 | F15–17 M10 | H5. Decoding.top_k, greedy, select and seam, Session.action. T15–18,22 E2,5–7,9 fixed ticket seam, same bytes and invalid choices | Insertion order takes at most V(V−1)/2 comparisons and moves, O(V) scratch. Positive temperature adds k exponentials, divisions, two sums and up to k comparisons. One draw versus none for greedy. Common |
| O14 | F16,18 M10–11 | H2,H5. NN.Prefix.model_prefix, key_image, cache_update and prompt_logits. T09–10,16–17,22 E2,7,9 full prefix replays and shifted positions | C04. Valid append adds one row and l score edges per head. Rebase or stale weights force full reconstruction at the new positions. No constant-cost eviction claim |
| O15 | F13,19 M09,11 | H4,H5. Session.batch_equivalence, pipeline, resume, Recompute.same and visits. T13–17 E2 continue from training and sampling snapshot, verify exact restored rows | Write and read every parameter and both moments, counters and prefix. No cache in interchange. Compare C06. Activation replay adds one forward block sweep before reverse |
| O16 | F10,17,24 M13 | H2–5, Numerics.sound, cell, refine, decision and zero_drift. T08–09,11,17–19,22 E2,3,5–6,9 and R7 | Check two finite endpoints per exported scalar. A straddle requires certified refinement or refusal. Eighth-grid direct refinement costs 2Rab products and Rab adds per requested cell plus conversions. No free certainty |
| O17 | F20–21,27 M05–08 | [R1–R7](routes.md), GPT.Routes and GPT.Tensor indexes. T02,06–09,18,20 E4 including failed ranks and changed bindings | See R1–R7 prepared and cold table for exact, TT/MPO, low-rank, block transform, derivative and plan comparisons including losses |
| O18 | F21–23,25 M04,12–13 | H5,H6. NN.validation, Accounting.peak, Statistics.panel, first, censor, ratios, endpoints, gates and guard. T15,19–21 E2–8. Check raw arrays, ordered logits, relative timings and quality differences | Linear over observed rows, report bytes and trials, O(t log t) with production merge sort for t timing observations. Ratios only on valid positive denominators. Pilot quality mixed, timings indicative |
| O19 | F24–26 A01–05 | Engineering delivery only, planned GPT-A01–07. File format semantics in O01,13–16, arithmetic of reports in O18 | Actual file bytes, library consumer and driver overhead counted at application review |

## Schedule extension

**O20, F28, M14.** [Scheduled forward, pullback, replay and decision
map](schedules.md) extends O05,07,10–16 with MESH-6 and H7. See
GPT-T23–27, E1 and E10. **C07** accounts for both nominal arithmetic
and the additional transfers, checks, refinement and tape storage.
C03 and C05 describe the original built-in route.

## Practical study

Use H8 and MESH-6 for the prepared path and H9 for the additional
host work. These rows extend O01–20. The linked chapters contain the
cost schedules, proof substitutions and actual observations. [T28–35](practice.md)
run under the reference limits, [E11–12](record.md) preserve the results.

| ID | Requirement | Formal and C correspondence | Comparative cost |
| --- | --- | --- | --- |
| O21 | F29 [M15](combined.md) | Combined.forward_eq, logits_eq, cache_rows. Mixed forward, replay, adjoints and mapped optimizer in ensemble.c and trajectory.c, T29–35 | C08. Nine specialised scores per edge using C07, seven ordinary heads, one pair of C07 maps per token. Count Q/K projections at their actual widths on both sides |
| O22 | F30 [M16](refinement.md) | Refinement proof map and refine.c. Resolve positive and signed ties, failed range and incompatible certificates, T31 and all changed stores | C09. Endpoint checks per store plus charged retries by kernel. Include exact scratch. Require the same store from the conventional evaluation |
| O23 | F31 [M17](lifetime.md) | Epoch indexing, complete and short batches. addresses, advance_checked, T28–29 | C10. One division-based position check per update, B·l targets, O(1) cursor, one linear input verification pass. Same input on both sides |
| O24 | F32 [M18](lifetime.md) | Lifetime.history and combined. Check every window against the explicit lane and every commit against its uninterrupted state. T29–30 | C11. C06 per step plus actual replay and validation. The paired fixture runs the streamed oracle twice per training window for independent commit checks |
| O25 | F33 [M19](lifetime.md) | Lifetime.trajectory, append, cache and invalidation cases. tile_planned, engine_bind and feedback. T32–33 | C12. Bind one or eleven weight handles, up to 256 row plans and two map plans. Compare prepared conventional reuse. Eviction repeats the prefix work |
| O26 | F34 [M20](lifetime.md) | Lifetime.roundtrip and inference_trace. snapshots.c, restart_case. T29,33 | C13. Linear encoding and parse plus a corpus scan per training image operation. With q retained bytes, 128+q+20P training versus 56+q+4P inference bytes. Same format for both routes |
| O27 | F35 [M21](lifetime.md) | Cost.horizon, shakespeare, files and boundary. addresses and context_case. T28,34 | C14. Count committed, attempted, replayed and measured work separately. Use simultaneous peak over owned buffers and process high-water figures |
| O28 | F23,36 [M22](lifetime.md) | Alignment and Control lemmas. T35 in [interventions.c](../reference/interventions.c). fit and measure check each model against its explicit evaluation. controls and contrast separately compare architectures and interventions. See [E11 decisions](record.md#standard-gpt-comparison) | C15. Copy only homologous addresses. Charge a second trained model per freeze trial and one separate evaluation per intervention, plus full probability and logit comparisons |

## Derived costs and named boundaries

**C01.** Tensor.exact_target. $N^2/(dn^2)=4,194,304$ for four
16-square factors. Equal-width illustration at four bytes per slot,
16 GiB versus 4 KiB. The C model widens the learned binary32 factors
to binary64. A binary64 inspection dump would write 32 GiB. Products
can require rounding even at that width (M13). The interval W descriptor alone
reports 106,624 bytes. Whole-model evaluation coefficient counts
4,295,468,224 versus 501,952 give about 8,557.53×, **only** if W replaces
the corresponding factors. Retaining W alongside training state adds
$N^2$, never subtracts the factors. Standard's 493,248 and Structured's
$419520+832R$ slots are separate learned architectures. Logical five-axis
W has $2^{40}$ entries versus 1,280 coefficients, or 4 TiB versus 5 KiB
at binary32. No five-axis model or timing is claimed.

**C02.** Tensor.mode_count, three_sweeps, retained_schedule. An explicit
prebuilt W matvec uses $N^2$ MAC visits. Arbitrary-input mode sweeps
use $dnN$ visits, 4,194,304 at the flagship, a 1,024× multiplication
ratio. Reversing for both input and factors doubles this work, giving
12,582,912 multiplies including forward. The conventional forward,
transposed apply and raw outer product use $3N^2=12,884,901,888$
multiplies **before** any pullback into factors. The reverse comparison
is a schedule lower bound, not a claim about identical training by a
free dense optimizer. The host witness holds $2(d+1)N+2dn^2=657408$
slots for both stage stacks and A,dA. Independent probes add two N
buffers and a local direction. Full coordinate output costs N writes.

**C03.** Tensor.flagship_dot, reverse_counts, Accounting.score_boundary.
Product input permits $dn^2=1024$ local MAC visits with product output.
The 4,194,304× multiplication ratio against an explicit W matvec ends
before output expansion. A complete product output needs N writes and
d products per direct evaluation from one. For the deployed S15 schedule
count 68 multiplications and 65 additions per key/query dot before
scaling, versus a 65,536-component feature dot. An ideal seeded schedule
uses 67 and 60. The key apply plus all 32,896 unscaled dots at length
256 cost 2,499,072 multiplications versus 1,101,667,500,032 for
an explicit matrix applied once per key and full dots. The latter is
derived only. The feature route uses the same local transforms plus
explicit lifting and dots, a different comparator.

Charge the host reverse cache reconstruction in H2 an additional $dn^2$
MAC visits per key on the Mesh path in this reference. The shared head
pullback uses $(3dn+4d)E+2ldn^2$ multiplications and $3dnE+2ldn^2$
additions before activation slopes, plus d scalar divisions per score as written. Dense
explicit construction in head.c multiplies d factors in d−1 products
per cell. The pilot DENSE path also lifts one K per token and Q again
per edge. The practical FEATURES path uses two prefix multiplies per
$n^3$ triples and one multiply per feature for each query and transformed
key. Interval endpoint work and library accounting are separate.

**C04.** Tensor.cache. At 256 positions the special transformed keys alone
occupy 16,777,216 versus 16,384 coefficients, 1,024×, or 64 MiB versus
64 KiB in an equal-width binary32 illustration only. Add 256·24 ordinary values for that head, 15 other
heads with keys and values, query scratch, retained gradients, probability
tape, storage of input factors and per-handle metadata. The C feature
arrays use binary64. Reuse is invalid after an update or position shift.

**C05.** Tensor.ffn_sizes and crossover. Pre-expanded up and down cost
36,864 MACs each. The independent C dense oracle additionally reconstructs
each coefficient from R products and R additions per use. The host
schedule uses 5,376R multiplies per map. The executed CP schedule uses
9,472R up and 9,728R down including **all** S15 output products. Add
6,400R and 8,192R additions. At R=2 use 38,400 multiplications versus
73,728 for both dense maps. At R≥4 this CP multiplication advantage
is lost, while the host schedule wins through R=6. The host backward
pass recomputes the intermediate, using 13,056R and 13,824R multiplies
respectively. Add 160+320R or 640+320R CP input and output slots
beside matrices and dense activations. Caches do not survive GELU as CP.

**C06.** Accounting.working and Recompute.payload. For active P, numeric
state on the reference host needs 24P bytes for weights and moments and
8P for gradients. Fixed Model capacity is MAXP=501,952 even on smaller
runs. The training snapshot writes 36+24P bytes plus prefix. The raw
ABI-independent application state uses 20P bytes plus header and prefix.
Independent four-array FP32 optimization of a **free** W would cost
64 GiB versus 16 KiB for its factors. That is a different training
problem. No such gain is credited to same-model optimization.

The full fixed token tape takes 92,160 bytes per active position.
The checkpointed version holds boundaries, readout and one layer pool
at 27,520 bytes per position. Add the reverse array (624 doubles per
position), model, gradient, cache, stack temporaries and host allocator
overhead on either route. Paired instrumentation records E scores or
l(F+D) structured activations per pass per lane. The original short trace reserved 32,768 doubles per lane.
The extended diagnostic reserves 245,760 doubles and one size counter
per lane, 1,966,088 bytes here, enough for two full structured passes. Replays check and release the duplicate suffix. A full application
must budget the actual length or compare in chunks. Cross-check C sizes from core.h. Use one
microbatch window at a time. No tape from a finished window is retained.
For the complete high-water model use the maximum simultaneous sum over
unique allocations in load, import, forward, reverse, replacement and
output. Include temporary arrays during construction and any concurrent
comparison states. Context peaks and process high-water marks are
measured separately. The [record](record.md) names the measurement
scope and contrary evidence.

## Verification work outside measured paths

A trained inspection line in [inspect.c](../reference/inspect.c) streams
N binary64 entries into 524,288 bytes of scratch. Prefix expansion costs
16+256+4,096+65,536 multiplies. Cross-check against two direct products
of four factors per cell and one subtraction. Each line also builds
one operator, applies one product selector and observes 17 entries through
S15. A complete dump still visits every row and column.

[The ordinary oracle](../reference/oracle.c) executes windows of two
and one on each of two routes. M04 gives 936,192 and 467,712 forward
MACs. Two corresponding reverse sweeps give 8,423,424 visits in all
including both routes, excluding elementwise work. Add one checkpoint
and gradient, up to two token and reverse rows, scalar recurrences
and scans of the tape, slots and gradients. This is test overhead.
The four zero-factor ablations each add one four-token host forward.
The statistics fixture needs at most 20 ratios per sorted series and
constant-size decision state. Comparison sorting costs depend on the
sort routine. For a bounded production implementation use merge sort
with linear scratch.

### GR5 · O01, O07–08 · Boundary costs

Both routes check split bounds once with one integer division, a
constant number of comparisons and no additional persistent state.
Invalid requests consume no tokens. Moving the target subtraction in
M04 changes neither the scalar count nor the probability buffer.

For F20 let $P=96·384$, $R$ be the map rank and $q$ the number of
entries including repeats. Per map the dense oracle renders current
and saved checkpoints with $2RP$ products and $2RP$ additions into
$2P$ binary64 slots, then reads both for each difference. The selected
host scan uses $2Rq$ products, $2Rq$ additions and two running scalars.
Both subtract $q$ times and return $2q$ numbers. At $R=2,q=484$ per
map these are 147,456 versus 1,936 products and as many additions.
A prepared dense image can instead serve repeated reads without
rebuilding. Per-entry work then favors direct addressing.

Charge the independent Mesh selector checks in addition to that scan.
For a source shape $(a,b)$ and result $(c,e)$ the two selectors for one
map apply $2R(ca+eb)$ coefficient products. Each of $q$ probes reads
two factors per rank term and sums R products. For rows swap the axis
pairs, paying $416R$ transpose copies. Keep $416R$ active operator
entries, up to 40 basis entries and at most $40R$ applied CP entries,
plus descriptors, import copies, intervals and one scalar export.
The fixed checker also reserves 416·8 transpose doubles and two
386-entry line buffers. It keeps both oracle images for comparison,
so the selected-entry estimate is not a measured process saving.
