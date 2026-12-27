/* Typed convenience calls build borrowed descriptors and requests. Keep local arrays alive
 * through dispatch and release temporary handles on every exit. */
#include <mesh/mesh.h>
#include <mesh/adapters/int.h>
#include <mesh/adapters/vector.h>
#include <mesh/adapters/tensor.h>
#include <mesh/adapters/probability.h>
#include <mesh/adapters/symbolic.h>
#include <mesh/adapters/graph.h>
#include <mesh/adapters/fields.h>
#include <mesh/adapters/simulation.h>
#include <mesh/adapters/learning.h>

/* Publish handles only after the underlying operation succeeds. */
static MeshApiStatus adapters_import_value(MeshContext *c, const char *id, const void *in, size_t size,
                                  MeshValue **out)
{
    MeshValue *value = NULL;
    MeshApiStatus s;
    if (!c || !in || !out)
        return MESH_INVALID;
    s = mesh_value_import(c, id, in, size, &value);
    if (s == MESH_OK)
        *out = value;
    else
        mesh_value_release(value);
    return s;
}
static MeshApiStatus call_request(MeshContext *c, const MeshRequest *request, const MeshValue *const *in,
                                  size_t n, const MeshPolicy *p, MeshValue **out)
{
    MeshValue *value = NULL;
    MeshApiStatus s;
    if (!c || !out)
        return MESH_INVALID;
    for (size_t i = 0; i < n; ++i)
        if (!in[i])
            return MESH_INVALID;
    s = mesh_call(c, request, in, n, p, &value);
    if (s == MESH_OK)
        *out = value;
    else
        mesh_value_release(value);
    return s;
}
static MeshApiStatus call_value(MeshContext *c, const char *op, const MeshValue *const *in, size_t n,
                                const MeshPolicy *p, MeshValue **out)
{
    const MeshRequest request = {.operation_id = op};
    return call_request(c, &request, in, n, p, out);
}
static MeshApiStatus call_u64(MeshContext *ctx, const char *op, const char *key, uint64_t value,
                             const MeshValue *const *args, size_t count, const MeshPolicy *policy, MeshValue **out)
{
    const MeshAttr attr = {.key = key, .kind = MESH_ATTR_U64, .as.u64 = value};
    const MeshRequest request = {op, &attr, 1};
    return call_request(ctx, &request, args, count, policy, out);
}

static MeshApiStatus call_u64_list(MeshContext *ctx, const char *op, const char *key, const uint64_t *values,
                                  size_t count, const MeshValue *input, const MeshPolicy *policy, MeshValue **out)
{
    if (count && !values)
        return MESH_INVALID;
    const MeshAttr attr = {.key = key, .kind = MESH_ATTR_U64_LIST, .as.u64_list = {values, count}};
    const MeshRequest request = {op, &attr, 1};
    const MeshValue *args[] = {input};
    return call_request(ctx, &request, args, 1, policy, out);
}

