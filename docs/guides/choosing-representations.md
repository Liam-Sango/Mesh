# Choose a representation

Write down one representative input and the smallest result the application will accept. Label the axes, identify the arithmetic domain, and record which dimensions or factors could grow. Use the following table to shortlist a representation before writing import code.

| Input structure | Consider | Main risk |
| --- | --- | --- |
| A few sums of independent axis products | [Separated functions](../specialists/S15.md) | Pairwise term growth |
| Many identical factors | [Repeated products](../specialists/S16.md) | Exact result width |
| A chain of local dependencies | [Tensor trains](../specialists/S18.md) | Bond ranks |
| A factored operator on a product space | [Kronecker](../specialists/S17.md) or [matrix product](../specialists/S19.md) | Rank growth on application |
| Thin matrix factors | [Low rank](../specialists/S20.md) | A high rank can exceed dense storage |
| Irregular nonzeros or narrow diagonals | [CSR](../specialists/S21.md) or [banded](../specialists/S22.md) | Fill during multiplication |
| Independent choices or binary equations | [Product sets](../specialists/S13.md) or [GF(2) constraints](../specialists/S11.md) | Coupling between choices |
| Repeated states or shared logical suffixes | [Automata](../specialists/S31.md) or [decision diagrams](../specialists/S32.md) | State count and variable order |
| Scheduled constraints or weighted decisions | [Frontier compiler](../specialists/S57.md), [circuits](../specialists/S56.md) and [sampling](../specialists/S59.md) | Live frontier size, smoothing and random bit budget |
| Sparse families of subsets | [Zero-suppressed diagrams](../specialists/S58.md) | Missing variables mean exclusion |
| Numeric leaves under Boolean tests | [Algebraic diagrams](../specialists/S60.md) | Node pairs and exact coefficient growth |
| Functions of counts or explicit permutation groups | [Histogram tables](../specialists/S61.md) or [orbit counts](../specialists/S63.md) | Histogram count or full group size |
| Stochastic matrix with a proposed state partition | [Exact lumping](../specialists/S62.md) and [Markov evolution](../specialists/S37.md) | Unequal outgoing block sums or rewards |
| Samples without replacement and affine updates | [Population observations](../specialists/S65.md) and [moment transfer](../specialists/S91.md) | Mixed basis size and coefficient growth |
| Exact linear systems | [Block, sparse, dense and interface solves](../mathematics/exact-systems.md) | Factor reuse, fill, boundary width and denominator growth |
| Sparse least squares, iterative solves and conductance graphs | [Verified linear systems](../mathematics/verified-systems.md) | Rank, residual-to-error bounds and symbolic fill |
| Polynomial batches, Taylor coefficients or dyadic grids | [Polynomial, jet and Haar transforms](../mathematics/transforms.md) | Degree, coefficient growth, reconstruction range and weighted loss |
| Spectral solves, nested blocks or reduced states | [Spectral solves and reduced models](../mathematics/reduction.md) | Basis checks, stored factors, tensor loss and accumulated defects |
| Curvature, convex objectives or directional bounds | [Optimization and convex support](../mathematics/optimization.md) | Domain guards, witnesses, basis counts and matching directions |
| Grammars, ranked trees, subset tables, matroids or sampling | [Combinatorics and sampling](../mathematics/combinatorics.md) | Normal forms, explicit table sizes, rank certificates and sampling assumptions |
| Continuous functions, integrals, roots and flows | [Validated continuous calculations](../mathematics/validated.md) | Analytic tail evidence, box inclusion, regular branches and propagated errors |
| Few interactions per variable | [Factor graphs](../specialists/S33.md) | Width of the elimination order |
| Factor tables with a proposed tree of overlapping bags | [Checked decomposition](../specialists/S51.md) and [reusable messages](../specialists/S52.md) | Bag cardinality products and retained messages |
| Repeated independent trials | [Moments](../specialists/S02.md), [parity](../specialists/S05.md) or [distribution](../specialists/S38.md) | Independence assumptions and degree cutoff |
| A local kernel on a factored grid | [Stencil](../specialists/S47.md) or [filter](../specialists/S48.md) | Boundary convention and separability |
| Repeated calculations with shared expressions | [Forward](../specialists/S45.md) or [reverse](../specialists/S46.md) differentiation | Number of directions and retained intermediates |

## Check the observation before committing to an import

If the input is a product of binary tables and the result is a single sum,
check whether repeated tables have an explicit grouping. A grouped product
can replace a long list of identical factors with a repeat count. If the
result instead needs arbitrary coordinate queries, compare the
[CP point request](../reference/operations/function.evaluate.md) with the
[grouped multiplicity request](../reference/operations/function.evaluate_counts.md).
The latter needs a count for each local value in each group.

A stencil and a filter can use the same tap arrays with different results.
The stencil adds axis-local actions and reads `j+s`. The convolution filter
applies the product of local actions and reads `j−s`. See
[grid conventions](../mathematics/grid.md).

## Distinguish shape from semantics

Two labelled vectors with equal length can describe different coordinates. A matrix with many zero entries need not have low rank. A recurrence can summarize a distant term without providing a cheap list of all earlier terms. Validate these assumptions in the host application before import.

For a concrete decision, a 1,024-square diagonal matrix has only 1,024 potentially nonzero entries but can have full rank. A zero-bandwidth representation can preserve the diagonal much more cheaply than two full-rank factors. For a dense outer product, the opposite choice is appropriate.

[All specialist tasks](../specialists/index.md) · [Import a descriptor](importing-data.md) · [Check downstream formats](../reference/formats/index.md)
