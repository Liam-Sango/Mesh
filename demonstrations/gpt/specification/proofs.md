# Formal coverage and trust

[Operation inventory](operations.md) · [Executable checks](verification.md) · [Trust report](evidence/axioms.txt)

[GPT.lean](../formal/GPT.lean) imports all obligations through NNPrefix,
Accounting, Numerics, Routes, Inspection, Statistics, ScheduledGraph, ScheduleCost, Correspondence,
Combined, Refinement, Lifetime, LifetimeCache and LifetimeAudit. Lean 4.36.0 and bundled Std, Apache-2.0,
no additional packages. The [lock file](../formal/lake-manifest.json)
has no external entries. [Audit.lean](../formal/Audit.lean) lists the
fully qualified declaration of each public theorem, grouped by source.
Run the commands in the [README](../README.md) from an empty build.
Inspect all dependencies, including the private affine-sum helper
used by the normalization adjoint. Only `propext`, `Quot.sound` and
`Classical.choice` are permitted. Kernel reductions and reflected
arithmetic are rechecked by Lean. No native proof shortcut, unfinished
proof or new project axiom is admitted.

The [E13 correspondence table](roundtrip.md#restoring-the-original-computation)
applies the same Combined and refinement declarations to the two readers.
Pretraining supplies the common initial weights. The paired numerical
claim begins there. Checkpoint portability, the batched implementation
and finite exponential range are tested separately.

## Reading the proof graph

The following local indexes are part of this specification.

* [Network calculus](nn-proofs.md) identifies the scalar laws, input
  hypotheses, all ordinary forward and reverse operators, tied-address
  interpretation, train-step recurrence, worked examples and causal
  cache theorems. Entry modules are GPT.NN and GPT.NNPrefix.
* [Tensor algebra](tensor-proofs.md) maps local obligations T01–T17
  to GPT.TensorCosts and its imports. These T labels denote tensor
  lemmas, distinct from the project tests GPT-T01–GPT-T27.
* [Route index](routes.md) maps R1–R7 to GPT.Routes and the tensor
  lemmas. These checks include changes to representation and domain,
  point order, shared graph derivatives and budget-conditional reuse.

For the tables below prepend the exact namespace in column one to **each**
name in column two. Each namespace links to its source. The [audit](../formal/Audit.lean)
provides the expanded names. Use these declarations with the dimensions
and layouts in [M01–13](mathematics.md).

| Namespace | Declarations | Conclusion, dependencies and premises |
| --- | --- | --- |
| [GPT.Rewrite](../formal/GPT/Rewrite.lean) | `reassoc`, `flip`, `left`, `right`, `swap` | NN.Node operations on one complete duplicate-free parameter axis. From NN.Node.extensional, equality of values and pushes for every direction gives equality of all shared-coordinate pulls |
| [GPT.Rewrite](../formal/GPT/Rewrite.lean) | `score`, `map_eq` | Distribute the actual node sums over Cartesian row/column choices and over learned terms. Applies at arbitrary rank or dimension, including zero products. These graph equalities supplement Tensor.score_eq and Tensor.ffn_eq |
| [GPT.Rewrite](../formal/GPT/Rewrite.lean) | `admissible_scale`, `tensor_eq`, `structured_eq` | Attach learned projections, tanh, score scale, common stores, GELU and the down map. Positive width and Signs supply domain. Use identity stores for differential calculus or the same rounding function with unit local pullback |
| [GPT.Rewrite](../formal/GPT/Rewrite.lean) | `first_eq`, `logits`, `train_graph` | Replace head zero or FFN of the actual first block. Compose with any remaining NN.Graph.stack, final norm, tied logits, visible positions, labels and mean. For C choose three remaining blocks, heads in numeric order, channel pairs in row-major order and addresses in M02 order |
| [GPT.Decoding](../formal/GPT/Decoding.lean) | `permutation`, `ordered`, `sort_ok`, `top_k`, `greedy` | Insertion preserves all IDs. Every retained candidate precedes every dropped one. With the full ID axis this proves maximum and smallest-ID tie order |
| [GPT.Decoding](../formal/GPT/Decoding.lean) | `cdf`, `draw_bounds`, `select`, `seam` | A positive nonempty weight list and a ticket in [0,1) select the half-open prefix interval. Worked equal weights, exact seam and one-binary64-step near tie. No assertion that the finite generator is uniform over real numbers |
| [GPT.Session](../formal/GPT/Session.lean) | `byte_roundtrip`, `next_byte`, `split`, `init_bound` | Reversible legal byte codes, distinct next target within the assigned split and radius bound via Decoding.draw_bounds. Initialization assignment is supplied by M02 |
| [GPT.Session](../formal/GPT/Session.lean) | `extend`, `invalidate` | Prefix-row append and complete rebuild after eviction when the old length fits. NNPrefix proves that actual contextual projections are such rows, including the transformed key |
| [GPT.Session](../formal/GPT/Session.lean) | `batch_equivalence`, `action`, `pipeline` | Layout instantiates the same factor addresses and parameter nodes in the two graphs. Equal-length microbatches and common hyperparameters. Rewrite.train_graph and logits imply equality under the concrete train, validate, prefill, sample and reject actions, then induction for any finite sequence |
| [GPT.Session](../formal/GPT/Session.lean) | `restore`, `resume` | Serialize weights, moments, cursor, counter, stream and encoded prompt, decode and continue on the opposite route. The action theorem assumes the same admitted graph and corpus. Physical I/O and allocation are tested separately |
| [GPT.Recompute](../formal/GPT/Recompute.lean) | `same`, `visits`, `payload` | Freeze all layer maps and their inputs. Inductively replay one local layer tape when pulling back, preserving outputs and accumulated gradients. Count block visits and apply Accounting.tape_words |
| [GPT.Numerics](../formal/GPT/Numerics.lean) | `add`, `between`, `corners`, `sound`, `scale` | A trace of outward primitive enclosures contains its rational target, including multiplication across zero and nonnegative scaling |
| [GPT.Numerics](../formal/GPT/Numerics.lean) | `certify`, `cell`, `refine`, `bounded_integer` | Monotone finite store and same endpoint cell imply exact stored value and signed local error bounds. The independent eighth-grid numerator and integer stress bounds use actual finite dimensions |
| [GPT.Numerics](../formal/GPT/Numerics.lean) | `smooth_limit`, `decision`, `seam`, `zero_drift`, `observed` | Strict separation rules. Through shared deterministic steps and certified stores the observed difference under the common finite execution contract is zero. No Lipschitz approximation through a discontinuous draw |
| [GPT.Accounting](../formal/GPT/Accounting.lean) | `parameter_count`, `models`, `sizes` | Symbolic ordinary, expanded and structured parameter formulas, instantiated slots and byte counts via Tensor.shapes and ffn_sizes |
| [GPT.Accounting](../formal/GPT/Accounting.lean) | `triangle`, `paired`, `score_boundary`, `standard_mac` | Count visible pairs, key and scalar-product visits, direct model GEMM schedule and full T specializations |
| [GPT.Accounting](../formal/GPT/Accounting.lean) | `tape_words`, `working`, `peak`, `qualify` | Tape, gradient and state allocation formulas, maximum over unique live allocations, positive-denominator bound consistency. No OS or clock theorem |
| [GPT.NN](../formal/GPT/Correspondence.lean) | `centered_loss`, `offset_loss`, `uniform_loss` | The shifted target gap plus the shifted log partition equals M04. Translating all logits and the shift equally leaves this unchanged. For uniform logits and exp(0)=1 recover log of the vocabulary length. T12 tests actual floating arithmetic. |
| [GPT.Session](../formal/GPT/Correspondence.lean) | `batch_room`, `short_batch`, `full_batch` | Before multiplying, use the last available target to test capacity. Instantiate `stepWith` with either route. A missing target preserves the entire state. A complete batch increments once and leaves the stream unchanged. T15 tests the adjacent starts. |
| [GPT.Tensor](../formal/GPT/Correspondence.lean) | `term_order`, `term_exact`, `inspect_exact`, `inspect_transpose`, `inspect_deltas` | The streaming term scan equals the ordered dense fold for any common rounding function. Identity rounding recovers `TensorFFN`'s exact entry. Transposing both factors exchanges row and column even with rounding. Subtract after both reads at each request, retaining order and duplicates. T09 checks the specified binary64 instance. |
| [GPT.Tensor](../formal/GPT/Inspection.lean) | `column`, `row`, `difference`, `expansion_bits` | Product selectors recover any exact coefficient and its transpose via dense_cp, basis_read and kron_transpose. Subtract checkpoints. Exhibit a 93-bit numerator even from binary32 factors |
| [GPT.Statistics](../formal/GPT/Statistics.lean) | `signed`, `mean_screen`, `panel`, `first`, `censor` | Signed excess, positive-count pilot decision, equivalence of the maximum test to every paired inequality, first inclusive hit and right censoring on chronological data |
| [GPT.Statistics](../formal/GPT/Statistics.lean) | `ratios`, `sort`, `endpoints`, `gates`, `guard`, `calibration`, `tails` | Equal-work time and rate directions, sorted permutation and ranks 6 and 15, threshold decisions, valid 20-pair domain, median-of-three rule and exact binomial counts. Sampling assumptions are external |

## Limits of the interpretation

Take the coefficient proofs over the exact rational inputs to each
polynomial kernel. The neural proofs reason about values and formal
first-order rules at the point of evaluation. The nonlinear functions are
parameters. Their signs and any analytic identities used in a lemma
are explicit hypotheses. The concrete log and root examples discharge
their local premises. There is no assumption of a rational-valued
global real exponential with all real identities. Kernel derivatives,
same-address substitutions and deterministic state transitions are
distinct claims. Equality holds for any supplied common scalar schedule
at the unchanged nodes. Correctness of real transcendental primitives,
the IEEE implementation, primitive outward rounding, adherence to the
graph, allocation, file decoding and the production C program are outside
the proof kernel. Verify them separately at the stated boundary.

[The C checks](verification.md) compare complete tapes on short runs,
finite differences without precision stores, and application-sized
projections under the store rule. For a fixed model, the history
results below carry equality through learning, validation and decoding.
They imply equal predictive behavior under the declared premises.
Experiments determine the actual loss attained, the comparison with
Standard and the runtime on a given machine.

## M14 and O20

The [schedule proof map](schedules.md) links every additional theorem
and its C case. [Retained](../formal/GPT/Retained.lean) specializes
the dense directional derivatives to saved data, proves prefix extension
and checks the interval replay rule. [ScheduledGraph](../formal/GPT/ScheduledGraph.lean)
instantiates the actual graph with both contraction orders and uses
the same `Session.stepWith` transition rules as both original backends.
[ScheduleCost](../formal/GPT/ScheduleCost.lean) counts the changed
kernels and checks the packed offsets. The proof of an identical
command trace operates on the stated mathematical graph. C checks
the finite arithmetic assumptions and exact observations on fixed runs.

## M15–22 and O21–28

The 400 earlier declarations and 127 additions are audited together.
Use these three indexes for the exact theorem, dependency, assumption
and executable checks at each new boundary.

| Module | Audited declarations | Scope |
| --- | ---: | --- |
| [Combined](combined.md) | 35 | Physical addresses, mixed heads and maps, logits, derivatives, cache and trajectory |
| [Refinement](refinement.md) | 29 | Interval intersection, corner products, fixed-point range, parity, rounding, exact cells and refusal assumptions |
| [Lifetime, LifetimeCache, LifetimeAudit](lifetime.md) | 63 | Epoch arithmetic, traces and persistence, aligned controls, frozen coordinates, interventions, counts and live storage |

A trace theorem requires the corresponding graph, operands, observation
rules and shared admission decisions. It gives equality for any finite
accepted history under those hypotheses. The concrete paired tests
check these premises at specific windows. A typed image theorem starts
after parsing and compatibility validation. A cost bound over a list
of samples requires that all relevant live allocations were counted.
The trust boundary includes C and compiler arithmetic, the digest
provider, the public runtime and system measurements.
