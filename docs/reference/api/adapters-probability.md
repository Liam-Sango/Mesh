# mesh/adapters/probability.h

[API index](index.md) · [Status and ownership](../errors.md) · [Types](../types/index.md)

Adapters borrow inputs and policies for the call. For routed adapters, a null policy selects the library defaults. A successful result is owned and released with `mesh_value_release`, and failure leaves the output pointer unchanged. Invalid required arguments return `MESH_INVALID`. Import or execution status follows the underlying format, route, numerical policy, and budget.

[Host integration](../../guides/application-adapter.md) · [Calls and pins](../../guides/calling-operations.md)

## mesh_probability_groups

```c
MeshApiStatus mesh_probability_groups(MeshContext *, const MeshGroupedBernoulliInput *, MeshValue **);
```

Import `MeshGroupedBernoulliInput` as `legacy.fp_groups@1`, with binary64 probabilities and independent groups.

## mesh_probability_moments

```c
MeshApiStatus mesh_probability_moments(MeshContext *, const MeshValue *, const MeshPolicy *, MeshValue **);
```

Request `distribution.moments12` for a grouped model or Bernoulli PGF to obtain the mean and population variance. For a weighted summary the tuple contains a mean vector and a row-major population covariance vector. Use an enclosed policy for interval results.

## mesh_probability_factors

```c
MeshApiStatus mesh_probability_factors(MeshContext *ctx, const MeshFactorGraphInput *input,
                                       MeshValue **out);
```

Import finite scoped factor tables and an elimination order. The order determines the axes retained by a marginal.

## mesh_probability_factor_observable

```c
MeshApiStatus mesh_probability_factor_observable(MeshContext *ctx, const MeshFactorGraphInput *input,
                                                 MeshValue **out);
```

Import one signed Q or interval factor table through `factor.graph@1/observable-input`. The returned observable can be paired with a compatible nonnegative weight graph.

## mesh_probability_total

```c
MeshApiStatus mesh_probability_total(MeshContext *ctx, const MeshValue *weights, const MeshPolicy *policy,
                                     MeshValue **out);
```

Sum finite function weights over all axes. A factor graph requires a complete elimination order.

## mesh_probability_marginal

```c
MeshApiStatus mesh_probability_marginal(MeshContext *ctx, const MeshValue *factors,
                                        const MeshPolicy *policy, MeshValue **out);
```

Eliminate the axes named in a factor graph’s supplied elimination order. The retained axes stay in their original order.

## mesh_probability_normalize

```c
MeshApiStatus mesh_probability_normalize(MeshContext *ctx, const MeshValue *weights,
                                         const MeshPolicy *policy, MeshValue **out);
```

Normalize compatible nonnegative weights with a certified positive total. Use an enclosed policy for interval weights.

## mesh_probability_expectation

```c
MeshApiStatus mesh_probability_expectation(MeshContext *ctx, const MeshValue *weights,
                                           const MeshValue *observable, const MeshPolicy *policy,
                                           MeshValue **out);
```

Return the expectation of an observable under nonnegative weights with positive total. The operand order is weights then observable.

## mesh_probability_markov

```c
MeshApiStatus mesh_probability_markov(MeshContext *ctx, const MeshMarkovRationalInput *input,
                                      MeshValue **out);
```

Import the exact rational initial distribution and transition matrix from `MeshMarkovRationalInput`. Each distribution must have unit mass.

## mesh_probability_markov_enclosed

```c
MeshApiStatus mesh_probability_markov_enclosed(MeshContext *ctx, const MeshMarkovRationalInput *input,
                                               MeshValue **out);
```

Validate the stochastic input as exact rationals and enclose the entries in binary64 intervals. Select an enclosed policy when querying the resulting chain.

## mesh_probability_markov_evolve

```c
MeshApiStatus mesh_probability_markov_evolve(MeshContext *ctx, const MeshValue *chain, uint64_t steps,
                                             const MeshPolicy *policy, MeshValue **out);
```

Return the state distribution after the supplied number of Markov steps. Zero steps returns the initial distribution.

## mesh_probability_markov_condition

```c
MeshApiStatus mesh_probability_markov_condition(MeshContext *ctx, const MeshValue *chain, uint64_t steps,
                                                const uint64_t *indices, size_t count,
                                                const MeshPolicy *policy, MeshValue **out);
```

Condition the evolved Markov distribution on the supplied state indices. The selected event must have positive probability.

## mesh_probability_markov_expectation

```c
MeshApiStatus mesh_probability_markov_expectation(MeshContext *ctx, const MeshValue *chain, uint64_t steps,
                                                  const uint64_t *numerators, const uint64_t *denominators,
                                                  const uint64_t *negative, size_t count,
                                                  const MeshPolicy *policy, MeshValue **out);
```

Evaluate a signed rational reward at the requested Markov step. Provide a numerator magnitude and a positive denominator per state. An optional array of zero or one flags selects negative rewards.

## mesh_probability_pgf

```c
MeshApiStatus mesh_probability_pgf(MeshContext *ctx, const MeshBernoulliPgfInput *input,
                                   MeshValue **out);
```

Import exact grouped Bernoulli probabilities from `MeshBernoulliPgfInput`.

## mesh_probability_pgf_interval

```c
MeshApiStatus mesh_probability_pgf_interval(MeshContext *ctx, const MeshBernoulliIntervalPgfInput *input,
                                            MeshValue **out);
```

Import interval grouped Bernoulli probabilities from `MeshBernoulliIntervalPgfInput`. Select an enclosed policy for the resulting queries.

## mesh_probability_pgf_prefix_pmf

```c
MeshApiStatus mesh_probability_pgf_prefix_pmf(MeshContext *ctx, const MeshValue *pgf, uint64_t k,
                                              const MeshPolicy *policy, MeshValue **out);
```

Return the probability mass entries for counts from zero through the inclusive cutoff `k`, subject to the explicit-output limits.

## mesh_probability_pgf_cdf_prefix

```c
MeshApiStatus mesh_probability_pgf_cdf_prefix(MeshContext *ctx, const MeshValue *pgf, uint64_t k,
                                             const MeshPolicy *policy, MeshValue **out);
```

Return the probability of at most `k` successes in the grouped Bernoulli model.

## mesh_probability_weighted_summary

```c
MeshApiStatus mesh_probability_weighted_summary(MeshContext *ctx, const MeshStatsInput *input,
                                                MeshValue **out);
```

Import `MeshStatsInput` and aggregate its integer rows and nonnegative weights into sufficient statistics.

## mesh_probability_weighted_summary_numeric

```c
MeshApiStatus mesh_probability_weighted_summary_numeric(MeshContext *ctx, const MeshNumericStatsInput *input,
                                                        MeshValue **out);
```

Import `MeshNumericStatsInput` and aggregate exact rational or interval weighted rows. Use the enclosed policy when querying interval summaries.

## mesh_probability_merge_summaries

```c
MeshApiStatus mesh_probability_merge_summaries(MeshContext *ctx, const MeshValue *left, const MeshValue *right,
                                               const MeshPolicy *policy, MeshValue **out);
```

Merge sufficient statistics with matching feature counts and arithmetic domains. Query the merged mean and covariance with `mesh_probability_moments`.
