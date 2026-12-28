# Choose a specialist

Start with the structure you have and the result you need. The ID also selects a corpus test and a benchmark. For ordinary calls use the [operation name](../reference/operations/index.md). Check [compatibility](../reference/formats/index.md) before connecting two operations.

## Algebra

| Task | Specialist | ID |
| --- | --- | --- |
| Evaluate many polynomials on a fixed set of points | [Multipoint polynomial evaluation](S76.md) | S76 |
| Compute in a power series quotient | [Truncated formal power series](S77.md) | S77 |
| Recover a signed linear convolution | [Certified integer convolution](S78.md) | S78 |
| Extract mixed derivatives up to a fixed order | [Multivariate truncated jets](S79.md) | S79 |
| Bound a polynomial or geometric Chebyshev series at one point | [Chebyshev series enclosures](S84.md) | S84 |
| Apply a Hessian to a direction | [Hessian vector products](S86.md) | S86 |
| Differentiate a local solution of a polynomial system | [Implicit solution sensitivities](S87.md) | S87 |
| Integrate a sum of products over a box | [Separable quadrature with error](S96.md) | S96 |
| Certify one root in a closed box | [Contraction root certificates](S97.md) | S97 |
| Enclose an autonomous polynomial flow after fixed cubic Taylor steps | [Validated Taylor ODE steps](S98.md) | S98 |

## Arithmetic

| Task | Specialist | ID |
| --- | --- | --- |
| Keep a count with enormous binary exponents | [Symbolic cardinalities](S08.md) | S08 |
| Jump to a distant recurrence index | [Linear recurrence summary](S30.md) | S30 |

## Calculus

| Task | Specialist | ID |
| --- | --- | --- |
| Compute a product’s logarithmic derivative at zero | [Grouped product sensitivity](S07.md) | S07 |
| Integrate a sum of separated polynomials | [Separable continuous polynomials](S26.md) | S26 |
| Interpolate from distinct nodes | [Polynomial interpolation](S40.md) | S40 |
| Query one location in a piecewise field | [Piecewise polynomial fields](S42.md) | S42 |
| Compute a directional derivative | [Forward automatic differentiation](S45.md) | S45 |
| Compute many partial derivatives of a scalar | [Reverse automatic differentiation](S46.md) | S46 |

## Discrete

| Task | Specialist | ID |
| --- | --- | --- |
| Count where two integer maps agree | [Modular affine pipeline](S01.md) | S01 |
| Compare maps driven by four control bits | [Four control XOR](S04.md) | S04 |
| Count initial states reaching an event after a transition | [Eight context event count](S06.md) | S06 |
| Compose independent bit transformations | [Coordinate Boolean functions](S09.md) | S09 |
| Map labelled Boolean vectors | [Binary affine maps](S10.md) | S10 |
| Count solutions or find a witness | [Binary linear constraints](S11.md) | S11 |
| Compare or compose maps driven by shared parity controls | [Shared control XOR maps](S12.md) | S12 |
| Count or intersect independent sets | [Independent finite sets](S13.md) | S13 |
| Count assignments using a decision diagram | [Ordered decision diagrams](S32.md) | S32 |
| Check a proposed bag tree before running inference | [Decomposition validation](S51.md) | S51 |
| Prepare one model for repeated totals and bag marginals | [Reusable junction tree messages](S52.md) | S52 |
| Aggregate over a selected cutset or recover a witness | [Cutset conditioning](S53.md) | S53 |
| Compute weighted sums and expectations of additive observations | [Additive statistics](S54.md) | S54 |
| Recover several lowest-cost assignments | [Bounded optimal traceback](S55.md) | S55 |
| Compute weighted counts and recover a satisfying assignment | [Deterministic decomposable circuits](S56.md) | S56 |
| Compile constraints on a bounded active set of variables | [Frontier decision compilation](S57.md) | S57 |
| Combine and inspect sparse families of sets | [Zero-suppressed set diagrams](S58.md) | S58 |
| Draw weighted assignments from a prepared circuit | [Exact weighted circuit sampling](S59.md) | S59 |
| Apply arithmetic to piecewise discrete functions | [Algebraic decision diagrams](S60.md) | S60 |
| Aggregate a function of category counts | [Permutation-invariant histogram functions](S61.md) | S61 |
| Count orbits of points or colourings | [Finite group orbit counts](S63.md) | S63 |
| Parse a word with a weighted binary grammar | [Weighted context-free parsing](S92.md) | S92 |
| Evaluate an automaton on a ranked tree | [Weighted tree automata evaluation](S93.md) | S93 |
| Sum a table over all submasks or invert the transform | [Subset lattice transforms](S94.md) | S94 |
| Choose a maximum-weight independent set or basis | [Certified matroid greedy optimization](S95.md) | S95 |

## Fields

| Task | Specialist | ID |
| --- | --- | --- |
| Read dyadic samples and certify detail loss | [Certified Haar coefficient processing](S80.md) | S80 |
| Evaluate a convex set in a requested direction | [Convex support observations](S99.md) | S99 |

## Geometry

| Task | Specialist | ID |
| --- | --- | --- |
| Bound transformed instances of a shape | [Structured geometry transforms](S44.md) | S44 |
| Filter a factored image or volume | [Separable image filters](S48.md) | S48 |
| Extract a projected tile | [Structured field extraction](S49.md) | S49 |

## Graphs

