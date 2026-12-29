# Workflow benchmarks and numerical quality

Run from the source root with Python 3.10 or later and a C11 compiler for a
64-bit target. Use the compiler and flags from your [benchmark build](../README.md)
when reusing it.

```sh
make -j1 BUILD_DIR=build/perf CFLAGS='-O2 -std=c11 -Wall -Wextra -Wpedantic' \
  benchmark-workflows JSON=build/perf/workflows.json
```

To use another build, pass its executable to the Python runner.

```sh
python3 benchmarks/run.py --binary build/perf/benchmarks/mesh_benchmark --workflows --json build/perf/workflows.json
```

## Workflows

| Workflow | Scales | Mesh pipeline | Conventional reference |
| --- | --- | --- | --- |
| Reciprocal and multipoint evaluation | 4, 8, 16 coefficients and sample points | Prepare one S76 product tree. Compute an S77 reciprocal series, evaluate it at the tree's points and interpolate the samples with S76. Reuse the same tree across three denominator datasets. | Integer coefficient recurrence, Horner evaluation, and exact Newton divided differences. Precompute the point differences once and reuse them. |
| Certified sensitivity | 2, 3, 4 state variables | S97 proves an exact root in a box for a coupled quadratic system. S87 differentiates the regular branch through that root. A second S97 call computes a rational enclosure of the contraction image. | A dense exact interval Jacobian certificate at the same box midpoint followed by Gaussian elimination with partial pivoting. |

The coupled system uses `F[i](z, theta) = z[i]^2 + c[i] z[(i+1) mod n] - theta[i]` with coupling coefficients of ±1. Each box extends 1/4 to either side of its prescribed midpoint. The data changes signs of states and coupling coefficients and supplies distinct directional derivatives. The exact rational oracle checks both residuals, the contraction and invariance margins, and the output enclosure endpoints. The reciprocal oracle uses a truncated geometric series and direct point powers. Its quality check includes the residual of the reciprocal identity in the truncated polynomial ring.

Each scale compares a compiled graph, separately routed calls, and a conventional method with the same outputs. Each Mesh trial uses a fresh context, imports three shape-compatible datasets and prepares any fixed representation. The compiled method creates one graph and compiles it once. Each method runs the first dataset and then performs nine further calls that cycle through the three datasets. Separately routed calls use the same inputs and fixed representation. The report keeps phase samples for import, preparation, compilation, first run, repeated runs, and decoding.

Timing uses monotonic elapsed nanoseconds with seven trials and rotates the method order across trials. The reuse summaries divide the batch time by its call count. Each trial retains and decodes all ten results for validation outside execution timing. The report records median, median absolute deviation, and range for each phase. The amortization model adds median time to the first result and the median repeated-call cost for each subsequent result. Timed decoding is reported separately. A break-even count is an estimate under that model.

Mesh memory is context high-water memory including the declared caller input and scratch allowance. Reference memory describes the benchmark's caller fixture and working arrays. Mesh work units apply to the Mesh methods. Result payload bytes describe one dataset's output representations. The report includes a tighter compile budget probe and an invalid dataset that fails at a downstream guarantee check. Both probes verify that output slots, live bytes, and emitted bytes are preserved.

## Numerical observations

- S98 advances `x' = x` from `x(0) = 1` to the fixed time 1/4 with 1, 2, 4, and 8 steps. A rational exponential series with a geometric tail bound checks containment. The report records interval width, midpoint absolute error, and the observed refinement order in both.
- S100 estimates the mean of an equally weighted four-point population at 16, 64, and 256 draws using eight deterministic replay tapes. The report checks the exact sample mean on every tape and records absolute error against the analytical population mean, replay coverage, and the theoretical standard error for independent draws. The reported confidence requires fresh independent fair bits and a draw count fixed before observation. Replay coverage describes these fixed tapes.

The JSON includes the exact outputs, oracle checks and phase samples. A failed oracle or an incomplete grid prevents the report from being published.
