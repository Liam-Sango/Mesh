# Resource snapshot across the 50 specialists

This is one quick sweep of the private prerelease on x86-64 Linux, GCC 15.2.0, with the default Make floating-point settings and no optimization flag. The runner checked 152 common-budget cases and 347 boundary probes. One ordinary seed per scale tests operation coverage. It does not characterize a distribution of workloads.

## Read a row

The last column is the range of peak **routed Mesh context bytes** across the common-budget cases for that ID. It excludes application storage outside context accounting. The two comparison methods are the names recorded by the runner. Sizes, outputs and method definitions vary between rows. Do not rank specialists by this table. Timing is omitted because the host throttled benchmark execution.

## A concrete comparison

For [S20](specialists/S20.md), the two square matrix cases used rank two and width five. At order 16, the reported peaks were 35,450 bytes for routed Mesh, 968 for the factored reference and 2,984 for the dense reference. At order 64 those figures were 87,866, 3,656 and 36,392. The complete Mesh call carried more tracked storage than either reference at both of these small sizes.

The [large matrix tutorial](tutorials/linear-algebra.md) asks a different question. It checks a 1,024-square factored application under a 4 MiB live cap. A full dense array of 64-bit entries would need 8 MiB. Both results can hold at once. Include setup, tracking scope and the best applicable structured alternative in a comparison.

## Checked cases

