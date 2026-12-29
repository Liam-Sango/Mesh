# Numerical stress fixtures

Run from the source root with a C11 compiler and Python 3.10 or later. Use
the compiler and flags from your [benchmark build](../README.md) when reusing it.

```sh
make -j1 BUILD_DIR=build/perf CFLAGS='-O2 -std=c11 -Wall -Wextra -Wpedantic' \
  benchmark-stress JSON=build/perf/stress.json
```

For an existing executable, pass its path to `python3 benchmarks/run.py`
with `--binary`, `--stress` and `--json FILE`. The sweep checks full exact
rational answers for pinned and routed calls in three specialist families.

| Specialist | Fixtures | Independent check |
| --- | --- | --- |
| S84 | 8, 16 and 32 signed rational coefficients at interior points. Polynomial and alternating geometric series with coefficient error. | Forward Chebyshev recurrence and the geometric series' closed-form value. |
| S98 | 2, 4 and 8 signed steps through a coupled quadratic field. Positive steps for an affine field with initial uncertainty. | Closed-form integration of the triangular system. Closed forms for the repeated affine center and propagated radius. |
| S100 | Signed rational tables of 4, 8 and 16 entries. Deterministic tapes with 64, 128 and 256 complete draws and one tape just below the required draw count per size. | Exact replay mean, error, confidence field and draw count. The short tapes must return `guarantee` with the output and live resources intact. |

The tape is a deterministic fixture. Its reported confidence is checked as an
arithmetic result of the request under the supplied IID assumption. The replay
does not provide empirical evidence of independence or coverage.

The report preserves seven import and call intervals per path from fresh
contexts. Each round alternates which path runs first and verifies stable
answers and accounting across repetitions. Call intervals exclude setup and
answer decoding. Work charges cover the call and peak bytes include setup and
decoding. Each result includes a median, median absolute deviation and range
in nanoseconds. The shared ceiling is 2⁴⁰ work units and 32 MiB live storage.
The work ceiling accommodates S84's conservative bound on intermediate
rational widths for the largest geometric fixture.
