# Historical resource snapshot across the 100 specialists

This table records one historical private-prerelease quick sweep on x86-64
Linux with GCC 15.2.0, the default Make floating-point settings and no
optimization flag. The sweep checked 303 common-budget family cases and 800
boundary probes, with one ordinary seed per scale. Timings were omitted
because the host throttled while the benchmark ran.

The rows belong to the family workload suite. To measure one of the 394
isolated implementation IDs or compare optimized builds, use the
[performance guide](performance/index.md) for a fresh capture.

## Read a row

The last column gives the range of peak **routed Mesh context bytes** across
the common-budget cases for that ID. Application storage outside context
accounting is excluded. The two comparison methods are the names recorded
by the runner. Interpret each row at its own sizes, outputs and reference
definitions.

## A concrete comparison

For [S20](specialists/S20.md), the two square matrix cases used rank two and width five. At order 16, the reported peaks were 22,994 bytes for routed Mesh, 968 for the factored reference and 2,984 for the dense reference. At order 64 those figures were 75,410, 3,656 and 36,392. The complete Mesh call carried more tracked storage than either reference at both of these small sizes.

The [large matrix tutorial](tutorials/linear-algebra.md) asks a different question. It checks a 1,024-square factored application under a 4 MiB live cap. A full dense array of 64-bit entries would need 8 MiB. Both results can hold at once. Include setup, tracking scope and the best applicable structured alternative in a comparison.

## Checked cases

