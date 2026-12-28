# Algebra, calculus, arithmetic and numerical comparison grids

These four executables pair each exact registration ID with an independent C
calculation at three input sizes. A grid imports the inputs with the public API,
calls the pinned operation, and checks its output against the reference before
timing the reference in calibrated batches. Reference samples start from
decoded C operands and end with the mathematical result. Preparation, encoding,
result inspection, and comparison stay outside the reference samples.

`reference_bytes` is the algorithmic data footprint in bytes for one call. It
includes the active scalar or array answer and the reference's coefficient
buffers or maintained working state. It excludes read-only operands, fixture
storage, unused caller-owned answer capacity, loop bookkeeping, ABI overhead,
and scratch introduced by the compiler. It measures fixed-width C
representations chosen for the fixture ranges. Consequently, it is separate from
Mesh's allocator counters and can remain constant as work increases.

| Grid | Owners | Sweep and C comparison |
| --- | --- | --- |
| `mathx_diff_grid` | S07, S45, S46, S86, S87 | 2, 4, 8 groups or independent coordinates. Expand repeated product factors through degree one, evaluate the explicit expression and its derivatives, form the Hessian-vector product, and differentiate the positive branch of the triangular implicit system. |
| `mathx_cert_grid` | S43, S84, S96, S97, S98 | Use 2, 4, 6 box coordinates, 3, 6, 10 Chebyshev coefficients, 1, 2, 3 quadrature dimensions, 2, 3, 4 root coordinates, and 2, 5, 9 ODE steps. Compare box endpoints and exhaustive corner extrema, direct Chebyshev summation and its generating function, exact tensor Simpson quadrature for quadratic factors, scalar contraction bounds or triangular substitution, and an analytic polynomial flow. |
| `mathx_formal_grid` | S30, S76, S77, S78, S79 | Use recurrence indices 12, 24, 42, node counts 3, 5, 8, series lengths 4, 8, 16, left convolution lengths 8, 24, 73, and jet orders 2, 3, 5. Iterate the recurrence, compute multipoint evaluations and Lagrange coefficients, apply closed series formulas and coefficient operations, perform signed schoolbook convolution, and use bivariate coefficient arithmetic with binomial identities. |
| `mathx_poly_grid` | S25, S26, S40, S42 | Use 3, 5, 8 univariate coefficients, 2, 4, 6 separated summands with increasing factor degree, 3, 5, 8 Newton nodes, and 3, 6, 12 piecewise cells. Compute power sums and antiderivatives, operate on dense bivariate coefficients, use Lagrange interpolation and forward Newton basis sums, and scan or differentiate individual cells. |

The comparisons use the following observable results and fixture restrictions.

- Polynomial and continuous CP outputs are evaluated at enough distinct
  points to determine the fixture polynomial. The S42 partial is checked at
  two interior points of every cell because each result cell has degree at most
  one. S76 tree construction represents the evaluation map by a Vandermonde
  table and checks the result on every monomial basis vector. Jet results are
  checked at every graded derivative coordinate.
- S25, S40 and S42 interval evaluation and integration use singleton argument
  intervals and check containment against exact rational values. The S46
  interval VJP varies the seed over an interval and compares both endpoints of
  each resulting coordinate with independent analytic values. The permitted
  widening at each endpoint is half the difference between the sum of
  absolute slopes and the absolute total slope, plus rounding tolerance.
- S43 endpoint and emptiness operate on boxes of varying dimension. S42 point
  evaluation visits one cell in the Mesh result, and S79 derivative reads one
  mixed derivative at the selected order. S98 varies steps for an exactly
  representable flow, so its analytic comparison has constant work. These
  sweeps include the containing shape or query parameter even when the
  comparison returns a scalar or a fixed-size answer.
- S30 uses the public typed integer recurrence input so the grid can cover
  larger indices while the checked i64 descriptor and its tighter admission
  bound are exercised by the existing contract oracle.
