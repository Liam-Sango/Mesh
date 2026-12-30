# Benchmark an implementation

The registration suite measures all 394 public implementation IDs, including
the three shared core operations. Each ID has its own pinned observations.
Use this suite to investigate a particular implementation, compare the same
call between builds, or inspect its work and memory requirements. For an
end-to-end application decision, also run the [family and workflow suites](../README.md).
The library and installed package contain no benchmark instrumentation.

## Build and select

Use a fresh optimized build and run from the repository root with a C11
compiler and Python 3.10 or later. These targets
compile separate executables for the independent oracle programs and the
additional scale grids. The initial build takes longer than an ordinary
family benchmark. Later captures can reuse the binaries.

```sh
make -j1 BUILD_DIR=build/pins CFLAGS='-std=c11 -O2 -Wall -Wextra -Wpedantic' benchmark-pin-build
python3 benchmarks/run.py --registrations --binary build/pins/benchmarks/mesh_benchmark \
  --json build/pins/all.json
python3 benchmarks/run.py --registrations --binary build/pins/benchmarks/mesh_benchmark \
  --operation count.add --work-cap 50000 --byte-cap 65536 --output-cap 65536 --time-cap-ns 100000 \
  --json build/pins/add.json
```

`--binary` locates the directory of the native executables. Registration
runs launch sibling `mesh_pin_*` programs. The family executable itself is
unnecessary for this mode. Use `--specialist S08` or `--specialist core` to
select an owner. `--operation` accepts a registered operation name or an
exact implementation ID such as `S08.add.left.v1`. Combining both filters
takes their intersection. The whole oracle program still executes to preserve
its assertions and cleanup. Only selected pins enter the report.

```sh
cmake -S . -B build/pins-cmake -DCMAKE_BUILD_TYPE=Release -DMESH_BUILD_BENCHMARKS=ON
cmake --build build/pins-cmake --target mesh_pin_checks -j1
python3 benchmarks/run.py --registrations --binary build/pins-cmake/mesh_benchmark \
  --json build/pins-cmake/all.json
```

CMake needs Python 3.10 or later for these targets. Use `mesh_pin_benchmarks` to build
without the checks. On multi-configuration generators select Release and
pass the executable path in the active configuration directory. Make also
offers `benchmark-registrations`, `benchmark-registration-test` and
`benchmark-registration-regression`. Supply the same compiler and optimization
settings whenever reusing a build. Use `JSON=...`, `SPECIALIST=...`,
`OPERATION=...`, `WORK_CAP=...`, `BYTE_CAP=...`, `OUTPUT_CAP=...` and `TIME_CAP_NS=...` as needed.