| Specialist | Cases | Boundary probes | References | Routed peak bytes |
| --- | ---: | ---: | --- | ---: |
| [S01 · Modular affine pipeline](specialists/S01.md) | 6 | 12 | structured and explicit | 6,492–6,690 |
| [S02 · Grouped Bernoulli moments](specialists/S02.md) | 3 | 9 | grouped and explicit | 5,230–5,542 |
| [S03 · Product Rayleigh](specialists/S03.md) | 3 | 9 | grouped and explicit | 4,208–4,496 |
| [S04 · Four control XOR](specialists/S04.md) | 3 | 6 | structured and explicit | 6,252–6,492 |
| [S05 · Independent parity probability](specialists/S05.md) | 3 | 9 | grouped and explicit | 4,720–4,928 |
| [S06 · Eight context event count](specialists/S06.md) | 3 | 6 | structured and explicit | 4,131–4,131 |
| [S07 · Grouped product sensitivity](specialists/S07.md) | 3 | 9 | grouped and explicit | 4,144–4,816 |
| [S08 · Symbolic cardinalities](specialists/S08.md) | 3 | 6 | sparse and explicit | 7,956–13,780 |
| [S09 · Coordinate Boolean functions](specialists/S09.md) | 3 | 6 | factored and explicit | 4,666–5,156 |
| [S10 · Binary affine maps](specialists/S10.md) | 3 | 6 | packed and explicit | 4,960–5,776 |
| [S11 · Binary linear constraints](specialists/S11.md) | 3 | 6 | packed and explicit | 4,820–5,332 |
| [S12 · Shared control XOR maps](specialists/S12.md) | 3 | 9 | structured and explicit | 8,164–9,750 |
| [S13 · Independent finite sets](specialists/S13.md) | 3 | 6 | factored and explicit | 4,796–4,868 |
| [S14 · Semiring relation chains](specialists/S14.md) | 3 | 6 | frontier and explicit | 30,282–131,082 |
| [S15 · Separated functions](specialists/S15.md) | 3 | 6 | factored and explicit | 5,978–12,026 |
| [S16 · Repeated product factors](specialists/S16.md) | 3 | 6 | factored and explicit | 4,442–5,418 |
| [S17 · Kronecker operator algebra](specialists/S17.md) | 3 | 6 | factored and explicit | 10,338–40,098 |
| [S18 · Tensor train functions](specialists/S18.md) | 3 | 6 | transfer and explicit | 7,226–34,810 |
| [S19 · Matrix product operators](specialists/S19.md) | 3 | 6 | transfer and explicit | 10,986–81,818 |
| [S20 · Low rank matrices](specialists/S20.md) | 2 | 2 | factored and dense | 22,994–75,410 |
| [S21 · Sparse matrices](specialists/S21.md) | 3 | 6 | sparse and explicit | 12,638–96,682 |
| [S22 · Banded linear operators](specialists/S22.md) | 3 | 6 | banded and explicit | 14,982–138,378 |
| [S23 · Sparse Boolean polynomials](specialists/S23.md) | 3 | 6 | sparse and explicit | 6,210–7,666 |
| [S24 · Sparse Walsh spectra](specialists/S24.md) | 3 | 9 | sparse and explicit | 7,648–14,300 |
| [S25 · Univariate polynomials](specialists/S25.md) | 3 | 6 | sparse and dense | 7,436–8,444 |
| [S26 · Separable continuous polynomials](specialists/S26.md) | 3 | 6 | factored and explicit | 17,828–33,388 |
| [S27 · Rank one response families](specialists/S27.md) | 3 | 6 | rank_one and dense | 7,686–10,484 |
| [S28 · Low rank inverse updates](specialists/S28.md) | 3 | 9 | structured and dense | 7,934–16,154 |
| [S29 · Bounded depth interactions](specialists/S29.md) | 3 | 6 | conditioned and explicit | 16,344–57,480 |
| [S30 · Linear recurrence summary](specialists/S30.md) | 3 | 6 | polynomial and explicit | 8,992–11,488 |
| [S31 · Weighted finite automata](specialists/S31.md) | 2 | 4 | cycle and explicit | 5,274–15,802 |
| [S32 · Ordered decision diagrams](specialists/S32.md) | 3 | 6 | dp and explicit | 5,676–7,292 |
| [S33 · Bounded width factor graphs](specialists/S33.md) | 3 | 6 | transfer and explicit | 10,418–40,562 |
| [S34 · Separated tropical optimization](specialists/S34.md) | 6 | 12 | factored and explicit | 7,759–19,871 |
| [S35 · Directed acyclic path aggregates](specialists/S35.md) | 3 | 6 | propagation and explicit | 6,502–33,270 |
| [S36 · Finite graph reachability](specialists/S36.md) | 2 | 4 | csr and explicit | 10,644–58,756 |
| [S37 · Finite Markov chains](specialists/S37.md) | 3 | 9 | row and explicit | 5,848–9,568 |
| [S38 · Grouped count distributions](specialists/S38.md) | 3 | 6 | grouped and explicit | 4,876–5,860 |
| [S39 · Mergeable sufficient statistics](specialists/S39.md) | 3 | 6 | grouped and explicit | 5,454–7,134 |
| [S40 · Polynomial interpolation](specialists/S40.md) | 3 | 6 | nested and explicit | 11,544–17,368 |
| [S41 · Finite field convolution](specialists/S41.md) | 2 | 4 | ntt and explicit | 9,600–24,848 |
| [S42 · Piecewise polynomial fields](specialists/S42.md) | 3 | 6 | indexed and linear | 12,760–1,472,376 |
| [S43 · Interval box and affine bounds](specialists/S43.md) | 3 | 9 | structured and explicit | 7,286–11,654 |
| [S44 · Structured geometry transforms](specialists/S44.md) | 3 | 9 | structured and explicit | 11,256–11,280 |
| [S45 · Forward automatic differentiation](specialists/S45.md) | 3 | 9 | factored and explicit | 34,400–41,296 |
| [S46 · Reverse automatic differentiation](specialists/S46.md) | 3 | 9 | factored and explicit | 32,148–38,972 |
| [S47 · Separable grid stencils](specialists/S47.md) | 3 | 9 | local and explicit | 12,526–92,570 |
| [S48 · Separable image filters](specialists/S48.md) | 3 | 9 | local and explicit | 11,072–50,140 |
| [S49 · Structured field extraction](specialists/S49.md) | 3 | 6 | selected and explicit | 10,332–19,736 |
| [S50 · Structured least squares](specialists/S50.md) | 3 | 9 | structured and dense | 6,698–10,730 |
| [S51 · Decomposition validation](specialists/S51.md) | 3 | 9 | specialized and explicit | 10,076–12,540 |
| [S52 · Reusable junction tree messages](specialists/S52.md) | 3 | 9 | specialized and explicit | 13,452–19,244 |
| [S53 · Cutset conditioning](specialists/S53.md) | 3 | 9 | specialized and explicit | 11,152–14,480 |
| [S54 · Additive statistics](specialists/S54.md) | 3 | 9 | specialized and explicit | 16,274–27,058 |
| [S55 · Bounded optimal traceback](specialists/S55.md) | 3 | 9 | specialized and explicit | 11,250–16,434 |
| [S56 · Deterministic decomposable circuits](specialists/S56.md) | 3 | 9 | specialized and explicit | 10,356–12,820 |
| [S57 · Frontier decision compilation](specialists/S57.md) | 3 | 9 | specialized and explicit | 13,264–18,368 |
| [S58 · Zero-suppressed set diagrams](specialists/S58.md) | 4 | 12 | specialized and explicit | 14,908–31,708 |
| [S59 · Exact weighted circuit sampling](specialists/S59.md) | 3 | 9 | specialized and explicit | 10,545–12,721 |
| [S60 · Algebraic decision diagrams](specialists/S60.md) | 3 | 9 | specialized and explicit | 9,658–11,770 |
| [S61 · Permutation-invariant histogram functions](specialists/S61.md) | 3 | 9 | specialized and explicit | 7,004–7,420 |
| [S62 · Exact Markov lumping](specialists/S62.md) | 3 | 9 | specialized and explicit | 10,478–15,918 |
| [S63 · Finite group orbit counts](specialists/S63.md) | 3 | 9 | specialized and explicit | 6,594–6,978 |
| [S64 · Certified block diagonal operators](specialists/S64.md) | 3 | 9 | specialized and explicit | 18,418–23,314 |
| [S65 · Finite population factorial moments](specialists/S65.md) | 3 | 9 | specialized and explicit | 6,608–6,608 |
| [S66 · Sparse elimination patterns](specialists/S66.md) | 3 | 9 | specialized and explicit | 16,262–18,806 |
| [S67 · Sparse positive definite factor solves](specialists/S67.md) | 3 | 9 | specialized and explicit | 16,810–19,106 |
| [S68 · Sparse QR least squares](specialists/S68.md) | 3 | 9 | specialized and explicit | 11,032–13,976 |
| [S69 · Residual-certified conjugate gradients](specialists/S69.md) | 3 | 9 | specialized and explicit | 11,802–13,802 |
| [S70 · Residual-certified restarted GMRES](specialists/S70.md) | 3 | 9 | specialized and explicit | 12,576–15,248 |
| [S71 · Fraction-free integer linear algebra](specialists/S71.md) | 3 | 9 | specialized and explicit | 16,202–18,586 |
| [S72 · Schur interface condensation](specialists/S72.md) | 3 | 9 | specialized and explicit | 15,814–16,726 |
| [S73 · Diagonalized Sylvester solves](specialists/S73.md) | 3 | 9 | specialized and explicit | 13,192–19,936 |
| [S74 · Approximate inverse residual certificates](specialists/S74.md) | 3 | 9 | specialized and explicit | 12,518–14,214 |
| [S75 · Anchored Laplacian observations](specialists/S75.md) | 3 | 9 | specialized and explicit | 8,598–9,510 |
| [S76 · Multipoint polynomial evaluation](specialists/S76.md) | 3 | 9 | specialized and explicit | 10,826–19,018 |
| [S77 · Truncated formal power series](specialists/S77.md) | 3 | 9 | specialized and explicit | 7,814–9,724 |
| [S78 · Certified integer convolution](specialists/S78.md) | 3 | 9 | specialized and explicit | 11,424–21,216 |
| [S79 · Multivariate truncated jets](specialists/S79.md) | 3 | 9 | specialized and explicit | 7,146–9,618 |
| [S80 · Certified Haar coefficient processing](specialists/S80.md) | 3 | 9 | specialized and explicit | 5,290–5,290 |
| [S81 · Tensor train rounding with error](specialists/S81.md) | 3 | 9 | specialized and explicit | 11,094–14,838 |
| [S82 · Hierarchical low rank matrices](specialists/S82.md) | 3 | 9 | specialized and explicit | 18,358–39,574 |
| [S83 · Projection residual certification](specialists/S83.md) | 3 | 9 | specialized and explicit | 7,354–8,986 |
| [S84 · Chebyshev series enclosures](specialists/S84.md) | 3 | 9 | specialized and explicit | 10,062–13,326 |
| [S85 · Reduced linear dynamics with defect](specialists/S85.md) | 3 | 9 | specialized and explicit | 9,728–9,728 |
| [S86 · Hessian vector products](specialists/S86.md) | 3 | 9 | specialized and explicit | 11,954–20,498 |
| [S87 · Implicit solution sensitivities](specialists/S87.md) | 3 | 9 | specialized and explicit | 9,800–9,800 |
| [S88 · Convex quadratic optimality certificates](specialists/S88.md) | 3 | 9 | specialized and explicit | 19,446–45,270 |
| [S89 · Bounded linear programming](specialists/S89.md) | 3 | 9 | specialized and explicit | 8,402–9,626 |
| [S90 · Separable proximal minimization](specialists/S90.md) | 3 | 9 | specialized and explicit | 21,182–37,214 |
| [S91 · Fixed-order affine moment transfer](specialists/S91.md) | 3 | 9 | specialized and explicit | 12,948–34,476 |
| [S92 · Weighted context-free parsing](specialists/S92.md) | 3 | 9 | specialized and explicit | 11,778–26,562 |
| [S93 · Weighted tree automata evaluation](specialists/S93.md) | 3 | 9 | specialized and explicit | 11,358–16,254 |
| [S94 · Subset lattice transforms](specialists/S94.md) | 3 | 9 | specialized and explicit | 6,406–9,382 |
| [S95 · Certified matroid greedy optimization](specialists/S95.md) | 3 | 9 | specialized and explicit | 10,874–15,674 |
| [S96 · Separable quadrature with error](specialists/S96.md) | 3 | 9 | specialized and explicit | 10,280–12,456 |
| [S97 · Contraction root certificates](specialists/S97.md) | 3 | 9 | specialized and explicit | 12,838–26,446 |
| [S98 · Validated Taylor ODE steps](specialists/S98.md) | 3 | 9 | specialized and explicit | 7,754–7,754 |
| [S99 · Convex support observations](specialists/S99.md) | 3 | 9 | specialized and explicit | 9,722–12,986 |
| [S100 · Bounded observable Monte Carlo](specialists/S100.md) | 3 | 9 | specialized and explicit | 10,222–13,486 |

## Repeat the measurement

From a fresh source build run `make -j1 BUILD_DIR=build/snapshot benchmark-quick JSON=build/snapshot/results.json`. For each ID, take the minimum and maximum of `routed_peak_bytes` or `routed_peak` in `cases`. Count `boundaries` separately. Record compiler flags, platform and source revision. Object sizes and accounting can change with the build. See the [report guide](performance/interpreting-results.md) for field definitions.

The older excerpts in `benchmarks/results-linux-x86_64.txt` illustrate symbolic output and plan selection in the extended text format. Their resource figures predate the compact graph builder.
