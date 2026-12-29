# Comparing computational costs

Separate the size of the mathematical object, the size of the supplied representation and the size of the answer. Compare methods that receive the same information. If another method accepts factors directly, include it alongside any dense baseline.

## A factored matrix

For `A = U Vᵀ`, let `U` have shape `m × r`, `V` have shape `n × r` and `x` have length `n`. Compute `z = Vᵀ x`, then `y = U z`. Each of the `r` inner products in the first step uses `n` entries. Each of the `m` outputs in the second step uses `r` entries.

| Quantity | Dense A | Supplied factors |
| --- | ---: | ---: |
| Matrix coefficients | mn | r(m+n) |
| Scalar multiply-adds for one action | mn | r(m+n) |
| Output entries | m | m |
| Intermediate in the two-step formula | None | r |

For square order 1,024 and rank four, the comparison is 1,048,576 versus 8,192 coefficients. The ratio 128 describes coefficient counts. It predicts neither elapsed time nor the ratio of tracked bytes. At `r ≥ mn/(m+n)` the factors no longer reduce this storage count.

To apply the factors in Mesh, see [low-rank matrices](../specialists/S20.md).
The 8,192 entries count mathematical coefficients. A typed rational
descriptor also carries signs, limb counts and pointers. Retained
coefficients, temporary arithmetic and the output vector all contribute
to live storage.

## Growth during composition

For a sum of `R` products over axes of lengths `dᵢ`, coefficient storage is `R Σ dᵢ` for positive axis count. Multiplying two such sums distributively can create `R S` terms. A tensor train uses `Σ rᵢ₋₁ dᵢ rᵢ` coefficients. Rank growth can make the intermediate more expensive than either input.

When the only requested result is the sum of a product, the planner can
replace multiplication followed by summation with a direct contraction.
It still visits pairs of terms but can avoid storing the product. Inspect
[the plan](../guides/graphs-and-plans.md) for `fusion=F01` before using
that storage estimate.

A compact solution count such as `2ⁿ` stores an exponent. Its explicit binary integer needs `n+1` bits. Even when the number of arithmetic operations grows slowly, denominator and numerator widths can dominate exact computation.

## Establish advantage for your workload

Measure descriptor preparation, import, planning, execution and decoding separately. Compare a single query and a batch. For a reusable plan with setup cost `P` and run cost `R`, the average over `k` runs is `P/k + R` before per-run input and output costs. Check a direct calculation at small scale and then vary rank, width and output size independently. See [measurement](../performance/methodology.md).

## Compare the same observation

For repeated queries, let one method have setup cost A and cost a per
query, and another have setup B and cost b per query. If A exceeds B and
a is smaller than b, the first wins on total time exactly when
`k > (A − B)/(b − a)` for k identical-cost queries. At equality the two
costs tie. With a 12 ms setup difference and a 3 ms saving per query,
the first strictly faster batch has five queries. These are illustrative
numbers. Measure both methods on the same inputs and include output handling.

The calculation assumes that setup remains valid. If a new input changes
the graph signature, count recompilation. If a sparse product fills in,
measure the largest intermediate. If the application requests a whole
table from a compact handle, include the table's storage while the handle
is still live. For example, a [checked factor tree](../guides/combining-specialists.md#reuse-a-checked-factor-model)
can be useful for many bag marginals while one oversized bag can make
preparation infeasible. A time advantage cannot compensate for a working
set that exceeds the available memory.

[Choose a measurement](../performance/index.md) · [Check resource limits](../performance/resource-measurement.md)
