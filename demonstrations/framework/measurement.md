# Comparing application workloads

[Stage G](../README.md) · [Application contract](application.md) · [Review](review.md)

In `specification/verification.md`, define the experiment before choosing
results. A user should be able to tell which calculation ran, how its
answer was checked and what each number includes.

## Evidence due at specification review

Fill in the [operation inventory](operations.md) for the whole workflow
before assigning the application. Cost comparisons for individual
mathematical operations are due with the proofs and executable fixtures.
Separate each stage's one-time and repeated cost from those of the
complete workflow. State any fixed resource target and a failing case.
Use the full application later to measure matched elapsed time, process
memory, throughput and capacity under the rules below.

## Specify the workload

Define named cases with immutable input or generator revisions, seeds,
scale, structural parameters, actions in order, observation, precision,
tolerance, repetition count and resource limits. State the data source,
license, preprocessing, checksums and any permitted caches. Publish
reproducible small inputs even when the full dataset cannot be bundled.

| Case | Purpose |
| --- | --- |
| Reference | Check a small complete answer, intermediate values and a hand-derived result. |
| Quick | Run the real workflow on both backends within a stated default budget. Show the result and the measured differences, including losses. |
| Representative | Exercise a meaningful domain workload. Justify its scale and structure with domain data or an explicit model of the application. |
| Scaling | Vary logical size at fixed structure and structure at fixed size. Include a weak or broken structural assumption, and cover setup versus reuse if relevant. |
| Capacity | Under explicit limits, find the largest tested successful problem on each backend. Record every attempted point and mark untested ranges. |

One fixture may serve multiple purposes if all associated checks hold.
Specify which cases ship, which run only on request and which are needed
to support each claim. A large result cannot inherit correctness merely
from a smaller case. Define scalable independent checks, such as sampled
observations with a specified sampling rule, conservation identities or
residuals. Report their limits.

Use the same ordered sequence of sizes, size unit and input instances
for Mesh and the conventional baseline in a capacity comparison. Hold structure fixed or
declare how it scales with size. State the stopping rule in advance.
If a limit prevents a run, record why. A different plan may fit at a
larger size, so a refusal does not establish a maximum. If the tested
range ends in success, say that the limit was not reached.

## Choose the comparison

1. **Conventional baseline.** Name and justify the practical method a
   user would run for this task. Record version, layout, precision and
   tuning. Allow normal optimizations, including blocking, streaming
   and reuse. Justify any dense materialization. A theoretical dense
   size alone cannot establish how an implementation actually runs.
2. **Mesh application.** Run the same job using the public library.
   Record acquisition of the representation, the actual specialists,
   the largest intermediate, where compact evaluation ends and all
   reconstruction. Use this pair for performance and capacity decisions.
3. **Independent validation.** Check a direct calculation at feasible
   sizes and justify scalable checks above them. The conventional
   baseline can serve as the oracle when independently derived.
4. **Optional diagnostics.** A bespoke implementation of the same
   compact mathematics can isolate library overhead or cross-check
   results. Label it separately. Its timing and capacity do not decide
   acceptance. If the established conventional method itself exploits
   structure, preserve its normal behavior.

Match task, input information, quality, required output, hardware access,
thread budget, optimization policy, time and memory limits. Give both
sides access to the same available structure. If one starts with a
prepared representation, report an equivalent prepared comparison and
a separate end-to-end comparison from a common source. Include costs of
finding or fitting structure whenever the task requires it.

Apply the [preservation contract](preservation.md) first, including its
performance gates. Comparisons of different models at matched quality
are supplementary experiments only. Keep them outside the equivalence
and resource claims for the original calculation.

## Validate before interpreting performance

- For exact outputs, compare the specified mathematical values, including
  ordering, multiplicity and units. Check canonicalization separately.
- For approximate outputs, name the reference and its uncertainty, metric,
  aggregation and threshold. An example component rule is
  `abs(actual - reference) <= atol + rtol * abs(reference)`.
  Specify zero handling, non-finite results and any permitted exceptions.
  For enclosures check containment and width.
- For stochastic results, fix the comparison population, independent
  repetitions, seed handling, uncertainty measure and decision rule.
  Preserve the individual outcomes. Check restart and determinism only
  to the extent promised by the application.
