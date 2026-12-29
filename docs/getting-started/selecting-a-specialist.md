# Choose a specialist for a calculation

Start with one question about your data. For example, suppose a model
provides a matrix as two thin factors. Do you need the product with a
vector, four entries, a sum or the entire matrix? The output determines
how much of the factorization can stay intact.

## Start from the structure you already have

| Available input | Requested observation | First route to investigate | Check before committing |
| --- | --- | --- | --- |
| Two thin factors | Matrix action | [S20](../specialists/S20.md) | Inner labels, rank and coefficient growth |
| Sorted rows with few nonzeros | Matrix action or sparse product | [S21](../specialists/S21.md) | Fill in the product can exceed storage limits |
| A chain of local factors | Contraction | [S17–S19](../mathematics/tensor.md) | Intermediate bond widths |
| A sum of products on a grid | Filtering and a small output tile | [Field tutorial](../tutorials/fields.md) | Boundary convention, surviving labels and permission for dense output |
| A factor model and proposed bag tree | Many local marginals | [S51 and S52](../guides/combining-specialists.md#reuse-a-checked-factor-model) | Largest bag table, preparation cost and reuse |
| A transition matrix and partition | Probability of a block at a later step | [S62 and S37](../guides/combining-specialists.md#evolve-a-smaller-markov-chain) | Every state in a block must agree on outgoing block probabilities |
| A black-box function with no supplied structure | Values at selected points | [Representation guide](../guides/choosing-representations.md) | Identify a supported descriptor or evaluate directly in the host |

## Follow one request

1. Find the [specialist](../specialists/index.md) by task. For the two thin
   factors, check the [low-rank identity](../mathematics/matrix.md) and
   [matrix tutorial](../tutorials/linear-algebra.md).
2. Match the host descriptor to an [import selector](../reference/formats/imports.md).
   Check the stored format after import. When reusing an existing handle,
   start with its description instead.
3. Open the request from the specialist's operation table. Match **all**
   operands in order, then check attributes, arithmetic domain and output
   guarantee. Two implementations of the same request may take different
   representations. [Read the evidence columns](../guides/extracting-results.md#read-an-operation-table).
4. Start with an ordinary [call](../guides/calling-operations.md). For
   repeated applications or multiple connected requests, inspect the
   [compiled plan](../guides/graphs-and-plans.md). A specialist ID selects
   a family. An implementation ID selects one registration.
5. Compare a small case with a direct calculation. Increase the dimension
   and rank separately, observing [work and storage](../performance/resource-measurement.md).
   Include the cost of obtaining the factors and decoding the requested answer.

If all entries must eventually be written, count those writes in both
implementations. A small intermediate can still help, but exporting an
entire matrix costs at least one write per entry. Revisit the output
contract before increasing a resource limit.
