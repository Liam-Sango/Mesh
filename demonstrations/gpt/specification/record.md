# G5 specification record

**Mesh GPT, Stage G5.** Preserve the same learned function and training
trajectory through representation changes. Compare ordinary GPT quality
separately. Specification and fixed references only. Candidate submitted
for independent specification review. Owner decision and implementation
assignment pending.

## Revision and requirement index

Use Liam-Sango/Mesh development base
`37b870197e37f82d3a81585c7834bb6e4ed55122` and G0 framework
`9fee3df7ca249d49d946bb1910a9eede53f4ab1f` at demonstrations/framework.
The library sources and public headers agree at these revisions. Mesh
1.0.0 static Release, all built-ins, v1 work. Use the GPT order agreed
by the owner. The earlier application brief labels GPT G3. Its functional
requirements, model comparison and operator ratio apply here. Record the
immutable specification commit in a subsequent decision entry to avoid
identifying a file by a revision that includes its own hash.

| Requirements | Authoritative definition and checks | State |
| --- | --- | --- |
| F01–27 | [Observable requirements](product.md) and [inverse operation, cost and case mapping](operations.md), including engineering-only O19 | Mathematical cases checked. Application planned |
| M01–13 | [Mathematics](mathematics.md), [proof dependencies](proofs.md) and E1 | Algebra and stated conditional bounds passed |
| MESH-1–5, H1–6, R1–7 | [Execution map](specialists.md), [additional contracts](routes.md) and E2–7 | Passed, including required adverse behavior |
| GPT-T01–20 | [Tests and expected observations](verification.md), E1–7 | Deterministic checks passed. Comparative outcomes below |
| C01–06 | [Formulas](operations.md), E1–7 | Scoped counts supported. Measured claims separate |
| A01–05 engineering | [Handoff](architecture.md) | Specified. Production checks planned |
| GPT-A01–07 | [Application protocol](verification.md) | Planned. No qualification yet |

## Reproduction

Run the [README](../README.md) from an exported copy. Hashes in
[SHA256SUMS](evidence/SHA256SUMS) cover the immutable captured files and
input text. The candidate revision identifies source, build files and
specifications. Linux x86-64, Intel i7-1165G7, single low-priority pinned
worker, GCC 15.2.0, C11 -O2 -ffp-contract=off and warning flags in
[Makefile](../reference/Makefile). No accelerator. Time commands use
CLOCK_MONOTONIC. Run `make -s -C reference compile`, then from this
directory use `build/reference/network MODE datasets/guide.txt` for
check, pilot, practical and control. Run `build/reference/operators` and
`build/reference/routes` directly. For the resource capture wrap each
executable separately with `/usr/bin/time -f 'elapsed_s=%e peak_KiB=%M status=%x'`.
The [process observations](evidence/resources.txt) cover the entire
named reference, including all backends in that process. Do not interpret
them as isolated application memory or per-route memory savings.
The host governor can pause computation. Elapsed time includes pauses.

| ID | Capture | Reproduction result |
| --- | --- | --- |
| E1 | [Clean build](evidence/build.txt) with duration suffixes removed and [trust report](evidence/axioms.txt) | Fresh Lake build with 52 jobs in the build graph. Lean 4.36.0, Lake 5.0.0-src+611c117. All 333 public theorem checks, permitted foundations only |
| E2 | [check](evidence/check.txt) | Standard, 4×4 and 4×16 Expanded and R=2 Structured. Full short tapes, gradients, moments, three updates and two kinds of resume equal. Largest smooth directional discrepancy about 5.01e−8. All rank derivatives checked, 32 exact dyadic refinements |
| E3 | [scales](evidence/scales.txt) | n=2,4,8,16 and five-axis stress. Full flagship dot −96,875,520, host arbitrary-input bilinear result 146,975. W reports 106,624 bytes. Five-axis dot −968,755,200. No large W allocated |
| E4 | [routes](evidence/routes.txt) | Seven optional comparisons, exact results, binding recovery, growth and budget failures. See [costs and observed work](routes.md) |
| E5 | [pilot](evidence/pilot.txt), [overlap](evidence/pilot-overlap.txt) | Explicit 4,096-square time pair and three architectures × three seeds. Loss, decisions and complete paired states agree. Independent quality screen mixed |
| E6 | [practical](evidence/practical.txt), [overlap](evidence/practical-overlap.txt) | 65,536-feature model with 32 training positions, updated prompt and generation. All gradients, state and 33×256 decode logits agree. Loss 5.562138749, greedy bytes 69 69 hex |
| E7 | [control](evidence/control.txt) | Shared initialization control and 256-token context. 32,896 causal pairs in head zero. Largest selected logit error versus smooth recomputation 2.61e−11 or less |

Clang 21.1.8 built a copied reference against a separately copied
installed prefix. Check, scales and routes matched GCC stdout exactly.
The same three GCC client targets passed -O1 -g -fsanitize=address,undefined
-fno-omit-frame-pointer with ASAN_OPTIONS=detect_leaks=0:halt_on_error=1
and UBSAN_OPTIONS=halt_on_error=1. These diagnostics cover the clients
with a Release library. They provide neither leak-sanitizer nor full
library instrumentation evidence. The explicit context baselines still
apply. No cross-platform application testing is implied.

## Decisions by claim

**Preservation.** For the same structured checkpoint, the graph proofs
cover arbitrary finite traces under the specified scalar and domain
premises. The references check actual interval certificates and require
equal shared finite state at the specified horizons. A free dense
edit is refused as outside the model family. No promise about a
different optimizer or unconstrained dense model follows.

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
| n=8 explicit matrix | 14.77 / 16.44 / 16.79 | 41.36 / 42.48 / 43.56 | 22.19 / 24.05 / 24.22 |
| n=16 explicit features | 1.46 / 1.50 / 1.62 | 1.72 / 1.77 / 1.85 | 1.58 / 1.61 / 1.66 |
| n=8 with concurrent proof work | 15.79 / 16.67 / 24.70 | 18.08 / 43.38 / 44.92 | 16.79 / 24.26 / 26.18 |
| n=16 with concurrent proof work | 0.55 / 1.37 / 1.50 | 0.83 / 1.42 / 1.78 | 0.63 / 1.33 / 1.58 |

Two contended full-width pairs were slower in total. The unpaired
hand-coded compact host diagnostic is faster than Mesh in the serial
full-width capture. This quantifies a remaining implementation cost.
The explicit matrix experiment measures repeated construction and
application and is not a substitute for the practical feature comparison.
The full application time, throughput and capacity gates remain unverified.

**Learning quality.** In the fixed eight-target pilot the mean validation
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
| G5-I03 | The R=2 short quality screen failed. Retained in E5. E7 separates shared initialization and sample size. Full quality gate remains planned |
| G5-I04 | The activation-replay verification capture overlapped the proof build. Preserve all trials and document the additional isolated comparison |
| G5-I05 | Extra derivative budget and rank challenges refused as documented in R5 and R7. No fallback success credited |

The owner authorized the G5 package only. Source, proofs and evidence
stay within `demonstrations/gpt`. This is local development work.
A fresh independent Astra reviewer at Extra High must recheck this
snapshot and any corrections. No application assignment, merge,
publication or implementation approval is recorded. After G1–G6
review and owner approval, one dedicated Astra implementation owner
at Extra High receives this exact package. A different independent
reviewer checks the candidate, all three build modes, parity,
performance, quality and contrary evidence. Return changes to model,
precision, comparison, dependency scope or library interfaces to the
owner for a separate decision. Later integration and presentation
require separate verification.
