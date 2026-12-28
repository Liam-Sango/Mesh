# Qualifying a change to registered implementations

Use the Linux campaign for a decision on prepared calls. The default scope
covers 394 registrations and 2,737 Mesh observations under each of v1, v2
guaranteed and v2 incremental. Each policy also captures 1,182 conventional
reference points. The decision concerns median throughput at these shapes.
It does not establish tail latency, application speedups or performance on
other inputs.

## Freeze the comparison

Build two independent directories with the same current harness, compiler,
flags and inputs. Link each to its intended library. Preserve the build logs,
source revisions and any local patches. The supplied build description is
a declaration. The collector also records executable hashes and the shared
library identity where applicable. Keep both builds unchanged throughout.
Use a quiet machine with stable power settings and ample free disk space.
Full campaigns can take hours and produce gigabytes of evidence.

```sh
make BUILD_DIR=build/candidate benchmark-reliability-test
make BUILD_DIR=build/candidate benchmark-qualify \
  BASELINE=build/base/benchmarks/mesh_benchmark \
  PLAN=release EVIDENCE=build/review-01
```

The baseline needs its own `mesh_benchmark`, pin executables and link record.
The candidate target builds these and `mesh_benchmark_controls`. With CMake
enable `MESH_BUILD_BENCHMARKS`, build the benchmark, `mesh_pin_benchmarks`
and `mesh_reliability_checks`, then use the Python command with the actual
paths. For a focused trial, for example, run

```sh
python3 benchmarks/registrations/qualification.py \
  --baseline build/base/benchmarks/mesh_benchmark \
  --candidate build/candidate/benchmarks/mesh_benchmark \
  --build 'cc -std=c11 -O2' --output build/focused-01 \
  --operation S08.add.sparse.v1 --models guaranteed --plan diagnostic
```

Use `--baseline-revision` and `--candidate-revision` to record the source
commits. An exact implementation ID or model subset limits the claim to
that selection. A same-directory A/A run is diagnostic only. A new output
directory is required. Archive unsuccessful attempts along with successes.

## Sampling and decisions

The plan freezes the selection, profiles, error budget and limits before
the first capture. Each profile uses discarded calibration followed by
seven timed batches per measurement. A clock-dependent floor can raise
the requested duration. Each pair supplies **one** candidate/baseline
ratio of per-call medians. The seven batches are internal repetitions.

| Profile | Minimum target | Iteration cap | Accepted pairs per look |
| --- | ---: | ---: | ---: |
| quick | 50 µs | 4,096 | 1 |
| standard | 1 ms | 131,072 | 24 |
| precise | 5 ms | 524,288 | 32 |
| release | 10 ms | 1,048,576 | 48 |

A diagnostic uses quick alone and cannot pass. Standard (the default)
uses standard then precise. Release adds the last look. Only unresolved
pins advance. Each look starts fresh, keeps every scheduled observation
and leaves previously resolved shapes untouched. Additional measurements
for those shapes may be present in the raw pin reports. To collect one
standalone report use `--registrations --timing-profile precise` or
`TIMING_PROFILE=precise` with `benchmark-registrations`.

The interval for the median paired ratio uses exact binomial order
statistics. Each tail receives 0.05 divided by twice the number of Mesh
observations across selected models and the number of planned looks.
The full release family has 8,211 observations and three looks. This
bounds family error at 5% assuming independent, representative pairs
with a common median for each comparison. Host drift or selection bias
can break that assumption. Do not repeat a campaign until it passes.

* Upper endpoint below 1 means improved. Otherwise an upper endpoint
  strictly below 1.15 means preserved within the slowdown margin.
* A lower endpoint strictly above 1.15 means regression.
* Touching or straddling 1.15, missing pairs, clock-limited observations
  or insufficient rank support leave the decision inconclusive.

## Host controls and failure handling

A single worker uses the selected logical CPU (`--cpu` or automatic
selection). Linux affinity, CPU ticks and sibling telemetry are required.
The idle gate reserves room for one worker and checks again immediately
before launch. The default host ceiling is 70%, adjustable downwards
with `--cpu-ceiling`. Sampling every 250 ms cannot prevent transient
load from other jobs. Contaminated captures are discarded, never paused
and resumed. Five control workloads check arithmetic, floating point,
memory copy, allocation and pointer chasing before and after each arm.
See [isolation.py](isolation.py) for thresholds and telemetry checks.

