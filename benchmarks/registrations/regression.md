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
Full campaigns can take hours and produce gigabytes of evidence. Build
the baseline first from its source revision.

```sh
make -j1 BUILD_DIR=build/base CFLAGS='-O2 -std=c11' benchmark benchmark-pin-build
```

Run the remaining commands from the candidate revision. Keep both build
directories available at the paths shown. If using separate checkouts,
set `BASELINE` to the absolute path of the baseline executable.

```sh
make -j1 BUILD_DIR=build/candidate CFLAGS='-O2 -std=c11' benchmark-reliability-test
make -j1 BUILD_DIR=build/candidate CFLAGS='-O2 -std=c11' benchmark-qualify \
  BASELINE=build/base/benchmarks/mesh_benchmark \
  PLAN=release EVIDENCE=build/review-01
```

The baseline needs its own `mesh_benchmark`, pin executables and link record.
The candidate target builds these and `mesh_benchmark_paired_control` on Linux. With CMake
enable `MESH_BUILD_BENCHMARKS`, build `mesh_benchmark` and `mesh_pin_benchmarks`
for both revisions and `mesh_reliability_checks` for the candidate.
Substitute the actual executable paths and compiler flags in the Python
command. Single-configuration CMake normally puts these executables in
the build root. This focused trial uses the Make paths and default
floating-point flags.

```sh
python3 benchmarks/registrations/qualification.py \
  --baseline build/base/benchmarks/mesh_benchmark \
  --candidate build/candidate/benchmarks/mesh_benchmark \
  --build 'cc -O2 -std=c11 -fno-fast-math -ffp-contract=off -frounding-math' \
  --output build/focused-01 \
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

## Grouping and recovery

Each look sorts the pending implementation IDs, then divides them into
balanced groups of at most 32 registrations. A group is the unit of
collection and retry. Its two arms use exactly the same pins and profile.
The full default selection produces 13 groups per model on the first look.
The error budget still covers all 8,211 observations. Later looks can
regroup unresolved pins, with no pooling of pairs across profiles.

Use `--group-size N` (1 through 394) to trade capture duration against
process startup and control overhead. A group of one still runs the
relevant oracle and scale generators. To reproduce a group outside a
campaign, use `--registrations --pins PIN1 PIN2` with the registration
runner. Supply exact implementation IDs once each, without other selectors.

Each campaign uses a new directory. To continue a stopped campaign, repeat
the same command with `--resume`. The following example gives each invocation
a separate ten-minute scheduling budget for new work. Replay of completed
attempts precedes that budget.

```sh
make -j1 BUILD_DIR=build/candidate CFLAGS='-O2 -std=c11' benchmark-qualify \
  BASELINE=build/base/benchmarks/mesh_benchmark \
  EVIDENCE=build/review-02 GROUP_SIZE=16 SECONDS_LIMIT=600
make -j1 BUILD_DIR=build/candidate CFLAGS='-O2 -std=c11' benchmark-qualify \
  BASELINE=build/base/benchmarks/mesh_benchmark \
  EVIDENCE=build/review-02 GROUP_SIZE=16 SECONDS_LIMIT=600 RESUME=1