- Record mismatch, refusal, exhausted budget, unsupported case, timeout,
  unattempted case and execution error separately. Never use an invalid
  result for a speed or savings claim. A refusal is evidence about that
  configuration, not a proof that the problem cannot fit.

## Measure the whole task

Use release builds with recorded flags and a monotonic elapsed-time clock.
Keep measurement overhead comparable. Separate verification and optional
diagnostics from timed work. Include production output work even if result
checking happens later.

| Quantity | Boundary |
| --- | --- |
| Logical size | Dimensions, state count or query cardinality with a defined unit. |
| Representation | Payload count times declared width or a variable-width calculation. Report metadata and indices separately. |
| Work | Symbolic arithmetic by operation class, including construction and reconstruction. State the cost per class or retain separate counts. |
| Elapsed time | Record input preparation, import, planning, execution, observation, writing required results and cleanup. Also time the complete run directly. |
| Application memory | Use an isolated fresh process per backend and an identified OS high-water measurement. State units, child process handling, shared pages and external device memory. |
| Mesh accounting | Use a fresh context for whole-context peaks. Record configured limits, policy, live and peak bytes, phase deltas in charged work and emitted bytes, and any refusal stage. |
| Capacity | Compare successful logical sizes at the same measured budget, quality and output. State enforcement and any sampling limitations. |

Mesh charges, admission bounds, observed context peaks, process memory and
coefficient counts measure different things. Never subtract two cumulative
peaks to infer a phase peak. Report unavailable measurements as unavailable.
See [resource measurement](../../docs/performance/resource-measurement.md)
and [workload methodology](../../docs/performance/methodology.md).

Record cold and prepared runs separately. For a reusable plan, model
total cost for *k* uses as setup plus the sum of all update, application
and output costs plus final cleanup. Include rebuilds. Compare at the same
*k* and report the first observed crossover, if any. A marginal correction
count cannot describe the whole solve.

For published timings, predeclare warmup, sample count, paired order
balanced between backends, cache policy, summary statistic, uncertainty
method, exclusion reasons and stop rule. Retain raw observations and
excluded trials. Record clock resolution and batch short work if necessary.
A quick run is indicative. If variation prevents a conclusion, report
uncertainty instead of selecting a favorable trial. A valid application
may have no demonstrated speed advantage. Application acceptance still
requires evidence of no degradation under the preservation contract.

## Report and reproduce

Lead with the largest verified job each method completed under the
same limits and state which useful observations it returned. Alongside
capacity, distinguish representation and operation counts from measured
whole-task time and process memory. For example, show an input payload,
the actual context peak and the cost of producing the requested output
as separate quantities. Include every tested scale and reason for a gap.

Produce a readable summary and a versioned machine-readable record.
Use one observation per workload, backend, phase and trial, joined by a
run identifier. The project specification must define field types, units,
required fields, unavailable values and how to reproduce the summary.

| Record | Minimum contents |
| --- | --- |
| Run | Revision and dependency IDs, environment, hardware, build commands and flags, linked Mesh version, case manifest, invocation and budget. |
| Observation | Backend requested and used, phase, trial order, resource method, raw values with units, status, result or durable reference, validation value and threshold. |
| Comparison | IDs of source observations or derivations, numerator and denominator, statistic, uncertainty, scope, assumptions and decision. |

Keep raw evidence immutable and identify it by digest. Store a portable
reproduction recipe and an index to retained evidence in the project.
Explain how to regenerate each table or chart without relying on an
author's local paths.

For a lower-is-better quantity, a reduction factor is conventional cost
divided by Mesh cost at the same boundary. For capacity, divide the
largest successful size tested with Mesh by the largest successful size
tested with the comparator. Label this as a ratio of tested sizes only.
Omit it if either side has no successful run. Require a positive
denominator for every ratio. Preserve
the raw numbers and units. Label each quantity **derived**, **measured**
or **projected**. A proposed target is a hypothesis until supported.

For example, 1,024 versus 16 stored coefficients at equal width supports
a derived 64× payload ratio. It says nothing about peak process memory
or runtime. If a conventional array would exceed the budget, give the
formula, mark the run unattempted and show agreement at a feasible size.
Never invent a time, an observed failure or an infinite speedup.

Only promote a claim after independent reproduction of its supporting
evidence. Include workload, comparator, scale, accuracy and exclusions
with the claim. A headline about an operator must name the operator.
An application headline needs application-level evidence.