| Specialist | Cases | Boundary probes | References | Routed peak bytes |
| --- | ---: | ---: | --- | ---: |
| [S01 · Modular affine pipeline](specialists/S01.md) | 6 | 12 | structured and explicit | 18,948–19,146 |
| [S02 · Grouped Bernoulli moments](specialists/S02.md) | 3 | 9 | grouped and explicit | 13,574–13,886 |
| [S03 · Product Rayleigh](specialists/S03.md) | 3 | 9 | grouped and explicit | 12,552–12,840 |
| [S04 · Four control XOR](specialists/S04.md) | 3 | 6 | structured and explicit | 18,708–18,948 |
| [S05 · Independent parity probability](specialists/S05.md) | 3 | 9 | grouped and explicit | 13,064–13,272 |
| [S06 · Eight context event count](specialists/S06.md) | 3 | 6 | structured and explicit | 12,475–12,475 |
| [S07 · Grouped product sensitivity](specialists/S07.md) | 3 | 9 | grouped and explicit | 12,488–13,160 |
| [S08 · Symbolic cardinalities](specialists/S08.md) | 3 | 6 | sparse and explicit | 20,412–26,236 |
| [S09 · Coordinate Boolean functions](specialists/S09.md) | 3 | 6 | factored and explicit | 13,010–13,500 |
| [S10 · Binary affine maps](specialists/S10.md) | 3 | 6 | packed and explicit | 13,304–14,120 |
| [S11 · Binary linear constraints](specialists/S11.md) | 3 | 6 | packed and explicit | 13,164–13,676 |
| [S12 · Shared control XOR maps](specialists/S12.md) | 3 | 9 | structured and explicit | 24,860–26,446 |
| [S13 · Independent finite sets](specialists/S13.md) | 3 | 6 | factored and explicit | 13,140–13,212 |
| [S14 · Semiring relation chains](specialists/S14.md) | 3 | 6 | frontier and explicit | 38,626–139,426 |
| [S15 · Separated functions](specialists/S15.md) | 3 | 6 | factored and explicit | 14,322–20,370 |
| [S16 · Repeated product factors](specialists/S16.md) | 3 | 6 | factored and explicit | 12,786–13,762 |
| [S17 · Kronecker operator algebra](specialists/S17.md) | 3 | 6 | factored and explicit | 18,682–48,442 |
| [S18 · Tensor train functions](specialists/S18.md) | 3 | 6 | transfer and explicit | 15,570–43,154 |
| [S19 · Matrix product operators](specialists/S19.md) | 3 | 6 | transfer and explicit | 19,330–90,162 |
| [S20 · Low rank matrices](specialists/S20.md) | 2 | 2 | factored and dense | 35,450–87,866 |
| [S21 · Sparse matrices](specialists/S21.md) | 3 | 6 | sparse and explicit | 25,094–109,138 |
| [S22 · Banded linear operators](specialists/S22.md) | 3 | 6 | banded and explicit | 27,438–150,834 |
| [S23 · Sparse Boolean polynomials](specialists/S23.md) | 3 | 6 | sparse and explicit | 14,554–16,010 |
| [S24 · Sparse Walsh spectra](specialists/S24.md) | 3 | 9 | sparse and explicit | 20,104–26,756 |
| [S25 · Univariate polynomials](specialists/S25.md) | 3 | 6 | sparse and dense | 19,892–20,900 |
| [S26 · Separable continuous polynomials](specialists/S26.md) | 3 | 6 | factored and explicit | 34,524–50,084 |
| [S27 · Rank one response families](specialists/S27.md) | 3 | 6 | rank_one and dense | 20,142–22,170 |
| [S28 · Low rank inverse updates](specialists/S28.md) | 3 | 9 | structured and dense | 16,278–24,498 |
| [S29 · Bounded depth interactions](specialists/S29.md) | 3 | 6 | conditioned and explicit | 24,688–65,824 |
| [S30 · Linear recurrence summary](specialists/S30.md) | 3 | 6 | polynomial and explicit | 17,336–19,832 |
| [S31 · Weighted finite automata](specialists/S31.md) | 2 | 4 | cycle and explicit | 13,618–24,146 |
| [S32 · Ordered decision diagrams](specialists/S32.md) | 3 | 6 | dp and explicit | 14,020–15,636 |
| [S33 · Bounded width factor graphs](specialists/S33.md) | 3 | 6 | transfer and explicit | 18,762–48,906 |
| [S34 · Separated tropical optimization](specialists/S34.md) | 6 | 12 | factored and explicit | 16,143–28,215 |
| [S35 · Directed acyclic path aggregates](specialists/S35.md) | 3 | 6 | propagation and explicit | 14,846–41,614 |
| [S36 · Finite graph reachability](specialists/S36.md) | 2 | 4 | csr and explicit | 18,988–67,100 |
| [S37 · Finite Markov chains](specialists/S37.md) | 3 | 9 | row and explicit | 14,192–17,912 |
| [S38 · Grouped count distributions](specialists/S38.md) | 3 | 6 | grouped and explicit | 13,220–14,204 |
| [S39 · Mergeable sufficient statistics](specialists/S39.md) | 3 | 6 | grouped and explicit | 13,798–15,478 |
| [S40 · Polynomial interpolation](specialists/S40.md) | 3 | 6 | nested and explicit | 24,000–29,824 |
| [S41 · Finite field convolution](specialists/S41.md) | 2 | 4 | ntt and explicit | 22,056–37,304 |
| [S42 · Piecewise polynomial fields](specialists/S42.md) | 3 | 6 | indexed and linear | 25,216–1,484,832 |
| [S43 · Interval box and affine bounds](specialists/S43.md) | 3 | 9 | structured and explicit | 19,742–24,110 |
| [S44 · Structured geometry transforms](specialists/S44.md) | 3 | 9 | structured and explicit | 23,712–23,736 |
| [S45 · Forward automatic differentiation](specialists/S45.md) | 3 | 9 | factored and explicit | 51,096–57,992 |
| [S46 · Reverse automatic differentiation](specialists/S46.md) | 3 | 9 | factored and explicit | 44,604–51,428 |
| [S47 · Separable grid stencils](specialists/S47.md) | 3 | 9 | local and explicit | 24,982–105,026 |
| [S48 · Separable image filters](specialists/S48.md) | 3 | 9 | local and explicit | 23,528–62,596 |
| [S49 · Structured field extraction](specialists/S49.md) | 3 | 6 | selected and explicit | 19,838–28,080 |
| [S50 · Structured least squares](specialists/S50.md) | 3 | 9 | structured and dense | 15,042–19,074 |

## Reproduce the sweep

From a fresh source build run `make -j1 BUILD_DIR=build/snapshot benchmark-quick JSON=build/snapshot/results.json`. For each ID, take the minimum and maximum of `routed_peak_bytes` or `routed_peak` in `cases`. Count `boundaries` separately. Record compiler flags and platform. Object sizes and accounting can change with the build. Follow the [benchmark guide](performance/benchmarking.md) for optimized comparisons and the [report guide](performance/interpreting-results.md) for field definitions.

The older transcript at `benchmarks/results-linux-x86_64.txt` uses the extended text format. The accompanying historical analysis is archived separately in the source workspace.
