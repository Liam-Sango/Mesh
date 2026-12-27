# Resource snapshot across the 50 specialists

This is one quick sweep of the private prerelease on x86-64 Linux, GCC 15.2.0, with the default Make floating-point settings and no optimization flag. The runner checked 152 common-budget cases and 347 boundary probes. One ordinary seed per scale tests operation coverage. It does not characterize a distribution of workloads.

## Read a row

The last column is the range of peak **routed Mesh context bytes** across the common-budget cases for that ID. It excludes application storage outside context accounting. The two comparison methods are the names recorded by the runner. Sizes, outputs and method definitions vary between rows. Do not rank specialists by this table. Timing is omitted because the host throttled benchmark execution.

## A concrete comparison

For [S20](specialists/S20.md), the two square matrix cases used rank two and width five. At order 16, the reported peaks were 27,890 bytes for routed Mesh, 968 for the factored reference and 2,984 for the dense reference. At order 64 those figures were 80,306, 3,656 and 36,392. The complete Mesh call carried more tracked storage than either reference at both of these small sizes.

The [large matrix tutorial](tutorials/linear-algebra.md) asks a different question. It checks a 1,024-square factored application under a 4 MiB live cap. A full dense array of 64-bit entries would need 8 MiB. Both results can hold at once. Include setup, tracking scope and the best applicable structured alternative in a comparison.

## Checked cases

