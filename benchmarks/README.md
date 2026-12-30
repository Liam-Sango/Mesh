# Specialist benchmarks

These development tools stay outside the installed C library. Run from the
source root with Python 3.10 or later and a C11 compiler. Use a fresh,
uninstrumented build directory when changing compiler flags so all methods
use the same optimization level. The [published benchmarking guide](https://liam-sango.github.io/Mesh/performance/benchmarking.html)
explains which reports to use for each measurement.

```sh
make -j1 BUILD_DIR=build/perf CFLAGS='-O2 -std=c11 -Wall -Wextra -Wpedantic' benchmark-quick
make -j1 BUILD_DIR=build/perf CFLAGS='-O2 -std=c11 -Wall -Wextra -Wpedantic' benchmark-full SPECIALIST=S15 JSON=build/perf/S15.json

cmake -S . -B build/perf-cmake -DCMAKE_BUILD_TYPE=Release -DMESH_BUILD_BENCHMARKS=ON
cmake --build build/perf-cmake --target mesh_benchmark -j1
python3 benchmarks/run.py --binary build/perf-cmake/mesh_benchmark --quick \
  --specialist S15 --json build/perf-cmake/S15.json
```

On a multi-configuration CMake generator, build with `--config Release`
and pass the executable in that configuration's directory.

Use `--quick` for one deterministic seed at each size or `--full` for three.
Both include additional fixed infeasibility cases. Add `--specialist S15` to
select one ID. The runner prints a table and writes JSON next to the binary
unless given `--json FILE`. A failed calculation or invalid report exits
with an error before writing results. Run on an idle host for timing studies.

## Reproduce the complete benchmark audit

From a clean checkout, use a fresh build directory. The following target
uses the same optimized static library for every ordinary capture. It runs
the full family grid, all pinned calls under v1 and both v2 policies,
and the public grid lifecycle under both v2 policies. It checks the
compiled registry, the memory-only trials and the two v2 debit streams.

```sh
export MESH_BENCH_REVISION="$(git rev-parse HEAD)" MESH_BENCH_DIRTY=0
make -j1 BUILD_DIR=build/release-bench CFLAGS='-O2 -std=c11 -Wall -Wextra -Wpedantic -Werror' benchmark-audit
```

Only set the revision and clean flag when they describe the compiled
sources. Omit them in an unversioned source archive. The target creates
`build/release-bench/audit/`. Choose a new `AUDIT_DIR` for a repeat run.
Existing evidence is never overwritten by this target. The final
`contracts.json` appears after both policies reconcile. Earlier files
are useful diagnostics if a run stops. Each complete registration capture
covers 100 specialist families and the shared core, with 394 registrations,
1,555 oracle observations and 1,182 grid comparisons in total. Each pin
has three grid comparisons. Fixed-budget refusals are recorded outcomes.
A missing comparison, a Mesh memory-only refusal or an incomplete aggregate
lifecycle fails the audit.
The [instrumented recount](registrations/README.md#recount-prepared-v2-calls)
is a separate build. Use the audit directory as its evidence directory.

For changes to the harness, run `benchmark-test` and
`benchmark-registration-test` with the same build directory and flags.
For performance claims, collect independent captures on an idle machine.
An audit on a busy machine checks correctness and coverage only.

## Choose the question first

| Question | Make target | JSON evidence |
| --- | --- | --- |
| What does a specific implementation cost on prepared inputs? | [`benchmark-registrations`](registrations/README.md) | All 394 pins, isolated timings, allocation and admission probes |
| Did the fixture and both controls give the expected answer? | `benchmark-quick`, `benchmark-full` | Cases, routes, resource ceilings and boundary checks |
| Which fixture exercises an implementation? | `benchmark-specialist SPECIALIST=S16 OPERATION=S16.grouped.sum.v1` | Selected case indices and full family evidence |
| What still completes under one fixed budget? | `benchmark-capacity WORK_CAP=10000 BYTE_CAP=8192` | Observed sizes, statuses and refusal stages |
| Where do the measured costs change order? | `benchmark-scaling` | Qualified timing curves and adjacent observed switches |
| Does compiling and retaining intermediates help? | `benchmark-workflows` or `benchmark-reuse` | Complete multi-specialist jobs and amortization |
| Are the validated outputs still useful at scale? | `benchmark-numerical`, `benchmark-stress` | Enclosures, exact checks and refusals |
| Can an interrupted campaign keep completed measurements? | [Grouped qualification](registrations/regression.md#grouping-and-recovery) | Resume with `RESUME=1` after a scheduling stop |
| How does SMT contention affect timing? | [`benchmark-interference`](registrations/regression.md#measure-sibling-interference) | Linux synthetic workload and duty-cycle study |
| Can this host distinguish controlled changes in work? | [Physical controls](registrations/physical-controls.md) | Run `benchmark-qualify` with `CONTROLS_ONLY=1` for a separate check |
| Did prepared calls stay within the slowdown margin? | [`benchmark-qualify`](registrations/regression.md) | Guarded paired measurements across all three accounting modes |
| Has a change regressed? | `benchmark-regression BASELINE="a1.json a2.json" CANDIDATE="b1.json b2.json"` | Paired comparisons and measurement limits |

Use `JSON=path` or `--json path` for a durable report. Choose a distinct
filename for each capture. The Python equivalents use `--quick`, `--full`,
`--operation`, `--capacity --work-cap N --byte-cap N`, `--scaling`,
`--workflows`, `--numerical` and `--stress`. Use `--precise` (Make
`PRECISE=1`) on the ordinary grids for calibrated samples. Scaling always
calibrates. Pass the actual compiler and flags through `MESH_BENCH_BUILD`
when launching Python directly. Run `make benchmark-test` to exercise the
reporting and failure paths.

### What counts as covered

All 100 specialist families are present. The [registration audit](inventory/README.md)
distinguishes measured kernels, parts of a pipeline, supporting operations,
contract checks and gaps in quick/full workloads. For any of the 394
registrations, use the [isolated suite](registrations/README.md) to time
the call itself. All 394 registrations have independently timed
references across three levels. Some vary context or fixed-width data. In quick/full mode, exact pin or operation filters identify
matching pipelines. An operation selection keeps its complete family alongside
`selection.rows` for verification. A pipeline measurement cannot isolate the
time spent in an individual call. An operation without a measured pipeline
is rejected. Use the reference methods and assumptions in `contracts` to
decide if the conventional calculation answers the question you care about.

### Capacity and scaling

Ordinary cases first establish a common successful comparison. Capacity runs
a separate work probe with the same requested work **and** byte cap for all
four paths at every full-grid point. Defaults are 1,000,000 work units and
1,048,576 bytes. The observation size is unchanged. In this mode the work
probe replaces the adjacent work decrement. Byte and output boundary probes
remain relative to the original calibration. Calibration, oracle construction
and timing use the ordinary ceilings. A fixed cap constrains an individual
attempt, never the whole process or its setup.

Inspect `reach` by seed, encoding and feasible/infeasible fixture, then follow
`case_index` to the calibrated case. Each fixed work probe carries raw Mesh
context snapshots in destruction order, including repeated trials where used.
A refusal can occur before context creation. Use the labelled statuses and
stages for attribution. Conventional methods use their declared accounting
bounds. A conservative refusal shows what that implementation admits under
the model. It cannot establish a lower bound on the cost of the mathematics.
Largest verified and first refused sizes describe only the sampled grid and
may appear out of order. Success at the final point leaves the limit open.

Scaling uses the full ordinary grid and reports observed changes between
adjacent retained measurements. Curves exclude phase sums, weaker results,
fixture shortcuts and measurements near the clock floor. Differences within
three times the sum of median absolute deviations are marked uncertain.
A switch is descriptive evidence for those two inputs. No extrapolation,
statistical confidence or guaranteed crossover is implied.

### Reproduction and maintenance

* [Timing and calibration](harness/timing.md) explains the seven raw observations,
  clock floor and phase timing. [Paired regression](reporting/regression.md)
  covers repeat runs and the exit codes.
* [Composed workflows](workflows/README.md) and [numerical stress](stress/README.md)
  have separate answer contracts and timing scopes.
* The report writer verifies the complete grid before replacing the requested
  file. `mesh.benchmark.v1` retains the case fields and adds `contracts`,
  `instrumentation` and `provenance`. Each raw metric uses the family ID,
  zero-based case row and normalized timing field name. Capture the library
  build separately when linking dynamically. A binary hash covers the executable.
* `baselines/dcc2989.json` freezes the original answers, formats, timing field
  membership and routes. Normal validation excludes machine-dependent resource
  values from the fingerprint. For the original Linux x86-64 build, run
  `python3 benchmarks/baselines/check.py quick.json full.json numerical.json`
  to include native work, memory, refusal and numerical evidence. Investigate
  any changed fingerprint against the old fixture and an independent oracle.
  Never regenerate expected evidence from an unreviewed candidate.

## Reading a report

Each ID in `specialists.def` selects one workload family. Paired IDs share
setup code and select separate operations. The C fixtures compare a pinned
call and normal routing against two conventional implementations on the
same input, requested result and per-case work and live-byte ceilings.
The ceilings are sized to admit the compared methods. The fixtures verify
answers and probe tighter limits. Work units follow `mesh.work.v1` and do
not measure elapsed time.

* `specialists.S15.cases` contains input dimensions, seed, output evidence,
  resource caps and measurements. `references` gives the two conventional
  methods in table order. `boundaries` keeps tighter-limit probes separate.
* Times are microseconds. Repeated measurements have a median, minimum and
  maximum over seven samples. Construction costs reported as numbers are
  single samples. `checked_trial` includes the fixture's setup and verification
  inside each trial. `job` measures the job directly. For `phases` the table
  sums phase medians, an estimate of job time. Compare within a case using
  the detailed fields. The table ranges span sizes and seeds.
* The table shows maximum routed live bytes. Mesh peaks use context accounting.
  Reference fields named `upper_bytes` or `bytes_upper` are bounds. A shared
  `reference_upper_bytes` applies to both methods. These figures exclude
  process overhead and may exclude caller-owned inputs. They cannot establish
  a process memory or universal speed advantage.

For the extended historical sweeps, run the C binary without arguments.
The [quick resource snapshot](../docs/benchmark-results.md) reports a
separate sweep. Historical excerpts and the full transcript checksum are in `results-linux-x86_64.txt`.
The JSON runner always measures the current binary.

## Inference workloads

S51–S55 use four, six and eight binary axes. The quick run uses overlapping
pair factors in a chain. Full mode adds two trees whose factors all share
the first axis. One arranges the bags in a star, the other in a binary tree.
The seed also selects the weights, so a timing difference between seeds
cannot be attributed to tree shape alone.

For S51 the two references check parent connectivity and walk ancestor
paths, respectively. For S52–S55 they use a two-state recurrence and full
assignment enumeration. S53 conditions the first axis. S54 observes the
mass and a weighted statistic. S55 returns three ordered assignments.

S52 prepares messages once, then reads a total and the first and last bag
marginals. The report includes seven samples of setup and the combined
three-query phase, summarized as `setup_routed_us` and `queries_routed_us`
with the corresponding direct and work fields. Setup covers context
creation, import and message construction. Queries include decoding.
The complete trial already includes both phases and cleanup. The adjacent
output limit applies to all nine returned integers together.

## Compiled discrete workloads

S56–S60 use four, six and eight binary axes. S58 also runs ten axes
to exercise the growth of pair-table costs. Each trial includes import,
the pinned or routed operation sequence, decoding and cleanup. The
specialized calculation and an exhaustive oracle check the same result.

* S56 sums weighted assignments where at least one of the first
  `axes - seed` bits is set. The reference subtracts the all-zero prefix
  mass from the unrestricted product.
* S57 compiles a chain of constraints, each forbidding one adjacent pair,
  and counts paths through the resulting circuit. The reference keeps
  two counts, one for each value of the most recent bit.
* S58 counts the union of two power sets on the first and last
  `axes - seed` positions. The reference uses inclusion-exclusion.
* S59 prepares a sampler for a true circuit and draws one assignment.
  As for S52, setup includes the import and preparation. The query
  includes sampling and decoding the assignment and both bit counts.
  The references use the coordinate weights or sum the masses of all
  extensions of each prefix. Seed two uses fair bits. Seeds one and three
  use weights 1 and 2, so each two-bit attempt succeeds with probability
  3/4. The first stream forces one rejection per axis and the third forces
  none. `actual_bits` records this replay. The exact expectation for unbiased
  input bits is `expected_bits_numerator / expected_bits_denominator`.
  `expected_bits_upper` bounds that expectation. Rejection can run for
  arbitrarily many attempts.
* S60 sums a function of the first set bit in an `axes - seed` prefix.
  The reference multiplies each leaf by the number of free suffixes.

## Symmetry, moments, linear systems and transforms

These twenty jobs import the descriptors, perform the reduction and decode one
signed 64-bit result on every trial. The specialized references exploit known
fixture structure without validating an arbitrary descriptor. They show what
a caller with that extra knowledge can do. The explicit references use the
unreduced inputs. Both references include a conservative work and storage
bound. A tighter work or memory probe can reject a reference alone. Check
each status before attributing a refusal to Mesh.

| ID | Size and observation | Specialized and explicit references |
| --- | --- | --- |
| S61 | Binary words of length 4, 6 or 8, valued at squared zero count plus seed | Pascal row and labelled enumeration |
| S62 | Rotation on 4, 6 or 8 states, parity reward after one to three steps | Parity formula and full distribution updates |
| S63 | Rotation group on 4, 6 or 8 positions, two to four colours | Cycle counts from greatest common divisors and least rotations of every word |
| S64 | First coordinate after a shear basis change and singleton block solves | Triangular substitution and dense Cramer expansion |
| S65 | Two equal categories, total population equal to size times seed, sizes 4, 6 and 8 | Closed form for the second falling moment and enumeration of every omitted individual |
| S66 | Sum of squared later-neighbour counts on a star | Count the remaining clique and simulate fill in a dense adjacency matrix |
| S67 | First coordinate after symbolic analysis, sparse LDLᵀ and solve | Eliminate leaves directly and use dense Cramer expansion |
| S68 | First least-squares coordinate for an identity matrix with one row of ones appended | Rank-one normal equation formula and dense Givens QR |
| S69 | First CG coordinate for a symmetric system with one coupled pair | Binary64 CG and dense Givens QR |
| S70 | First GMRES coordinate for an upper triangular system | Triangular substitution and dense Givens QR |
| S71 | First coordinate from a dense pivoted fraction-free solve | Eliminate leaves directly and use dense Cramer expansion |
| S72 | Scalar boundary after condensation of independent leaves | Eliminate leaves directly and use dense Cramer expansion |
| S73 | Solve IX + X[1] = C for a constant column and read its last entry | Scalar division and explicit elimination |
| S74 | Infinity error bound for an iterate with its first coordinate zeroed | Closed form and dense residual and contraction calculation |
| S75 | End-to-end resistance of a path with n edges | Series addition and dense Givens QR after grounding one end |
| S76 | Evaluate a polynomial with n copies of the seed as coefficients at points 1 through n and read the first value | Sum at one and repeated Horner evaluation |
| S77 | Last coefficient of the reciprocal of 1 − seed·z modulo zⁿ | Geometric power and full coefficient recurrence |
| S78 | Central coefficient of the square of n copies of the negative seed | Constant-array formula and schoolbook multiplication |
| S79 | Last pure second derivative of the square of seed times the sum of d variables | Single product rule and explicit Hessian |
| S80 | Sample zero given three nonzero Haar coefficients | Direct ancestor formula and full synthesis |
| S81 | Rank-one rounding of diag(2s,s,0,…) with seed s and squared error s² | Diagonal tail and explicit residual |
| S82 | Apply two adjacent rank-one blocks to ones and read the last coordinate | Block contraction and dense multiplication |
| S83 | Measure the squared residual of a constant vector on the first coordinate axis | Energy formula and dense projector |
| S84 | Evaluate a Chebyshev sum at the right endpoint | Endpoint identity and direct recurrence |
| S85 | Propagate the error bound for a two-state system reduced to one coordinate | Closed form and dense defect recurrence |
| S86 | Apply the Hessian of the squared sum to a constant direction and read component zero | Direction sum and explicit Hessian |
| S87 | Differentiate zᵈ = θ at the unit root | Closed form and differentiated product |
| S88 | Verify the minimum of the squared norm with lower bounds | Closed form and dense objective at the supplied point |
| S89 | Maximize x + y under a square box and parallel inequality cuts | Tightest cut and integral lattice scan |
| S90 | Apply the proximal map of absolute value to each coordinate | Soft threshold and explicit piece candidates |
| S91 | Second moment of the sum of 2, 3 or 4 independent uniform 0/2 coordinates plus seed | Variance plus squared mean and explicit pushforward |
| S92 | Count derivations of a word of length 2, 4 or 8 | Catalan formula and explicit binary tree enumeration |
| S93 | Sum tree weights on a 3, 7 or 15 node comb | Root symmetry and all binary state assignments |
| S94 | Read the full mask of a constant table of 4, 8 or 16 cells | Constant times length and direct submask scan |
| S95 | Read the closing edge indicator on a 4, 8 or 12 edge cycle | Drop a lightest edge and exhaustive subset optimization |
| S96 | Integrate a separable polynomial over a product box | Separated moments and product grid |
| S97 | Certify the first coordinate of a diagonal affine system | Known inverse and dense preconditioned Jacobian check |
| S98 | Advance a constant derivative from zero | Closed form and repeated increments |
| S99 | Observe the convex hull of points (i,i²) along (seed,1) | Last point and full directional scan |
| S100 | Read the sample mean of a balanced replay of 8, 16 or 32 draws | Balanced average and explicit tape scan |

S64, S66, S67, S71 and S72 use dimension `size + 1`, where size is 2, 3 or 4. The
star has centre diagonal n + 1 for dimension n, leaf diagonals two and
unit couplings. The seed moves the centre behind zero, one or two leaves
in S66 and S67. S64 uses diagonal entries 2 through n + 1 with a unit entry
to the right of the first pivot. Loads come from multiplying by the vector whose
entry j is seed + j. The first solution coordinate must equal the seed.

The independent dense reference expands two small integer determinants.
Its factorial cost restricts it to these tiny checks. The direct leaf and
triangular formulas exploit the fixture structure and read only what the
first coordinate requires. Mesh includes matrix import and preparation,
one solve and coordinate extraction. These measurements do not quantify
factor reuse or predict performance against optimized sparse libraries.

S68–S70, S74 and S75 use n = 2, 3 or 4. S68 perturbs the load by
(−1, …, −1, 1), orthogonal to all columns. S69 uses twice the identity
with unit couplings between coordinates zero and one. Jacobi scaling is
uniform here. Mesh allows n iterations and 128-bit rational components.
The binary64 CG reference checks every true residual component within
1e-10 of zero. S70 retains only the upper coupling and runs one cycle
with restart length two and reorthogonalization. Its structured comparison
uses the triangular formula. S74 uses that same matrix with half the
identity as approximate inverse, giving contraction factor 1/2 and error
bound twice the seed. S75 uses conductance 1/seed on each edge.

For S68–S70 the compared scalar is coordinate zero, equal to the seed.
The references check the observed scalar to absolute tolerance 1e-10.
These small comparisons include Mesh report construction where applicable.
They do not compare entire certificates or measure convergence on large systems.

S84 uses 4, 8 and 16 equal coefficients at the mapped endpoint 1. S87
uses degrees 2, 4 and 8 and scales the parameter direction by the degree.
S96 uses 2, 3 or 4 axes. The tensor trapezoid rule is exact for this
multilinear family. S97 uses 1, 2 and 4 equations with identity Jacobian.
S98 advances by 1, 2 or 4 unit steps. These scalar observations compare
the selected coordinate. They do not measure the quality of nonzero-width
enclosures. The specialist tests check those separately.

S92 counts both lexical rules for every occurrence of the second token. S93
uses unit transitions and a seed-dependent final weight. S94 computes a
full transform before decoding one entry. S95 uses distinct cyclically shifted
weights. S100 uses a deterministic test tape with alternating bits. Its
references compare only the scalar mean. Timing includes the Mesh confidence
check and provides no evidence of statistical coverage.

S86, S88 and S90 use 2, 4 and 8 variables. S88 includes the full
optimality check, while its references evaluate the objective at a known
minimizer. S89 adds 1, 2 and 4 bounds of the form x + y ≤ k, with the
tightest equal to the seed. Their integral vertices make the lattice scan
exact for this family. S99 scans 4, 8 and 16 points and extracts the scalar
support. See the [optimization guide](../docs/mathematics/optimization.md)
for the certificate and input layouts.

S73 uses left orders 1, 2 and 4 and right order one, including both
spectral checks. S81 and S83 use dimensions 2, 4 and 8. S82 uses orders
8, 16 and 32. S85 uses 2, 4 and 8 steps. The observed bound grows by the
seed at every step even though the actual error stops growing after one
step. The [mathematical guide](../docs/mathematics/reduction.md) gives
input layouts and the limits of each certificate.

S76 and S77 use lengths 2, 4 and 8. The timed S76 call includes building
the tree once per observation. S78 and S80 use 8, 16 and 32 entries.
S78 includes both field transforms and signed reconstruction. S80 supplies
the sum n·seed and details n and 2 at labels 1 and n/2. S79 uses total order
two and d = 1, 2 or 3. These are small correctness and accounting workloads.
They do not establish where reuse or asymptotically faster kernels pay off.

## Adding a workload

Follow the [contributor guide](../CONTRIBUTING.md) when submitting a fixture
or harness change. Include the revision, compiler flags, report mode and
measurement scope when sharing results.

To add a specialist, place its equal-budget fixture in `specialists/`,
include it in `workloads.c` and add its ID, slug, function and variant in
`tools/specialists.json`. Refresh `specialists.def` from the repository root
with `python3 tools/mesh_inventory.py`. The inventory's `sweep` declares the
size field (`scale`), distinct `sizes` and expected `limits` for each case.
List `encodings` when the runner reports alternate representations. For fixed
infeasible cases, list one `infeasible_seeds` entry per size in size order.
The parser requires every seed, size and encoding combination exactly once,
with matching tighter probes. Maintain the route and reference entries in `inventory/`. Share setup via `support/` and conventional kernels via `references/`. Include at least two sizes,
independent reference checks and a tighter-limit probe. Verify quick, full
and isolated runs before interpreting the results.

## Validated calculation capacity sweep

Use the same benchmark executable with the development runner.

```sh
python3 benchmarks/run.py --binary build/perf/benchmarks/mesh_benchmark --validated-scale --json build/perf/validated.json
```

This separate `mesh.validated-scale.v1` report uses fresh contexts at the
default 100 million work units and at 2⁴⁴ units (capped at the platform
maximum). Both keep the 256 MiB live-byte ceiling. Each case doubles its
size from one through the listed maximum. The Python checker reconstructs
the complete grid and verifies every returned observation with rational
arithmetic, including repeated executions.

| Observation | Size | Variant 0 | Variant 1 |
| --- | --- | --- | --- |
| S84 endpoints at x = 1 | 1–256 coefficients | Unit polynomial coefficients | Geometric coefficients 2⁻ᵏ with zero centers and unit errors |
| S97 → S87 derivative | 1–32 degree d | Singleton at z = 1 | Center 1 with radius 1/(2d) |
| S96 integral bounds | 1–64 dimensions | One product of 2xᵢ | Two identical products |
| S97 first endpoint pair | 1–16 equations xᵢ = 1 | Identity preconditioner | Half the identity |
| S98 endpoints | 1–64 steps of 1/16 | x′ = 1 | x′ = x |

The S87 graph first proves zᵈ = 1 with M = 1/d and then differentiates
zᵈ = θ at θ = 1 along the unit direction. S98 starts at 1 with zero
initial uncertainty and box radius 4. A failed whole-step check is
inconclusive. The test checks the specified cubic method and its error
recurrence. Independent analytic trajectory checks live in the test suite.

Each row records whether planning admitted the graph, the first execution
status and the repeat status. A single cumulative budget covers input
import, graph construction, planning and both attempts. Setup time excludes
fixture construction. First and repeat execution share a compiled plan.
The first output stays live during the second attempt. A null execution
time denotes a skipped call. Times are single process CPU measurements in
microseconds, useful for diagnosis only. Charged work and peak bytes are
sampled before decoding. The fixture byte allowance covers the numeric
arrays and temporary entry descriptors. The payload byte count excludes
separately allocated numeric limbs. Payload bytes and coefficient bits
come from the first returned vector. The `values` list contains the sampled
coordinates in execution order. Decoding uses the remaining context budget
and must succeed for a report to be written. Compare these results separately from
the ordinary seven-sample quick and full reports.