For several exact IDs, pass `--pins S08.add.sparse.v1 S08.compare.left.v1`
with `--registrations`. The list replaces the owner and operation selectors.
The [grouped qualification guide](regression.md#grouping-and-recovery)
covers resumable campaigns and verification of the combined inventory.

## What the report establishes

The runner invokes the [native probe](probe.md) and requires a successful
fixture process, an exact pin measurement and the expected independent
oracle receipt, including its ordered operand and result domains. A receipt
describes the fixture's correctness checks. Its check count is unrelated
to the number of timed samples. The original result goes to the independent
oracle. An additional untimed replay checks the output as far as its
representation permits. Read `comparison` for the actual verification scope.
Current v1 and v2 probes verify typed outputs and record operand and result
fingerprints outside timed batches. Older v1 files may record metadata-only
replay. See the [qualification procedure](regression.md) for evidence rules.

A `mesh.registration-benchmark.v2` report includes the following fields.

| Field | Meaning |
| --- | --- |
| `selection`, `budget` | Requested owner, operation and per-call caps |
| `binaries` | Native executable hashes and clock calibration per source |
| `registrations[pin].registration` | Compiled contract inventory entry, including the separate quick/full role |
| `registrations[pin].design` | Checked generator, scale class, axis, sizes, method and scope |
| `registrations[pin].sources` | Oracle receipts, observations and matched conventional records |
| `analysis.operations` | Operation name to selected implementations |
| `analysis.profiles[pin]` | Oracle work range, peak additional storage, fixed-limit outcomes, paired capacity and timing curve |
| `provenance` | Runner checkout, environment, invocation and any supplied build identity |

Calibration is always enabled. Both methods discard the calibration
batches and record seven new batches. Mesh timing includes the per-call
usage reset, the public call on prepared operands and result disposal.
Under v2 it also includes attaching and detaching the work ledger.
References can reuse prepared buffers and follow the scope in their design. Import, construction of the caller's
inputs, comparison against the oracle and measuring allocations are outside
the timed batches. Read the seven elapsed totals together with their batch
counts. A short call can remain near the clock floor. Follow the
[paired comparison procedure](regression.md) before drawing conclusions about
a change. The runner reads
`mesh_pin_link.txt` from the build directory and fingerprints the configured
shared library before and after collection. It also checks each fixture
executable before and after running it. Native subprocesses receive only
the fixture controls set for that invocation. Inherited `MESH_BENCH_*`
settings cannot silently select a case or switch on a refusal sweep. Avoid loader overrides that
substitute another library. Static builds include the code in each executable. Set
`MESH_BENCH_BUILD`, `MESH_BENCH_REVISION` and `MESH_BENCH_DIRTY` for known
compiler flags, full source revision and build-tree state (0 or 1).

### Capacity, memory and output

The runner defaults to 1,000,000 charged work units, 1,048,576 additional live
bytes and 1,048,576 emitted bytes per fixed attempt. The byte cap is added
to the observed baseline residency, which includes the original result that
the oracle will inspect. Subtract `baseline_live_bytes` from `peak_bytes` for
the incremental peak. Use `result.stored_bytes` for the returned object's
storage. Emitted bytes count API emissions, so returning an owned handle can
emit zero bytes. Allocation calls and work are measured separately from time.

Each observation records successful work and live-byte limits alongside
actual refusals one unit below, varying one limit at a time. A fixed attempt
applies all three limits together. The adjacent limits demonstrate that
boundary for the sampled inputs. A planner may conservatively admit less
than would fit based on the measured charge. No monotonic cost model is
assumed across distinct shapes or domains.

### Audit resource admission

Run the audit against a saved registration capture. Omit filters at capture
time to include every registration. Use the inventory check below to verify
that the capture is complete.

```sh
python3 benchmarks/registrations/resources.py build/pins/all.json \
  --json build/pins/resources.json --require-fit --require-complete
```

Use `--baseline old.json` to compare matching pin, source and shape keys.
`--require-complete` requires all 394 registrations, the expected number
of oracle observations for each pin (1,555 in total) and three paired
levels per registration. Mesh and reference lists must both follow the
generator order of small, medium and large.
With a baseline it also rejects missing, added or excluded fixture pairs.
If an estimate changes the reported coefficient width, inspect unmatched
shapes and use the paired timing comparator's `--compare-widths` option
for unambiguous width changes.

Each replay starts with prepared inputs and fresh work and emission counters.
The following trials run outside the timing samples.

| Trial | Work units | Live memory | Output |
| --- | ---: | --- | --- |
| `fixed` | Configured | Configured increment | Configured |
| `work_only` | Configured | Unrestricted | Unrestricted |
| `default_budget` | 100,000,000 | 256 MiB total | 16 MiB |
| `high_capacity` | 1,000,000,000 | 512 MiB total | 64 MiB |

The last two trials omit contexts already over the total live limit.
These trials change only the three listed limits. They exclude setup work
and do not simulate a full application session. The audit reports measured
statuses separately from projections based on individual limits. Historical
captures without these trials have projections only for the missing profiles.

For a successful v1 calibration, `work_units` includes `reserved_units`.
The difference is charged directly. `inner_units` counts debits within
reservations. The audit calls the balance `unspent_units`. It can cover
fixed loop costs and stays charged. The admission gap instead compares the
successful work threshold with the total charge. Neither quantity measures
elapsed time. The audit groups these observations by registration, specialist,
operation, source and scale.

Under v2 the consumed work is `direct_units + inner_units`. Each
reservation returns its unused balance. For a balanced, unsaturated
trial, `reserved_units = inner_units + released_units`. Never add the
reservation total to v2 consumption.

The audit validates the capture and checks that successful byte-boundary,
work-boundary and combined-budget replays reproduce the original allocation,
live, peak, emission and charged-work counters. It lists every observation
in descending order of the difference between the admission threshold and
the observed peak. Both byte counts exclude the prepared input residency.
A zero incremental peak leaves the ratio undefined. Use the pin, source and
shape together to locate the same observation in the full report.

| Memory outcome | Interpretation |
| --- | --- |
| `fits` | The memory-only trial executed under the selected incremental cap. |
| `admission_only_refusal` | The unrestricted peak fits, but the call needed a higher limit for admission. |
| `peak_exceeds_cap` | The unrestricted call's tracked peak already exceeds the cap. |

`--require-fit` writes the audit and exits with status 1 on either refusal
for the selected fixtures. Omit it when studying deliberately small limits.
`fixed_status` reflects the separate combined work, memory and emission trial.
An admission gap can include planner costs and conservative bounds for
different operands with the same metadata. Inspect absolute gaps alongside
ratios. Small scalar outputs can have large ratios even with modest scratch.

To interpret large gaps, start with the terms used by the relevant probe.
The following estimates can exceed the storage required by a particular
realization. A small observed allocation alone does not justify reducing
a bound.

| Registrations | What to inspect |
| --- | --- |
| S14 relation powers | The allowance for several full relation buffers during repeated squaring. |
| S18 conditioning and S49 slices | Maximum bond ranks and consecutive intermediate trains. The actual rank profile can be uneven. |
| S18 unit-mass expectation | Denominator growth across rational cores, including the two transfer vectors. |
| S19 composition and S49 projection | Per-coordinate visit bounds, retained bonds and workspace for contracting gaps. |
| S33 factor graph reductions | Maximum bucket size, factor slots and fixed workspace. Normalization and expectation reserve space for multiple reduction stages. |
| S50 ridge and loss | Conservative common workspace for rank-sized matrices and exact arithmetic, including the loss-only path. |
| S87 implicit derivatives | Denominator clearing, Jacobian minors and intermediate elimination widths. |

For a tighter estimate, establish which buffers coexist, which entries can
contribute to a single coefficient and how large unreduced arithmetic can
become. Verify the revised estimator with both pinned calls and reusable
plans, including cancellation, empty inputs and failure at the adjacent
budget. Keep worst-case shapes in the corpus even when typical usage falls
well below the estimate.

### Scaling and reference scope

The 25 grid programs cover all 394 registrations with **1,182 paired cases**.
The [comparison inventory](comparisons.json) records each method, axis,
three increasing sizes, scope and generator. Combine this with the
[registration inventory](../inventory/registrations.json) for the public
contract, arithmetic guarantee and independent oracle. The runner checks
both inventories against each capture. Version 2 requires these records
and separate capacity trials. Recapture version 1 reports before comparison.

| Grid documentation | Pins | Conventional calculation |
| --- | ---: | --- |
| [S08 counts and promotions](counts.md) | 23 | Dense signed limbs and exact fractions |
| [S49 fields](fields.md) | 21 | Explicit grid and query calculations |
| [S15 and S18 tensors](tensor_grid.md) | 22 | Row-major dense reductions and transformations |
| [Core, S20 and S21](linear_grid.md) | 12 | Dense vector and matrix arithmetic |
| [S23 and S24](spectral_grid.md) | 17 | Cube enumeration, neighbors and basis transforms |
| [S32 and S33](discrete_grid.md) | 14 | Assignment and factor calculations |
| [Six discrete grids](dsc_grids.md) | 81 | State enumeration, graph algorithms, inference and parsing |
| [Four linear and tensor grids](linx_grids.md) | 64 | Dense systems, matrices, tensor slices and optimization |
| [Four mathematical grids](mathx_grids.md) | 59 | Polynomial, derivative, arithmetic and enclosure methods |
| [Five application grids](application_grids.md) | 81 | Models, graphs, probability, signals, spatial and optimization problems |

Each level has one of four interpretations. The `input` class increases
mathematical input dimensions or representation size. The `workload` class
increases a query horizon or job length. The `context` class measures
access to prepared or surrounding data of increasing size. The
`fixed_width` class changes operand values or active entries in a fixed-size
representation. A repeated call on the same input is a throughput sample.
Only use dimensions relevant to the operation when discussing growth.

### Compare budgets

The ordinary `fixed` attempt tests all three Mesh-specific limits together.
A separate `memory_trial` tests a common additional byte ceiling. Mesh
executes with its live allocation limit, leaving work and emission unrestricted.
The reference checks its declared active result and workspace bytes before
dispatching a fresh computation. It can reuse prepared storage. A refused
reference records zero elapsed time and is excluded from completion ratios.
The unrestricted timing batches still run so a small limit cannot hide a
correctness failure.

`--time-cap-ns` sets the completion deadline for this single call on each
side. The default is 1,000,000 ns. The clock records late completion without
interrupting native execution. A star flags one or more single trials near
the clock floor. Repeat such cases before interpreting the deadline. A
deadline fit also requires byte admission. Read `grid.capacity` for each
method's largest observed fit and first miss. The earlier `largest_verified`
field concerns the combined Mesh limits. These summaries do not extrapolate
between sizes or assume that admission is monotone.

The memory comparison is a model of active data. Mesh measures allocator
charges including representation overhead. The C references declare
active result and scratch storage, excluding unused array capacity,
compiler temporaries and read-only prepared inputs. Neither number measures
process RSS. `reference_payload_over_mesh_peak` is null for zero incremental
Mesh peak. A ratio alone cannot establish a physical memory advantage.

### Interpret timing and preparation

`reference_ns_over_mesh_ns` divides calibrated median times. A value above
one means the reference took longer on the specified fixture. A question
mark indicates clock-limited samples. `lower_median` marks overlap within
three times the sum of the two median absolute deviations. A sampled lead
change records a reversal at adjacent measured levels, without estimating a
crossover between them. These are descriptive results. Some comparisons
produce equivalent dense observations, use special-case formulas or start
from cached tables. Read the scope and the grid-specific notes before
drawing conclusions about speed or numerical guarantees.

Enclosed grid outputs retain all checked endpoints in `enclosures`.
Each sample's `verification` gives the guarantee, interval count and
maximum width. Width includes variation already present in the inputs.
It is distinct from actual error and from excess width beyond a reference
enclosure. Exact results have no interval width.

Each grid executable reports `binaries[grid].phases` as pairs of call
count and total nanoseconds. The groups cover imports, direct reads
(exports, tuple extraction, integer and interval access), and unpinned
routed calls. They include setup and verification shared across the
executed fixtures. They exclude explicitly pinned helper calls and
conventional data generation. Filters may still execute other fixtures.
Do not allocate these aggregate costs to an individual pin. For complete
preparation and reuse costs use the family and `--workflows` runs. Use
`--stress` and `--numerical` for the separate numerical quality studies.

## Maintaining the inventory

Use the [contributor guide](../../CONTRIBUTING.md) when submitting fixture
or registration changes. Add the registration and an independent test receipt
first. Update
[the inventory](../inventory/README.md) and run
`python3 benchmarks/registrations/sources.py` to refresh `sources.list`.
When oracle shapes change, review the affected entries in
`oracle_counts.json` against the fixture source. Count distinct prepared
observations per pin, excluding the three grid calls. The complete
inventory check uses this independent list so a new observation for
one pin cannot mask lost coverage for another.
For a new comparative grid add a standalone source named `*_grid.c`, emit
one reference record and one `GRID_CAPACITY` trial per pin and scale,
map the supported owners in `report.py` and add the intended cases to
`comparisons.json`. Verify the pin count, scopes, dimensions and
active storage calculations. Check outputs with an independent method.
Update the integration inventory counts for new sources.
Run a fresh complete report and check it against the actual registry.

```sh
cmake --build build/pins-cmake --target mesh_registry_dump -j1
python3 benchmarks/inventory/catalogue.py --registry-dump build/pins-cmake/mesh_registry_dump \
  --registration-report build/pins-cmake/all.json
```

The inventory check rejects a filtered report as evidence of complete
coverage. The dedicated comparison
tests exercise selection, refusal, corruption and capture reuse.

## Experimental work accounting

The default capture uses v1. For v2, run both policies on the same build.
The prepared-call process obtains the original oracle under v1 and replays
the same handles with an isolated development ledger. It resets counters
between trials and restores the original context. Setup and verification
costs are outside the prepared call.

```sh
python3 -m benchmarks.registrations.work_contracts > build/pins/contracts.json
for policy in guaranteed incremental
do
    python3 benchmarks/run.py --registrations --work-policy "$policy" \
        --binary build/pins/benchmarks/mesh_benchmark --json "build/pins/$policy.json"
    python3 benchmarks/registrations/resources.py "build/pins/$policy.json" \
        --require-complete --json "build/pins/$policy-resources.json"
done
python3 benchmarks/registrations/lifecycle.py build/pins/benchmarks --json build/pins/life.json
python3 -m benchmarks.registrations.work_contracts --evidence build/pins > build/pins/observations.json
```

The separate lifecycle run repeats each scale grid using the public v2
creation API. It records cumulative usage across creation,
imports, calls, observation and teardown. A context may serve multiple
registrations, so attribute cumulative usage to the grid. If a supported
fixture stops early, the runner repeats each pin and scale in a fresh
process with the original inputs and required preparation. The report
retains the aggregate exit and records verified cases, dispatch refusals,
preparation refusals and oracle observation refusals. Isolated processes
have their own starting work balance. A refusal can end the fixture before
explicit context teardown, which is visible in its context counts.
`observations_complete` requires a verified result or classified refusal for
each case. The command fails on unverified cases. `complete` requires a
successful aggregate run with all three calls and balanced context teardown
for every registration in that fixture.

Use the standalone lifecycle inventory when platform limits prevent the
full prepared experiment. It requires all 394 registrations, three distinct
named scales, both policies and consistent call and refusal diagnostics.
The stricter `--evidence` join requires every public grid call to succeed.

```sh
python3 -m benchmarks.registrations.work_contracts --lifecycle build/pins/life.json > build/pins/attempts.json
```

In prepared reports, `work_admission.work_limit` is the adjacent passing
threshold for the pinned replay. `success.work_units` is consumption.
`largest_phase` tracks the largest accepted debit or indivisible kernel
reservation. `peak_reserved` includes the enclosing guaranteed reservation.
`released_units` excludes transfers between parent and child scopes.
Isolated work, memory and output trials preserve the reason for refusal.

A debit fingerprint identifies the sequence of charged amounts in the
instrumented trials. The timing pass omits this tracing. Equal amounts
alone cannot prove identical mathematical events. Current v2 captures use
the [typed operand traversal](probe.md). The reader retains historical
canonical exports, including null entries, for analysis of older builds.
Different encoding schemes cannot establish matching payloads.

The `capacity_witness` identifies the first root gate maximizing committed
work plus requested headroom. The runner checks the number of gates, the
failing phase, node, prefix charge and request against the independently
rerun one-short refusal and the incremental sweep where available. A gate
inside an existing reservation draws on its parent. Counting that request
again as additional root headroom would overstate the starting requirement.

Use `--accounting-review` with `compare_pins.py` for four or more
chronological pairs with alternating order (AB, BA, AB, BA). The threshold
is 15 percent. Keep each comparison within one model and policy. Clock
floor and unconfirmed slowdowns prevent a conclusive pass.

The evidence command joins each prepared case to its registration and
records the three application call deltas from the matching grid program.
It checks executable hashes, policy coverage, fixture identities, budgets
and context balances. For typed captures it also requires equal prepared
debit fingerprints, work totals, comparison counters and grid call charges
across policies. The two sets of measurements have different scopes.
Do not add their charges together. A matching shape with unavailable
operand exports leaves payload identity unverified.

### Incremental work refusal sweep

Use the incremental capture and exactly the same executables and library.
The sweep validates the capture before starting. Run it separately from
timing comparisons.

```sh
python3 benchmarks/registrations/phase_sweep.py build/pins/benchmarks \
    --baseline build/pins/incremental.json --cover-registrations \
    --json build/pins/refusals.json
```

The first pass repeats each selected call with a gate observer. It compares
the successful trial, operand evidence and both shape identifiers to the
prepared capture. For a fixed trace, the largest sum of committed work and
requested headroom must equal the passing threshold from the adjacent
budget trials. A mismatch fails verification. The observer is private to
the test executable. No public API changes a context limit after creation.

The default small-case limits are 4,096 charged units and 256 positive root
work gates. For each eligible case, replay once per gate. Preserve the
successful prefix and reduce available headroom to one unit short at that
gate alone. This reaches later gates even when an earlier phase needed more
capacity. A successful check requires the expected refusal, matching debit
prefix, unchanged output handle, no added emission, restored live storage,
balanced reservations and the correct phase and node. An earlier peak may
exceed the injected limit because the limit changes during this experiment.

With `--cover-registrations`, the driver also selects a representative of
each registration still missing a fully tested case. It minimizes gate count,
then charged work, then fixture program name. Each additional run uses that
case's two limits for that pin and program. Cases that fit those limits are
all tested. The report keeps supplemental counts separate to avoid counting
the same prepared inventory twice. A pin without a complete case fails this
mode. An unsupported representative above 4,096 gates remains uncovered.

The JSON keeps failed gate records, per-case counts, trace digests and the
registration coverage list. Adjust the limits with `--work-limit` and
`--gate-limit`. Filter by `--specialist` or `--operation` to investigate.
The observer sees direct debits, root reservations and definitive admission
checks. Speculative planner checks, nested proof overruns, setup, teardown
and unvisited branches need separate tests. An omitted debit creates no gate
for this observer. Independent source-level tariff review remains necessary.

### Recount prepared v2 calls

Keep the ordinary policy captures from the commands above. Build a
separate static fixture set using the same toolchain, architecture and
optimization flags. Prepare a fresh directory under the checkout's
`build/` tree. In a Git checkout the generator copies the working contents of
tracked files, including local edits. Newly created inputs must be tracked.
In a source archive it walks the same source directories. It inserts
observers into the isolated copy only.
The instrumentation requires the registration probe and is unsuitable
for installation, shared libraries or timing.

```sh
python3 benchmarks/registrations/price_build.py build/recount
make -C build/recount -j1 BUILD_DIR=out \
    CFLAGS='-std=c11 -O2 -Wall -Wextra -Wpedantic -Werror -include audit.h -DMESH_BENCH_RECOUNT' \
    benchmark-pin-build
python3 benchmarks/registrations/recount.py build/recount/out/benchmarks \
    --evidence build/pins --json build/pins/recount.json
```

For each policy the runner joins each oracle and grid observation to
its ordinary capture by source, pin, variant and shape. It checks operand
fingerprints, result metadata, successful trial counters, the first maximum
gate, ordered debit fingerprints and the multiset of oracle receipts. The
unrestricted replay compares the value with the original fixture output.
A v2 probe can tighten a numerical bound. Where supported, the first replay
establishes that bound and subsequent trials must return the same metadata.
Native payload comparison uses equivalent metadata on both sides after
those checks. Operand fingerprints retain the original metadata.

The verification build records accepted debits by C file and line, with
visit count, total and maximum debit. A separate stack reconstructs
delegations, debits and unused balances and requires zero outstanding
capacity on return. Its fixed limits are 128 active scopes and 512 distinct
sites per call. Exceeding either limit fails verification.

The `repriced` subtotal is the sum of the independently calculated prices
for observed integer products, shifts, long divisions, linear limb
operations and limb buffer passes. The separate `enrollment_units`
subtotal uses the independently constructed registry search tree. Each
prepared call must pay for the expected number of comparisons and right
edges at the two corresponding sites.

The `mesh.work-recount.v2` report separates the `structural` subtotal
from arithmetic and enrollment. The frozen `fixed_tariffs.tsv` records
the source path, original line, helper, price and JSON source context.
The original line is a review hint. The context contains the call's
zero-based offset and a sequence of nonblank lines. The generator
requires a unique match and checks the debit argument before writing
the copy. It tolerates unrelated line shifts. Review stale or ambiguous
matches against the caller before updating the schedule. The variable rules in
`price_build.py` and the specialist C observers in `observers.inc` derive expected amounts
from storage dimensions, metadata and runtime branches. They share some
inputs with the implementation. A changed tariff needs a fresh capture.
Do not regenerate the schedule from the build under test.

Each observer block starts with two or more consecutive nonblank source
lines marked `// before:` under its `// source:` path. The builder inserts
the C body immediately before the unique match, in the isolated copy only.
Keep the same conditional execution as the debit. Separate blocks with a
blank line. A changed or ambiguous context stops preparation.

Each accepted debit must have one observer, including zero-unit debits.
Only the two registry sites are priced offline. The runner rejects nonzero
`unrepriced`, unmatched visits, unbalanced prefixes, different ordinary binaries
or budgets, and mismatched prices or ordered debit fingerprints. Each registration includes its dispatch record, work-bound
notes and a witness for the largest observed admission requirement.
A skipped operation can escape both the debit and its observer. These
checks establish trace agreement on the prepared fixtures. They cannot
establish that every loop is billed or that a maximum holds for unseen inputs.