| Task | Specialist | ID |
| --- | --- | --- |
| Aggregate paths through relation layers | [Semiring relation chains](S14.md) | S14 |
| Aggregate weights over fixed-length words | [Weighted finite automata](S31.md) | S31 |
| Total the weights of many acyclic paths | [Directed acyclic path aggregates](S35.md) | S35 |
| Find reachable vertices or strongly connected components | [Finite graph reachability](S36.md) | S36 |

## Linear

| Task | Specialist | ID |
| --- | --- | --- |
| Evaluate a Rayleigh quotient on a product state | [Product Rayleigh](S03.md) | S03 |
| Apply an operator given as tensor factors | [Kronecker operator algebra](S17.md) | S17 |
| Apply an operator with coupled local dimensions | [Matrix product operators](S19.md) | S19 |
| Multiply a vector by a factored matrix | [Low rank matrices](S20.md) | S20 |
| Apply a matrix with irregular sparsity | [Sparse matrices](S21.md) | S21 |
| Work with a narrow diagonal band | [Banded linear operators](S22.md) | S22 |
| Apply or solve with a supplied change of basis | [Certified block diagonal operators](S64.md) | S64 |
| Estimate symbolic fill for a supplied order | [Sparse elimination patterns](S66.md) | S66 |
| Solve symmetric positive definite systems repeatedly | [Sparse positive definite factor solves](S67.md) | S67 |
| Fit a full-column-rank rectangular sparse system | [Sparse QR least squares](S68.md) | S68 |
| Bound the error of a partial conjugate gradient solve | [Residual-certified conjugate gradients](S69.md) | S69 |
| Solve a nonsymmetric system in bounded restart cycles | [Residual-certified restarted GMRES](S70.md) | S70 |
| Compute a determinant or solve a dense rational system | [Fraction-free integer linear algebra](S71.md) | S71 |
| Reduce independent interiors to a shared boundary | [Schur interface condensation](S72.md) | S72 |
| Solve AX + XB = C with reusable spectra | [Diagonalized Sylvester solves](S73.md) | S73 |
| Check an externally proposed linear solution | [Approximate inverse residual certificates](S74.md) | S74 |
| Query a positive conductance network | [Anchored Laplacian observations](S75.md) | S75 |
| Reduce bond ranks under a squared error limit | [Tensor train rounding with error](S81.md) | S81 |
| Apply nested blocks without expanding their entries | [Hierarchical low rank matrices](S82.md) | S82 |
| Certify a proposed orthonormal basis | [Projection residual certification](S83.md) | S83 |
| Bound the error of a reduced linear trajectory | [Reduced linear dynamics with defect](S85.md) | S85 |
| Check a proposed quadratic minimum | [Convex quadratic optimality certificates](S88.md) | S88 |
| Maximize a linear functional on a bounded polytope | [Bounded linear programming](S89.md) | S89 |
| Solve independent convex proximal problems | [Separable proximal minimization](S90.md) | S90 |

## Numerical

| Task | Specialist | ID |
| --- | --- | --- |
| Enclose an affine image of a box | [Interval box and affine bounds](S43.md) | S43 |

## Optimization

| Task | Specialist | ID |
| --- | --- | --- |
| Find a minimum and its coordinates | [Separated tropical optimization](S34.md) | S34 |
| Solve a ridge regression or evaluate its loss | [Structured least squares](S50.md) | S50 |

## Probability

| Task | Specialist | ID |
| --- | --- | --- |
| Enclose the mean and variance of weighted binary outcomes | [Grouped Bernoulli moments](S02.md) | S02 |
| Find the probability of an odd number of successes | [Independent parity probability](S05.md) | S05 |
| Eliminate variables in a factor model | [Bounded width factor graphs](S33.md) | S33 |
| Propagate a finite-state probability distribution | [Finite Markov chains](S37.md) | S37 |
| Ask for a count distribution up to a cutoff | [Grouped count distributions](S38.md) | S38 |
| Combine grouped sample statistics | [Mergeable sufficient statistics](S39.md) | S39 |
| Reduce a Markov chain to blocks of states | [Exact Markov lumping](S62.md) | S62 |
| Observe counts under uniform sampling without replacement | [Finite population factorial moments](S65.md) | S65 |
| Propagate mixed moments through an affine update | [Fixed-order affine moment transfer](S91.md) | S91 |

## Simulation

| Task | Specialist | ID |
| --- | --- | --- |
| Query a family of rank-one responses | [Rank one response families](S27.md) | S27 |
| Solve a system after a low-rank update | [Low rank inverse updates](S28.md) | S28 |
| Propagate bounded-depth interactions | [Bounded depth interactions](S29.md) | S29 |
| Apply a local stencil over a product grid | [Separable grid stencils](S47.md) | S47 |
| Estimate an expectation from fresh fair bits | [Bounded observable Monte Carlo](S100.md) | S100 |

## Spectral

| Task | Specialist | ID |
| --- | --- | --- |
| Convolve two modular coefficient sequences | [Finite field convolution](S41.md) | S41 |

## Symbolic

| Task | Specialist | ID |
| --- | --- | --- |
| Evaluate a small list of Boolean monomials | [Sparse Boolean polynomials](S23.md) | S23 |
| Compute with a sparse frequency expansion | [Sparse Walsh spectra](S24.md) | S24 |
| Evaluate a polynomial with widely spaced powers | [Univariate polynomials](S25.md) | S25 |

## Tensor

| Task | Specialist | ID |
| --- | --- | --- |
| Contract a sum of product functions | [Separated functions](S15.md) | S15 |
| Sum products with repeated axes | [Repeated product factors](S16.md) | S16 |
| Sum a chain of tensor cores | [Tensor train functions](S18.md) | S18 |