| Specialist | Cases | Boundary probes | References | Routed peak bytes |
| --- | ---: | ---: | --- | ---: |
| [S01 · Modular affine pipeline](specialists/S01.md) | 6 | 12 | structured and explicit | 11,388–11,586 |
| [S02 · Grouped Bernoulli moments](specialists/S02.md) | 3 | 9 | grouped and explicit | 8,494–8,806 |
| [S03 · Product Rayleigh](specialists/S03.md) | 3 | 9 | grouped and explicit | 7,472–7,760 |
| [S04 · Four control XOR](specialists/S04.md) | 3 | 6 | structured and explicit | 11,148–11,388 |
| [S05 · Independent parity probability](specialists/S05.md) | 3 | 9 | grouped and explicit | 7,984–8,192 |
| [S06 · Eight context event count](specialists/S06.md) | 3 | 6 | structured and explicit | 7,395–7,395 |
| [S07 · Grouped product sensitivity](specialists/S07.md) | 3 | 9 | grouped and explicit | 7,408–8,080 |
| [S08 · Symbolic cardinalities](specialists/S08.md) | 3 | 6 | sparse and explicit | 12,852–18,676 |
| [S09 · Coordinate Boolean functions](specialists/S09.md) | 3 | 6 | factored and explicit | 7,930–8,420 |
| [S10 · Binary affine maps](specialists/S10.md) | 3 | 6 | packed and explicit | 8,224–9,040 |
| [S11 · Binary linear constraints](specialists/S11.md) | 3 | 6 | packed and explicit | 8,084–8,596 |
| [S12 · Shared control XOR maps](specialists/S12.md) | 3 | 9 | structured and explicit | 14,692–16,278 |
| [S13 · Independent finite sets](specialists/S13.md) | 3 | 6 | factored and explicit | 8,060–8,132 |
| [S14 · Semiring relation chains](specialists/S14.md) | 3 | 6 | frontier and explicit | 33,546–134,346 |
| [S15 · Separated functions](specialists/S15.md) | 3 | 6 | factored and explicit | 9,242–15,290 |
| [S16 · Repeated product factors](specialists/S16.md) | 3 | 6 | factored and explicit | 7,706–8,682 |
| [S17 · Kronecker operator algebra](specialists/S17.md) | 3 | 6 | factored and explicit | 13,602–43,362 |
| [S18 · Tensor train functions](specialists/S18.md) | 3 | 6 | transfer and explicit | 10,490–38,074 |
| [S19 · Matrix product operators](specialists/S19.md) | 3 | 6 | transfer and explicit | 14,250–85,082 |
| [S20 · Low rank matrices](specialists/S20.md) | 2 | 2 | factored and dense | 27,890–80,306 |
| [S21 · Sparse matrices](specialists/S21.md) | 3 | 6 | sparse and explicit | 17,534–101,578 |
| [S22 · Banded linear operators](specialists/S22.md) | 3 | 6 | banded and explicit | 19,878–143,274 |
| [S23 · Sparse Boolean polynomials](specialists/S23.md) | 3 | 6 | sparse and explicit | 9,474–10,930 |
| [S24 · Sparse Walsh spectra](specialists/S24.md) | 3 | 9 | sparse and explicit | 12,544–19,196 |
| [S25 · Univariate polynomials](specialists/S25.md) | 3 | 6 | sparse and dense | 12,332–13,340 |
| [S26 · Separable continuous polynomials](specialists/S26.md) | 3 | 6 | factored and explicit | 24,356–39,916 |
| [S27 · Rank one response families](specialists/S27.md) | 3 | 6 | rank_one and dense | 12,582–14,610 |
| [S28 · Low rank inverse updates](specialists/S28.md) | 3 | 9 | structured and dense | 11,198–19,418 |
| [S29 · Bounded depth interactions](specialists/S29.md) | 3 | 6 | conditioned and explicit | 19,608–60,744 |
| [S30 · Linear recurrence summary](specialists/S30.md) | 3 | 6 | polynomial and explicit | 12,256–14,752 |
| [S31 · Weighted finite automata](specialists/S31.md) | 2 | 4 | cycle and explicit | 8,538–19,066 |
| [S32 · Ordered decision diagrams](specialists/S32.md) | 3 | 6 | dp and explicit | 8,940–10,556 |
| [S33 · Bounded width factor graphs](specialists/S33.md) | 3 | 6 | transfer and explicit | 13,682–43,826 |
| [S34 · Separated tropical optimization](specialists/S34.md) | 6 | 12 | factored and explicit | 11,063–23,135 |
| [S35 · Directed acyclic path aggregates](specialists/S35.md) | 3 | 6 | propagation and explicit | 9,766–36,534 |
| [S36 · Finite graph reachability](specialists/S36.md) | 2 | 4 | csr and explicit | 13,908–62,020 |
| [S37 · Finite Markov chains](specialists/S37.md) | 3 | 9 | row and explicit | 9,112–12,832 |
| [S38 · Grouped count distributions](specialists/S38.md) | 3 | 6 | grouped and explicit | 8,140–9,124 |
| [S39 · Mergeable sufficient statistics](specialists/S39.md) | 3 | 6 | grouped and explicit | 8,718–10,398 |
| [S40 · Polynomial interpolation](specialists/S40.md) | 3 | 6 | nested and explicit | 16,440–22,264 |
| [S41 · Finite field convolution](specialists/S41.md) | 2 | 4 | ntt and explicit | 14,496–29,744 |
| [S42 · Piecewise polynomial fields](specialists/S42.md) | 3 | 6 | indexed and linear | 17,656–1,477,272 |
| [S43 · Interval box and affine bounds](specialists/S43.md) | 3 | 9 | structured and explicit | 12,182–16,550 |
| [S44 · Structured geometry transforms](specialists/S44.md) | 3 | 9 | structured and explicit | 16,152–16,176 |
| [S45 · Forward automatic differentiation](specialists/S45.md) | 3 | 9 | factored and explicit | 40,928–47,824 |
| [S46 · Reverse automatic differentiation](specialists/S46.md) | 3 | 9 | factored and explicit | 37,044–43,868 |
| [S47 · Separable grid stencils](specialists/S47.md) | 3 | 9 | local and explicit | 17,422–97,466 |
| [S48 · Separable image filters](specialists/S48.md) | 3 | 9 | local and explicit | 15,968–55,036 |
| [S49 · Structured field extraction](specialists/S49.md) | 3 | 6 | selected and explicit | 14,758–23,000 |
| [S50 · Structured least squares](specialists/S50.md) | 3 | 9 | structured and dense | 9,962–13,994 |

## Reproduce the sweep

From a fresh source build run `make -j1 BUILD_DIR=build/snapshot benchmark-quick JSON=build/snapshot/results.json`. For each ID, take the minimum and maximum of `routed_peak_bytes` or `routed_peak` in `cases`. Count `boundaries` separately. Record compiler flags and platform. Object sizes and accounting can change with the build. Follow the [benchmark guide](performance/benchmarking.md) for optimized comparisons and the [report guide](performance/interpreting-results.md) for field definitions.

The older excerpts in `benchmarks/results-linux-x86_64.txt` illustrate symbolic output and plan selection in the extended text format. Their resource figures predate the compact graph builder.