Alternate AB and BA, repeating the rejected order on retry. With at least
12 usable conventional timings, a median reference ratio (geometric midpoint for even counts) outside
[0.8, 1.25] also rejects the pair. Reference times never rescale Mesh.
Default limits are three extra attempts per group, 1,800 seconds per arm
and 86,400 seconds for starting new pairs. Override with `--retries`,
`--timeout` and `--seconds`. A started pair may finish after the budget.
A completed benchmark failure or inconsistent evidence invalidates the run.

The synthetic check exercises noisy simulated pairs. The native control
uses 64 alternating pairs per factor and a separately compiled dependent
integer loop. Expected outcomes for 0%, 5% and 10% extra work are preserved,
15% inconclusive, and 20%, 30% and 50% regression. Added work does not
guarantee identical elapsed-time ratios. A control mismatch blocks a pass.
Only interrupted controls without a verdict may retry. A completed control
failure stops a standard or release campaign before timing. Diagnostic runs
retain the failure and continue. Run `make benchmark-controls JSON=build/controls-01.json` for a standalone
experiment. Only the campaign wraps this experiment in host monitoring.

## Interpret the evidence

Read `plan.json`, `report.json`, the native report and host record, then
the per-attempt arm logs, reports, telemetry and `pair.json`. Interrupted
arms may have no report. Verify the policy counts, missing observations,
rejection reasons and control results before interpreting intervals.
A complete pass exits 0. Regression exits 1. Other outcomes including
invalid evidence, incomplete coverage and review required exit 2.

The collector checks stable fixture identities, oracle receipts, typed
input and result fingerprints, clocks and build identities. Fingerprints
are replay checks, not proofs of mathematical equality. Deterministic
resource changes require inspection even when timing improves. To approve
a verified transition, supply `--reviews reviews.json` with an object
mapping the exact change digest in `deterministic_changes` to a nonempty
rationale. Each key binds policy, pin, source, shape, field and both values.
Review cannot waive output mismatches or inconsistent counters. Single-call
deadline changes are listed separately and do not establish a throughput
regression.

## Archived comparisons

The historical command below remains available for diagnosis. Add
`--accounting-review` for a single fixed-look assessment of archived
reports. Supply at least four chronological pairs in alternating order.
It lacks the live host controls. Legacy evidence without typed
payloads and relaxed-width comparisons cannot qualify in that mode.

For the historical rule, capture at least two independent reports for each build. Use the same registration selection, fixed budgets, host and CPU affinity. Pair captures by their position on the command line.

```sh
python3 benchmarks/registrations/compare_pins.py \
  --baseline baseline-1.json baseline-2.json \
  --candidate candidate-1.json candidate-2.json \
  --json registration-comparison.json
```

The comparator validates each registration report and checks pin, source, fixture, reference, environment and clock identities. Each cohort must contain the same runner and benchmark binaries. Across cohorts, benchmark binary identities may differ. Both cohorts must use the same runner fingerprint. Reused capture timestamps and repeated sets of raw timing vectors are rejected.

By default every full shape must match. When reviewing a change to
coefficient bounds, use `--compare-widths` with captures made by a probe
that records `width_independent_shape`. The alternate fingerprint omits
only coefficient width bounds on results and operands. An upstream result
can become a downstream operand. Compare only fixtures with unchanged
generators, policies, requests and values. Neither fingerprint hashes
coefficient payloads.

When several observations share the alternate fingerprint in one source
and pin, the comparator retains the input widths to distinguish them.
Any remaining duplicates must match by full shape. Both widths and full shapes
must be stable within each build. Changes appear under `resource_changes`
as `input_widths`, `result_width` and `full_shape`. Each metric carries
`baseline_shape` and `candidate_shape` for looking up the original rows.

The historical comparator’s default slowdown threshold is 15 percent. Use `--min-slowdown-percent` to change it. Each paired observation uses the seven batch samples, their median and median absolute deviation, and the measured clock floor. A Mesh timing is a repeatable slowdown only if every pair independently supports a slowdown above the threshold after applying the uncertainty margin. Conventional reference timings are reported separately. The output also lists replay-counter changes, fixed-cap outcomes and changes in accounting or work and byte admission boundaries.

The command exits with 0 for a passing comparison, 1 for a repeatable Mesh slowdown, and 2 when the comparison is inconclusive or the inputs fail validation.

Keep generator definitions, verification methods and fixture inputs identical
between builds. Shape identifiers omit operand payloads. For v2 the comparator also matches
the operand fingerprint scheme and each recorded operand digest. Historical
null digests leave payload identity unresolved. Comparison version 2
captures require the checked three-level designs. The comparator rejects
reuse of either complete timing set independently. Storage and single-call
admission changes appear under `resource_changes`. A missed deadline does
not by itself qualify as a repeatable regression in calibrated batches.