```

Keep the same Linux boot, CPU, build directories, benchmark sources, flags,
models, thresholds, review file contents and sampling plan. An exclusive lock
prevents concurrent collectors. The atomic `checkpoint.json` records the plan
digest, ordered evidence directories and one pending attempt. Preserve the
entire tree, including rejected evidence. The collector verifies file hashes,
replays the decisions from raw captures and continues the original alternating
sequence. A resume retains rejected attempts against the retry limit and
never replaces a completed verdict. An interrupted pair without complete
evidence can consume an attempt. Inconsistent evidence, including a finished
arm without host records, requires investigation. These checks detect
accidental changes and do not authenticate a hostile archive.

Keep the runner checkout's Git HEAD and dirty flag stable across captures.
Each arm records a boolean from `git status --porcelain`, which includes
untracked files. Put evidence and build outputs in an ignored directory
such as `build/` or outside the checkout. Creating untracked files,
committing or stashing between slices can cause an evidence mismatch even
when the library binaries match. Record the contents of local patches
separately.

## Host controls and failure handling

A single worker uses the selected logical CPU. Automatic selection observes
all eligible physical cores over five 250 ms intervals. Each core is ranked
by the median, mean and peak load of its busiest thread per interval.
The plan records the observations. Use `--cpu` to choose a permitted CPU
explicitly. Affinity alone does not reserve the other hardware thread.

Before launch the collector requires headroom for a full worker, checks
the target and sibling idle limits and repeats the check after the control
workloads. The default system ceiling is 70%, adjustable downwards with
`--cpu-ceiling`. An observed violation during an arm stops the process
group immediately. Sampling cannot prevent intervening spikes or control
unrelated processes. Captures are never suspended and resumed for timing.

Each registration arm writes a separate `.windows` file. Every line contains
the start and end in monotonic nanoseconds of a reported Mesh or conventional
batch. The timestamps come from the batch timer. Calibration, untimed
verification and unrelated generator work have no reported windows. The
collector matches durations to the seven raw samples per measurement.

The monitor intersects the windows with CPU sampling intervals. It estimates
sibling utilisation by weighting each interval's measured load by its timed
overlap. A sample can include both setup and execution. Attribution is limited
by the 250 ms sampling resolution. The following observations reject timing.

* Weighted sibling load above 20%, two consecutive timed intervals above
  20%, or any overlapping interval above 40%.
* More than ten percentage points of difference between paired sibling means.
* Missing required load data, malformed intervals or incomplete coverage.

These are conservative operating limits subject to experimental review.
Paired physical controls monitor their measured batch windows. Five
additional workloads check arithmetic, floating point, memory copy,
allocation and pointer chasing before and after each arm. See
[isolation.py](isolation.py) for drift thresholds.

Alternate AB and BA, repeating the rejected order on retry. With at least
12 usable conventional timings, a median reference ratio (geometric midpoint for even counts) outside
[0.8, 1.25] also rejects the pair. Reference times never rescale Mesh.
Default limits are three extra attempts per group and look, 1,800 seconds per arm
and 86,400 seconds for starting new pairs. Override with `--retries`,
`--timeout` and `--seconds`. A started pair may finish after the budget.
A completed benchmark failure or inconsistent evidence invalidates the run.

### Recovery after repeated interference

A group that exhausts its environmental retries can split into two balanced
subgroups for the outstanding pairs. Each pin inherits its accepted pairs and
continues AB/BA alternation from that count. Only the rejected or missing
measurements are repeated. Each child has the same retry allowance. At most
two levels of splitting are permitted. Setting `--retries 0` disables this
recovery. A group with at least four pins only splits when each child retains
at least four pins, preserving the 12-point reference drift check. Smaller
initial selections can still split down to one pin. Expiry of the scheduling
budget pauses the original sequence and never justifies a split.

Read the `recovery` tree for inherited, collected, rejected and outstanding
counts. The accepted count in a group summary is the minimum across its
descendants. Each fixture uses its own history. An unresolved fixture can
advance only according to the fixed sampling plan. Splitting never changes
the error budget, the sample target or the data used by an already completed
fixture.

### Controls before measurement

The [control protocol](physical-controls.md) defines the statistical power
target, physical workload matrix, fixed decision rules and host evidence.
Standard and release collection require all three checks to pass. A diagnostic
can continue after completed control failures, with an explicit failed gate.
A control-only check can finish with `controls_passed` without claiming a
registration result. Use a new evidence directory for version 3 campaigns.

## Interpret the evidence

Read `plan.json`, `report.json`, the per-cell control receipts and host records, then
the per-attempt arm logs, reports, telemetry and `pair.json`. Interrupted
arms may have no report. Verify the policy counts, missing observations,
rejection reasons and control results before interpreting intervals.
The Python collector exits 0 for a complete pass or a successful
controls-only run, 1 for a regression and 2 for other outcomes including
invalid evidence, incomplete coverage and required review. GNU Make
returns 2 for a failed recipe. Check `report.json` for the actual verdict.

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

For an example with exact reviewed transitions, see the [S44 accounting review](s44-review.md).

## Measure sibling interference

The Linux development workload pairs a target worker with a load generator
on the same physical core. It needs two permitted SMT threads. Run it
separately from qualification or builds. The start gate reserves two full
worker shares and the monitor stops the process group on an observed host
ceiling violation. Supply a fresh output filename for each experiment.

```sh
make -j1 BUILD_DIR=build/candidate CFLAGS='-O2 -std=c11' benchmark-interference \
  PROFILE=characterize JSON=build/sibling-study.json
```

Alternatively build `mesh_benchmark_interference` with CMake, then run
`python3 benchmarks/registrations/interference.py --binary PATH --json FILE`.
Use `--cpu` and `--sibling-cpu` for a specific permitted pair. The default
`smoke` profile checks the instrumentation once. `characterize` repeats
each cell 12 times and `full` repeats it 24 times with longer interventions.

Each repeat randomizes the 40 combinations of arithmetic, memory, allocation,
symbolic and numerical work with requested sibling duty cycles of 0, 5, 10,
20, 30, 50, 75 and 100 percent. Each cell has a quiet arm, a loaded arm and
a loaded arm with 30% additional work. Arm order rotates through all six
permutations. Each arm uses the mean duration of its completed timed batches
to capture short bursts of contention. Medians of the paired ratios summarize
the repeats. Inspect actual CPU time and window coverage. The study excludes
trials with a descheduled target, inadequate coverage or an unrealized duty.
The study reports realized duty, timing bias, variance, usable
trial counts and whether the extra work was distinguishable at the 15%
margin. Read the per-arm issues and actual duty before interpreting a cell.
A completed run may still have insufficient usable observations. An aborted
run retains available evidence and exits 2.

The workloads are synthetic. The report identifies candidates for further
host-specific study and never changes the qualification limits. Keep host
settings and the hardware topology with the report. Do not generalize a
single machine's results to all processors or Mesh operations.

## Verify group coverage

After `benchmark-audit`, use the same build and audit directory to run
`make benchmark-group-audit`. Set `BUILD_DIR`, `AUDIT_DIR` and `GROUP_SIZE`
when using nondefault locations or sizes. This replays all three accounting
modes in groups, matches the union of fixtures and reference points against
the full reports, and checks every raw duration against its timing window.
Single-call deadline classifications can vary. This functional check cannot
establish throughput preservation.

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