MeshApiStatus mesh_int_constraints(MeshContext *c, const MeshConstraintsInput *in, MeshValue **out)
{
    return adapters_import_value(c, "bool.constraints@1", in, sizeof *in, out);
}
MeshApiStatus mesh_int_count(MeshContext *c, const MeshValue *v0, const MeshPolicy *p, MeshValue **out)
{
    const MeshValue *v[] = {v0};
    return call_value(c, "constraints.count", v, 1, p, out);
}
MeshApiStatus mesh_int_witness(MeshContext *c, const MeshValue *v0, const MeshPolicy *p, MeshValue **out)
{
    const MeshValue *v[] = {v0};
    return call_value(c, "constraints.witness", v, 1, p, out);
}
MeshApiStatus mesh_int_affine(MeshContext *ctx, const MeshIntegerAffine *input, MeshValue **out)
{
    return adapters_import_value(ctx, "legacy.integer_affine@1", input, sizeof *input, out);
}
MeshApiStatus mesh_int_modular_affine(MeshContext *ctx, const MeshModularAffineInput *input,
                                      MeshValue **out)
{
    return adapters_import_value(ctx, "map.modular_affine@1", input, sizeof *input, out);
}
MeshApiStatus mesh_int_compose(MeshContext *ctx, const MeshValue *outer, const MeshValue *inner,
                               const MeshPolicy *policy, MeshValue **out)
{
    const MeshValue *args[] = {outer, inner};
    return call_value(ctx, "map.compose", args, 2, policy, out);
}
MeshApiStatus mesh_int_compare_affine(MeshContext *ctx, const MeshValue *left, const MeshValue *right,
                                      uint64_t bits, const MeshPolicy *policy, MeshValue **out)
{
    const MeshValue *args[] = {left, right};
    return call_u64(ctx, "map.compare", "bits", bits, args, 2, policy, out);
}
MeshApiStatus mesh_int_compare_modular(MeshContext *ctx, const MeshValue *left, const MeshValue *right,
                                       const MeshPolicy *policy, MeshValue **out)
{
    const MeshValue *args[] = {left, right};
    return call_value(ctx, "map.compare", args, 2, policy, out);
}
MeshApiStatus mesh_int_dyadic_count(MeshContext *ctx, const MeshDyadicCountInput *input, MeshValue **out)
{
    return adapters_import_value(ctx, "count.dyadic_sparse@1", input, sizeof *input, out);
}
MeshApiStatus mesh_int_compare_counts(MeshContext *ctx, const MeshValue *left, const MeshValue *right,
                                      const MeshPolicy *policy, MeshValue **out)
{
    const MeshValue *args[] = {left, right};
    return call_value(ctx, "count.compare", args, 2, policy, out);
}
MeshApiStatus mesh_int_binary_affine(MeshContext *ctx, const MeshAffineGF2Input *input, MeshValue **out)
{
    return adapters_import_value(ctx, "bool.affine@1", input, sizeof *input, out);
}
MeshApiStatus mesh_int_evaluate_bits(MeshContext *ctx, const MeshValue *map, const uint64_t *input,
                                     size_t count, const MeshPolicy *policy, MeshValue **out)
{
    return call_u64_list(ctx, "map.evaluate", "input", input, count, map, policy, out);
}
MeshApiStatus mesh_vector_dense(MeshContext *c, const MeshNumericVectorInput *in, MeshValue **out)
{
    return adapters_import_value(c, "vector.number@1", in, sizeof *in, out);
}
MeshApiStatus mesh_vector_factors(MeshContext *c, const MeshCpI64Input *in, MeshValue **out)
{
    return adapters_import_value(c, "function.cp@1/i64-input", in, sizeof *in, out);
}
MeshApiStatus mesh_vector_dot(MeshContext *c, const MeshValue *v0, const MeshValue *v1, const MeshPolicy *p,
                              MeshValue **out)
{
    const MeshValue *v[] = {v0, v1};
    return call_value(c, "function.contract", v, 2, p, out);
}
MeshApiStatus mesh_vector_sum(MeshContext *c, const MeshValue *v0, const MeshPolicy *p, MeshValue **out)
{
    const MeshValue *v[] = {v0};
    return call_value(c, "function.sum", v, 1, p, out);
}
MeshApiStatus mesh_vector_apply(MeshContext *c, const MeshValue *operator_value, const MeshValue *vector,
                                const MeshPolicy *p, MeshValue **out)
{
    const MeshValue *inputs[] = {operator_value, vector};
    return call_value(c, "linear.apply", inputs, 2, p, out);
}
MeshApiStatus mesh_vector_condition(MeshContext *c, const MeshValue *vector, const uint64_t *axes,
                                    const uint64_t *indices, size_t count, const MeshPolicy *p, MeshValue **out)
{
    if (count && (!axes || !indices))
        return MESH_INVALID;
    const MeshAttr attrs[] = {
        {.key = "axes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {axes, count}},
        {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {indices, count}}};
    const MeshRequest request = {"function.condition", attrs, 2};
    const MeshValue *inputs[] = {vector};
    return call_request(c, &request, inputs, 1, p, out);
}
MeshApiStatus mesh_tensor_cp(MeshContext *c, const MeshCpInput *in, MeshValue **out)
{
    return adapters_import_value(c, "function.cp@1", in, sizeof *in, out);
}
MeshApiStatus mesh_tensor_tt(MeshContext *c, const MeshTtInput *in, MeshValue **out)
{
    return adapters_import_value(c, "function.tt@1", in, sizeof *in, out);
}
MeshApiStatus mesh_tensor_mpo(MeshContext *c, const MeshMpoInput *in, MeshValue **out)
{
    return adapters_import_value(c, "linear.mpo@1", in, sizeof *in, out);
}
MeshApiStatus mesh_tensor_contract(MeshContext *c, const MeshValue *v0, const MeshValue *v1,
                                   const MeshPolicy *p, MeshValue **out)
{
    const MeshValue *v[] = {v0, v1};
    return call_value(c, "function.contract", v, 2, p, out);
}
MeshApiStatus mesh_tensor_sum(MeshContext *c, const MeshValue *v0, const MeshPolicy *p, MeshValue **out)
{
    const MeshValue *v[] = {v0};
    return call_value(c, "function.sum", v, 1, p, out);
}
MeshApiStatus mesh_tensor_slice(MeshContext *c, const MeshValue *tensor, const uint64_t *axes,
                                const uint64_t *indices, size_t count, const MeshPolicy *p, MeshValue **out)
{
    return mesh_vector_condition(c, tensor, axes, indices, count, p, out);
}
MeshApiStatus mesh_probability_groups(MeshContext *c, const MeshGroupedBernoulliInput *in, MeshValue **out)
{
    return adapters_import_value(c, "legacy.fp_groups@1", in, sizeof *in, out);
}
MeshApiStatus mesh_probability_moments(MeshContext *c, const MeshValue *v0, const MeshPolicy *p,
                                       MeshValue **out)
{
    const MeshValue *v[] = {v0};
    return call_value(c, "distribution.moments12", v, 1, p, out);
}
MeshApiStatus mesh_probability_factors(MeshContext *ctx, const MeshFactorGraphInput *input, MeshValue **out)
{
    return adapters_import_value(ctx, "factor.graph@1", input, sizeof *input, out);
}
MeshApiStatus mesh_probability_factor_observable(MeshContext *ctx, const MeshFactorGraphInput *input,
                                                 MeshValue **out)
{
    return adapters_import_value(ctx, "factor.graph@1/observable-input", input, sizeof *input, out);
}
MeshApiStatus mesh_probability_total(MeshContext *ctx, const MeshValue *weights, const MeshPolicy *policy,
                                     MeshValue **out)
{
    const MeshValue *args[] = {weights};
    return call_value(ctx, "function.sum", args, 1, policy, out);
}
MeshApiStatus mesh_probability_marginal(MeshContext *ctx, const MeshValue *factors,
                                        const MeshPolicy *policy, MeshValue **out)
{
    const MeshValue *args[] = {factors};
    return call_value(ctx, "function.marginal", args, 1, policy, out);
}
MeshApiStatus mesh_probability_normalize(MeshContext *ctx, const MeshValue *weights,
                                         const MeshPolicy *policy, MeshValue **out)
{
    const MeshValue *args[] = {weights};
    return call_value(ctx, "distribution.normalize", args, 1, policy, out);
}
MeshApiStatus mesh_probability_expectation(MeshContext *ctx, const MeshValue *weights,
                                           const MeshValue *observable, const MeshPolicy *policy,
                                           MeshValue **out)
{
    const MeshValue *args[] = {weights, observable};
    return call_value(ctx, "distribution.expectation", args, 2, policy, out);
}
MeshApiStatus mesh_probability_markov(MeshContext *ctx, const MeshMarkovRationalInput *input, MeshValue **out)
{
    return adapters_import_value(ctx, "distribution.markov@1", input, sizeof *input, out);
}
MeshApiStatus mesh_probability_markov_enclosed(MeshContext *ctx, const MeshMarkovRationalInput *input, MeshValue **out)
{
    return adapters_import_value(ctx, "distribution.markov@1/enclosed-input", input, sizeof *input, out);
}
MeshApiStatus mesh_probability_markov_evolve(MeshContext *ctx, const MeshValue *chain, uint64_t steps,
                                             const MeshPolicy *policy, MeshValue **out)
{
    const MeshValue *args[] = {chain};
    return call_u64(ctx, "distribution.evolve", "steps", steps, args, 1, policy, out);
}
MeshApiStatus mesh_probability_markov_condition(MeshContext *ctx, const MeshValue *chain, uint64_t steps,
                                                const uint64_t *indices, size_t count,
                                                const MeshPolicy *policy, MeshValue **out)
{
    const MeshValue *args[] = {chain};
    const MeshAttr attrs[] = {{"steps", MESH_ATTR_U64, {.u64 = steps}},
                              {"indices", MESH_ATTR_U64_LIST, {.u64_list = {indices, count}}}};
    const MeshRequest request = {"distribution.condition", attrs, 2};
    return call_request(ctx, &request, args, 1, policy, out);
}
MeshApiStatus mesh_probability_markov_expectation(MeshContext *ctx, const MeshValue *chain, uint64_t steps,
                                                  const uint64_t *numerators, const uint64_t *denominators,
                                                  const uint64_t *negative, size_t count,
                                                  const MeshPolicy *policy, MeshValue **out)
{
    const MeshValue *args[] = {chain};
    const MeshAttr attrs[] = {{"steps", MESH_ATTR_U64, {.u64 = steps}},
                              {"numerators", MESH_ATTR_U64_LIST, {.u64_list = {numerators, count}}},
                              {"denominators", MESH_ATTR_U64_LIST, {.u64_list = {denominators, count}}},
                              {"negative", MESH_ATTR_U64_LIST, {.u64_list = {negative, count}}}};
    const MeshRequest request = {"distribution.expectation", attrs, negative ? 4 : 3};
    return call_request(ctx, &request, args, 1, policy, out);
}
MeshApiStatus mesh_probability_pgf(MeshContext *ctx, const MeshBernoulliPgfInput *input, MeshValue **out)
{
    return adapters_import_value(ctx, "distribution.bernoulli_pgf@1", input, sizeof *input, out);
}
MeshApiStatus mesh_probability_pgf_interval(MeshContext *ctx, const MeshBernoulliIntervalPgfInput *input, MeshValue **out)
{
    return adapters_import_value(ctx, "distribution.bernoulli_pgf@1/interval-input", input, sizeof *input, out);
}
MeshApiStatus mesh_probability_pgf_prefix_pmf(MeshContext *ctx, const MeshValue *pgf, uint64_t k,
                                              const MeshPolicy *policy, MeshValue **out)
{
    const MeshValue *args[] = {pgf};
    return call_u64(ctx, "distribution.prefix_pmf", "k", k, args, 1, policy, out);
}
MeshApiStatus mesh_probability_pgf_cdf_prefix(MeshContext *ctx, const MeshValue *pgf, uint64_t k,
                                             const MeshPolicy *policy, MeshValue **out)
{
    const MeshValue *args[] = {pgf};
    return call_u64(ctx, "distribution.cdf_prefix", "k", k, args, 1, policy, out);
}
MeshApiStatus mesh_probability_weighted_summary(MeshContext *ctx, const MeshStatsInput *input, MeshValue **out)
{
    return adapters_import_value(ctx, "stats.weighted_summary@1", input, sizeof *input, out);
}
MeshApiStatus mesh_probability_weighted_summary_numeric(MeshContext *ctx, const MeshNumericStatsInput *input,
                                                        MeshValue **out)
{
    return adapters_import_value(ctx, "stats.weighted_summary@1/numeric-input", input, sizeof *input, out);
}
MeshApiStatus mesh_probability_merge_summaries(MeshContext *ctx, const MeshValue *left, const MeshValue *right,
                                               const MeshPolicy *policy, MeshValue **out)
{
    const MeshValue *args[] = {left, right};
    return call_value(ctx, "stats.merge", args, 2, policy, out);
}
MeshApiStatus mesh_symbolic_polynomial(MeshContext *c, const MeshUnivariateInput *in, MeshValue **out)
{
    return adapters_import_value(c, "polynomial.univariate@1", in, sizeof *in, out);
}
MeshApiStatus mesh_symbolic_derivative(MeshContext *c, const MeshValue *v0, const MeshPolicy *p,
                                       MeshValue **out)
{
    const MeshValue *v[] = {v0};
    return call_value(c, "calculus.partial", v, 1, p, out);
}
MeshApiStatus mesh_symbolic_evaluate(MeshContext *c, const MeshValue *v0, const MeshValue *v1,
                                     const MeshPolicy *p, MeshValue **out)
{
    const MeshValue *v[] = {v0, v1};
    return call_value(c, "polynomial.evaluate", v, 2, p, out);
}
MeshApiStatus mesh_symbolic_boolean_polynomial(MeshContext *ctx, const MeshSymbolicInput *input,
                                               MeshValue **out)
{
    return adapters_import_value(ctx, "polynomial.boolean_sparse@1", input, sizeof *input, out);
}
MeshApiStatus mesh_symbolic_walsh(MeshContext *ctx, const MeshSymbolicInput *input, MeshValue **out)
{
    return adapters_import_value(ctx, "function.walsh@1", input, sizeof *input, out);
}
MeshApiStatus mesh_symbolic_evaluate_bits(MeshContext *ctx, const MeshValue *function,
                                          const uint64_t *indices, size_t count, const MeshPolicy *policy,
                                          MeshValue **out)
{
    return call_u64_list(ctx, "function.evaluate", "indices", indices, count, function, policy, out);
}
MeshApiStatus mesh_symbolic_to_walsh(MeshContext *ctx, const MeshValue *polynomial,
                                     const MeshPolicy *policy, MeshValue **out)
{
    const MeshValue *args[] = {polynomial};
    return call_value(ctx, "convert.walsh", args, 1, policy, out);
}
MeshApiStatus mesh_symbolic_partial(MeshContext *ctx, const MeshValue *function, uint64_t axis,
                                    const MeshPolicy *policy, MeshValue **out)
{
    const MeshValue *args[] = {function};
    return call_u64(ctx, "calculus.partial", "axis", axis, args, 1, policy, out);
}
MeshApiStatus mesh_symbolic_definite_integral(MeshContext *ctx, const MeshValue *polynomial,
                                              const MeshValue *lower, const MeshValue *upper,
                                              const MeshPolicy *policy, MeshValue **out)
{
    const MeshValue *args[] = {polynomial, lower, upper};
    return call_value(ctx, "calculus.definite_integral", args, 3, policy, out);
}
MeshApiStatus mesh_graph_adjacency(MeshContext *c, const MeshGraphCsrInput *in, MeshValue **out)
{
    return adapters_import_value(c, "graph.csr@1", in, sizeof *in, out);
}
MeshApiStatus mesh_graph_dag(MeshContext *ctx, const MeshNumericDagInput *input, MeshValue **out)
{
    return adapters_import_value(ctx, "graph.dag@1/numeric-input", input, sizeof *input, out);
}
MeshApiStatus mesh_graph_path_total(MeshContext *ctx, const MeshValue *dag, const MeshPolicy *policy,
                                    MeshValue **out)
{
    const MeshValue *args[] = {dag};
    return call_value(ctx, "graph.path_total", args, 1, policy, out);
}
MeshApiStatus mesh_graph_automaton(MeshContext *ctx, const MeshWeightedAutomatonInput *input,
                                   MeshValue **out)
{
    return adapters_import_value(ctx, "automata.weighted@1/numeric-input", input, sizeof *input, out);
}
MeshApiStatus mesh_graph_evaluate_word(MeshContext *ctx, const MeshValue *automaton, const uint64_t *word,
                                       size_t count, const MeshPolicy *policy, MeshValue **out)
{
    return call_u64_list(ctx, "automata.evaluate_word", "word", word, count, automaton, policy, out);
}
MeshApiStatus mesh_graph_total_length(MeshContext *ctx, const MeshValue *automaton, uint64_t length,
                                      const MeshPolicy *policy, MeshValue **out)
{
    const MeshValue *args[] = {automaton};
    return call_u64(ctx, "automata.total_length", "length", length, args, 1, policy, out);
}
MeshApiStatus mesh_fields_kernel(MeshContext *c, const MeshGridKernelInput *in, MeshValue **out)
{
    return adapters_import_value(c, "signal.separable_kernel@1", in, sizeof *in, out);
}
MeshApiStatus mesh_fields_field(MeshContext *c, const MeshSeparableFieldInput *in, MeshValue **out)
{
    return adapters_import_value(c, "field.separable_discrete@1", in, sizeof *in, out);
}
MeshApiStatus mesh_fields_filter(MeshContext *c, const MeshValue *v0, const MeshValue *v1,
                                 const MeshPolicy *p, MeshValue **out)
{
    const MeshValue *v[] = {v0, v1};
    return call_value(c, "signal.filter", v, 2, p, out);
}
MeshApiStatus mesh_fields_sum(MeshContext *c, const MeshValue *v0, const MeshPolicy *p, MeshValue **out)
{
    const MeshValue *v[] = {v0};
    return call_value(c, "function.sum", v, 1, p, out);
}
MeshApiStatus mesh_fields_box(MeshContext *ctx, const MeshBoxInput *input, MeshValue **out)
{
    return adapters_import_value(ctx, "bounds.box@1", input, sizeof *input, out);
}
MeshApiStatus mesh_fields_affine3(MeshContext *ctx, const MeshAffine3Input *input, MeshValue **out)
{
    return adapters_import_value(ctx, "geometry.affine3@1", input, sizeof *input, out);
}
MeshApiStatus mesh_fields_transform_box(MeshContext *ctx, const MeshValue *transform, const MeshValue *box,
                                        const MeshPolicy *policy, MeshValue **out)
{
    const MeshValue *args[] = {transform, box};
    return call_value(ctx, "geometry.aabb_transform", args, 2, policy, out);
}
MeshApiStatus mesh_fields_piecewise(MeshContext *ctx, const MeshPiecewisePolynomialInput *input,
                                    MeshValue **out)
{
    return adapters_import_value(ctx, "field.piecewise_polynomial@1", input, sizeof *input, out);
}
MeshApiStatus mesh_fields_evaluate_piecewise(MeshContext *ctx, const MeshValue *field,
                                             const MeshValue *coordinate, const MeshPolicy *policy,
                                             MeshValue **out)
{
    const MeshValue *args[] = {field, coordinate};
    return call_value(ctx, "function.evaluate", args, 2, policy, out);
}
MeshApiStatus mesh_simulation_family(MeshContext *c, const MeshRankOneFamilyInput *in, MeshValue **out)
{
    return adapters_import_value(c, "system.rank1_family@1", in, sizeof *in, out);
}
MeshApiStatus mesh_simulation_solve(MeshContext *c, const MeshValue *v0, const MeshPolicy *p,
                                    MeshValue **out)
{
    const MeshValue *v[] = {v0};
    return call_value(c, "system.solve_family", v, 1, p, out);
}
MeshApiStatus mesh_simulation_observe(MeshContext *c, const MeshValue *v0, const MeshValue *v1,
                                      const MeshPolicy *p, MeshValue **out)
{
    const MeshValue *v[] = {v0, v1};
    return call_value(c, "system.observe", v, 2, p, out);
}
MeshApiStatus mesh_simulation_stencil(MeshContext *ctx, const MeshGridKernelInput *input, MeshValue **out)
{
    return adapters_import_value(ctx, "linear.grid_stencil@1", input, sizeof *input, out);
}
MeshApiStatus mesh_simulation_apply(MeshContext *ctx, const MeshValue *operator_value,
                                    const MeshValue *vector, const MeshPolicy *policy, MeshValue **out)
{
    return mesh_vector_apply(ctx, operator_value, vector, policy, out);
}
MeshApiStatus mesh_simulation_rayleigh(MeshContext *ctx, const MeshValue *stencil,
                                       const MeshValue *function, const MeshPolicy *policy, MeshValue **out)
{
    const MeshValue *args[] = {stencil, function};
    return call_value(ctx, "linear.rayleigh", args, 2, policy, out);
}
MeshApiStatus mesh_simulation_response_at(MeshContext *ctx, const MeshValue *response,
                                          const uint64_t *configuration, size_t count,
                                          const MeshPolicy *policy, MeshValue **out)
{
    return call_u64_list(ctx, "function.evaluate", "configuration", configuration, count, response, policy, out);
}
MeshApiStatus mesh_simulation_energy(MeshContext *ctx, const MeshValue *response,
                                     const MeshValue *quadratic_form, const MeshPolicy *policy,
                                     MeshValue **out)
{
    const MeshValue *args[] = {response, quadratic_form};
    return call_value(ctx, "system.energy", args, 2, policy, out);
}
MeshApiStatus mesh_simulation_extrema(MeshContext *ctx, const MeshValue *observable, const char *mode,
                                      const MeshPolicy *policy, MeshValue **out)
{
    if (!mode)
        return MESH_INVALID;
    const MeshAttr attr = {.key = "mode", .kind = MESH_ATTR_STRING, .as.string = mode};
    const MeshRequest request = {"function.extrema", &attr, 1};
    const MeshValue *args[] = {observable};
    return call_request(ctx, &request, args, 1, policy, out);
}
MeshApiStatus mesh_simulation_woodbury(MeshContext *ctx, const MeshWoodburyInput *input, MeshValue **out)
{
    return adapters_import_value(ctx, "system.woodbury@1", input, sizeof *input, out);
}
MeshApiStatus mesh_simulation_solve_updated(MeshContext *ctx, const MeshValue *system,
                                            const MeshPolicy *policy, MeshValue **out)
{
    const MeshValue *args[] = {system};
    return call_value(ctx, "system.solve_updated", args, 1, policy, out);
}
MeshApiStatus mesh_simulation_layered(MeshContext *ctx, const MeshNilpotentFamilyInput *input, MeshValue **out)
{
    return adapters_import_value(ctx, "system.nilpotent_family@1", input, sizeof *input, out);
}
MeshApiStatus mesh_simulation_layered_at(MeshContext *ctx, const MeshValue *response,
                                         const uint64_t *indices, size_t count,
                                         const MeshPolicy *policy, MeshValue **out)
{
    return call_u64_list(ctx, "function.evaluate", "indices", indices, count, response, policy, out);
}
MeshApiStatus mesh_simulation_layered_expectation(MeshContext *ctx, const MeshValue *response,
                                                  const uint64_t *numerators, const uint64_t *denominators,
                                                  size_t count, const MeshPolicy *policy, MeshValue **out)
{
    const MeshValue *args[] = {response};
    const MeshAttr attrs[] = {{"numerators", MESH_ATTR_U64_LIST, {.u64_list = {numerators, count}}},
                              {"denominators", MESH_ATTR_U64_LIST, {.u64_list = {denominators, count}}}};
    const MeshRequest request = {"distribution.expectation", attrs, 2};
    return call_request(ctx, &request, args, 1, policy, out);
}
MeshApiStatus mesh_learning_low_rank(MeshContext *c, const MeshLowRankInput *in, MeshValue **out)
{
    return adapters_import_value(c, "linear.low_rank@1", in, sizeof *in, out);
}
MeshApiStatus mesh_learning_apply(MeshContext *c, const MeshValue *operator_value, const MeshValue *vector,
                                  const MeshPolicy *p, MeshValue **out)
{
    return mesh_vector_apply(c, operator_value, vector, p, out);
}
MeshApiStatus mesh_learning_expression(MeshContext *c, const MeshExpressionInput *in, MeshValue **out)
{
    return adapters_import_value(c, "expression.dag@1", in, sizeof *in, out);
}
MeshApiStatus mesh_learning_evaluate(MeshContext *c, const MeshValue *expression, const MeshValue *point,
                                     const MeshPolicy *p, MeshValue **out)
{
    const MeshValue *inputs[] = {expression, point};
    return call_value(c, "expression.evaluate", inputs, 2, p, out);
}
MeshApiStatus mesh_learning_directional_derivative(MeshContext *c, const MeshValue *expression,
                                                   const MeshValue *point, const MeshValue *tangent,
                                                   const MeshPolicy *p, MeshValue **out)
{
    const MeshValue *inputs[] = {expression, point, tangent};
    return call_value(c, "calculus.directional_derivative", inputs, 3, p, out);
}
MeshApiStatus mesh_learning_gradient(MeshContext *c, const MeshValue *expression, const MeshValue *point,
                                     const MeshPolicy *p, MeshValue **out)
{
    const MeshValue *inputs[] = {expression, point};
    return call_value(c, "calculus.gradient", inputs, 2, p, out);
}
MeshApiStatus mesh_learning_vjp(MeshContext *c, const MeshValue *expression, const MeshValue *point,
                                const MeshValue *cotangent, const MeshPolicy *p, MeshValue **out)
{
    const MeshValue *inputs[] = {expression, point, cotangent};
    return call_value(c, "calculus.vjp", inputs, 3, p, out);
}
MeshApiStatus mesh_learning_ridge(MeshContext *c, const MeshRidgeDesignInput *in, MeshValue **out)
{
    return adapters_import_value(c, "linear.design_low_rank@1", in, sizeof *in, out);
}
MeshApiStatus mesh_learning_solve(MeshContext *c, const MeshValue *v0, const MeshPolicy *p, MeshValue **out)
{
    const MeshValue *v[] = {v0};
    return call_value(c, "optimization.ridge_solve", v, 1, p, out);
}
MeshApiStatus mesh_learning_loss(MeshContext *c, const MeshValue *v0, const MeshValue *v1,
                                 const MeshPolicy *p, MeshValue **out)
{
    const MeshValue *v[] = {v0, v1};
    return call_value(c, "optimization.loss", v, 2, p, out);
}
MeshApiStatus mesh_graph_reachable(MeshContext *c, const MeshValue *graph, uint64_t source,
                                   const MeshPolicy *p, MeshValue **out)
{
    MeshValue *value = NULL;
    MeshAttr a = {.key = "source", .kind = MESH_ATTR_U64, .as.u64 = source};
    MeshRequest req = {.operation_id = "graph.reachability", .attrs = &a, .attr_count = 1};
    const MeshValue *args[] = {graph};
    MeshApiStatus s;
    if (!c || !graph || !out)
        return MESH_INVALID;
    s = mesh_call(c, &req, args, 1, p, &value);
    if (s == MESH_OK)
        *out = value;
    else
        mesh_value_release(value);
    return s;
}

MeshApiStatus mesh_fields_project(MeshContext *c, const MeshValue *field, const uint64_t *axes, size_t n,
                                  const MeshPolicy *p, MeshValue **out)
{
    MeshAttr attr = {.key = "axes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {axes, n}};
    MeshRequest req = {"field.project", &attr, 1};
    const MeshValue *args[] = {field};
    MeshValue *value = NULL;
    MeshApiStatus s;
    if (!c || !field || !out || (n && !axes))
        return MESH_INVALID;
    s = mesh_call(c, &req, args, 1, p, &value);
    if (s == MESH_OK)
        *out = value;
    else
        mesh_value_release(value);
    return s;
}
MeshApiStatus mesh_fields_tile(MeshContext *c, const MeshValue *field, const uint64_t *starts,
                               const uint64_t *sizes, size_t n, const MeshPolicy *p, MeshValue **out)
{
    MeshAttr attrs[] = {{.key = "starts", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {starts, n}},
                        {.key = "sizes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {sizes, n}}};
    MeshRequest req = {"field.materialize_tile", attrs, 2};
    const MeshValue *args[] = {field};
    MeshValue *value = NULL;
    MeshApiStatus s;
    if (!c || !field || !out || (n && (!starts || !sizes)))
        return MESH_INVALID;
    s = mesh_call(c, &req, args, 1, p, &value);
    if (s == MESH_OK)
        *out = value;
    else
        mesh_value_release(value);
    return s;
}
