# Qualification control protocol

A registration comparison makes three separate decisions. The statistical
checks test inference on known distributions. The physical controls test
whether a particular host can discriminate changes in real work. The
registration campaign compares two Mesh builds on the selected fixtures.
Only the last decision can establish performance preservation.

## Acceptance and evidence

The standard and release plans require both control checks and the power
design check to pass before the first registration pair. A diagnostic can
continue after a completed control failure. It cannot qualify a build.
A control-only run never earns a registration pass.

Use the [campaign build instructions](regression.md#freeze-the-comparison)
and add `--controls-only` to the Python command, or `CONTROLS_ONLY=1` to
Make. A control-only campaign can use the same directory for both builds.
Use a fresh directory for the actual qualification. The controls in that
campaign run under the same plan as its registration measurements.

The `mesh.qualification.v3` report separates the following records.

| Field | Interpretation |
| --- | --- |
| `controls` | Fixed-seed simulations of noisy pairs, family coverage, A/A and boundary errors, and sensitivity to known effects |
| `control_power` | Exact fixed-look power calculations and the design criterion |
| `native_controls` | All 35 physical cells, with ordered attempts, exclusions, timing intervals and host observations |
| `measurement_gate` | Independent outcomes for simulation, power and physical checks, plus the count of pending cells |
| `policies` | Registration decisions, only after measurement begins |

A scheduling stop leaves pending cells. Resume the original command with
`--resume`. A completed failed check cannot be resampled by resuming.
Inspect the host and workload before any new experiment, and retain
earlier failures. Older campaigns lack the frozen v3 control design.
Use them as historical evidence, without pooling their timings into v3.

## Statistical checks

The deterministic tests exhaust the 35 cells at all four sample sizes,
including corrupt receipts, incorrect unit counts and invalid schedules.
The separately seeded simulation in [inference.py](inference.py) uses
256 trials of eight simulated fixtures with 32, 64 and 128 pairs.
Family noncoverage, A/A false improvement and false boundary decisions
must each be at most 5%. At the last simulated look at least 90% of
observations must be preserved at 0%, 5% and 10% and classified as
regressions at 20%, 30% and 50%. These checks exercise the estimator
independently of processor behaviour.

## Physical design

One cell combines one kernel and one injected workload. The kernels cover
dependent integer arithmetic, block copies, allocation and release, sparse
polynomial products and dense numerical iteration. They are synthetic
sensitivity probes. Their timings cannot substitute for a Mesh measurement.
Each cell compares a baseline with 0%, 5%, 10%, 15%, 20%, 30% or 50%
additional units of the same work. An increase in units does not guarantee
a proportional increase in elapsed time.

A single process runs all pairs for a cell at one look. It calibrates a
baseline multiple of 20 units, checks independent reference checksums,
warms each arm, and alternates the pair order. Each pair contains three
timed batches per arm. An AB pair runs AB, BA, AB and the next pair
reverses those orders. One observation is the ratio of candidate to baseline
median batch duration. Repeated batches within a pair are not extra pairs.
Short-range pairing reduces drift but does not eliminate autocorrelation.
The interval and power claims assume independent, representative pair ratios
with a stable median.

| Look | Pairs | Target per baseline batch | Rank of lower endpoint | Pairs strictly above 1.15 needed for regression |
| --- | ---: | ---: | ---: | ---: |
| Diagnostic | 32 | 1 ms | 6 | 27 |
| Standard | 64 | 5 ms | 18 | 47 |
| Precise | 128 | 10 ms | 44 | 85 |
| Extended | 256 | 20 ms | 100 | 157 |

The diagnostic plan starts at diagnostic. Standard and release begin at
standard. An eligible but unresolved cell alone advances to the next row,
with fresh measurements. The family always reserves all four looks, even
when one is skipped. The sorted ratios at ranks `r` and `n+1-r` bound the
median. The exact binomial tail through `r-1` cannot exceed
`0.05 / (2 × 35 × 4)`. This controls the physical family's error budget
separately from the registration family.

* At 0%, the interval must include 1 with upper endpoint below 1.15.
* At 5% and 10%, the expected classification is preserved.
* At 15%, an informative inconclusive interval includes 1.15 and excludes
  both neighbouring ratios 1.10 and 1.20. A wider overlapping interval
  needs more evidence.
* At 20%, 30% and 50%, the lower endpoint must exceed 1.15.

A decisive unexpected result fails the cell. An unresolved final look
remains inconclusive. Neither outcome permits qualification. The controller
cannot discard a completed eligible look based on its observed ratio.

## Sensitivity and limits

Let `p` be the probability that a pair falls strictly above the regression
threshold. For one fixed look the detection probability is the binomial
upper tail starting at `n-r+1`. The corresponding calculation applies to
ratios below the margin. At the design assumption `p = 0.65`, the extended
look must reach at least 90% power. Its calculated value is about 90.2%.
This concerns one fixed look. It gives neither the probability of reaching
that look nor the probability of passing the entire campaign. In particular,
20% extra work does not imply any particular value of `p`.

## Host checks and reproduction

The same [host guard](regression.md#host-controls-and-failure-handling)
covers calibration, warmup and timed work. Only measured intervals contribute
to the sibling overlap calculation. Each attempt retains its raw measurements,
monotonic sidecar, monitor record and decision. Reported minimum, median and
maximum frequencies describe timed sample intervals where available.
Frequencies do not rescale observations. Inspect missing readings, CPU load,
sibling overlap and control drift together. An environmental rejection can
consume a bounded retry. Malformed evidence or native errors invalidate the
campaign. The journal verifies the saved attempts on resume.

The historical `benchmark-controls` target still runs the original
single-kernel experiment for comparison with earlier evidence. Its output
cannot satisfy this protocol.
