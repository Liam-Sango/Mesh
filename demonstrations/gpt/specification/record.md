# G5 specification record

The [checkpoint interoperability results](#g5-r6--checkpoint-interoperability)
cover the ordinary Shakespeare model, two independent training runs,
paired inference, eight more updates through Mesh and dense recovery.

**G5 met its specification objective.** The C references trained,
saved, restored and ran Expanded and Combined while retaining the
**4,194,304× coefficient reduction per expanded attention operator**.
The paired runs preserved each model's learning and predictions through
the tested transitions. See [same-model preservation](#same-model-preservation)
and the separate [Standard GPT comparison](#standard-gpt-comparison).

The original independent review returned **ready** on 2026-12-31.
The schedule extension, GR5 corrections and G5-P review below identify
the later checks and reviewed revisions. This documentation clarification
follows the G5-P10 decision at `19535c2`. It retains the same proofs,
fixtures, captured results and numerical thresholds. Application work
awaits owner approval.

## Revision and requirement index

Use Liam-Sango/Mesh development base
`37b870197e37f82d3a81585c7834bb6e4ed55122` and G0 framework
`901a2f9951897fe2abc451be94e1ccdb9ab973e4` at demonstrations/framework.
The library sources and public headers agree at these revisions. Mesh
1.0.0 static Release, all built-ins, v1 work. Use the GPT order agreed
by the owner. The earlier application brief labels GPT G3. Its functional
requirements, model comparison and operator ratio apply here. Record the
immutable specification commit in a subsequent decision entry to avoid
identifying a file by a revision that includes its own hash.

| Requirements | Authoritative definition and checks | State |
| --- | --- | --- |
| F01–28 | [Observable requirements](product.md) and [inverse operation, cost and case mapping](operations.md), including engineering-only O19 | Mathematical cases checked. Application planned |
| M01–14 | [Mathematics](mathematics.md), [proof dependencies](proofs.md) and E1 | Algebra and stated conditional bounds passed |
| MESH-1–6, H1–7, R1–7 | [Execution map](specialists.md), [additional contracts](routes.md) and E2–10 | Passed, including required adverse behavior |
| GPT-T01–27 | [Tests and expected observations](verification.md), E1–10 | Deterministic checks passed. Comparative outcomes below |
| C01–07 | [Formulas](operations.md), E1–10 | Scoped counts supported. Measured claims separate |
| A01–05 engineering | [Handoff](architecture.md) | Specified. Production checks planned |
| GPT-A01–07 | [Application protocol](verification.md) | Planned. No qualification yet |

## G5-P0–10 · Practical study · 2027-01-02

This extension starts from the reviewed Stage G snapshot
`759c3e289d38853651f1e28925f6244c017f474d`. The C and Lean sources
and both local inputs are pinned at
`d830cada6bdf002e0e3d9aea84c97e9ff6275fec`. The original test cases,
negative results and application gates remain in force. The current
manifest and E1 supersede the earlier files of those names.

| Additional obligations | Evidence | Decision |
| --- | --- | --- |
| F29–36, O21–28, M15–22, C08–15, H8–9, MESH-6 | [Product](product.md), [operation crosswalk](operations.md), [public execution](specialists.md) and [proof indexes](proofs.md) | Supported on the stated graph, assumptions and cases |
| E1 | [Lean build](evidence/build.txt) and [trust report](evidence/axioms.txt) | 74 jobs. All 527 named declarations checked. 16 free of axioms, 13 use propext, 35 additionally use Quot.sound, 463 also use Classical.choice |
| E11 · T28–35 | [Offline study](evidence/practice.txt) | Paired training, validation, resume, generation and required refusals passed. Standard comparisons reported separately |
| E12 · T28,32–34 | [External study](evidence/shakespeare.txt) | Full data identity and split, one complete batch per model and weights-only inference passed |
| A01–05 engineering, GPT-A08–12 | [Image formats and API](architecture.md), [fixed campaign](practice.md) | Specified. The long training campaign, its learning curves and application performance measurements remain planned |

### Reproduction and resource boundary

Follow the [README](../README.md) and use the full [P0 source and
digests](practice.md). The [manifest](evidence/SHA256SUMS) has 20
entries. Use the original Linux CPU and compiler profile below and
OpenSSL libcrypto 3.5.5. The [resource capture](evidence/resources-practice.txt)
gives clean build and audit, offline pairs, batch and restore, then
external batch and restore in order. Use one low-priority pinned worker.
The times include contention and serve only to check the CPU envelope.
Use the Makefile for a transient handoff. For separate reproduction
build `make -s -C reference ../build/reference/practice`, then run
these from the project root with a fresh private temporary directory.

```sh
set -eu
p=$(mktemp -d)
exe=build/reference/practice
timed() {
    /usr/bin/time -o "$p/time" -a -f "$1 elapsed_s=%e cpu_s=%U+%S peak_KiB=%M status=%x" "$exe" "$@"
}
timed pairs datasets/scene.txt > "$p/pairs"
timed batch datasets/scene.txt "$p/offline" > "$p/batch"
timed restore "$p/offline" > "$p/restore"
timed batch datasets/scene.txt "$p/full" build/shakespeare.txt > "$p/external"
timed restore "$p/full" > "$p/restart"
cmp "$p/full" "$p/offline"
cmp "$p/restore" "$p/restart"
cat "$p/pairs" "$p/batch" "$p/restore" | cmp - specification/evidence/practice.txt
cat "$p/external" "$p/restart" | cmp - specification/evidence/shakespeare.txt
sha256sum "$p/full"
cat "$p/time"
```

Keep or dispose of the scratch files locally. The 4,006,512-byte
pair of weights-only images had SHA-256
`c14f7bebcae38fd7422cb57644b4d12ba1852edf1b59f489f78321a33899c6f0`
for **both** inputs. Only the declared split and derived training
position fields differed in the batch reports. They share the actual
first batch and held-out prompt. Each restart received just the image
pair. No training arrays or corpus are required to generate from them.

| Reference process | Mesh emitted bytes | Highest tracked live bytes per context | Maximum process RSS, KiB |
| --- | ---: | ---: | ---: |
| Pairs | 17,837,362 | 343,851 | 76,628 |
| Batch | 204,525,546 | 1,613,842 | 75,940 |
| Restore | 153,675,732 | 2,796,340 | 89,376 |

Sum emission across contexts in a process, take peak resident memory
over that process, and keep process boundaries visible. This is the
cost of the reference including its checks. The two processes exchange
files. Splitting them isolates the generator and keeps each invocation
within the predeclared output budget. Neither count is a total-session
memory reduction. All returned to their registered baseline. The nine
guide targets were rerun with GCC and passed the GR5 comparisons below.
Clang 21.1.8 also reproduced the E11 pairs text byte for byte.

### Same-model preservation

For each model, conventional evaluation expands that model's own
operators. Both routes learn in the same factor coordinates. The
[history proofs](lifetime.md) extend equality to any finite sequence
under the stated numerical, graph and admission assumptions. The C
checks below establish agreement over the executed comparisons.

* Four short updates crossed two pass boundaries. Every changed store,
  boundary and output probability row matched. Each window's final-row
  logits and specialised attention, accumulated gradient, loss and each
  committed optimizer state agreed with the explicit route. The paired
  readout controls additionally compare every row's logits. Generation
  after resume agreed under both policies. Greedy Expanded produced
  five identical bytes. Combined had three adjacent repeats out of four.
  The matching continuations preserve this repetition. The test does
  not identify its cause.
* At 256 positions, four windows contributed 131,584 Expanded scores
  or 1,184,256 Combined scores plus 491,520 Combined map outputs.
  One and eight wider certificates respectively were needed. The
  separate midpoint tests exercised all three exact routes. Each
  attention factor received a nonzero gradient. The compact engines
  reported zero explicit lifts. After training, fresh inference emitted
  byte 105 or 101 respectively and the shifted prefix matched a fresh
  evaluation. This longer case checks recomputation. The short paired
  cases supply the conventional comparison for Combined.
* Each accepted update retains 1,024 coefficients per operator,
  equivalent to 4,294,967,296 logical entries. Nine such operators give
  9,216 versus 38,654,705,664. The exact **4,194,304×** coefficient
  ratio holds on both models. See [C08](combined.md) and
  [refinement costs](refinement.md) before interpreting this ratio.

### Standard GPT comparison

The [E11 control](evidence/practice.txt) used seed 17, two single-window
updates of four targets each and **four held-out targets**. For each
variant, [measure](../reference/interventions.c) checked the loss,
logits and probabilities of every held-out row against that variant's
explicit evaluation. Independently trained Standard scored 5.6126311199
nats per byte. All loss columns below use nats per byte. The reference
computes the difference before rounding each value for display.

| Model | Held-out loss | Mesh minus own explicit evaluation | Model minus Standard | Excess ≤ 0.02 |
| --- | ---: | ---: | ---: | --- |
| Expanded | 5.6126687645 | 0 | +0.0000376447 | Yes |
| Combined | 5.6607725627 | 0 | +0.0481414428 | No |

Combined's explicit and compact calculations produced the same loss.
Both exceeded the margin against Standard. The difference therefore
belongs to this comparison between trained models. The separate
[guide pilot](#decisions-by-claim) covers Structured R=2.

**Factor contribution.** Resetting or freezing the attention factors
slightly increased loss in Expanded and slightly reduced it in Combined.
Both models used their factors. This short experiment shows influence
and leaves the longer-term benefit to the learning study.

### Application measurements

The 8,192-step address walk checked the boundaries of the windows
covering 8,388,608 targets. Training for that horizon, measuring the
resulting learning curves and comparing whole-process resource use
belong to [A08–12](practice.md). The operator coefficient ratio alone
does not quantify whole-model speed or peak memory.

## GR5 · Corrections to the reference · 2027-01-02

The G5 specification author addressed three blocking findings from
`6a651cfbe7f21d2ecd98d6236577bf18cd40ece5`. See [proofs](proofs.md)
for the new correspondence lemmas, [verification](verification.md) for
the cases and [operations](operations.md) for both schedules' costs.
The independent decision belongs to the subsequent review record.

| Finding | Former behavior | Required result and author evidence |
| --- | --- | --- |
| GR5-1 · M04, O08 | Adding log partition to a large shift before subtracting the target could make a uniform predictor appear to have zero loss. | Subtract the target first. T12 checks ±2⁶⁰ and zero on both backends including recomputation. All gave 8 bits per byte, perplexity 256 and no crossing of the four-nat threshold. |
| GR5-2 · M01, O01 | Per-window admission could start a batch without enough targets for every window. | T15 verifies refusal before any write at cursor 4894 for two windows of length three. Starting one byte earlier commits once to 4899 with the same loss, norm, stored scores and optimizer state on full tapes and replay. |
| GR5-3 · F20, O07 | Applying the Structured maps did not test their specified binary64 inspection image. | T09 compares both trained maps to dense renders, including 968 ordered requests and differences, duplicates and a separate rounding tie. Mesh selector intervals enclose the trained cells. The inspection image cannot replace a checkpoint. |

E1 and E2 below are the updated captures. Read earlier reviews and
timing tables against their own revisions. In particular, the historical
E5 and E6 time pairs and [process observations](evidence/resources.txt)
remain as captured before GR5. This correction does not repeat a learning
quality study or qualify application performance.

The [GR5 process capture](evidence/resources-gr5.txt) covers the nine
GCC reference commands below on one shared low-priority logical CPU.
Use `elapsed_s=%e cpu_s=%U+%S peak_KiB=%M status=%x` for each command.
The largest process used 403,620 KiB and 39.41 CPU seconds. Every
command exited successfully. The final E2 rerun includes the extra
cross-tape comparison at cursor 4893. The other commands do not invoke
that check. Compare E2–4 and E7–10 byte for byte, running E8 on the
retained inputs. For E5 and E6 remove only the numeric time values
following `_s=` on both sides before comparing. All these comparisons
passed. The original 16 digests at `759c3e2` include the corpus and
both generations of process measurements.

## Reproduction

Run the [README](../README.md) from an exported copy. Hashes in
[SHA256SUMS](evidence/SHA256SUMS) cover the immutable captured files and
input text. The candidate revision identifies source, build files and
specifications. Linux x86-64, Intel i7-1165G7, single low-priority pinned
worker, GCC 15.2.0, C11 -O2 -ffp-contract=off and warning flags in
[Makefile](../reference/Makefile). No accelerator. Time commands use
CLOCK_MONOTONIC. Run `make -s -C reference compile`, then from this
directory use `build/reference/network MODE datasets/guide.txt` for
check, pilot, practical, control, generate and schedules. Run `build/reference/operators` and
`build/reference/routes` directly. For statistics, pass the pilot,
practical and control captures in that order to `build/reference/summary`.
For the resource capture wrap each
executable separately with `/usr/bin/time -f 'elapsed_s=%e peak_KiB=%M status=%x'`.
For schedules add `cpu_s=%U+%S` after elapsed seconds.
The [process observations](evidence/resources.txt) cover the entire
named reference, including all backends in that process. Do not interpret
them as isolated application memory or per-route memory savings.
The host governor can pause computation. Elapsed time includes pauses.

| ID | Capture | Reproduction result |
| --- | --- | --- |
| E1 | [Clean build](evidence/build.txt) with duration suffixes removed and [trust report](evidence/axioms.txt) | Current build and trust report above. GR5 at `759c3e2` used 64 jobs and 400 public checks. Lean 4.36.0, Lake 5.0.0-src+611c117, permitted foundations only |
| E2 | [check](evidence/check.txt) | Standard, 4×4 and 4×16 Expanded and R=2 Structured. Independent ordinary scalar oracle passed. Full short tapes, stores, gradients, moments, three updates and two kinds of resume equal. Post-update inspection of 131,072 cells and 34 selector probes passed. GR5 added uniform loss, batch admission and 968 structured inspection requests with differences. Largest smooth directional discrepancy about 5.01e−8. All rank derivatives checked, 32 exact dyadic refinements |
| E3 | [scales](evidence/scales.txt) | n=2,4,8,16 and five-axis stress. Full flagship dot −96,875,520, host arbitrary-input bilinear result 146,975. W reports 106,624 bytes. Five-axis dot −968,755,200. No large W allocated |
| E4 | [routes](evidence/routes.txt) | Seven optional comparisons, exact results, binding recovery, growth and budget failures. See [costs and observed work](routes.md) |
| E5 | [pilot](evidence/pilot.txt), [overlap](evidence/pilot-overlap.txt) | Explicit 4,096-square time pair with 81 matched stores and three architectures × three seeds. Loss, decisions and complete paired states agree. Independent quality screen mixed |
| E6 | [practical](evidence/practical.txt), [overlap](evidence/practical-overlap.txt) | 65,536-feature model with 32 training positions, updated prompt and generation. All gradients, state and 33×256 decode logits and 1,089 stores agree. Loss 5.562138749, greedy bytes 69 69 hex |
| E7 | [control](evidence/control.txt) | Shared initialization control and 256-token context. 32,896 causal pairs in head zero. Largest selected logit error versus smooth recomputation 2.61e−11 or less |
| E8 | [statistics](evidence/statistics.txt) | All simulated gate decisions, censoring, paired ratio directions and calibration checks passed. Signed three-seed means reproduced within 2e−9 from printed values. The illustrative panel does not supply application data |
| E9 | [generate](evidence/generate.txt) | For every architecture, eight matched updates then two 64-byte continuations. All 73 rows, stores, bytes and final streams match within each same-model pair. Greedy repeats `e`. The sampled text is not coherent |
| E10 | [schedules](evidence/schedules.txt) | Three-way equality on both 256-position training cases and all short cases. 534,474 scheduled model stores including recomputation and feedback. Extra scalar replays certified. One binary64-only counterexample preserved |

Before GR5, Clang 21.1.8 built a copied reference against a separately copied
installed prefix. Check, scales, routes, statistics and generate matched
GCC stdout exactly. The same five GCC client targets passed -O1 -g -fsanitize=address,undefined
-fno-omit-frame-pointer with ASAN_OPTIONS=detect_leaks=0:halt_on_error=1
and UBSAN_OPTIONS=halt_on_error=1. These diagnostics cover the clients
with a Release library. They provide neither leak-sanitizer nor full
library instrumentation evidence. The explicit context baselines still
apply. No cross-platform application testing is implied.

## Decisions by claim

**Preservation.** For the same structured checkpoint, the graph proofs
cover arbitrary finite traces under the specified scalar and domain
premises. The references check actual interval certificates and require
equal shared finite state at the specified horizons. The selected free dense
edit violates a necessary condition for the model family. The application
must refuse such imports. No promise about a different optimizer or
unconstrained dense model follows.

**Storage and arithmetic.** C01 passes at the required boundary of
4,294,967,296 versus 1,024 coefficient slots. C02–06 are conditional on
the named schedules. At n=16 arbitrary mode sweeps count 4,194,304
forward and 8,388,608 reverse multiplies. Compact key payload per token
is 64 versus 65,536. The full tape and replay payloads are 92,160 and
27,520 bytes per position. CP map arithmetic loses at high rank. No
whole-process, optimizer or universal throughput reduction follows.

**Timing.** Derived from paired seconds in E5 and E6. Each entry gives
minimum, median and maximum conventional/Mesh elapsed ratios for six
measured pairs. Exclude only pair zero by [prior design](pilot.md).
The sum covers the two measured phases. It omits initialization, corpus
loading, report files and external verification. Pilot decode includes
prefill and byte selection. These are indicative CPU measurements.

| Case | Training | Decode | Combined |
| --- | ---: | ---: | ---: |
| n=8 explicit matrix | 15.23 / 16.45 / 17.78 | 34.41 / 42.76 / 44.11 | 21.58 / 24.01 / 25.07 |
| n=16 explicit features | 1.47 / 1.51 / 1.74 | 1.64 / 1.73 / 1.81 | 1.56 / 1.61 / 1.70 |
| n=8 with concurrent proof work | 15.79 / 16.67 / 24.70 | 18.08 / 43.37 / 44.92 | 16.79 / 24.26 / 26.18 |
| n=16 with concurrent proof work | 0.55 / 1.37 / 1.50 | 0.83 / 1.42 / 1.78 | 0.63 / 1.33 / 1.58 |

The first two rows include store capture on both sides. Comparison
is outside timing. They precede adding the separate `generate` command,
which shares the same training code. The concurrent rows predate
store tracing and are historical diagnostics only. The initial serial
runs at `fa56d2c` are superseded and retained in history.
Two contended full-width pairs were slower in total. The unpaired
hand-coded compact host diagnostic is faster than Mesh in the serial
full-width capture. This quantifies a remaining implementation cost.
The explicit matrix experiment measures repeated construction and
application and is not a substitute for the practical feature comparison.
The full application time, throughput and capacity gates remain unverified.

**Guide pilot against Standard.** In the fixed eight-target pilot the mean validation
excess over Standard was +0.002056381 nats/byte for Expanded, inside
the +0.02 screen. Structured R=2 produced +0.061564583 and **failed**
that screen. With common initial parameter rows and 128 held-out targets
the exploratory values were +0.000301478 and +0.011661135 respectively.
Both training and evaluation changes matter. This post hoc study does
not erase the failure or establish noninferiority. The comparison
against an independently trained ordinary model remains inconclusive
until GPT-A04. No coherent-language or quality-neutral architecture
claim is authorized.

## Findings and handoff

| Finding | Observed and disposition |
| --- | --- |
| G5-I01 | Checking exact endpoint equality on interval arithmetic failed. Test containment plus a width cap for unrounded integer probes. Keep mandatory common-cell certification for learned stores |
| G5-I02 | Exact-zero FFN cancellations straddled cells. Use the eighth-grid integer certificate only for the named sweep, retain the count, refuse unresolved learned cells |
| G5-I03 | Structured R=2 missed the margin against Standard in E5. E7 separates shared initialization and sample size. The full architecture comparison remains planned under A04 |
| G5-I04 | The activation-replay verification capture overlapped the proof build. Preserve all trials and document the additional isolated comparison |
| G5-I05 | Extra derivative budget and rank challenges refused as documented in R5 and R7. No fallback success credited |

## Original independent specification audit

Independent Astra, Extra High, returned **changes required** at
`fa56d2ce33015b4d66a7169065a7b887d3e246d6`. Clean export on the
same host with a copied installed prefix reproduced all 12 hashes,
333 public theorem reports, the six original C modes and all
deterministic observations. Combined reviewer medians were 23.42×
and 1.57×. The G5 integrator owns the corrections below. The original
decision is retained alongside the independent recheck below.

| Finding | Affected requirement and severity | Initial observation, required remedy and submitted evidence |
| --- | --- | --- |
| G5-R01 | F22–23 O18, blocking | No full decision algorithm or fixture. Prove signed comparisons, maximum panel, crossing, ordering and gate cases. T21, E1 and E8 add the decision family. Fix A02 and A04 actions, budgets and comparison scope |
| G5-R02 | F07–08,10,17 O05,16, blocking | A discarded score could change with unchanged softmax. Require explicit trace equality. T09 detects the single-key change. T16,19,22 cover training, replay and feedback. M13 specifies standalone verification |
| G5-R03 | F01–06,09–12 O01–04,08–09, blocking | Ordinary backend comparison shared the forward code. Require independent expectations. T12–13 and E2 check positions, targets, seeded slots, causal block recurrence, normalization and gradients. Check training counter transitions |
| G5-R04 | F07 O05, claim scope | Unproven implication of changed selected bytes. State dependency only. T09 measures nonzero gradients in every factor and changed objective in four single-block ablations |
| G5-R05 | F10,17 O08,13, numerical domain | Positive-weight assumption could fail on exponent underflow. Require rejection and no stream commit. M10 and T18 add tiny-temperature and extreme softmax cases |
| G5-R06 | F20–21 O06 C01,04, precision | Fixed-width byte examples could imply exact storage of arbitrary products. Separate count from rounded byte illustrations. M13 fixes export semantics. E1 proves the 93-bit example and selector identities. T09 checks the trained inspection output. Correct the historical decode median to 43.37 |

## Original decision and limits

On 2026-12-31 the independent Astra reviewer at Extra High rechecked
`03891e44a6dd5c9065eb870e942795e9415ba86a` against G0.
**Ready for specification handoff.** G5-R01 through G5-R06 closed.
The reviewer checked the corrected inspection pointer and mathematical
exclusion wording separately. No change to a proof, workload, reference
or capture followed that review before the original decision at `b57b4f9`.

The reviewer used a clean Git export with a copied installed Mesh
prefix on the same host. All 14 checksums, 56 build jobs and 349 public
theorem reports passed. All eight C targets succeeded. Six captures
matched byte for byte. The other two matched after excluding elapsed
fields. E8 also ran on the reviewer's new captures. E9 reproduced the
73 rows per case and final streams 17 and 414206545. The independent
role and clean build do not provide hardware or platform diversity.

| Reviewer conventional/Mesh elapsed ratios | Median training | Median decode | Combined minimum / median / maximum |
| --- | ---: | ---: | ---: |
| E5 explicit matrix | 16.77 | 43.40 | 23.92 / 24.48 / 24.78 |
| E6 explicit features | 1.48 | 1.75 | 1.54 / 1.57 / 1.64 |

The compact host diagnostic again ran faster. Its median combined
elapsed time divided by Mesh time was 0.578. The reviewer reproduced
the Structured quality failure. The decision covers the specification
and reference evidence only. Owner approval remains pending.

### What the ordinary training control measured

The three short E5 seed runs give the following descriptive results.
Use batch one with eight updates of eight tokens, then two top-eight
samples at temperature 0.8. Average the three held-out losses after
training. Report the median of 64 divided by training seconds and
the median of two divided by decoding seconds. Generation includes the eight-token prefill. These runs
measure different parameterizations with different initial draws. They
use a different workload from E6's single update of 32 tokens, 32-token
prompt and two greedy bytes. No same-function speedup follows from them.

| E5 architecture | Mean held-out nats/byte | Training tokens/s | Generated bytes/s |
| --- | ---: | ---: | ---: |
| Standard | 4.916193 | 244.08 | 172.14 |
| Expanded n=16 | 4.918249 | 190.17 | 94.99 |
| Structured R=2 | 4.977758 | 30.32 | 7.04 |

Both variants were slower than Standard here. E9's greedy continuations
collapse to one repeated byte on all three architectures. For each
variant the two evaluations reproduced the same continuation. GPT-A04
extends the architecture study. Application latency, throughput and
capacity have their own tests under GPT-A01–07.

## Schedule extension, 2027-01-01

The [M14 supplement](schedules.md) extends `b57b4f90ead2abaad45276ac7259e8372001a36f`.
E1 and the manifest cover the extended package. E2–9, their timing
fields and original resource rows retain the original measurements.
E10 adds a fresh process and a separate resource row. A copied
Clang 21.1.8 build reproduced E2–4 and E8–10 byte for byte. GCC
client sanitizer runs for the same six modes matched those captures
with the flags above plus `quarantine_size_mb=8` in ASAN_OPTIONS.
Use the README
and the unchanged host, library and compiler profile above. Include
the wider arithmetic requirements and the public v1 extension header.

| Finding | Impact and disposition |
| --- | --- |
| G5-X01, F07 O05,16,20 | Binary64 explicit features missed the correct store at (98,36) by one binary32 step on the new 256-position workload. E10 rejects the old result. Independent outward bounds, explicit wider features, built-ins and scheduled evaluation agree. The 32-position E6 evidence keeps its original boundary |
| G5-X02, F08 O07,16,20 | A coarse enclosure for learned factors straddled a binary32 boundary. E10 uses the M13 certified wider scalar replay. One built-in and three scheduled replays covered 192 and 576 terms respectively. The unresolved zero-centre probe remains a refusal at the coarse test |
| G5-X03, F12–19 O09–16,20 | E10 compares each gradient vector, both moments, weights and all replayed stores through training. After restoration each lane consumes the same feedback and finishes with identical stream state |
| G5-X04, F21,28 C07 | At 256 positions, nominal attention forward and reverse together save 2,367,488 products. The corresponding R=2 feed-forward saving is 7,077,888 products before interval and replay costs. Additional retained host arrays and repeated imports are charged separately |

Across the E10 model calls the largest outward tile width was below
4.18e−14. The largest upper bound on the distance between an exact
changed scalar and its binary32 store was below 5.96e−8. The maximum
uses both endpoints of the original interval even if it was refined.
It bounds a local store. The same-model observed difference at the
agreed stores and decisions was zero. The separate `certified` total
in the context footer counts direct single-cell helper successes,
including probes and both paths, excluding the wider replay routine.
The registered baseline increased by 3,064 bytes and returned to that
level before destruction. Process peak was 403,536 KiB, Mesh peak
2,348,674 bytes and cumulative emission 45,432,864 bytes, all within
the reference limits. The combined comparison provides no isolated
runtime measurement of MESH-6.

The [C07 conventional comparison](schedules.md) includes the cost of
forming every coefficient or feature in the two conventional witnesses.
The explicit dot count alone exceeds 120 times the guarded
multiplication bound for the attention subcalculation. For the
FFN it establishes a saving against the executed coefficient rebuild,
with no strict verdict against free preparation. Neither comparison
uses Standard GPT as a proxy for the same model.

## Independent schedule review

**Ready for G0 specification handoff, 2027-01-01.** A fresh Astra
reviewer at Extra High, with no authorship role, reviewed
`9b9ddc0af5c0ff5e40b091b8f85a323350acee1c` and the final proof
and specification delta at `4ee464cbad3446e61d5f2cfbd0ea19ddcc22bb65`.
The C and corpus trees are identical at both revisions. No blocking
findings remain. The owner decides on application work.

The reviewer used a clean Git export with a separately copied installed
Mesh prefix on the same host. All nine C targets passed. Seven matched
exactly. Pilot and practical matched after excluding only `train_s`,
`decode_s`, `sum_s` and `diagnostic_s`. Reanalysis reproduced the initial
R=2 quality screen failure. The independent E10 process peaked at
403,356 KiB. The final proof check covered all 15 hashes, a 62-job
Lake graph and 389 distinct public theorem reports, byte-identical to
E1 with only the permitted foundations. The reviewer independently
recounted C07, including both conventional methods and the limit on
the claim for prepared weights.

For an additional check the reviewer exported the actual initial
256-position forward inputs and output trace in a separate C harness.
Convert each point array to integer numerators over a common power of
two. Compute the four bilinear sums and their scaled product exactly.
Recompute each rectangular map in the opposite contraction order,
using the actual post-GELU inputs for the down map. Compare each exact
integer ratio to the two adjacent binary32 midpoints, including parity
at equality. All 32,896 scores, 98,304 up outputs and 24,576 down
outputs matched. The reviewer also independently reconstructed the
projections and factors at (98,36) from guide bytes and seed 17. The
exact score is inside the E10 enclosure and about 0.0012731 binary32
steps above the lower midpoint. The integrator independently checked
that edge and all 384 up outputs at position 27, including the refined
cell (15,15).

The temporary C and Python integer checks supplement the retained C and Lean
evidence. They cover those initial windows under the shared host
arithmetic profile. Later states use the recorded replay and equality
tests. The review supplies no platform diversity or verified compiler.
The longer comparison with Standard and application performance
qualification remain open.

## GR8 independent decision · 2027-01-02

**Ready** for the G5 specification at
`a05c49c3adc674290c9743fd35efbcdb9129d081`. Independent Astra at
Extra High checked a clean export on the same Linux x86-64 host with
static Mesh 1.0.0. All 16 digests, the normalized 64-job build and
the 400 Lean reports matched. All nine GCC 15.2 commands passed.
Seven matched byte for byte, including E8 on retained inputs. E5
and E6 matched after excluding only the numeric times.

The reviewer also used a separate C harness for these challenges.

| Finding | Independent recheck |
| --- | --- |
| GR5-1 | Nonuniform logits with gaps 0, 256 and 512 under both ±2⁶⁰ shifts kept the expected negative log probability for each target. |
| GR5-2 | Dense and compact paths with full tapes and replay refused 36 invalid cases without changes. At 4893 all four paths agreed on the transition to 4899, twelve scores, state, loss 5.58753391172419 and norm 11.5982700634779. |
| GR5-3 | Both map directions matched full renders at 368,640 addresses across ranks 1, 2, 4, 6 and 8. An odd-significand half-way case rounded up, complementing the retained tie at one. |

These findings are closed. The reviewer independently verified C01–07,
including the operator coefficient ratio and the separate working
storage boundary. The integrator also matched E2 with Clang 21.1.8
and a GCC ASan/UBSan client with leak detection off and uninstrumented
static Mesh. No new historical overlap runs or application measurements
were made. The failed R=2 quality screen remains part of the record.

## G5-P10 · Independent review · 2027-01-02

**Ready for owner review as a specification and executable reference.**
The reviewed candidate is
`c31e111b38e9d99876835e1db8e1a687db7bc18f`.
Reviewers were independent Astra agents at Extra High on the same
Linux x86-64 host, using the installed static Mesh 1.0.0 and common
arithmetic libraries. They did not author the work they reviewed.
A review on this shared system is not a cross-platform replication.

| Scope and finding | Correction and independent recheck |
| --- | --- |
| G5-P10-1 · T30, T35 | Gradient and final-state comparisons in the original control fit could conceal a wrong intermediate. The revised check observes stores and boundaries before commit. Changing an isolated first score in the oracle was detected even with singleton softmax |
| G5-P10-2 · T29, T32–33 | Separate the inference process from training. State which header checks belong to an importing caller and require new immutable storage. An independent clean export reproduced both E11 and E12, the identical image pair, both digests and exact held-out prefixes |
| G5-P10-3 · M16, M20, GPT-A10, A12 | Clarify outward scaling, the extra corpus hash pass, the window mean order, inclusive time target and calibration tie order. The authors updated the operation links and the reviewers rechecked the text |

The numerical reviewer independently checked the Combined and Refinement
proofs, 64 trust entries, E11 paired output and C08 counts. A separate
C++17 reverse-mode calculation on bytes 0,255,0,97 at seed `0xadf23751`
used the C initializer and checked all 499,520 coordinates. Maximum
absolute gradient difference on that window was $1.89\times10^{-15}$
(rounded). An exact rational probe of 282 broad-interval inputs gave
188 exact resolutions, 26 wider results and 68 expected refusals.
These supplementary checks do not attest every possible enclosure.

The lifecycle reviewer independently matched the 74-job build, 527
audit entries, 20 manifest entries and both current C captures from
clean sources. Additional probes checked both models' initialization
maps, frozen nonzero moments, ten invalid-image cases per family with
atomic recovery and a seed-29 continuation across restore. Both
specialist reviewers returned **ready**. These challenge probes were
temporary independent checks. The maintained acceptance fixtures are
[the mapped cases](verification.md). The integrator separately
verified the nine original guide regressions.

A third independent reviewer assessed the complete candidate against
G0 and returned **ready** with no blocking findings. This review
inspected the implementation and operation mapping and independently
recounted storage, emissions, hashes and audit entries. It relied on
the clean runs above for execution. The combined conclusion covers
P0–P10 at specification scope. Combined's adverse four-target
comparison with Standard remains recorded separately.
Neither the long campaign nor application implementation was authorized.

## G5-R6 · Checkpoint interoperability

**Scope.** [R0–R6](roundtrip.md) uses the existing proofs and the
ordinary NanoGPT attention graph. It tests the same learned weights
in two layouts. The first-block feed-forward pair has a shared
binary32 store after each projection. The independently trained
Standard control above, the Expanded score and the Combined model
are separate experiments.

| Evidence | Retained output | What was run |
| --- | --- | --- |
| E13 · T36 | [Training curve](evidence/roundtrip-training.txt) and [ordinary image](../datasets/shakespeare.dense) | Four passes, 15,652 AdamW updates from seed 17, 4,006,912 training targets and five validation reads of 111,360 targets each |
| E14 · T37–40 | [Offline round trip](evidence/roundtrip-quick.txt) | One 48-byte sample before and after an eight-target update. Each pair matched. All 73,728 reordered weights changed. |
| E15 · T37–40 | [Reserved suffix and complete samples](evidence/roundtrip-replay.txt) | Six 160-byte continuations and 1,024 validation targets per revision. Eight updates on 2,048 new targets. Separate process per reader and action. |

[Reproduction](../README.md#run-the-checkpoint-round-trip) uses the
[manifest](evidence/SHA256SUMS) and the [P0 corpus](practice.md).
E14 and E15 store the SHA-256 of raw stdout first. In the displayed
transcript a terminal space is written as `\x20` so editors preserve
the sample. The last line is external elapsed seconds, user and
system CPU seconds and peak KiB from GNU time. Exact comparisons use
the raw in-process values and file bytes. Machine times and resident
high-water marks vary.

### Dense training

| Pass | Cumulative targets | Training mean | Held-out mean |
| --- | ---: | ---: | ---: |
| Initialization | 0 | — | 5.533266 |
| 1 | 1,001,728 | 2.452117 | 2.382520 |
| 2 | 2,003,456 | 2.071518 | 1.963029 |
| 3 | 3,005,184 | 1.750974 | 1.820581 |
| 4 | 4,006,912 | 1.629963 | 1.763637 |

Loss is in nats per next byte. Training means combine successive
pre-update losses. Validation uses the frozen revision at each row.
The held-out improvement establishes learning on this split. Generated
text is still uneven. Greedy output often repeats short phrases.
Temperature sampling yields more variety and occasional speaker labels,
with many grammatical errors. The comparison preserves these behaviors.

### Paired observations

E15 generated **1,920 matched bytes** across the two revisions.
All 256 logits and probabilities agreed at every compared row.
The maximum observed absolute difference was zero for logits,
probabilities and window losses. The eight full gradients, norms,
weight vectors and both moment vectors matched byte for byte. All
eight updates clipped. Both file inversions were exact. The
conventional reader loaded the result without a Mesh dependency.

| Observation | Before adaptation | After adaptation |
| --- | ---: | ---: |
| Paired validation, nats per byte | 1.572630105382 | 1.576176131523 |
| Generated bytes matched | 960 / 960 | 960 / 960 |
| Dense file bytes | 1,973,032 | 1,973,032 |
| Mesh file bytes | 1,973,032 | 1,973,032 |

All 493,248 weights changed across the eight steps, including the
73,728 first-block map entries. On the same `ROMEO:` prefix the maximum
logit change across revisions was 1.92558000379 and the L1 distance
between the distributions was 0.0851024234104. The two routes preserved
the change. On the paired subset, adaptation **increased** held-out loss
by 0.003546 nats per byte. The subset has a different denominator from
the full training curve. The experiment demonstrates real adaptation and
preservation of its outcome. It establishes no benefit to held-out quality
from those extra steps.

The five Mesh jobs used 24 weight imports, 12,304 applications and
2,952,960 scalar evaluations. Of these, 2,952,954 stores certified
directly and six used wider refinement. The jobs emitted 47,247,360
bytes through Mesh. Each context returned to baseline. See the
[work and storage calculation](roundtrip.md#costs-and-limits).

| E15 job | Ordinary CPU seconds | Mesh CPU seconds |
| --- | ---: | ---: |
| Initial inference | 0.5599 | 109.3197 |
| Initial validation | 0.3401 | 114.6161 |
| Eight updates | 2.0219 | 217.7749 |
| Updated inference | 0.5975 | 108.0630 |
| Updated validation | 0.3462 | 105.6433 |
| Total in the five readers | 3.8656 | 655.4170 |

The largest observed reader RSS was 52,096 KiB for ordinary and
61,212 KiB for Mesh. The public interval route was slower and used
more resident memory here. It does more scalar work and issues one
public evaluation per cell. These timings include trace generation,
exclude separate conversion and comparison processes and do not
qualify production performance. The complete E15 invocation took
820.33 elapsed seconds on the shared host including scheduling pauses.
No resource claim from Expanded or Combined is transferred to this case.

### Independent checks and provenance

The training and review host was Linux x86-64 on an i7-1165G7. The
reference used GCC 15.2.0, C11, -O2, no fast math, -ffp-contract=off,
OpenBLAS 0.3.32 SkylakeX with one thread, libcrypto and the installed
Mesh 1.0.0 static Release library. Measurements include contention
and scheduling pauses. They are single observations. E13 used the
initial local training build, timed externally before the elapsed
column was added and the common AdamW loop was extracted. The
independent training build was exported from
`d4a58ad1a40ef0954b8ab788a1cff73009e38023`. The guarded consumer
build for E14–15 was `63ce8f776a9aa5abc456ddefdfc6e8bfba621222`.
The later file and range checks do not change the arithmetic for the
recorded finite training inputs.

Independent Astra reviewers at Extra High shared the machine, corpus
and installed libraries. They had no implementation role. The Lean
builds from clean exports matched all seven G0 and 527 GPT trust
entries under Lean 4.36.0. The [instantiation](roundtrip.md#r5--existing-proof-coverage-and-executable-checks)
distinguishes the general map theorem, fixed-axis graph and finite C checks.

| Finding or challenge | Resolution and independent recheck |
| --- | --- |
| R6-1 · d4a58ad · output aliases | An input named like a later output could be overwritten. The integrator added path checks at 63ce8f7. A reviewer verified all ten output hard-link pairs, twenty input and link cases, and direct reader paths. |
| R6-2 · d4a58ad · dense range | The integrator added an explicit finite and binary32 range check before narrowing the dense store. The reviewer tested both signs above range, both midpoint parities and surrounding cells in both directions. |
| R6-3 · arithmetic scope | Independent append versus full-batch BLAS calls differed in some logits by up to 8.88 × 10⁻¹⁶. The contract fixes batching on both routes. The difference precludes generalizing bitwise agreement to arbitrary partitions. |
| R6-4 · address and derivative checks | Independent basis tests covered 73,728 coefficients, all map parameter adjoints and 156,672 input adjoints. A separate C++ reverse-mode calculation checked all 493,248 trainable coordinates at initialization on two five-target windows. Maximum absolute error was 1.11 × 10⁻¹⁵. |
| R6-5 · existing coverage | The integrator reproduced the nine original guide jobs and both practice jobs. Only timing fields were excluded for pilot and practical. An additional GCC ASan/UBSan quick test on seed-17 initialization matched the original observations. The static Mesh library was uninstrumented. LeakSanitizer was unavailable under the process tracer. |

The [independent training log](evidence/roundtrip-independent.txt)
reproduced every printed loss and the entire ordinary checkpoint byte
for byte. The reviewer also reproduced the three E14 streams and all
image digests. A separate reviewer rebuilt the ordinary consumer and
independently checked the probabilities, sampling decisions, clipping,
AdamW state and checkpoint permutations using the full E15 traces
from that reader. All five trace hashes agreed with the public Mesh run.
These checks share a platform. They do not establish cross-BLAS equality.

**Decision.** T36–40 passed at fixed-reference scope. The application,
separate Standard comparison and performance gates retain their original
status. No change to the core library or existing proof package is required.

## Assignment

The owner authorized the G5 package only. Source, proofs and evidence
stay within `demonstrations/gpt`. This is local development work.
No application assignment, merge, publication or implementation
approval is recorded. After G1–G6
review and owner approval, one dedicated Astra implementation owner
at Extra High receives this exact package. A different independent
reviewer checks the candidate, all three build modes, parity,
performance, quality and contrary evidence. Return changes to model,
precision, comparison, dependency scope or library interfaces to the
owner for a separate decision. Later integration and presentation
require separate verification.
