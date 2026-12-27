#ifndef MESH_ADAPTERS_PROBABILITY_H
#define MESH_ADAPTERS_PROBABILITY_H
#include <mesh/formats/legacy.h>
#include <mesh/formats/process.h>
#include <mesh/formats/structured_discrete.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Inputs and policies are borrowed for the call. Returned values belong to the
 * caller and must be released. On failure, output pointers are unchanged. */

/** Import `MeshGroupedBernoulliInput` as `legacy.fp_groups@1`, with binary64 probabilities and
 * independent groups. */
MESH_PUBLIC MeshApiStatus mesh_probability_groups(MeshContext *, const MeshGroupedBernoulliInput *, MeshValue **);

/** Request `distribution.moments12` for a grouped model or Bernoulli PGF to obtain the mean and
 * population variance. For a weighted summary the tuple contains a mean vector and a
 * row-major population covariance vector. Use an enclosed policy for interval results. */
MESH_PUBLIC MeshApiStatus mesh_probability_moments(MeshContext *, const MeshValue *, const MeshPolicy *, MeshValue **);

/** Import finite scoped factor tables and an elimination order. The order determines the axes
 * retained by a marginal. */
MESH_PUBLIC MeshApiStatus mesh_probability_factors(MeshContext *ctx, const MeshFactorGraphInput *input,
                                       MeshValue **out);

/** Import one signed Q or interval factor table through `factor.graph@1/observable-input`. The
 * returned observable can be paired with a compatible nonnegative weight graph. */
MESH_PUBLIC MeshApiStatus mesh_probability_factor_observable(MeshContext *ctx, const MeshFactorGraphInput *input,
                                                 MeshValue **out);

/** Sum finite function weights over all axes. A factor graph requires a complete elimination
 * order. */
MESH_PUBLIC MeshApiStatus mesh_probability_total(MeshContext *ctx, const MeshValue *weights, const MeshPolicy *policy,
                                     MeshValue **out);

/** Eliminate the axes named in a factor graph’s supplied elimination order. The retained axes
 * stay in their original order. */
MESH_PUBLIC MeshApiStatus mesh_probability_marginal(MeshContext *ctx, const MeshValue *factors,
                                        const MeshPolicy *policy, MeshValue **out);

/** Normalize compatible nonnegative weights with a certified positive total. Use an enclosed
 * policy for interval weights. */
MESH_PUBLIC MeshApiStatus mesh_probability_normalize(MeshContext *ctx, const MeshValue *weights,
                                         const MeshPolicy *policy, MeshValue **out);

/** Return the expectation of an observable under nonnegative weights with positive total. The
 * operand order is weights then observable. */
MESH_PUBLIC MeshApiStatus mesh_probability_expectation(MeshContext *ctx, const MeshValue *weights,
                                           const MeshValue *observable, const MeshPolicy *policy,
                                           MeshValue **out);

/** Import the exact rational initial distribution and transition matrix from
 * `MeshMarkovRationalInput`. Each distribution must have unit mass. */
MESH_PUBLIC MeshApiStatus mesh_probability_markov(MeshContext *ctx, const MeshMarkovRationalInput *input,
                                      MeshValue **out);

/** Validate the stochastic input as exact rationals and enclose the entries in binary64
 * intervals. Select an enclosed policy when querying the resulting chain. */
MESH_PUBLIC MeshApiStatus mesh_probability_markov_enclosed(MeshContext *ctx, const MeshMarkovRationalInput *input,
                                               MeshValue **out);

/** Return the state distribution after the supplied number of Markov steps. Zero steps returns
 * the initial distribution. */
MESH_PUBLIC MeshApiStatus mesh_probability_markov_evolve(MeshContext *ctx, const MeshValue *chain, uint64_t steps,
                                             const MeshPolicy *policy, MeshValue **out);

/** Condition the evolved Markov distribution on the supplied state indices. The selected event
 * must have positive probability. */
MESH_PUBLIC MeshApiStatus mesh_probability_markov_condition(MeshContext *ctx, const MeshValue *chain, uint64_t steps,
                                                const uint64_t *indices, size_t count,
                                                const MeshPolicy *policy, MeshValue **out);

/** Evaluate a signed rational reward at the requested Markov step. Provide a numerator
 * magnitude and a positive denominator per state. An optional array of zero or one flags
 * selects negative rewards. */
MESH_PUBLIC MeshApiStatus mesh_probability_markov_expectation(MeshContext *ctx, const MeshValue *chain, uint64_t steps,
                                                  const uint64_t *numerators, const uint64_t *denominators,
                                                  const uint64_t *negative, size_t count,
                                                  const MeshPolicy *policy, MeshValue **out);

/** Import exact grouped Bernoulli probabilities from `MeshBernoulliPgfInput`. */
MESH_PUBLIC MeshApiStatus mesh_probability_pgf(MeshContext *ctx, const MeshBernoulliPgfInput *input,
                                   MeshValue **out);

/** Import interval grouped Bernoulli probabilities from `MeshBernoulliIntervalPgfInput`. Select
 * an enclosed policy for the resulting queries. */
MESH_PUBLIC MeshApiStatus mesh_probability_pgf_interval(MeshContext *ctx, const MeshBernoulliIntervalPgfInput *input,
                                            MeshValue **out);

/** Return the probability mass entries for counts from zero through the inclusive cutoff `k`,
 * subject to the explicit-output limits. */
MESH_PUBLIC MeshApiStatus mesh_probability_pgf_prefix_pmf(MeshContext *ctx, const MeshValue *pgf, uint64_t k,
                                              const MeshPolicy *policy, MeshValue **out);

/** Return the probability of at most `k` successes in the grouped Bernoulli model. */
MESH_PUBLIC MeshApiStatus mesh_probability_pgf_cdf_prefix(MeshContext *ctx, const MeshValue *pgf, uint64_t k,
                                             const MeshPolicy *policy, MeshValue **out);

/** Import `MeshStatsInput` and aggregate its integer rows and nonnegative weights into
 * sufficient statistics. */
MESH_PUBLIC MeshApiStatus mesh_probability_weighted_summary(MeshContext *ctx, const MeshStatsInput *input,
                                                MeshValue **out);

/** Import `MeshNumericStatsInput` and aggregate exact rational or interval weighted rows. Use
 * the enclosed policy when querying interval summaries. */
MESH_PUBLIC MeshApiStatus mesh_probability_weighted_summary_numeric(MeshContext *ctx, const MeshNumericStatsInput *input,
                                                        MeshValue **out);

/** Merge sufficient statistics with matching feature counts and arithmetic domains. Query the
 * merged mean and covariance with `mesh_probability_moments`. */
MESH_PUBLIC MeshApiStatus mesh_probability_merge_summaries(MeshContext *ctx, const MeshValue *left, const MeshValue *right,
                                               const MeshPolicy *policy, MeshValue **out);
#ifdef __cplusplus
}
#endif
#endif
