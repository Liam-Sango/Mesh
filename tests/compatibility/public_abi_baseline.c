/*
 * Frozen public ABI expectations for Mesh 1.0 declarations and the public V2
 * additions. Update only after reviewing the compatibility impact.
 *
 * Layout columns record the usual 64-bit ABI, default Linux i386 and Linux i386
 * with GCC -malign-double, in that order.
 * The 64-bit targets below share pointer, size_t and numeric dimensions used by
 * these declarations. Unlisted targets still check enum values and types.
 */
#include <mesh/adapters/fields.h>
#include <mesh/adapters/graph.h>
#include <mesh/adapters/int.h>
#include <mesh/adapters/learning.h>
#include <mesh/adapters/probability.h>
#include <mesh/adapters/simulation.h>
#include <mesh/adapters/symbolic.h>
#include <mesh/adapters/tensor.h>
#include <mesh/adapters/vector.h>
#include <mesh/core/core.h>
#include <mesh/core/family.h>
#include <mesh/core/interval.h>
#include <mesh/families/calculus.h>
#include <mesh/families/dynamics.h>
#include <mesh/families/floating_point.h>
#include <mesh/families/integer_logic.h>
#include <mesh/families/linear_algebra.h>
#include <mesh/families/non_linear.h>
#include <mesh/families/probabilistics.h>
#include <mesh/formats/arithmetic.h>
#include <mesh/formats/blocks.h>
#include <mesh/formats/bounds.h>
#include <mesh/formats/circuit.h>
#include <mesh/formats/dag.h>
#include <mesh/formats/diagrams.h>
#include <mesh/formats/discrete.h>
#include <mesh/formats/expression.h>
#include <mesh/formats/grid.h>
#include <mesh/formats/inference.h>
#include <mesh/formats/inverse.h>
#include <mesh/formats/laplacian.h>
#include <mesh/formats/legacy.h>
#include <mesh/formats/lumping.h>
#include <mesh/formats/matrix.h>
#include <mesh/formats/moments.h>
#include <mesh/formats/polynomial.h>
#include <mesh/formats/process.h>
#include <mesh/formats/qr.h>
#include <mesh/formats/schur.h>
#include <mesh/formats/separated.h>
#include <mesh/formats/simulation.h>
#include <mesh/formats/structured_discrete.h>
#include <mesh/formats/structured_fields.h>
#include <mesh/formats/structured_numeric.h>
#include <mesh/formats/symbolic.h>
#include <mesh/formats/symmetry.h>
#include <mesh/formats/tensor.h>
#include <mesh/formats/vector.h>
#include <mesh/mesh.h>
#include <mesh/mesh_extension.h>

#include <stddef.h>

#if (defined(__linux__) && defined(__x86_64__) && !defined(__ILP32__)) ||                                    \
    (defined(__APPLE__) && (defined(__x86_64__) || defined(__aarch64__))) ||                                 \
    (defined(_MSC_VER) && (defined(_M_X64) || defined(_M_ARM64)))
#define ABI_DIMENSION(wide, i386, i386_aligned) (wide)
#elif defined(__linux__) && defined(__i386__)
_Static_assert(_Alignof(double) == _Alignof(uint64_t) && (_Alignof(double) == 4 || _Alignof(double) == 8),
               "unrecorded Linux i386 scalar alignment");
#define ABI_DIMENSION(wide, i386, i386_aligned) (_Alignof(double) == 8 ? (i386_aligned) : (i386))
#else
#pragma message("Mesh ABI: no layout baseline for this compiler target; checking values and types")
#endif

#ifdef ABI_DIMENSION
#define ABI_LAYOUT(type, size_wide, size_i386, size_i386_aligned, align_wide, align_i386,                    \
                   align_i386_aligned)                                                                       \
    _Static_assert(sizeof(type) == ABI_DIMENSION(size_wide, size_i386, size_i386_aligned), #type " size");   \
    _Static_assert(_Alignof(type) == ABI_DIMENSION(align_wide, align_i386, align_i386_aligned),              \
                   #type " alignment")
#define ABI_OFFSET(type, member, wide, i386, i386_aligned)                                                   \
    _Static_assert(offsetof(type, member) == ABI_DIMENSION(wide, i386, i386_aligned),                        \
                   #type "." #member " offset")
#else
#define ABI_LAYOUT(type, size_wide, size_i386, size_i386_aligned, align_wide, align_i386,                    \
                   align_i386_aligned)                                                                       \
    _Static_assert(sizeof(type) > 0, #type " complete type")
#define ABI_OFFSET(type, member, wide, i386, i386_aligned)                                                   \
    _Static_assert(sizeof(((type *)0)->member) > 0, #type "." #member " present")
#endif

/* Spelling the expected convention explicitly matters on Windows, where
 * compiler defaults and per-declaration attributes can select other conventions. */
#if defined(_MSC_VER)
#define ABI_CALL __cdecl
#elif defined(__i386__) && (defined(__GNUC__) || defined(__clang__))
#define ABI_CALL __attribute__((cdecl))
#elif defined(__x86_64__) && defined(__linux__)
#define ABI_CALL __attribute__((sysv_abi))
#else
#define ABI_CALL
#endif

#define ABI_VALUE(name, value) _Static_assert((name) == (value), #name " value")
#define ABI_MATCH(expression, expected, label)                                                               \
    _Static_assert(_Generic((expression), expected: 1, default: 0), label " type")
#define ABI_CALLBACK(type, result, ...) ABI_MATCH((type)0, result(ABI_CALL *)(__VA_ARGS__), #type)
#define ABI_FIELD(type, member, result, ...)                                                                 \
    ABI_MATCH(((type *)0)->member, result(ABI_CALL *)(__VA_ARGS__), #type "." #member)
#define ABI_OBJECT(name, type) ABI_MATCH(&name, type *, #name)
#define ABI_FUNCTION(name, result, ...) ABI_MATCH(&name, result(ABI_CALL *)(__VA_ARGS__), #name)

/* mesh/adapters/fields.h */
ABI_FUNCTION(mesh_fields_kernel, MeshApiStatus, MeshContext *, const MeshGridKernelInput *, MeshValue **);
ABI_FUNCTION(mesh_fields_field, MeshApiStatus, MeshContext *, const MeshSeparableFieldInput *, MeshValue **);
ABI_FUNCTION(mesh_fields_filter, MeshApiStatus, MeshContext *, const MeshValue *, const MeshValue *,
             const MeshPolicy *, MeshValue **);
ABI_FUNCTION(mesh_fields_sum, MeshApiStatus, MeshContext *, const MeshValue *, const MeshPolicy *,
             MeshValue **);
ABI_FUNCTION(mesh_fields_project, MeshApiStatus, MeshContext *, const MeshValue *, const uint64_t *, size_t,
             const MeshPolicy *, MeshValue **);
ABI_FUNCTION(mesh_fields_tile, MeshApiStatus, MeshContext *, const MeshValue *, const uint64_t *,
             const uint64_t *, size_t, const MeshPolicy *, MeshValue **);
ABI_FUNCTION(mesh_fields_box, MeshApiStatus, MeshContext *, const MeshBoxInput *, MeshValue **);
ABI_FUNCTION(mesh_fields_affine3, MeshApiStatus, MeshContext *, const MeshAffine3Input *, MeshValue **);
ABI_FUNCTION(mesh_fields_transform_box, MeshApiStatus, MeshContext *, const MeshValue *, const MeshValue *,
             const MeshPolicy *, MeshValue **);
ABI_FUNCTION(mesh_fields_piecewise, MeshApiStatus, MeshContext *, const MeshPiecewisePolynomialInput *,
             MeshValue **);
ABI_FUNCTION(mesh_fields_evaluate_piecewise, MeshApiStatus, MeshContext *, const MeshValue *,
             const MeshValue *, const MeshPolicy *, MeshValue **);

/* mesh/adapters/graph.h */
ABI_FUNCTION(mesh_graph_adjacency, MeshApiStatus, MeshContext *, const MeshGraphCsrInput *, MeshValue **);
ABI_FUNCTION(mesh_graph_reachable, MeshApiStatus, MeshContext *, const MeshValue *, uint64_t,
             const MeshPolicy *, MeshValue **);
ABI_FUNCTION(mesh_graph_dag, MeshApiStatus, MeshContext *, const MeshNumericDagInput *, MeshValue **);
ABI_FUNCTION(mesh_graph_path_total, MeshApiStatus, MeshContext *, const MeshValue *, const MeshPolicy *,
             MeshValue **);
ABI_FUNCTION(mesh_graph_automaton, MeshApiStatus, MeshContext *, const MeshWeightedAutomatonInput *,
             MeshValue **);
ABI_FUNCTION(mesh_graph_evaluate_word, MeshApiStatus, MeshContext *, const MeshValue *, const uint64_t *,
             size_t, const MeshPolicy *, MeshValue **);
ABI_FUNCTION(mesh_graph_total_length, MeshApiStatus, MeshContext *, const MeshValue *, uint64_t,
             const MeshPolicy *, MeshValue **);

/* mesh/adapters/int.h */
ABI_FUNCTION(mesh_int_constraints, MeshApiStatus, MeshContext *, const MeshConstraintsInput *, MeshValue **);
ABI_FUNCTION(mesh_int_count, MeshApiStatus, MeshContext *, const MeshValue *, const MeshPolicy *,
             MeshValue **);
ABI_FUNCTION(mesh_int_witness, MeshApiStatus, MeshContext *, const MeshValue *, const MeshPolicy *,
             MeshValue **);
ABI_FUNCTION(mesh_int_affine, MeshApiStatus, MeshContext *, const MeshIntegerAffine *, MeshValue **);
ABI_FUNCTION(mesh_int_modular_affine, MeshApiStatus, MeshContext *, const MeshModularAffineInput *,
             MeshValue **);
ABI_FUNCTION(mesh_int_compose, MeshApiStatus, MeshContext *, const MeshValue *, const MeshValue *,
             const MeshPolicy *, MeshValue **);
ABI_FUNCTION(mesh_int_compare_affine, MeshApiStatus, MeshContext *, const MeshValue *, const MeshValue *,
             uint64_t, const MeshPolicy *, MeshValue **);
ABI_FUNCTION(mesh_int_compare_modular, MeshApiStatus, MeshContext *, const MeshValue *, const MeshValue *,
             const MeshPolicy *, MeshValue **);
ABI_FUNCTION(mesh_int_dyadic_count, MeshApiStatus, MeshContext *, const MeshDyadicCountInput *, MeshValue **);
ABI_FUNCTION(mesh_int_compare_counts, MeshApiStatus, MeshContext *, const MeshValue *, const MeshValue *,
             const MeshPolicy *, MeshValue **);
ABI_FUNCTION(mesh_int_binary_affine, MeshApiStatus, MeshContext *, const MeshAffineGF2Input *, MeshValue **);
ABI_FUNCTION(mesh_int_evaluate_bits, MeshApiStatus, MeshContext *, const MeshValue *, const uint64_t *,
             size_t, const MeshPolicy *, MeshValue **);

/* mesh/adapters/learning.h */
ABI_FUNCTION(mesh_learning_low_rank, MeshApiStatus, MeshContext *, const MeshLowRankInput *, MeshValue **);
ABI_FUNCTION(mesh_learning_apply, MeshApiStatus, MeshContext *, const MeshValue *, const MeshValue *,
             const MeshPolicy *, MeshValue **);
ABI_FUNCTION(mesh_learning_expression, MeshApiStatus, MeshContext *, const MeshExpressionInput *,
             MeshValue **);
ABI_FUNCTION(mesh_learning_evaluate, MeshApiStatus, MeshContext *, const MeshValue *, const MeshValue *,
             const MeshPolicy *, MeshValue **);
ABI_FUNCTION(mesh_learning_directional_derivative, MeshApiStatus, MeshContext *, const MeshValue *,
             const MeshValue *, const MeshValue *, const MeshPolicy *, MeshValue **);
ABI_FUNCTION(mesh_learning_gradient, MeshApiStatus, MeshContext *, const MeshValue *, const MeshValue *,
             const MeshPolicy *, MeshValue **);
ABI_FUNCTION(mesh_learning_vjp, MeshApiStatus, MeshContext *, const MeshValue *, const MeshValue *,
             const MeshValue *, const MeshPolicy *, MeshValue **);
ABI_FUNCTION(mesh_learning_ridge, MeshApiStatus, MeshContext *, const MeshRidgeDesignInput *, MeshValue **);
ABI_FUNCTION(mesh_learning_solve, MeshApiStatus, MeshContext *, const MeshValue *, const MeshPolicy *,
             MeshValue **);
ABI_FUNCTION(mesh_learning_loss, MeshApiStatus, MeshContext *, const MeshValue *, const MeshValue *,
             const MeshPolicy *, MeshValue **);

/* mesh/adapters/probability.h */
ABI_FUNCTION(mesh_probability_groups, MeshApiStatus, MeshContext *, const MeshGroupedBernoulliInput *,
             MeshValue **);
ABI_FUNCTION(mesh_probability_moments, MeshApiStatus, MeshContext *, const MeshValue *, const MeshPolicy *,
             MeshValue **);
ABI_FUNCTION(mesh_probability_factors, MeshApiStatus, MeshContext *, const MeshFactorGraphInput *,
             MeshValue **);
ABI_FUNCTION(mesh_probability_factor_observable, MeshApiStatus, MeshContext *, const MeshFactorGraphInput *,
             MeshValue **);
ABI_FUNCTION(mesh_probability_total, MeshApiStatus, MeshContext *, const MeshValue *, const MeshPolicy *,
             MeshValue **);
ABI_FUNCTION(mesh_probability_marginal, MeshApiStatus, MeshContext *, const MeshValue *, const MeshPolicy *,
             MeshValue **);
ABI_FUNCTION(mesh_probability_normalize, MeshApiStatus, MeshContext *, const MeshValue *, const MeshPolicy *,
             MeshValue **);
ABI_FUNCTION(mesh_probability_expectation, MeshApiStatus, MeshContext *, const MeshValue *, const MeshValue *,
             const MeshPolicy *, MeshValue **);
ABI_FUNCTION(mesh_probability_markov, MeshApiStatus, MeshContext *, const MeshMarkovRationalInput *,
             MeshValue **);
ABI_FUNCTION(mesh_probability_markov_enclosed, MeshApiStatus, MeshContext *, const MeshMarkovRationalInput *,
             MeshValue **);
ABI_FUNCTION(mesh_probability_markov_evolve, MeshApiStatus, MeshContext *, const MeshValue *, uint64_t,
             const MeshPolicy *, MeshValue **);
ABI_FUNCTION(mesh_probability_markov_condition, MeshApiStatus, MeshContext *, const MeshValue *, uint64_t,
             const uint64_t *, size_t, const MeshPolicy *, MeshValue **);
ABI_FUNCTION(mesh_probability_markov_expectation, MeshApiStatus, MeshContext *, const MeshValue *, uint64_t,
             const uint64_t *, const uint64_t *, const uint64_t *, size_t, const MeshPolicy *, MeshValue **);
ABI_FUNCTION(mesh_probability_pgf, MeshApiStatus, MeshContext *, const MeshBernoulliPgfInput *, MeshValue **);
ABI_FUNCTION(mesh_probability_pgf_interval, MeshApiStatus, MeshContext *,
             const MeshBernoulliIntervalPgfInput *, MeshValue **);
ABI_FUNCTION(mesh_probability_pgf_prefix_pmf, MeshApiStatus, MeshContext *, const MeshValue *, uint64_t,
             const MeshPolicy *, MeshValue **);
ABI_FUNCTION(mesh_probability_pgf_cdf_prefix, MeshApiStatus, MeshContext *, const MeshValue *, uint64_t,
             const MeshPolicy *, MeshValue **);
ABI_FUNCTION(mesh_probability_weighted_summary, MeshApiStatus, MeshContext *, const MeshStatsInput *,
             MeshValue **);
ABI_FUNCTION(mesh_probability_weighted_summary_numeric, MeshApiStatus, MeshContext *,
             const MeshNumericStatsInput *, MeshValue **);
ABI_FUNCTION(mesh_probability_merge_summaries, MeshApiStatus, MeshContext *, const MeshValue *,
             const MeshValue *, const MeshPolicy *, MeshValue **);

/* mesh/adapters/simulation.h */
ABI_FUNCTION(mesh_simulation_family, MeshApiStatus, MeshContext *, const MeshRankOneFamilyInput *,
             MeshValue **);
ABI_FUNCTION(mesh_simulation_solve, MeshApiStatus, MeshContext *, const MeshValue *, const MeshPolicy *,
             MeshValue **);
ABI_FUNCTION(mesh_simulation_observe, MeshApiStatus, MeshContext *, const MeshValue *, const MeshValue *,
             const MeshPolicy *, MeshValue **);
ABI_FUNCTION(mesh_simulation_stencil, MeshApiStatus, MeshContext *, const MeshGridKernelInput *,
             MeshValue **);
ABI_FUNCTION(mesh_simulation_apply, MeshApiStatus, MeshContext *, const MeshValue *, const MeshValue *,
             const MeshPolicy *, MeshValue **);
ABI_FUNCTION(mesh_simulation_rayleigh, MeshApiStatus, MeshContext *, const MeshValue *, const MeshValue *,
             const MeshPolicy *, MeshValue **);
ABI_FUNCTION(mesh_simulation_response_at, MeshApiStatus, MeshContext *, const MeshValue *, const uint64_t *,
             size_t, const MeshPolicy *, MeshValue **);
ABI_FUNCTION(mesh_simulation_energy, MeshApiStatus, MeshContext *, const MeshValue *, const MeshValue *,
             const MeshPolicy *, MeshValue **);
ABI_FUNCTION(mesh_simulation_extrema, MeshApiStatus, MeshContext *, const MeshValue *, const char *,
             const MeshPolicy *, MeshValue **);
ABI_FUNCTION(mesh_simulation_woodbury, MeshApiStatus, MeshContext *, const MeshWoodburyInput *, MeshValue **);
ABI_FUNCTION(mesh_simulation_solve_updated, MeshApiStatus, MeshContext *, const MeshValue *,
             const MeshPolicy *, MeshValue **);
ABI_FUNCTION(mesh_simulation_layered, MeshApiStatus, MeshContext *, const MeshNilpotentFamilyInput *,
             MeshValue **);
ABI_FUNCTION(mesh_simulation_layered_at, MeshApiStatus, MeshContext *, const MeshValue *, const uint64_t *,
             size_t, const MeshPolicy *, MeshValue **);
ABI_FUNCTION(mesh_simulation_layered_expectation, MeshApiStatus, MeshContext *, const MeshValue *,
             const uint64_t *, const uint64_t *, size_t, const MeshPolicy *, MeshValue **);

/* mesh/adapters/symbolic.h */
ABI_FUNCTION(mesh_symbolic_polynomial, MeshApiStatus, MeshContext *, const MeshUnivariateInput *,
             MeshValue **);
ABI_FUNCTION(mesh_symbolic_derivative, MeshApiStatus, MeshContext *, const MeshValue *, const MeshPolicy *,
             MeshValue **);
ABI_FUNCTION(mesh_symbolic_evaluate, MeshApiStatus, MeshContext *, const MeshValue *, const MeshValue *,
             const MeshPolicy *, MeshValue **);
ABI_FUNCTION(mesh_symbolic_boolean_polynomial, MeshApiStatus, MeshContext *, const MeshSymbolicInput *,
             MeshValue **);
ABI_FUNCTION(mesh_symbolic_walsh, MeshApiStatus, MeshContext *, const MeshSymbolicInput *, MeshValue **);
ABI_FUNCTION(mesh_symbolic_evaluate_bits, MeshApiStatus, MeshContext *, const MeshValue *, const uint64_t *,
             size_t, const MeshPolicy *, MeshValue **);
ABI_FUNCTION(mesh_symbolic_to_walsh, MeshApiStatus, MeshContext *, const MeshValue *, const MeshPolicy *,
             MeshValue **);
ABI_FUNCTION(mesh_symbolic_partial, MeshApiStatus, MeshContext *, const MeshValue *, uint64_t,
             const MeshPolicy *, MeshValue **);
ABI_FUNCTION(mesh_symbolic_definite_integral, MeshApiStatus, MeshContext *, const MeshValue *,
             const MeshValue *, const MeshValue *, const MeshPolicy *, MeshValue **);

/* mesh/adapters/tensor.h */
ABI_FUNCTION(mesh_tensor_cp, MeshApiStatus, MeshContext *, const MeshCpInput *, MeshValue **);
ABI_FUNCTION(mesh_tensor_tt, MeshApiStatus, MeshContext *, const MeshTtInput *, MeshValue **);
ABI_FUNCTION(mesh_tensor_mpo, MeshApiStatus, MeshContext *, const MeshMpoInput *, MeshValue **);
ABI_FUNCTION(mesh_tensor_contract, MeshApiStatus, MeshContext *, const MeshValue *, const MeshValue *,
             const MeshPolicy *, MeshValue **);
ABI_FUNCTION(mesh_tensor_sum, MeshApiStatus, MeshContext *, const MeshValue *, const MeshPolicy *,
             MeshValue **);
ABI_FUNCTION(mesh_tensor_slice, MeshApiStatus, MeshContext *, const MeshValue *, const uint64_t *,
             const uint64_t *, size_t, const MeshPolicy *, MeshValue **);

/* mesh/adapters/vector.h */
ABI_FUNCTION(mesh_vector_dense, MeshApiStatus, MeshContext *, const MeshNumericVectorInput *, MeshValue **);
ABI_FUNCTION(mesh_vector_factors, MeshApiStatus, MeshContext *, const MeshCpI64Input *, MeshValue **);
ABI_FUNCTION(mesh_vector_dot, MeshApiStatus, MeshContext *, const MeshValue *, const MeshValue *,
             const MeshPolicy *, MeshValue **);
ABI_FUNCTION(mesh_vector_sum, MeshApiStatus, MeshContext *, const MeshValue *, const MeshPolicy *,
             MeshValue **);
ABI_FUNCTION(mesh_vector_apply, MeshApiStatus, MeshContext *, const MeshValue *, const MeshValue *,
             const MeshPolicy *, MeshValue **);
ABI_FUNCTION(mesh_vector_condition, MeshApiStatus, MeshContext *, const MeshValue *, const uint64_t *,
             const uint64_t *, size_t, const MeshPolicy *, MeshValue **);

/* mesh/core/core.h */
ABI_FUNCTION(mesh_execution_create, MeshStatus, MeshLimits, size_t, MeshExecution **);
ABI_FUNCTION(mesh_execution_usage, MeshUsage, const MeshExecution *);
ABI_FUNCTION(mesh_execution_destroy, MeshStatus, MeshExecution *);
ABI_FUNCTION(mesh_code_format, const MeshFormat *, const MeshCode *);
ABI_FUNCTION(mesh_code_size, size_t, const MeshCode *);
ABI_FUNCTION(mesh_code_data, const void *, const MeshCode *);
ABI_FUNCTION(mesh_encode, MeshStatus, MeshExecution *, const MeshEncoder *, const void *, MeshCode **);
ABI_FUNCTION(mesh_apply, MeshStatus, MeshExecution *, const MeshOperation *, const MeshCode *const *, size_t,
             MeshCode **);
ABI_FUNCTION(mesh_execute, MeshStatus, MeshExecution *, const MeshProgram *, const MeshCode *const *, size_t,
             MeshCode **);
ABI_FUNCTION(mesh_decode, MeshStatus, MeshExecution *, const MeshDecoder *, const MeshCode *, const void *,
             void *);
ABI_FUNCTION(mesh_code_destroy, void, MeshExecution *, MeshCode *);
ABI_LAYOUT(MeshStatus, 4, 4, 4, 4, 4, 4);
ABI_VALUE(MESH_STATUS_OK, 0);
ABI_VALUE(MESH_STATUS_INVALID_ARGUMENT, 1);
ABI_VALUE(MESH_STATUS_FORMAT_MISMATCH, 2);
ABI_VALUE(MESH_STATUS_BUDGET_EXCEEDED, 3);
ABI_VALUE(MESH_STATUS_OUT_OF_MEMORY, 4);
ABI_VALUE(MESH_STATUS_ARITHMETIC_OVERFLOW, 5);
ABI_VALUE(MESH_STATUS_UNSUPPORTED_ENVIRONMENT, 6);
ABI_LAYOUT(MeshFormat, 8, 4, 4, 8, 4, 4);
ABI_OFFSET(MeshFormat, name, 0, 0, 0);
ABI_LAYOUT(MeshBuffer, 16, 8, 8, 8, 4, 4);
ABI_OFFSET(MeshBuffer, data, 0, 0, 0);
ABI_OFFSET(MeshBuffer, size, 8, 4, 4);
ABI_LAYOUT(MeshCost, 16, 8, 8, 8, 4, 4);
ABI_OFFSET(MeshCost, work, 0, 0, 0);
ABI_OFFSET(MeshCost, scratch_bytes, 8, 4, 4);
ABI_LAYOUT(MeshCodePlan, 24, 12, 12, 8, 4, 4);
ABI_OFFSET(MeshCodePlan, cost, 0, 0, 0);
ABI_OFFSET(MeshCodePlan, code_bytes, 16, 8, 8);
ABI_LAYOUT(MeshEncoder, 40, 20, 20, 8, 4, 4);
ABI_OFFSET(MeshEncoder, output_format, 0, 0, 0);
ABI_OFFSET(MeshEncoder, parameters, 8, 4, 4);
ABI_OFFSET(MeshEncoder, planning_work, 16, 8, 8);
ABI_OFFSET(MeshEncoder, plan, 24, 12, 12);
ABI_FIELD(MeshEncoder, plan, MeshStatus, const void *, const void *, MeshCodePlan *);
ABI_OFFSET(MeshEncoder, run, 32, 16, 16);
ABI_FIELD(MeshEncoder, run, MeshStatus, const void *, const void *, MeshBuffer, MeshBuffer);
ABI_LAYOUT(MeshOperation, 56, 28, 28, 8, 4, 4);
ABI_OFFSET(MeshOperation, input_formats, 0, 0, 0);
ABI_OFFSET(MeshOperation, input_count, 8, 4, 4);
ABI_OFFSET(MeshOperation, output_format, 16, 8, 8);
ABI_OFFSET(MeshOperation, parameters, 24, 12, 12);
ABI_OFFSET(MeshOperation, planning_work, 32, 16, 16);
ABI_OFFSET(MeshOperation, plan, 40, 20, 20);
ABI_FIELD(MeshOperation, plan, MeshStatus, const MeshOperation *, const MeshCode *const *, MeshCodePlan *);
ABI_OFFSET(MeshOperation, run, 48, 24, 24);
ABI_FIELD(MeshOperation, run, MeshStatus, const MeshOperation *, const MeshCode *const *, MeshBuffer,
          MeshBuffer);
ABI_LAYOUT(MeshDecoder, 48, 24, 24, 8, 4, 4);
ABI_OFFSET(MeshDecoder, input_format, 0, 0, 0);
ABI_OFFSET(MeshDecoder, parameters, 8, 4, 4);
ABI_OFFSET(MeshDecoder, answer_bytes, 16, 8, 8);
ABI_OFFSET(MeshDecoder, planning_work, 24, 12, 12);
ABI_OFFSET(MeshDecoder, plan, 32, 16, 16);
ABI_FIELD(MeshDecoder, plan, MeshStatus, const MeshDecoder *, const MeshCode *, const void *, MeshCost *);
ABI_OFFSET(MeshDecoder, run, 40, 20, 20);
ABI_FIELD(MeshDecoder, run, MeshStatus, const MeshDecoder *, const MeshCode *, const void *, MeshBuffer,
          MeshBuffer);
ABI_LAYOUT(MeshStep, 16, 8, 8, 8, 4, 4);
ABI_OFFSET(MeshStep, operation, 0, 0, 0);
ABI_OFFSET(MeshStep, input_indices, 8, 4, 4);
ABI_LAYOUT(MeshProgram, 32, 16, 16, 8, 4, 4);
ABI_OFFSET(MeshProgram, input_count, 0, 0, 0);
ABI_OFFSET(MeshProgram, step_count, 8, 4, 4);
ABI_OFFSET(MeshProgram, steps, 16, 8, 8);
ABI_OFFSET(MeshProgram, output_index, 24, 12, 12);
ABI_LAYOUT(MeshLimits, 16, 8, 8, 8, 4, 4);
ABI_OFFSET(MeshLimits, work, 0, 0, 0);
ABI_OFFSET(MeshLimits, live_bytes, 8, 4, 4);
ABI_LAYOUT(MeshUsage, 24, 12, 12, 8, 4, 4);
ABI_OFFSET(MeshUsage, work, 0, 0, 0);
ABI_OFFSET(MeshUsage, live_bytes, 8, 4, 4);
ABI_OFFSET(MeshUsage, peak_bytes, 16, 8, 8);

/* mesh/core/family.h */
ABI_FUNCTION(mesh_family_count, size_t, void);
ABI_FUNCTION(mesh_family_at, const MeshFamily *, size_t);
ABI_LAYOUT(MeshFamily, 16, 8, 8, 8, 4, 4);
ABI_OFFSET(MeshFamily, key, 0, 0, 0);
ABI_OFFSET(MeshFamily, name, 8, 4, 4);

/* mesh/core/interval.h */
ABI_LAYOUT(MeshFpInterval, 16, 16, 16, 8, 4, 8);
ABI_OFFSET(MeshFpInterval, lower, 0, 0, 0);
ABI_OFFSET(MeshFpInterval, upper, 8, 8, 8);

/* mesh/families/calculus.h */
ABI_OBJECT(mesh_family_calculus, const MeshFamily);
ABI_OBJECT(mesh_calculus_model_encoder, const MeshEncoder);
ABI_OBJECT(mesh_calculus_log_derivative, const MeshOperation);
ABI_OBJECT(mesh_calculus_decode_derivative, const MeshDecoder);
ABI_LAYOUT(MeshCalculusGroup, 24, 24, 24, 8, 4, 8);
ABI_OFFSET(MeshCalculusGroup, count, 0, 0, 0);
ABI_OFFSET(MeshCalculusGroup, base, 8, 8, 8);
ABI_OFFSET(MeshCalculusGroup, slope, 16, 16, 16);
ABI_LAYOUT(MeshCalculusModel, 16, 8, 8, 8, 4, 4);
ABI_OFFSET(MeshCalculusModel, groups, 0, 0, 0);
ABI_OFFSET(MeshCalculusModel, group_count, 8, 4, 4);

/* mesh/families/dynamics.h */
ABI_OBJECT(mesh_family_dynamics, const MeshFamily);
ABI_OBJECT(mesh_dynamics_encoder, const MeshEncoder);
ABI_OBJECT(mesh_dynamics_summarize, const MeshOperation);
ABI_OBJECT(mesh_dynamics_event_count, const MeshDecoder);
ABI_VALUE(MESH_DYNAMICS_CONTEXTS, 8);
ABI_LAYOUT(MeshDynamicsInput, 24, 20, 24, 8, 4, 8);
ABI_OFFSET(MeshDynamicsInput, free_bits, 0, 0, 0);
ABI_OFFSET(MeshDynamicsInput, next, 8, 8, 8);
ABI_OFFSET(MeshDynamicsInput, events, 16, 16, 16);
ABI_LAYOUT(MeshDynamicsEventCount, 24, 24, 24, 8, 4, 8);
ABI_OFFSET(MeshDynamicsEventCount, matching_contexts, 0, 0, 0);
ABI_OFFSET(MeshDynamicsEventCount, free_bits, 8, 8, 8);
ABI_OFFSET(MeshDynamicsEventCount, transition_lookups, 16, 16, 16);

/* mesh/families/floating_point.h */
ABI_OBJECT(mesh_family_floating_point, const MeshFamily);
ABI_OBJECT(mesh_fp_model_encoder, const MeshEncoder);
ABI_OBJECT(mesh_fp_compute_moments, const MeshOperation);
ABI_OBJECT(mesh_fp_decode_moments, const MeshDecoder);
ABI_LAYOUT(MeshFpGroup, 24, 24, 24, 8, 4, 8);
ABI_OFFSET(MeshFpGroup, count, 0, 0, 0);
ABI_OFFSET(MeshFpGroup, weight, 8, 8, 8);
ABI_OFFSET(MeshFpGroup, probability, 16, 16, 16);
ABI_LAYOUT(MeshFpModel, 24, 16, 16, 8, 4, 8);
ABI_OFFSET(MeshFpModel, bias, 0, 0, 0);
ABI_OFFSET(MeshFpModel, groups, 8, 8, 8);
ABI_OFFSET(MeshFpModel, group_count, 16, 12, 12);
ABI_LAYOUT(MeshFpMoments, 32, 32, 32, 8, 4, 8);
ABI_OFFSET(MeshFpMoments, mean, 0, 0, 0);
ABI_OFFSET(MeshFpMoments, variance, 16, 16, 16);

/* mesh/families/integer_logic.h */
ABI_OBJECT(mesh_family_integer_logic, const MeshFamily);
ABI_OBJECT(mesh_integer_affine_encoder, const MeshEncoder);
ABI_OBJECT(mesh_integer_affine_compose, const MeshOperation);
ABI_OBJECT(mesh_integer_affine_compare, const MeshOperation);
ABI_OBJECT(mesh_integer_agreement, const MeshDecoder);
ABI_FUNCTION(mesh_integer_compile_pipeline, MeshStatus, MeshExecution *, const MeshIntegerAffine *, size_t,
             MeshCode **);
ABI_LAYOUT(MeshIntegerAffine, 16, 16, 16, 8, 4, 8);
ABI_OFFSET(MeshIntegerAffine, scale, 0, 0, 0);
ABI_OFFSET(MeshIntegerAffine, offset, 8, 8, 8);
ABI_LAYOUT(MeshIntegerAgreement, 24, 20, 24, 8, 4, 8);
ABI_OFFSET(MeshIntegerAgreement, input_bits, 0, 0, 0);
ABI_OFFSET(MeshIntegerAgreement, agreement_exponent, 8, 8, 8);
ABI_OFFSET(MeshIntegerAgreement, counterexample, 16, 16, 16);
ABI_OFFSET(MeshIntegerAgreement, has_agreement, 17, 17, 17);
ABI_OFFSET(MeshIntegerAgreement, has_counterexample, 18, 18, 18);

/* mesh/families/linear_algebra.h */
ABI_OBJECT(mesh_family_linear_algebra, const MeshFamily);
ABI_OBJECT(mesh_linear_model_encoder, const MeshEncoder);
ABI_OBJECT(mesh_linear_rayleigh_quotient, const MeshOperation);
ABI_OBJECT(mesh_linear_decode_rayleigh, const MeshDecoder);
ABI_LAYOUT(MeshLinearAxisGroup, 48, 48, 48, 8, 4, 8);
ABI_OFFSET(MeshLinearAxisGroup, count, 0, 0, 0);
ABI_OFFSET(MeshLinearAxisGroup, vector, 8, 8, 8);
ABI_OFFSET(MeshLinearAxisGroup, diagonal, 24, 24, 24);
ABI_OFFSET(MeshLinearAxisGroup, off_diagonal, 40, 40, 40);
ABI_LAYOUT(MeshLinearModel, 16, 8, 8, 8, 4, 4);
ABI_OFFSET(MeshLinearModel, groups, 0, 0, 0);
ABI_OFFSET(MeshLinearModel, group_count, 8, 4, 4);

/* mesh/families/non_linear.h */
ABI_OBJECT(mesh_family_non_linear, const MeshFamily);
ABI_OBJECT(mesh_nonlinear_map_encoder, const MeshEncoder);
ABI_OBJECT(mesh_nonlinear_compose, const MeshOperation);
ABI_OBJECT(mesh_nonlinear_compare, const MeshOperation);
ABI_OBJECT(mesh_nonlinear_agreement, const MeshDecoder);
ABI_LAYOUT(MeshNonlinearMap, 16, 16, 16, 1, 1, 1);
ABI_OFFSET(MeshNonlinearMap, mask, 0, 0, 0);
ABI_LAYOUT(MeshNonlinearAgreement, 32, 24, 32, 8, 4, 8);
ABI_OFFSET(MeshNonlinearAgreement, input_bits, 0, 0, 0);
ABI_OFFSET(MeshNonlinearAgreement, matching_controls, 8, 8, 8);
ABI_OFFSET(MeshNonlinearAgreement, free_bits, 16, 12, 16);
ABI_OFFSET(MeshNonlinearAgreement, has_counterexample, 24, 20, 24);
ABI_OFFSET(MeshNonlinearAgreement, counterexample, 25, 21, 25);

/* mesh/families/probabilistics.h */
ABI_OBJECT(mesh_family_probabilistics, const MeshFamily);
ABI_OBJECT(mesh_probability_encoder, const MeshEncoder);
ABI_OBJECT(mesh_probability_parity, const MeshOperation);
ABI_OBJECT(mesh_probability_decode, const MeshDecoder);
ABI_LAYOUT(MeshProbabilityGroup, 16, 16, 16, 8, 4, 8);
ABI_OFFSET(MeshProbabilityGroup, count, 0, 0, 0);
ABI_OFFSET(MeshProbabilityGroup, probability, 8, 8, 8);
ABI_LAYOUT(MeshProbabilityModel, 16, 8, 8, 8, 4, 4);
ABI_OFFSET(MeshProbabilityModel, groups, 0, 0, 0);
ABI_OFFSET(MeshProbabilityModel, group_count, 8, 4, 4);

/* mesh/formats/arithmetic.h */
ABI_LAYOUT(MeshIntegerInput, 24, 12, 12, 8, 4, 4);
ABI_OFFSET(MeshIntegerInput, sign, 0, 0, 0);
ABI_OFFSET(MeshIntegerInput, limb_count, 8, 4, 4);
ABI_OFFSET(MeshIntegerInput, limbs, 16, 8, 8);
ABI_LAYOUT(MeshNumberInput, 72, 44, 48, 8, 4, 8);
ABI_OFFSET(MeshNumberInput, numerator, 0, 0, 0);
ABI_OFFSET(MeshNumberInput, denominator, 24, 12, 12);
ABI_OFFSET(MeshNumberInput, interval, 48, 24, 24);
ABI_OFFSET(MeshNumberInput, positive_infinity, 64, 40, 40);
ABI_LAYOUT(MeshDyadicTermInput, 32, 20, 24, 8, 4, 8);
ABI_OFFSET(MeshDyadicTermInput, exponent, 0, 0, 0);
ABI_OFFSET(MeshDyadicTermInput, coefficient, 8, 8, 8);
ABI_LAYOUT(MeshDyadicCountInput, 16, 8, 8, 8, 4, 4);
ABI_OFFSET(MeshDyadicCountInput, term_count, 0, 0, 0);
ABI_OFFSET(MeshDyadicCountInput, terms, 8, 4, 4);
ABI_LAYOUT(MeshU64VectorInput, 16, 8, 8, 8, 4, 4);
ABI_OFFSET(MeshU64VectorInput, length, 0, 0, 0);
ABI_OFFSET(MeshU64VectorInput, data, 8, 4, 4);

/* mesh/formats/blocks.h */
ABI_LAYOUT(MeshBareissInput, 24, 12, 12, 8, 4, 4);
ABI_OFFSET(MeshBareissInput, dimension, 0, 0, 0);
ABI_OFFSET(MeshBareissInput, a, 8, 4, 4);
ABI_OFFSET(MeshBareissInput, matrix_count, 16, 8, 8);
ABI_LAYOUT(MeshBlocksInput, 56, 28, 28, 8, 4, 4);
ABI_OFFSET(MeshBlocksInput, dimension, 0, 0, 0);
ABI_OFFSET(MeshBlocksInput, a, 8, 4, 4);
ABI_OFFSET(MeshBlocksInput, u, 16, 8, 8);
ABI_OFFSET(MeshBlocksInput, v, 24, 12, 12);
ABI_OFFSET(MeshBlocksInput, matrix_count, 32, 16, 16);
ABI_OFFSET(MeshBlocksInput, offsets, 40, 20, 20);
ABI_OFFSET(MeshBlocksInput, offset_count, 48, 24, 24);

/* mesh/formats/bounds.h */
ABI_LAYOUT(MeshBoxInput, 32, 16, 16, 8, 4, 4);
ABI_OFFSET(MeshBoxInput, domain, 0, 0, 0);
ABI_OFFSET(MeshBoxInput, length, 8, 4, 4);
ABI_OFFSET(MeshBoxInput, lower, 16, 8, 8);
ABI_OFFSET(MeshBoxInput, upper, 24, 12, 12);
ABI_LAYOUT(MeshAffineBoundsInput, 56, 28, 28, 8, 4, 4);
ABI_OFFSET(MeshAffineBoundsInput, domain, 0, 0, 0);
ABI_OFFSET(MeshAffineBoundsInput, rows, 8, 4, 4);
ABI_OFFSET(MeshAffineBoundsInput, columns, 16, 8, 8);
ABI_OFFSET(MeshAffineBoundsInput, coefficients, 24, 12, 12);
ABI_OFFSET(MeshAffineBoundsInput, bias, 32, 16, 16);
ABI_OFFSET(MeshAffineBoundsInput, coefficient_count, 40, 20, 20);
ABI_OFFSET(MeshAffineBoundsInput, bias_count, 48, 24, 24);

/* mesh/formats/circuit.h */
ABI_LAYOUT(MeshCircuitOp, 4, 4, 4, 4, 4, 4);
ABI_VALUE(MESH_CIRCUIT_FALSE, 0);
ABI_VALUE(MESH_CIRCUIT_TRUE, 1);
ABI_VALUE(MESH_CIRCUIT_AND, 2);
ABI_VALUE(MESH_CIRCUIT_DECISION, 3);
ABI_LAYOUT(MeshCircuitNode, 32, 16, 16, 8, 4, 4);
ABI_OFFSET(MeshCircuitNode, op, 0, 0, 0);
ABI_OFFSET(MeshCircuitNode, axis, 8, 4, 4);
ABI_OFFSET(MeshCircuitNode, count, 16, 8, 8);
ABI_OFFSET(MeshCircuitNode, children, 24, 12, 12);
ABI_LAYOUT(MeshCircuitInput, 48, 24, 24, 8, 4, 4);
ABI_OFFSET(MeshCircuitInput, axis_count, 0, 0, 0);
ABI_OFFSET(MeshCircuitInput, axis_ids, 8, 4, 4);
ABI_OFFSET(MeshCircuitInput, arities, 16, 8, 8);
ABI_OFFSET(MeshCircuitInput, weights, 24, 12, 12);
ABI_OFFSET(MeshCircuitInput, node_count, 32, 16, 16);
ABI_OFFSET(MeshCircuitInput, nodes, 40, 20, 20);
ABI_LAYOUT(MeshFrontierConstraint, 32, 16, 16, 8, 4, 4);
ABI_OFFSET(MeshFrontierConstraint, axis_count, 0, 0, 0);
ABI_OFFSET(MeshFrontierConstraint, axes, 8, 4, 4);
ABI_OFFSET(MeshFrontierConstraint, entry_count, 16, 8, 8);
ABI_OFFSET(MeshFrontierConstraint, allowed, 24, 12, 12);
ABI_LAYOUT(MeshFrontierInput, 56, 28, 28, 8, 4, 4);
ABI_OFFSET(MeshFrontierInput, axis_count, 0, 0, 0);
ABI_OFFSET(MeshFrontierInput, axis_ids, 8, 4, 4);
ABI_OFFSET(MeshFrontierInput, arities, 16, 8, 8);
ABI_OFFSET(MeshFrontierInput, weights, 24, 12, 12);
ABI_OFFSET(MeshFrontierInput, forget_after, 32, 16, 16);
ABI_OFFSET(MeshFrontierInput, constraint_count, 40, 20, 20);
ABI_OFFSET(MeshFrontierInput, constraints, 48, 24, 24);

/* mesh/formats/dag.h */
ABI_LAYOUT(MeshNumericDagEdge, 88, 52, 56, 8, 4, 8);
ABI_OFFSET(MeshNumericDagEdge, from, 0, 0, 0);
ABI_OFFSET(MeshNumericDagEdge, to, 8, 4, 4);
ABI_OFFSET(MeshNumericDagEdge, weight, 16, 8, 8);
ABI_LAYOUT(MeshNumericDagInput, 64, 32, 32, 8, 4, 4);
ABI_OFFSET(MeshNumericDagInput, domain, 0, 0, 0);
ABI_OFFSET(MeshNumericDagInput, vertex_count, 8, 4, 4);
ABI_OFFSET(MeshNumericDagInput, edge_count, 16, 8, 8);
ABI_OFFSET(MeshNumericDagInput, source_count, 24, 12, 12);
ABI_OFFSET(MeshNumericDagInput, sink_count, 32, 16, 16);
ABI_OFFSET(MeshNumericDagInput, edges, 40, 20, 20);
ABI_OFFSET(MeshNumericDagInput, sources, 48, 24, 24);
ABI_OFFSET(MeshNumericDagInput, sinks, 56, 28, 28);

/* mesh/formats/diagrams.h */
ABI_LAYOUT(MeshZddInput, 40, 20, 20, 8, 4, 4);
ABI_OFFSET(MeshZddInput, axis_count, 0, 0, 0);
ABI_OFFSET(MeshZddInput, node_count, 8, 4, 4);
ABI_OFFSET(MeshZddInput, root, 16, 8, 8);
ABI_OFFSET(MeshZddInput, axis_ids, 24, 12, 12);
ABI_OFFSET(MeshZddInput, nodes, 32, 16, 16);
ABI_LAYOUT(MeshAddInput, 64, 32, 32, 8, 4, 4);
ABI_OFFSET(MeshAddInput, domain, 0, 0, 0);
ABI_OFFSET(MeshAddInput, axis_count, 8, 4, 4);
ABI_OFFSET(MeshAddInput, leaf_count, 16, 8, 8);
ABI_OFFSET(MeshAddInput, node_count, 24, 12, 12);
ABI_OFFSET(MeshAddInput, root, 32, 16, 16);
ABI_OFFSET(MeshAddInput, axis_ids, 40, 20, 20);
ABI_OFFSET(MeshAddInput, leaves, 48, 24, 24);
ABI_OFFSET(MeshAddInput, nodes, 56, 28, 28);

/* mesh/formats/discrete.h */
ABI_LAYOUT(MeshUnaryInput, 24, 12, 12, 8, 4, 4);
ABI_OFFSET(MeshUnaryInput, n, 0, 0, 0);
ABI_OFFSET(MeshUnaryInput, axis_ids, 8, 4, 4);
ABI_OFFSET(MeshUnaryInput, tables, 16, 8, 8);
ABI_LAYOUT(MeshAffineGF2Input, 48, 24, 24, 8, 4, 4);
ABI_OFFSET(MeshAffineGF2Input, rows, 0, 0, 0);
ABI_OFFSET(MeshAffineGF2Input, cols, 8, 4, 4);
ABI_OFFSET(MeshAffineGF2Input, input_ids, 16, 8, 8);
ABI_OFFSET(MeshAffineGF2Input, output_ids, 24, 12, 12);
ABI_OFFSET(MeshAffineGF2Input, matrix, 32, 16, 16);
ABI_OFFSET(MeshAffineGF2Input, bias, 40, 20, 20);
ABI_LAYOUT(MeshConstraintsInput, 48, 24, 24, 8, 4, 4);
ABI_LAYOUT(MeshProductSetInput, 40, 20, 20, 8, 4, 4);
ABI_OFFSET(MeshProductSetInput, n, 0, 0, 0);
ABI_OFFSET(MeshProductSetInput, axis_ids, 8, 4, 4);
ABI_OFFSET(MeshProductSetInput, arities, 16, 8, 8);
ABI_OFFSET(MeshProductSetInput, offsets, 24, 12, 12);
ABI_OFFSET(MeshProductSetInput, values, 32, 16, 16);
ABI_LAYOUT(MeshControlXorInput, 40, 20, 20, 8, 4, 4);
ABI_OFFSET(MeshControlXorInput, n, 0, 0, 0);
ABI_OFFSET(MeshControlXorInput, k, 8, 4, 4);
ABI_OFFSET(MeshControlXorInput, axis_ids, 16, 8, 8);
ABI_OFFSET(MeshControlXorInput, control, 24, 12, 12);
ABI_OFFSET(MeshControlXorInput, masks, 32, 16, 16);
ABI_LAYOUT(MeshRelationInput, 48, 24, 24, 8, 4, 4);
ABI_OFFSET(MeshRelationInput, domain, 0, 0, 0);
ABI_OFFSET(MeshRelationInput, rows, 8, 4, 4);
ABI_OFFSET(MeshRelationInput, cols, 16, 8, 8);
ABI_OFFSET(MeshRelationInput, row_ids, 24, 12, 12);
ABI_OFFSET(MeshRelationInput, col_ids, 32, 16, 16);
ABI_OFFSET(MeshRelationInput, entries, 40, 20, 20);

/* mesh/formats/expression.h */
ABI_LAYOUT(MeshExpressionOp, 4, 4, 4, 4, 4, 4);
ABI_VALUE(MESH_EXPR_INPUT, 0);
ABI_VALUE(MESH_EXPR_CONSTANT, 1);
ABI_VALUE(MESH_EXPR_ADD, 2);
ABI_VALUE(MESH_EXPR_SUBTRACT, 3);
ABI_VALUE(MESH_EXPR_MULTIPLY, 4);
ABI_VALUE(MESH_EXPR_DIVIDE, 5);
ABI_VALUE(MESH_EXPR_POWER, 6);
ABI_LAYOUT(MeshExpressionNode, 112, 68, 72, 8, 4, 8);
ABI_OFFSET(MeshExpressionNode, op, 0, 0, 0);
ABI_OFFSET(MeshExpressionNode, slot, 8, 4, 4);
ABI_OFFSET(MeshExpressionNode, left, 16, 8, 8);
ABI_OFFSET(MeshExpressionNode, right, 24, 12, 12);
ABI_OFFSET(MeshExpressionNode, exponent, 32, 16, 16);
ABI_OFFSET(MeshExpressionNode, constant, 40, 24, 24);
ABI_LAYOUT(MeshExpressionInput, 48, 24, 24, 8, 4, 4);
ABI_OFFSET(MeshExpressionInput, domain, 0, 0, 0);
ABI_OFFSET(MeshExpressionInput, input_count, 8, 4, 4);
ABI_OFFSET(MeshExpressionInput, node_count, 16, 8, 8);
ABI_OFFSET(MeshExpressionInput, root, 24, 12, 12);
ABI_OFFSET(MeshExpressionInput, input_ids, 32, 16, 16);
ABI_OFFSET(MeshExpressionInput, nodes, 40, 20, 20);

/* mesh/formats/grid.h */
ABI_LAYOUT(MeshGridBoundary, 4, 4, 4, 4, 4, 4);
ABI_VALUE(MESH_BOUNDARY_ZERO, 0);
ABI_VALUE(MESH_BOUNDARY_PERIODIC, 1);
ABI_LAYOUT(MeshGridKernelAxis, 112, 72, 80, 8, 4, 8);
ABI_OFFSET(MeshGridKernelAxis, axis_id, 0, 0, 0);
ABI_OFFSET(MeshGridKernelAxis, length, 8, 8, 8);
ABI_OFFSET(MeshGridKernelAxis, tap_count, 16, 16, 16);
ABI_OFFSET(MeshGridKernelAxis, offsets, 24, 20, 20);
ABI_OFFSET(MeshGridKernelAxis, weights, 32, 24, 24);
ABI_OFFSET(MeshGridKernelAxis, spacing, 40, 28, 32);
ABI_LAYOUT(MeshGridKernelInput, 24, 16, 16, 8, 4, 4);
ABI_OFFSET(MeshGridKernelInput, domain, 0, 0, 0);
ABI_OFFSET(MeshGridKernelInput, boundary, 4, 4, 4);
ABI_OFFSET(MeshGridKernelInput, axis_count, 8, 8, 8);
ABI_OFFSET(MeshGridKernelInput, axes, 16, 12, 12);
ABI_LAYOUT(MeshSeparableFieldInput, 8, 4, 4, 8, 4, 4);
ABI_OFFSET(MeshSeparableFieldInput, function, 0, 0, 0);

/* mesh/formats/inference.h */
ABI_LAYOUT(MeshInferenceBag, 24, 12, 12, 8, 4, 4);
ABI_OFFSET(MeshInferenceBag, parent, 0, 0, 0);
ABI_OFFSET(MeshInferenceBag, axis_count, 8, 4, 4);
ABI_OFFSET(MeshInferenceBag, axes, 16, 8, 8);
ABI_LAYOUT(MeshInferenceFactor, 48, 24, 24, 8, 4, 4);
ABI_OFFSET(MeshInferenceFactor, owner, 0, 0, 0);
ABI_OFFSET(MeshInferenceFactor, axis_count, 8, 4, 4);
ABI_OFFSET(MeshInferenceFactor, axes, 16, 8, 8);
ABI_OFFSET(MeshInferenceFactor, entry_count, 24, 12, 12);
ABI_OFFSET(MeshInferenceFactor, entries, 32, 16, 16);
ABI_OFFSET(MeshInferenceFactor, statistics, 40, 20, 20);
ABI_LAYOUT(MeshInferenceInput, 88, 44, 44, 8, 4, 4);
ABI_OFFSET(MeshInferenceInput, domain, 0, 0, 0);
ABI_OFFSET(MeshInferenceInput, axis_count, 8, 4, 4);
ABI_OFFSET(MeshInferenceInput, axis_ids, 16, 8, 8);
ABI_OFFSET(MeshInferenceInput, arities, 24, 12, 12);
ABI_OFFSET(MeshInferenceInput, bag_count, 32, 16, 16);
ABI_OFFSET(MeshInferenceInput, bags, 40, 20, 20);
ABI_OFFSET(MeshInferenceInput, factor_count, 48, 24, 24);
ABI_OFFSET(MeshInferenceInput, factors, 56, 28, 28);
ABI_OFFSET(MeshInferenceInput, cutset_count, 64, 32, 32);
ABI_OFFSET(MeshInferenceInput, cutset, 72, 36, 36);
ABI_OFFSET(MeshInferenceInput, statistic_count, 80, 40, 40);
ABI_LAYOUT(MeshInferenceGraphInput, 32, 16, 16, 8, 4, 4);
ABI_OFFSET(MeshInferenceGraphInput, graph, 0, 0, 0);
ABI_OFFSET(MeshInferenceGraphInput, bag_count, 8, 4, 4);
ABI_OFFSET(MeshInferenceGraphInput, bags, 16, 8, 8);
ABI_OFFSET(MeshInferenceGraphInput, owners, 24, 12, 12);

/* mesh/formats/inverse.h */
ABI_LAYOUT(MeshInverseInput, 160, 80, 80, 8, 4, 4);
ABI_OFFSET(MeshInverseInput, a, 0, 0, 0);
ABI_OFFSET(MeshInverseInput, m, 80, 40, 40);

/* mesh/formats/laplacian.h */
ABI_LAYOUT(MeshLaplacianInput, 48, 24, 24, 8, 4, 4);
ABI_OFFSET(MeshLaplacianInput, vertices, 0, 0, 0);
ABI_OFFSET(MeshLaplacianInput, edges, 8, 4, 4);
ABI_OFFSET(MeshLaplacianInput, anchor, 16, 8, 8);
ABI_OFFSET(MeshLaplacianInput, from, 24, 12, 12);
ABI_OFFSET(MeshLaplacianInput, to, 32, 16, 16);
ABI_OFFSET(MeshLaplacianInput, conductance, 40, 20, 20);

/* mesh/formats/legacy.h */
ABI_LAYOUT(MeshModularAffineInput, 24, 16, 16, 8, 4, 8);
ABI_OFFSET(MeshModularAffineInput, bits, 0, 0, 0);
ABI_OFFSET(MeshModularAffineInput, stages, 8, 8, 8);
ABI_OFFSET(MeshModularAffineInput, stage_count, 16, 12, 12);

/* mesh/formats/lumping.h */
ABI_LAYOUT(MeshLumpingInput, 56, 28, 28, 8, 4, 4);
ABI_OFFSET(MeshLumpingInput, chain, 0, 0, 0);
ABI_OFFSET(MeshLumpingInput, blocks, 40, 20, 20);
ABI_OFFSET(MeshLumpingInput, block, 48, 24, 24);

/* mesh/formats/matrix.h */
ABI_LAYOUT(MeshLowRankInput, 64, 32, 32, 8, 4, 4);
ABI_OFFSET(MeshLowRankInput, domain, 0, 0, 0);
ABI_OFFSET(MeshLowRankInput, rows, 8, 4, 4);
ABI_OFFSET(MeshLowRankInput, columns, 16, 8, 8);
ABI_OFFSET(MeshLowRankInput, rank, 24, 12, 12);
ABI_OFFSET(MeshLowRankInput, u, 32, 16, 16);
ABI_OFFSET(MeshLowRankInput, v, 40, 20, 20);
ABI_OFFSET(MeshLowRankInput, u_count, 48, 24, 24);
ABI_OFFSET(MeshLowRankInput, v_count, 56, 28, 28);
ABI_LAYOUT(MeshCsrInput, 80, 40, 40, 8, 4, 4);
ABI_OFFSET(MeshCsrInput, domain, 0, 0, 0);
ABI_OFFSET(MeshCsrInput, rows, 8, 4, 4);
ABI_OFFSET(MeshCsrInput, columns, 16, 8, 8);
ABI_OFFSET(MeshCsrInput, nnz, 24, 12, 12);
ABI_OFFSET(MeshCsrInput, row_offsets, 32, 16, 16);
ABI_OFFSET(MeshCsrInput, column_indices, 40, 20, 20);
ABI_OFFSET(MeshCsrInput, row_offset_count, 48, 24, 24);
ABI_OFFSET(MeshCsrInput, column_index_count, 56, 28, 28);
ABI_OFFSET(MeshCsrInput, values, 64, 32, 32);
ABI_OFFSET(MeshCsrInput, value_count, 72, 36, 36);
ABI_LAYOUT(MeshCscInput, 80, 40, 40, 8, 4, 4);
ABI_OFFSET(MeshCscInput, domain, 0, 0, 0);
ABI_OFFSET(MeshCscInput, rows, 8, 4, 4);
ABI_OFFSET(MeshCscInput, columns, 16, 8, 8);
ABI_OFFSET(MeshCscInput, nnz, 24, 12, 12);
ABI_OFFSET(MeshCscInput, column_offsets, 32, 16, 16);
ABI_OFFSET(MeshCscInput, row_indices, 40, 20, 20);
ABI_OFFSET(MeshCscInput, column_offset_count, 48, 24, 24);
ABI_OFFSET(MeshCscInput, row_index_count, 56, 28, 28);
ABI_OFFSET(MeshCscInput, values, 64, 32, 32);
ABI_OFFSET(MeshCscInput, value_count, 72, 36, 36);
ABI_LAYOUT(MeshBandedInput, 48, 24, 24, 8, 4, 4);
ABI_OFFSET(MeshBandedInput, domain, 0, 0, 0);
ABI_OFFSET(MeshBandedInput, dimension, 8, 4, 4);
ABI_OFFSET(MeshBandedInput, lower, 16, 8, 8);
ABI_OFFSET(MeshBandedInput, upper, 24, 12, 12);
ABI_OFFSET(MeshBandedInput, values, 32, 16, 16);
ABI_OFFSET(MeshBandedInput, value_count, 40, 20, 20);
ABI_LAYOUT(MeshCertifiedDiagonalI64Input, 24, 12, 12, 8, 4, 4);
ABI_OFFSET(MeshCertifiedDiagonalI64Input, dimension, 0, 0, 0);
ABI_OFFSET(MeshCertifiedDiagonalI64Input, values, 8, 4, 4);
ABI_OFFSET(MeshCertifiedDiagonalI64Input, value_count, 16, 8, 8);

/* mesh/formats/moments.h */
ABI_LAYOUT(MeshPopulationInput, 24, 16, 24, 8, 4, 8);
ABI_OFFSET(MeshPopulationInput, dimensions, 0, 0, 0);
ABI_OFFSET(MeshPopulationInput, sample, 8, 4, 8);
ABI_OFFSET(MeshPopulationInput, sizes, 16, 12, 16);
ABI_LAYOUT(MeshMomentsInput, 40, 20, 20, 8, 4, 4);
ABI_OFFSET(MeshMomentsInput, dimensions, 0, 0, 0);
ABI_OFFSET(MeshMomentsInput, order, 8, 4, 4);
ABI_OFFSET(MeshMomentsInput, count, 16, 8, 8);
ABI_OFFSET(MeshMomentsInput, values, 24, 12, 12);
ABI_OFFSET(MeshMomentsInput, independent, 32, 16, 16);
ABI_LAYOUT(MeshMomentTransferInput, 32, 16, 16, 8, 4, 4);
ABI_OFFSET(MeshMomentTransferInput, dimensions, 0, 0, 0);
ABI_OFFSET(MeshMomentTransferInput, order, 8, 4, 4);
ABI_OFFSET(MeshMomentTransferInput, matrix, 16, 8, 8);
ABI_OFFSET(MeshMomentTransferInput, offset, 24, 12, 12);

/* mesh/formats/polynomial.h */
ABI_LAYOUT(MeshPolynomialTermInput, 80, 52, 56, 8, 4, 8);
ABI_OFFSET(MeshPolynomialTermInput, exponent, 0, 0, 0);
ABI_OFFSET(MeshPolynomialTermInput, coefficient, 8, 8, 8);
ABI_LAYOUT(MeshUnivariateInput, 24, 12, 12, 8, 4, 4);
ABI_OFFSET(MeshUnivariateInput, domain, 0, 0, 0);
ABI_OFFSET(MeshUnivariateInput, term_count, 8, 4, 4);
ABI_OFFSET(MeshUnivariateInput, terms, 16, 8, 8);
ABI_LAYOUT(MeshContinuousCpInput, 64, 32, 32, 8, 4, 4);
ABI_OFFSET(MeshContinuousCpInput, domain, 0, 0, 0);
ABI_OFFSET(MeshContinuousCpInput, axis_count, 8, 4, 4);
ABI_OFFSET(MeshContinuousCpInput, term_count, 16, 8, 8);
ABI_OFFSET(MeshContinuousCpInput, axis_ids, 24, 12, 12);
ABI_OFFSET(MeshContinuousCpInput, factors, 32, 16, 16);
ABI_OFFSET(MeshContinuousCpInput, factor_count, 40, 20, 20);
ABI_OFFSET(MeshContinuousCpInput, lower_bounds, 48, 24, 24);
ABI_OFFSET(MeshContinuousCpInput, upper_bounds, 56, 28, 28);

/* mesh/formats/process.h */
ABI_LAYOUT(MeshRecurrenceI64Input, 24, 12, 12, 8, 4, 4);
ABI_OFFSET(MeshRecurrenceI64Input, order, 0, 0, 0);
ABI_OFFSET(MeshRecurrenceI64Input, coefficients, 8, 4, 4);
ABI_OFFSET(MeshRecurrenceI64Input, initial, 16, 8, 8);
ABI_LAYOUT(MeshRecurrenceInput, 32, 16, 16, 8, 4, 4);
ABI_OFFSET(MeshRecurrenceInput, domain, 0, 0, 0);
ABI_OFFSET(MeshRecurrenceInput, order, 8, 4, 4);
ABI_OFFSET(MeshRecurrenceInput, coefficients, 16, 8, 8);
ABI_OFFSET(MeshRecurrenceInput, initial, 24, 12, 12);
ABI_LAYOUT(MeshModularRecurrenceInput, 32, 20, 24, 8, 4, 8);
ABI_OFFSET(MeshModularRecurrenceInput, order, 0, 0, 0);
ABI_OFFSET(MeshModularRecurrenceInput, modulus, 8, 4, 8);
ABI_OFFSET(MeshModularRecurrenceInput, coefficients, 16, 12, 16);
ABI_OFFSET(MeshModularRecurrenceInput, initial, 24, 16, 20);
ABI_LAYOUT(MeshDagEdge, 24, 16, 16, 8, 4, 8);
ABI_OFFSET(MeshDagEdge, from, 0, 0, 0);
ABI_OFFSET(MeshDagEdge, to, 8, 4, 4);
ABI_OFFSET(MeshDagEdge, weight, 16, 8, 8);
ABI_LAYOUT(MeshDagInput, 40, 20, 20, 8, 4, 4);
ABI_OFFSET(MeshDagInput, vertex_count, 0, 0, 0);
ABI_OFFSET(MeshDagInput, edge_count, 8, 4, 4);
ABI_OFFSET(MeshDagInput, source, 16, 8, 8);
ABI_OFFSET(MeshDagInput, sink, 24, 12, 12);
ABI_OFFSET(MeshDagInput, edges, 32, 16, 16);
ABI_LAYOUT(MeshDeterministicAutomatonInput, 40, 20, 20, 8, 4, 4);
ABI_OFFSET(MeshDeterministicAutomatonInput, states, 0, 0, 0);
ABI_OFFSET(MeshDeterministicAutomatonInput, alphabet, 8, 4, 4);
ABI_OFFSET(MeshDeterministicAutomatonInput, start, 16, 8, 8);
ABI_OFFSET(MeshDeterministicAutomatonInput, transition, 24, 12, 12);
ABI_OFFSET(MeshDeterministicAutomatonInput, accept, 32, 16, 16);
ABI_LAYOUT(MeshWeightedAutomatonInput, 48, 24, 24, 8, 4, 4);
ABI_OFFSET(MeshWeightedAutomatonInput, domain, 0, 0, 0);
ABI_OFFSET(MeshWeightedAutomatonInput, states, 8, 4, 4);
ABI_OFFSET(MeshWeightedAutomatonInput, alphabet, 16, 8, 8);
ABI_OFFSET(MeshWeightedAutomatonInput, start, 24, 12, 12);
ABI_OFFSET(MeshWeightedAutomatonInput, end, 32, 16, 16);
ABI_OFFSET(MeshWeightedAutomatonInput, transitions, 40, 20, 20);
ABI_LAYOUT(MeshStatsInput, 40, 20, 20, 8, 4, 4);
ABI_OFFSET(MeshStatsInput, dimensions, 0, 0, 0);
ABI_OFFSET(MeshStatsInput, groups, 8, 4, 4);
ABI_OFFSET(MeshStatsInput, rows, 16, 8, 8);
ABI_OFFSET(MeshStatsInput, weights, 24, 12, 12);
ABI_OFFSET(MeshStatsInput, repeats, 32, 16, 16);
ABI_LAYOUT(MeshNumericStatsInput, 48, 24, 24, 8, 4, 4);
ABI_OFFSET(MeshNumericStatsInput, domain, 0, 0, 0);
ABI_OFFSET(MeshNumericStatsInput, dimensions, 8, 4, 4);
ABI_OFFSET(MeshNumericStatsInput, groups, 16, 8, 8);
ABI_OFFSET(MeshNumericStatsInput, rows, 24, 12, 12);
ABI_OFFSET(MeshNumericStatsInput, weights, 32, 16, 16);
ABI_OFFSET(MeshNumericStatsInput, repeats, 40, 20, 20);
ABI_LAYOUT(MeshMarkovRationalInput, 40, 20, 20, 8, 4, 4);
ABI_OFFSET(MeshMarkovRationalInput, states, 0, 0, 0);
ABI_OFFSET(MeshMarkovRationalInput, initial_numerators, 8, 4, 4);
ABI_OFFSET(MeshMarkovRationalInput, initial_denominators, 16, 8, 8);
ABI_OFFSET(MeshMarkovRationalInput, transition_numerators, 24, 12, 12);
ABI_OFFSET(MeshMarkovRationalInput, transition_denominators, 32, 16, 16);
ABI_LAYOUT(MeshBernoulliGroup, 24, 24, 24, 8, 4, 8);
ABI_OFFSET(MeshBernoulliGroup, repeat, 0, 0, 0);
ABI_OFFSET(MeshBernoulliGroup, numerator, 8, 8, 8);
ABI_OFFSET(MeshBernoulliGroup, denominator, 16, 16, 16);
ABI_LAYOUT(MeshBernoulliPgfInput, 16, 8, 8, 8, 4, 4);
ABI_OFFSET(MeshBernoulliPgfInput, groups, 0, 0, 0);
ABI_OFFSET(MeshBernoulliPgfInput, group, 8, 4, 4);
ABI_LAYOUT(MeshBernoulliIntervalGroup, 24, 24, 24, 8, 4, 8);
ABI_OFFSET(MeshBernoulliIntervalGroup, repeat, 0, 0, 0);
ABI_OFFSET(MeshBernoulliIntervalGroup, probability, 8, 8, 8);
ABI_LAYOUT(MeshBernoulliIntervalPgfInput, 16, 8, 8, 8, 4, 4);
ABI_OFFSET(MeshBernoulliIntervalPgfInput, groups, 0, 0, 0);
ABI_OFFSET(MeshBernoulliIntervalPgfInput, group, 8, 4, 4);

/* mesh/formats/qr.h */
ABI_LAYOUT(MeshQrScheduleInput, 72, 36, 36, 8, 4, 4);
ABI_OFFSET(MeshQrScheduleInput, rows, 0, 0, 0);
ABI_OFFSET(MeshQrScheduleInput, columns, 8, 4, 4);
ABI_OFFSET(MeshQrScheduleInput, order, 16, 8, 8);
ABI_OFFSET(MeshQrScheduleInput, row_offsets, 24, 12, 12);
ABI_OFFSET(MeshQrScheduleInput, row_indices, 32, 16, 16);
ABI_OFFSET(MeshQrScheduleInput, prior_offsets, 40, 20, 20);
ABI_OFFSET(MeshQrScheduleInput, prior_indices, 48, 24, 24);
ABI_OFFSET(MeshQrScheduleInput, row_count, 56, 28, 28);
ABI_OFFSET(MeshQrScheduleInput, prior_count, 64, 32, 32);

/* mesh/formats/schur.h */
ABI_LAYOUT(MeshSchurInput, 40, 20, 20, 8, 4, 4);
ABI_OFFSET(MeshSchurInput, boundary, 0, 0, 0);
ABI_OFFSET(MeshSchurInput, block_count, 8, 4, 4);
ABI_OFFSET(MeshSchurInput, sizes, 16, 8, 8);
ABI_OFFSET(MeshSchurInput, entries, 24, 12, 12);
ABI_OFFSET(MeshSchurInput, entry_count, 32, 16, 16);

/* mesh/formats/separated.h */
ABI_LAYOUT(MeshCpInput, 56, 28, 28, 8, 4, 4);
ABI_OFFSET(MeshCpInput, domain, 0, 0, 0);
ABI_OFFSET(MeshCpInput, axis_ids, 8, 4, 4);
ABI_OFFSET(MeshCpInput, arities, 16, 8, 8);
ABI_OFFSET(MeshCpInput, axis_count, 24, 12, 12);
ABI_OFFSET(MeshCpInput, term_count, 32, 16, 16);
ABI_OFFSET(MeshCpInput, coefficients, 40, 20, 20);
ABI_OFFSET(MeshCpInput, coefficient_count, 48, 24, 24);
ABI_LAYOUT(MeshGroupedProductI64Input, 32, 16, 16, 8, 4, 4);
ABI_OFFSET(MeshGroupedProductI64Input, groups, 0, 0, 0);
ABI_OFFSET(MeshGroupedProductI64Input, group_count, 8, 4, 4);
ABI_OFFSET(MeshGroupedProductI64Input, coefficients, 16, 8, 8);
ABI_OFFSET(MeshGroupedProductI64Input, coefficient_count, 24, 12, 12);
ABI_LAYOUT(MeshGroupedProductInput, 40, 20, 20, 8, 4, 4);
ABI_OFFSET(MeshGroupedProductInput, domain, 0, 0, 0);
ABI_OFFSET(MeshGroupedProductInput, groups, 8, 4, 4);
ABI_OFFSET(MeshGroupedProductInput, group_count, 16, 8, 8);
ABI_OFFSET(MeshGroupedProductInput, coefficients, 24, 12, 12);
ABI_OFFSET(MeshGroupedProductInput, coefficient_count, 32, 16, 16);
ABI_LAYOUT(MeshCertifiedConstantI64Input, 40, 20, 20, 8, 4, 4);
ABI_OFFSET(MeshCertifiedConstantI64Input, axis_ids, 0, 0, 0);
ABI_OFFSET(MeshCertifiedConstantI64Input, arities, 8, 4, 4);
ABI_OFFSET(MeshCertifiedConstantI64Input, axis_count, 16, 8, 8);
ABI_OFFSET(MeshCertifiedConstantI64Input, values, 24, 12, 12);
ABI_OFFSET(MeshCertifiedConstantI64Input, value_count, 32, 16, 16);
ABI_LAYOUT(MeshCertifiedProductI64Input, 64, 32, 32, 8, 4, 4);
ABI_OFFSET(MeshCertifiedProductI64Input, factors, 0, 0, 0);
ABI_OFFSET(MeshCertifiedProductI64Input, values, 48, 24, 24);
ABI_OFFSET(MeshCertifiedProductI64Input, value_count, 56, 28, 28);
ABI_LAYOUT(MeshTropicalI64Input, 64, 32, 32, 8, 4, 4);
ABI_OFFSET(MeshTropicalI64Input, cp, 0, 0, 0);
ABI_OFFSET(MeshTropicalI64Input, infinity, 48, 24, 24);
ABI_OFFSET(MeshTropicalI64Input, infinity_count, 56, 28, 28);

/* mesh/formats/simulation.h */
ABI_LAYOUT(MeshRankOneFamilyInput, 128, 72, 80, 8, 4, 8);
ABI_OFFSET(MeshRankOneFamilyInput, domain, 0, 0, 0);
ABI_OFFSET(MeshRankOneFamilyInput, dimension, 8, 4, 4);
ABI_OFFSET(MeshRankOneFamilyInput, parameter_count, 16, 8, 8);
ABI_OFFSET(MeshRankOneFamilyInput, base_lower, 24, 12, 12);
ABI_OFFSET(MeshRankOneFamilyInput, direction, 32, 16, 16);
ABI_OFFSET(MeshRankOneFamilyInput, forcing, 40, 20, 20);
ABI_OFFSET(MeshRankOneFamilyInput, weights, 48, 24, 24);
ABI_OFFSET(MeshRankOneFamilyInput, offset, 56, 28, 32);
ABI_LAYOUT(MeshNilpotentEdgeInput, 96, 56, 64, 8, 4, 8);
ABI_OFFSET(MeshNilpotentEdgeInput, row, 0, 0, 0);
ABI_OFFSET(MeshNilpotentEdgeInput, col, 8, 4, 4);
ABI_OFFSET(MeshNilpotentEdgeInput, variable, 16, 8, 8);
ABI_OFFSET(MeshNilpotentEdgeInput, coefficient, 24, 12, 16);
ABI_LAYOUT(MeshNilpotentFamilyInput, 64, 32, 32, 8, 4, 4);
ABI_OFFSET(MeshNilpotentFamilyInput, domain, 0, 0, 0);
ABI_OFFSET(MeshNilpotentFamilyInput, dimension, 8, 4, 4);
ABI_OFFSET(MeshNilpotentFamilyInput, variable_count, 16, 8, 8);
ABI_OFFSET(MeshNilpotentFamilyInput, max_depth, 24, 12, 12);
ABI_OFFSET(MeshNilpotentFamilyInput, layers, 32, 16, 16);
ABI_OFFSET(MeshNilpotentFamilyInput, forcing, 40, 20, 20);
ABI_OFFSET(MeshNilpotentFamilyInput, edges, 48, 24, 24);
ABI_OFFSET(MeshNilpotentFamilyInput, edge_count, 56, 28, 28);

/* mesh/formats/structured_discrete.h */
ABI_LAYOUT(MeshGraphCsrInput, 32, 16, 16, 8, 4, 4);
ABI_OFFSET(MeshGraphCsrInput, vertex_count, 0, 0, 0);
ABI_OFFSET(MeshGraphCsrInput, edge_count, 8, 4, 4);
ABI_OFFSET(MeshGraphCsrInput, offsets, 16, 8, 8);
ABI_OFFSET(MeshGraphCsrInput, destinations, 24, 12, 12);
ABI_LAYOUT(MeshBddNode, 24, 12, 12, 8, 4, 4);
ABI_OFFSET(MeshBddNode, level, 0, 0, 0);
ABI_OFFSET(MeshBddNode, low, 8, 4, 4);
ABI_OFFSET(MeshBddNode, high, 16, 8, 8);
ABI_LAYOUT(MeshBddInput, 40, 20, 20, 8, 4, 4);
ABI_OFFSET(MeshBddInput, axis_count, 0, 0, 0);
ABI_OFFSET(MeshBddInput, node_count, 8, 4, 4);
ABI_OFFSET(MeshBddInput, root, 16, 8, 8);
ABI_OFFSET(MeshBddInput, axis_ids, 24, 12, 12);
ABI_OFFSET(MeshBddInput, nodes, 32, 16, 16);
ABI_LAYOUT(MeshFactorInput, 24, 16, 16, 8, 4, 8);
ABI_OFFSET(MeshFactorInput, scope, 0, 0, 0);
ABI_OFFSET(MeshFactorInput, entry_count, 8, 8, 8);
ABI_OFFSET(MeshFactorInput, entries, 16, 12, 12);
ABI_LAYOUT(MeshFactorGraphInput, 64, 32, 32, 8, 4, 4);
ABI_OFFSET(MeshFactorGraphInput, domain, 0, 0, 0);
ABI_OFFSET(MeshFactorGraphInput, axis_count, 8, 4, 4);
ABI_OFFSET(MeshFactorGraphInput, factor_count, 16, 8, 8);
ABI_OFFSET(MeshFactorGraphInput, elimination_count, 24, 12, 12);
ABI_OFFSET(MeshFactorGraphInput, axis_ids, 32, 16, 16);
ABI_OFFSET(MeshFactorGraphInput, arities, 40, 20, 20);
ABI_OFFSET(MeshFactorGraphInput, elimination_order, 48, 24, 24);
ABI_OFFSET(MeshFactorGraphInput, factors, 56, 28, 28);

/* mesh/formats/structured_fields.h */
ABI_LAYOUT(MeshAffine3Input, 872, 532, 584, 8, 4, 8);
ABI_OFFSET(MeshAffine3Input, domain, 0, 0, 0);
ABI_OFFSET(MeshAffine3Input, matrix, 8, 4, 8);
ABI_OFFSET(MeshAffine3Input, bias, 656, 400, 440);
ABI_LAYOUT(MeshPiecewisePolynomialInput, 32, 16, 16, 8, 4, 4);
ABI_OFFSET(MeshPiecewisePolynomialInput, domain, 0, 0, 0);
ABI_OFFSET(MeshPiecewisePolynomialInput, cell_count, 8, 4, 4);
ABI_OFFSET(MeshPiecewisePolynomialInput, breakpoints, 16, 8, 8);
ABI_OFFSET(MeshPiecewisePolynomialInput, cells, 24, 12, 12);
ABI_LAYOUT(MeshStructuredFieldInput, 16, 12, 16, 8, 4, 8);
ABI_OFFSET(MeshStructuredFieldInput, component_id, 0, 0, 0);
ABI_OFFSET(MeshStructuredFieldInput, values, 8, 8, 8);
ABI_LAYOUT(MeshStructuredVectorFieldInput, 24, 12, 12, 8, 4, 4);
ABI_OFFSET(MeshStructuredVectorFieldInput, component_count, 0, 0, 0);
ABI_OFFSET(MeshStructuredVectorFieldInput, component_ids, 8, 4, 4);
ABI_OFFSET(MeshStructuredVectorFieldInput, components, 16, 8, 8);
ABI_LAYOUT(MeshAffine3InstanceGroup, 24, 16, 16, 8, 4, 8);
ABI_OFFSET(MeshAffine3InstanceGroup, transform, 0, 0, 0);
ABI_OFFSET(MeshAffine3InstanceGroup, box, 8, 4, 4);
ABI_OFFSET(MeshAffine3InstanceGroup, repeats, 16, 8, 8);
ABI_LAYOUT(MeshAffine3InstancesInput, 16, 8, 8, 8, 4, 4);
ABI_OFFSET(MeshAffine3InstancesInput, group_count, 0, 0, 0);
ABI_OFFSET(MeshAffine3InstancesInput, groups, 8, 4, 4);

/* mesh/formats/structured_numeric.h */
ABI_LAYOUT(MeshNewtonPolynomialInput, 32, 16, 16, 8, 4, 4);
ABI_OFFSET(MeshNewtonPolynomialInput, domain, 0, 0, 0);
ABI_OFFSET(MeshNewtonPolynomialInput, length, 8, 4, 4);
ABI_OFFSET(MeshNewtonPolynomialInput, nodes, 16, 8, 8);
ABI_OFFSET(MeshNewtonPolynomialInput, coefficients, 24, 12, 12);
ABI_LAYOUT(MeshWoodburyInput, 80, 40, 40, 8, 4, 4);
ABI_OFFSET(MeshWoodburyInput, domain, 0, 0, 0);
ABI_OFFSET(MeshWoodburyInput, dimension, 8, 4, 4);
ABI_OFFSET(MeshWoodburyInput, rank, 16, 8, 8);
ABI_OFFSET(MeshWoodburyInput, a0, 24, 12, 12);
ABI_OFFSET(MeshWoodburyInput, u, 32, 16, 16);
ABI_OFFSET(MeshWoodburyInput, v, 40, 20, 20);
ABI_OFFSET(MeshWoodburyInput, c, 48, 24, 24);
ABI_OFFSET(MeshWoodburyInput, f, 56, 28, 28);
ABI_OFFSET(MeshWoodburyInput, w, 64, 32, 32);
ABI_OFFSET(MeshWoodburyInput, x0, 72, 36, 36);
ABI_LAYOUT(MeshRidgeDesignInput, 128, 72, 80, 8, 4, 8);
ABI_OFFSET(MeshRidgeDesignInput, domain, 0, 0, 0);
ABI_OFFSET(MeshRidgeDesignInput, rows, 8, 4, 4);
ABI_OFFSET(MeshRidgeDesignInput, columns, 16, 8, 8);
ABI_OFFSET(MeshRidgeDesignInput, rank, 24, 12, 12);
ABI_OFFSET(MeshRidgeDesignInput, u, 32, 16, 16);
ABI_OFFSET(MeshRidgeDesignInput, v, 40, 20, 20);
ABI_OFFSET(MeshRidgeDesignInput, y, 48, 24, 24);
ABI_OFFSET(MeshRidgeDesignInput, lambda, 56, 28, 32);
ABI_LAYOUT(MeshModularSignalInput, 16, 8, 8, 8, 4, 4);
ABI_OFFSET(MeshModularSignalInput, length, 0, 0, 0);
ABI_OFFSET(MeshModularSignalInput, coefficients, 8, 4, 4);

/* mesh/formats/symbolic.h */
ABI_LAYOUT(MeshSymbolicInput, 48, 24, 24, 8, 4, 4);
ABI_OFFSET(MeshSymbolicInput, axis_count, 0, 0, 0);
ABI_OFFSET(MeshSymbolicInput, term_count, 8, 4, 4);
ABI_OFFSET(MeshSymbolicInput, axis_ids, 16, 8, 8);
ABI_OFFSET(MeshSymbolicInput, supports, 24, 12, 12);
ABI_OFFSET(MeshSymbolicInput, coefficients, 32, 16, 16);
ABI_OFFSET(MeshSymbolicInput, domain, 40, 20, 20);

/* mesh/formats/symmetry.h */
ABI_LAYOUT(MeshHistogramInput, 32, 16, 16, 8, 4, 4);
ABI_OFFSET(MeshHistogramInput, n, 0, 0, 0);
ABI_OFFSET(MeshHistogramInput, d, 8, 4, 4);
ABI_OFFSET(MeshHistogramInput, count, 16, 8, 8);
ABI_OFFSET(MeshHistogramInput, values, 24, 12, 12);
ABI_LAYOUT(MeshActionKind, 4, 4, 4, 4, 4, 4);
ABI_VALUE(MESH_ACTION_POINTS, 0);
ABI_VALUE(MESH_ACTION_COLORINGS, 1);
ABI_LAYOUT(MeshActionInput, 40, 20, 20, 8, 4, 4);
ABI_OFFSET(MeshActionInput, kind, 0, 0, 0);
ABI_OFFSET(MeshActionInput, degree, 8, 4, 4);
ABI_OFFSET(MeshActionInput, order, 16, 8, 8);
ABI_OFFSET(MeshActionInput, permutations, 24, 12, 12);
ABI_OFFSET(MeshActionInput, colors, 32, 16, 16);

/* mesh/formats/tensor.h */
ABI_LAYOUT(MeshTtInput, 56, 28, 28, 8, 4, 4);
ABI_OFFSET(MeshTtInput, domain, 0, 0, 0);
ABI_OFFSET(MeshTtInput, axis_ids, 8, 4, 4);
ABI_OFFSET(MeshTtInput, arities, 16, 8, 8);
ABI_OFFSET(MeshTtInput, ranks, 24, 12, 12);
ABI_OFFSET(MeshTtInput, axis_count, 32, 16, 16);
ABI_OFFSET(MeshTtInput, coefficients, 40, 20, 20);
ABI_OFFSET(MeshTtInput, coefficient_count, 48, 24, 24);
ABI_LAYOUT(MeshTtI64Input, 48, 24, 24, 8, 4, 4);
ABI_OFFSET(MeshTtI64Input, axis_ids, 0, 0, 0);
ABI_OFFSET(MeshTtI64Input, arities, 8, 4, 4);
ABI_OFFSET(MeshTtI64Input, ranks, 16, 8, 8);
ABI_OFFSET(MeshTtI64Input, axis_count, 24, 12, 12);
ABI_OFFSET(MeshTtI64Input, coefficients, 32, 16, 16);
ABI_OFFSET(MeshTtI64Input, coefficient_count, 40, 20, 20);
ABI_LAYOUT(MeshKroneckerInput, 72, 36, 36, 8, 4, 4);
ABI_OFFSET(MeshKroneckerInput, domain, 0, 0, 0);
ABI_OFFSET(MeshKroneckerInput, output_axis_ids, 8, 4, 4);
ABI_OFFSET(MeshKroneckerInput, input_axis_ids, 16, 8, 8);
ABI_OFFSET(MeshKroneckerInput, output_arities, 24, 12, 12);
ABI_OFFSET(MeshKroneckerInput, input_arities, 32, 16, 16);
ABI_OFFSET(MeshKroneckerInput, axis_count, 40, 20, 20);
ABI_OFFSET(MeshKroneckerInput, term_count, 48, 24, 24);
ABI_OFFSET(MeshKroneckerInput, coefficients, 56, 28, 28);
ABI_OFFSET(MeshKroneckerInput, coefficient_count, 64, 32, 32);
ABI_LAYOUT(MeshKroneckerI64Input, 64, 32, 32, 8, 4, 4);
ABI_OFFSET(MeshKroneckerI64Input, output_axis_ids, 0, 0, 0);
ABI_OFFSET(MeshKroneckerI64Input, input_axis_ids, 8, 4, 4);
ABI_OFFSET(MeshKroneckerI64Input, output_arities, 16, 8, 8);
ABI_OFFSET(MeshKroneckerI64Input, input_arities, 24, 12, 12);
ABI_OFFSET(MeshKroneckerI64Input, axis_count, 32, 16, 16);
ABI_OFFSET(MeshKroneckerI64Input, term_count, 40, 20, 20);
ABI_OFFSET(MeshKroneckerI64Input, coefficients, 48, 24, 24);
ABI_OFFSET(MeshKroneckerI64Input, coefficient_count, 56, 28, 28);
ABI_LAYOUT(MeshMpoInput, 72, 36, 36, 8, 4, 4);
ABI_OFFSET(MeshMpoInput, domain, 0, 0, 0);
ABI_OFFSET(MeshMpoInput, output_axis_ids, 8, 4, 4);
ABI_OFFSET(MeshMpoInput, input_axis_ids, 16, 8, 8);
ABI_OFFSET(MeshMpoInput, output_arities, 24, 12, 12);
ABI_OFFSET(MeshMpoInput, input_arities, 32, 16, 16);
ABI_OFFSET(MeshMpoInput, ranks, 40, 20, 20);
ABI_OFFSET(MeshMpoInput, axis_count, 48, 24, 24);
ABI_OFFSET(MeshMpoInput, coefficients, 56, 28, 28);
ABI_OFFSET(MeshMpoInput, coefficient_count, 64, 32, 32);
ABI_LAYOUT(MeshMpoI64Input, 64, 32, 32, 8, 4, 4);
ABI_OFFSET(MeshMpoI64Input, output_axis_ids, 0, 0, 0);
ABI_OFFSET(MeshMpoI64Input, input_axis_ids, 8, 4, 4);
ABI_OFFSET(MeshMpoI64Input, output_arities, 16, 8, 8);
ABI_OFFSET(MeshMpoI64Input, input_arities, 24, 12, 12);
ABI_OFFSET(MeshMpoI64Input, ranks, 32, 16, 16);
ABI_OFFSET(MeshMpoI64Input, axis_count, 40, 20, 20);
ABI_OFFSET(MeshMpoI64Input, coefficients, 48, 24, 24);
ABI_OFFSET(MeshMpoI64Input, coefficient_count, 56, 28, 28);

/* mesh/formats/vector.h */
ABI_LAYOUT(MeshNumericVectorInput, 32, 16, 16, 8, 4, 4);
ABI_OFFSET(MeshNumericVectorInput, domain, 0, 0, 0);
ABI_OFFSET(MeshNumericVectorInput, length, 8, 4, 4);
ABI_OFFSET(MeshNumericVectorInput, axis_ids, 16, 8, 8);
ABI_OFFSET(MeshNumericVectorInput, entries, 24, 12, 12);

/* mesh/mesh.h */
ABI_FUNCTION(mesh_config_default, MeshConfig, void);
ABI_FUNCTION(mesh_policy_default, MeshPolicy, void);
ABI_FUNCTION(mesh_context_create, MeshApiStatus, const MeshConfig *, MeshContext **);
ABI_FUNCTION(mesh_context_create_v2, MeshApiStatus, const MeshContextConfigV2 *, MeshContext **);
ABI_FUNCTION(mesh_context_destroy, MeshApiStatus, MeshContext *);
ABI_FUNCTION(mesh_context_usage, MeshAccounting, const MeshContext *);
ABI_FUNCTION(mesh_context_diagnostic, MeshDiagnostic, const MeshContext *);
ABI_FUNCTION(mesh_context_work_diagnostic_v2, MeshWorkDiagnosticV2, const MeshContext *);
ABI_FUNCTION(mesh_value_import, MeshApiStatus, MeshContext *, const char *, const void *, size_t,
             MeshValue **);
ABI_FUNCTION(mesh_value_retain, MeshApiStatus, MeshValue *);
ABI_FUNCTION(mesh_value_release, void, MeshValue *);
ABI_FUNCTION(mesh_value_describe, MeshApiStatus, const MeshValue *, MeshValueInfo *);
ABI_FUNCTION(mesh_value_axis_group, MeshApiStatus, const MeshValue *, const char *, size_t, MeshAxisGroup *);
ABI_FUNCTION(mesh_value_get_i64, MeshApiStatus, MeshContext *, const MeshValue *, int64_t *);
ABI_FUNCTION(mesh_value_get_interval, MeshApiStatus, MeshContext *, const MeshValue *, MeshInterval *);
ABI_FUNCTION(mesh_tuple_size, MeshApiStatus, const MeshValue *, size_t *);
ABI_FUNCTION(mesh_tuple_get, MeshApiStatus, MeshContext *, const MeshValue *, size_t, MeshValue **);
ABI_FUNCTION(mesh_value_export, MeshApiStatus, MeshContext *, const MeshValue *, const char *,
             const MeshAttr *, size_t, MeshBlob *);
ABI_FUNCTION(mesh_blob_release, void, MeshContext *, MeshBlob *);
ABI_FUNCTION(mesh_call, MeshApiStatus, MeshContext *, const MeshRequest *, const MeshValue *const *, size_t,
             const MeshPolicy *, MeshValue **);
ABI_FUNCTION(mesh_call_specialist, MeshApiStatus, MeshContext *, const char *, const MeshRequest *,
             const MeshValue *const *, size_t, const MeshPolicy *, MeshValue **);
ABI_FUNCTION(mesh_graph_create, MeshApiStatus, MeshContext *, MeshGraph **);
ABI_FUNCTION(mesh_graph_input, MeshApiStatus, MeshGraph *, size_t, MeshNodeId *);
ABI_FUNCTION(mesh_graph_add, MeshApiStatus, MeshGraph *, const MeshRequest *, const MeshNodeId *, size_t,
             MeshNodeId *);
ABI_FUNCTION(mesh_graph_set_outputs, MeshApiStatus, MeshGraph *, const MeshNodeId *, size_t);
ABI_FUNCTION(mesh_graph_release, void, MeshGraph *);
ABI_FUNCTION(mesh_plan_compile, MeshApiStatus, MeshContext *, const MeshGraph *, const MeshValue *const *,
             size_t, const MeshPolicy *, MeshPlan **);
ABI_FUNCTION(mesh_plan_output_count, size_t, const MeshPlan *);
ABI_FUNCTION(mesh_plan_run, MeshApiStatus, MeshContext *, const MeshPlan *, const MeshValue *const *, size_t,
             MeshValue **, size_t);
ABI_FUNCTION(mesh_plan_explain, MeshApiStatus, MeshContext *, const MeshPlan *, MeshBlob *);
ABI_FUNCTION(mesh_plan_release, void, MeshPlan *);
ABI_FUNCTION(mesh_sampler_draw, MeshApiStatus, MeshContext *, const MeshValue *, MeshRandomBit, void *,
             size_t, MeshValue **);
ABI_FUNCTION(mesh_registry_specialist_count, size_t, const MeshContext *);
ABI_FUNCTION(mesh_registry_specialist_id, const char *, const MeshContext *, size_t);
ABI_FUNCTION(mesh_registry_describe, MeshApiStatus, MeshContext *, const char *, MeshBlob *);
ABI_FUNCTION(mesh_status_string, const char *, MeshApiStatus);
ABI_FUNCTION(mesh_version, const char *, void);
ABI_LAYOUT(MeshNodeId, 4, 4, 4, 4, 4, 4);
ABI_LAYOUT(MeshApiStatus, 4, 4, 4, 4, 4, 4);
ABI_VALUE(MESH_OK, 0);
ABI_VALUE(MESH_INVALID, 1);
ABI_VALUE(MESH_UNSUPPORTED, 2);
ABI_VALUE(MESH_NO_ROUTE, 3);
ABI_VALUE(MESH_BUDGET, 4);
ABI_VALUE(MESH_RANGE, 5);
ABI_VALUE(MESH_GUARANTEE, 6);
ABI_VALUE(MESH_NOMEM, 7);
ABI_VALUE(MESH_STALE_PLAN, 8);
ABI_VALUE(MESH_BUFFER_SMALL, 9);
ABI_VALUE(MESH_INTERNAL, 10);
ABI_LAYOUT(MeshPrecision, 4, 4, 4, 4, 4, 4);
ABI_VALUE(MESH_PRECISION_EXACT, 0);
ABI_VALUE(MESH_PRECISION_ENCLOSED, 1);
ABI_VALUE(MESH_PRECISION_IEEE64, 2);
ABI_LAYOUT(MeshDomain, 4, 4, 4, 4, 4, 4);
ABI_VALUE(MESH_DOMAIN_BOOL, 0);
ABI_VALUE(MESH_DOMAIN_NAT, 1);
ABI_VALUE(MESH_DOMAIN_GF2, 2);
ABI_VALUE(MESH_DOMAIN_Z, 3);
ABI_VALUE(MESH_DOMAIN_Q, 4);
ABI_VALUE(MESH_DOMAIN_MODULAR, 5);
ABI_VALUE(MESH_DOMAIN_MINPLUS, 6);
ABI_VALUE(MESH_DOMAIN_INTERVAL, 7);
ABI_VALUE(MESH_DOMAIN_IEEE64, 8);
ABI_LAYOUT(MeshBudget, 88, 44, 44, 8, 4, 4);
ABI_OFFSET(MeshBudget, work_units, 0, 0, 0);
ABI_OFFSET(MeshBudget, live_bytes, 8, 4, 4);
ABI_OFFSET(MeshBudget, output_bytes, 16, 8, 8);
ABI_OFFSET(MeshBudget, resident_bytes, 24, 12, 12);
ABI_OFFSET(MeshBudget, max_coefficient_bits, 32, 16, 16);
ABI_OFFSET(MeshBudget, max_terms, 40, 20, 20);
ABI_OFFSET(MeshBudget, max_rank, 48, 24, 24);
ABI_OFFSET(MeshBudget, max_context_bits, 56, 28, 28);
ABI_OFFSET(MeshBudget, max_plan_candidates, 64, 32, 32);
ABI_OFFSET(MeshBudget, max_conversion_depth, 72, 36, 36);
ABI_OFFSET(MeshBudget, max_plan_states, 80, 40, 40);
ABI_LAYOUT(MeshAllocator, 32, 16, 16, 8, 4, 4);
ABI_OFFSET(MeshAllocator, user, 0, 0, 0);
ABI_OFFSET(MeshAllocator, alloc, 8, 4, 4);
ABI_FIELD(MeshAllocator, alloc, void *, void *, size_t);
ABI_OFFSET(MeshAllocator, realloc, 16, 8, 8);
ABI_FIELD(MeshAllocator, realloc, void *, void *, void *, size_t);
ABI_OFFSET(MeshAllocator, free, 24, 12, 12);
ABI_FIELD(MeshAllocator, free, void, void *, void *);
ABI_LAYOUT(MeshConfig, 128, 64, 64, 8, 4, 4);
ABI_OFFSET(MeshConfig, api_version, 0, 0, 0);
ABI_OFFSET(MeshConfig, budget, 8, 4, 4);
ABI_OFFSET(MeshConfig, allocator, 96, 48, 48);
ABI_LAYOUT(MeshWorkPolicy, 4, 4, 4, 4, 4, 4);
ABI_VALUE(MESH_WORK_GUARANTEED, 1);
ABI_VALUE(MESH_WORK_INCREMENTAL, 2);
ABI_LAYOUT(MeshContextConfigV2, 160, 80, 80, 8, 4, 4);
ABI_OFFSET(MeshContextConfigV2, version, 0, 0, 0);
ABI_OFFSET(MeshContextConfigV2, config, 8, 4, 4);
ABI_OFFSET(MeshContextConfigV2, work_model, 136, 68, 68);
ABI_OFFSET(MeshContextConfigV2, work_policy, 144, 72, 72);
ABI_OFFSET(MeshContextConfigV2, work_limit, 152, 76, 76);
ABI_LAYOUT(MeshPolicy, 48, 36, 40, 8, 4, 8);
ABI_OFFSET(MeshPolicy, precision, 0, 0, 0);
ABI_OFFSET(MeshPolicy, compact_only, 4, 4, 4);
ABI_OFFSET(MeshPolicy, allow_dense, 5, 5, 5);
ABI_OFFSET(MeshPolicy, prefer_memory, 6, 6, 6);
ABI_OFFSET(MeshPolicy, use_abs_tolerance, 7, 7, 7);
ABI_OFFSET(MeshPolicy, use_rel_tolerance, 8, 8, 8);
ABI_OFFSET(MeshPolicy, abs_tolerance, 16, 12, 16);
ABI_OFFSET(MeshPolicy, rel_tolerance, 24, 20, 24);
ABI_OFFSET(MeshPolicy, result_format, 32, 28, 32);
ABI_OFFSET(MeshPolicy, disable_fusion, 40, 32, 36);
ABI_LAYOUT(MeshAccounting, 40, 20, 20, 8, 4, 4);
ABI_OFFSET(MeshAccounting, charged_work, 0, 0, 0);
ABI_OFFSET(MeshAccounting, live_bytes, 8, 4, 4);
ABI_OFFSET(MeshAccounting, peak_bytes, 16, 8, 8);
ABI_OFFSET(MeshAccounting, emitted_bytes, 24, 12, 12);
ABI_OFFSET(MeshAccounting, work_model, 32, 16, 16);
ABI_LAYOUT(MeshInterval, 16, 16, 16, 8, 4, 8);
ABI_OFFSET(MeshInterval, lower, 0, 0, 0);
ABI_OFFSET(MeshInterval, upper, 8, 8, 8);
ABI_LAYOUT(MeshValueInfo, 80, 48, 48, 8, 4, 8);
ABI_OFFSET(MeshValueInfo, format_id, 0, 0, 0);
ABI_OFFSET(MeshValueInfo, semantic_kind, 8, 4, 4);
ABI_OFFSET(MeshValueInfo, domain, 16, 8, 8);
ABI_OFFSET(MeshValueInfo, guarantee, 20, 12, 12);
ABI_OFFSET(MeshValueInfo, logical_axis_count, 24, 16, 16);
ABI_OFFSET(MeshValueInfo, stored_bytes, 32, 24, 24);
ABI_OFFSET(MeshValueInfo, coefficient_bits_upper, 40, 28, 28);
ABI_OFFSET(MeshValueInfo, terms_upper, 48, 32, 32);
ABI_OFFSET(MeshValueInfo, rank_upper, 56, 36, 36);
ABI_OFFSET(MeshValueInfo, context_bits_upper, 64, 40, 40);
ABI_OFFSET(MeshValueInfo, bounds_known, 72, 44, 44);
ABI_OFFSET(MeshValueInfo, logical_axis_count_known, 73, 45, 45);
ABI_LAYOUT(MeshAxisGroup, 24, 24, 24, 8, 4, 8);
ABI_OFFSET(MeshAxisGroup, id_base, 0, 0, 0);
ABI_OFFSET(MeshAxisGroup, count, 8, 8, 8);
ABI_OFFSET(MeshAxisGroup, arity, 16, 16, 16);
ABI_LAYOUT(MeshDiagnostic, 32, 20, 20, 8, 4, 4);
ABI_OFFSET(MeshDiagnostic, code, 0, 0, 0);
ABI_OFFSET(MeshDiagnostic, node, 4, 4, 4);
ABI_OFFSET(MeshDiagnostic, operation_id, 8, 8, 8);
ABI_OFFSET(MeshDiagnostic, implementation_id, 16, 12, 12);
ABI_OFFSET(MeshDiagnostic, message, 24, 16, 16);
ABI_LAYOUT(MeshResourceKind, 4, 4, 4, 4, 4, 4);
ABI_VALUE(MESH_RESOURCE_NONE, 0);
ABI_VALUE(MESH_RESOURCE_WORK, 1);
ABI_VALUE(MESH_RESOURCE_LIVE_MEMORY, 2);
ABI_VALUE(MESH_RESOURCE_OUTPUT, 3);
ABI_VALUE(MESH_RESOURCE_COEFFICIENT_WIDTH, 4);
ABI_VALUE(MESH_RESOURCE_RANK, 5);
ABI_VALUE(MESH_RESOURCE_TERMS, 6);
ABI_VALUE(MESH_RESOURCE_CONTEXT_WIDTH, 7);
ABI_VALUE(MESH_RESOURCE_CONVERSION_DEPTH, 8);
ABI_VALUE(MESH_RESOURCE_SEARCH, 9);
ABI_VALUE(MESH_RESOURCE_ARITHMETIC_RANGE, 10);
ABI_LAYOUT(MeshWorkDiagnosticV2, 168, 92, 92, 8, 4, 4);
ABI_OFFSET(MeshWorkDiagnosticV2, version, 0, 0, 0);
ABI_OFFSET(MeshWorkDiagnosticV2, code, 4, 4, 4);
ABI_OFFSET(MeshWorkDiagnosticV2, policy, 8, 8, 8);
ABI_OFFSET(MeshWorkDiagnosticV2, resource, 12, 12, 12);
ABI_OFFSET(MeshWorkDiagnosticV2, node, 16, 16, 16);
ABI_OFFSET(MeshWorkDiagnosticV2, phase, 24, 20, 20);
ABI_OFFSET(MeshWorkDiagnosticV2, requested, 32, 24, 24);
ABI_OFFSET(MeshWorkDiagnosticV2, remaining, 40, 28, 28);
ABI_OFFSET(MeshWorkDiagnosticV2, work_limit, 48, 32, 32);
ABI_OFFSET(MeshWorkDiagnosticV2, charged_delta, 56, 36, 36);
ABI_OFFSET(MeshWorkDiagnosticV2, direct_work, 64, 40, 40);
ABI_OFFSET(MeshWorkDiagnosticV2, scoped_work, 72, 44, 44);
ABI_OFFSET(MeshWorkDiagnosticV2, opaque_work, 80, 48, 48);
ABI_OFFSET(MeshWorkDiagnosticV2, available_work, 88, 52, 52);
ABI_OFFSET(MeshWorkDiagnosticV2, reserved_work, 96, 56, 56);
ABI_OFFSET(MeshWorkDiagnosticV2, peak_reserved_work, 104, 60, 60);
ABI_OFFSET(MeshWorkDiagnosticV2, issued_work, 112, 64, 64);
ABI_OFFSET(MeshWorkDiagnosticV2, released_work, 120, 68, 68);
ABI_OFFSET(MeshWorkDiagnosticV2, largest_reservation, 128, 72, 72);
ABI_OFFSET(MeshWorkDiagnosticV2, largest_phase, 136, 76, 76);
ABI_OFFSET(MeshWorkDiagnosticV2, resident_bytes, 144, 80, 80);
ABI_OFFSET(MeshWorkDiagnosticV2, owned_live_bytes, 152, 84, 84);
ABI_OFFSET(MeshWorkDiagnosticV2, broken_proof, 160, 88, 88);
ABI_OFFSET(MeshWorkDiagnosticV2, issued_work_overflow, 161, 89, 89);
ABI_OFFSET(MeshWorkDiagnosticV2, released_work_overflow, 162, 90, 90);
ABI_LAYOUT(MeshBlob, 24, 12, 12, 8, 4, 4);
ABI_OFFSET(MeshBlob, data, 0, 0, 0);
ABI_OFFSET(MeshBlob, size, 8, 4, 4);
ABI_OFFSET(MeshBlob, _owned, 16, 8, 8);
ABI_LAYOUT(MeshAttrKind, 4, 4, 4, 4, 4, 4);
ABI_VALUE(MESH_ATTR_U64, 0);
ABI_VALUE(MESH_ATTR_I64, 1);
ABI_VALUE(MESH_ATTR_BOOL, 2);
ABI_VALUE(MESH_ATTR_F64, 3);
ABI_VALUE(MESH_ATTR_STRING, 4);
ABI_VALUE(MESH_ATTR_U64_LIST, 5);
ABI_LAYOUT(MeshAttr, 32, 16, 16, 8, 4, 8);
ABI_OFFSET(MeshAttr, key, 0, 0, 0);
ABI_OFFSET(MeshAttr, kind, 8, 4, 4);
ABI_OFFSET(MeshAttr, as, 16, 8, 8);
ABI_OFFSET(MeshAttr, as.u64, 16, 8, 8);
ABI_OFFSET(MeshAttr, as.i64, 16, 8, 8);
ABI_OFFSET(MeshAttr, as.boolean, 16, 8, 8);
ABI_OFFSET(MeshAttr, as.f64, 16, 8, 8);
ABI_OFFSET(MeshAttr, as.string, 16, 8, 8);
ABI_OFFSET(MeshAttr, as.u64_list, 16, 8, 8);
ABI_OFFSET(MeshAttr, as.u64_list.data, 16, 8, 8);
ABI_OFFSET(MeshAttr, as.u64_list.length, 24, 12, 12);
ABI_LAYOUT(MeshRequest, 24, 12, 12, 8, 4, 4);
ABI_OFFSET(MeshRequest, operation_id, 0, 0, 0);
ABI_OFFSET(MeshRequest, attrs, 8, 4, 4);
ABI_OFFSET(MeshRequest, attr_count, 16, 8, 8);
ABI_LAYOUT(MeshCpI64Input, 48, 24, 24, 8, 4, 4);
ABI_OFFSET(MeshCpI64Input, axis_ids, 0, 0, 0);
ABI_OFFSET(MeshCpI64Input, arities, 8, 4, 4);
ABI_OFFSET(MeshCpI64Input, axis_count, 16, 8, 8);
ABI_OFFSET(MeshCpI64Input, term_count, 24, 12, 12);
ABI_OFFSET(MeshCpI64Input, coefficients, 32, 16, 16);
ABI_OFFSET(MeshCpI64Input, coefficient_count, 40, 20, 20);
ABI_LAYOUT(MeshGroupedBernoulli, 24, 24, 24, 8, 4, 8);
ABI_OFFSET(MeshGroupedBernoulli, count, 0, 0, 0);
ABI_OFFSET(MeshGroupedBernoulli, weight, 8, 8, 8);
ABI_OFFSET(MeshGroupedBernoulli, probability, 16, 16, 16);
ABI_LAYOUT(MeshGroupedBernoulliInput, 24, 16, 16, 8, 4, 8);
ABI_OFFSET(MeshGroupedBernoulliInput, bias, 0, 0, 0);
ABI_OFFSET(MeshGroupedBernoulliInput, groups, 8, 8, 8);
ABI_OFFSET(MeshGroupedBernoulliInput, group_count, 16, 12, 12);
ABI_LAYOUT(MeshRandomBit, 8, 4, 4, 8, 4, 4);
ABI_CALLBACK(MeshRandomBit, MeshApiStatus, void *, uint8_t *);

/* mesh/mesh_extension.h */
ABI_FUNCTION(mesh_register_format_v2, MeshApiStatus, MeshContext *, const MeshFormatRegistration *,
             const MeshCallbackContractV2 *);
ABI_FUNCTION(mesh_register_operation_v2, MeshApiStatus, MeshContext *, const MeshOperationRegistration *,
             const MeshCallbackContractV2 *);
ABI_FUNCTION(mesh_meta_charge_v2, MeshApiStatus, MeshMetaWriter *, size_t);
ABI_FUNCTION(mesh_register_format, MeshApiStatus, MeshContext *, const MeshFormatRegistration *);
ABI_FUNCTION(mesh_register_operation, MeshApiStatus, MeshContext *, const MeshOperationRegistration *);
ABI_FUNCTION(mesh_meta_describe, MeshApiStatus, const MeshMeta *, MeshValueInfo *);
ABI_FUNCTION(mesh_meta_axis_group, MeshApiStatus, const MeshMeta *, const char *, size_t, MeshAxisGroup *);
ABI_FUNCTION(mesh_meta_get_u64, MeshApiStatus, const MeshMeta *, const char *, uint64_t *);
ABI_FUNCTION(mesh_meta_set_info, MeshApiStatus, MeshMetaWriter *, const MeshValueInfo *);
ABI_FUNCTION(mesh_meta_add_axis_group, MeshApiStatus, MeshMetaWriter *, const char *, MeshAxisGroup);
ABI_FUNCTION(mesh_meta_set_u64, MeshApiStatus, MeshMetaWriter *, const char *, uint64_t);
ABI_FUNCTION(mesh_scope_charge, MeshApiStatus, MeshKernelScope *, size_t);
ABI_FUNCTION(mesh_scope_alloc, MeshApiStatus, MeshKernelScope *, size_t, void **);
ABI_FUNCTION(mesh_scope_free, void, MeshKernelScope *, void *);
ABI_LAYOUT(MeshNativeView, 24, 12, 12, 8, 4, 4);
ABI_OFFSET(MeshNativeView, data, 0, 0, 0);
ABI_OFFSET(MeshNativeView, bytes, 8, 4, 4);
ABI_OFFSET(MeshNativeView, meta, 16, 8, 8);
ABI_LAYOUT(MeshEnvelope, 40, 20, 20, 8, 4, 4);
ABI_OFFSET(MeshEnvelope, bounded, 0, 0, 0);
ABI_OFFSET(MeshEnvelope, work_upper, 8, 4, 4);
ABI_OFFSET(MeshEnvelope, scratch_upper, 16, 8, 8);
ABI_OFFSET(MeshEnvelope, payload_upper, 24, 12, 12);
ABI_OFFSET(MeshEnvelope, extra_metadata_upper, 32, 16, 16);
ABI_LAYOUT(MeshProbe, 4, 4, 4, 4, 4, 4);
ABI_VALUE(MESH_PROBE_MATCH, 0);
ABI_VALUE(MESH_PROBE_INCOMPATIBLE, 1);
ABI_VALUE(MESH_PROBE_UNKNOWN, 2);
ABI_VALUE(MESH_PROBE_ERROR, 3);
ABI_LAYOUT(MeshImportProbe, 8, 4, 4, 8, 4, 4);
ABI_CALLBACK(MeshImportProbe, MeshProbe, const void *, const void *, size_t, MeshMetaWriter *,
             MeshEnvelope *);
ABI_LAYOUT(MeshImportRun, 8, 4, 4, 8, 4, 4);
ABI_CALLBACK(MeshImportRun, MeshApiStatus, const void *, MeshKernelScope *, const void *, size_t, void *,
             size_t, size_t *);
ABI_LAYOUT(MeshValidatePayload, 8, 4, 4, 8, 4, 4);
ABI_CALLBACK(MeshValidatePayload, MeshApiStatus, const void *, MeshKernelScope *, MeshNativeView);
ABI_LAYOUT(MeshFormatRegistration, 80, 40, 40, 8, 4, 4);
ABI_OFFSET(MeshFormatRegistration, api_version, 0, 0, 0);
ABI_OFFSET(MeshFormatRegistration, format_id, 8, 4, 4);
ABI_OFFSET(MeshFormatRegistration, semantic_kind, 16, 8, 8);
ABI_OFFSET(MeshFormatRegistration, native_input_size, 24, 12, 12);
ABI_OFFSET(MeshFormatRegistration, probe_work_upper, 32, 16, 16);
ABI_OFFSET(MeshFormatRegistration, user, 40, 20, 20);
ABI_OFFSET(MeshFormatRegistration, import_probe, 48, 24, 24);
ABI_OFFSET(MeshFormatRegistration, import_run, 56, 28, 28);
ABI_OFFSET(MeshFormatRegistration, validate, 64, 32, 32);
ABI_OFFSET(MeshFormatRegistration, documentation, 72, 36, 36);
ABI_LAYOUT(MeshOperationProbe, 8, 4, 4, 8, 4, 4);
ABI_CALLBACK(MeshOperationProbe, MeshProbe, const void *, const MeshMeta *const *, size_t, const MeshAttr *,
             size_t, const MeshPolicy *, MeshMetaWriter *, MeshEnvelope *);
ABI_LAYOUT(MeshOperationRun, 8, 4, 4, 8, 4, 4);
ABI_CALLBACK(MeshOperationRun, MeshApiStatus, const void *, MeshKernelScope *, const MeshNativeView *, size_t,
             const MeshAttr *, size_t, void *, size_t, size_t *);
ABI_LAYOUT(MeshRegistrationKind, 4, 4, 4, 4, 4, 4);
ABI_VALUE(MESH_REG_PRIMITIVE, 0);
ABI_VALUE(MESH_REG_CONVERSION, 1);
ABI_LAYOUT(MeshOperationRegistration, 112, 60, 60, 8, 4, 4);
ABI_OFFSET(MeshOperationRegistration, api_version, 0, 0, 0);
ABI_OFFSET(MeshOperationRegistration, registration_kind, 4, 4, 4);
ABI_OFFSET(MeshOperationRegistration, specialist_id, 8, 8, 8);
ABI_OFFSET(MeshOperationRegistration, implementation_id, 16, 12, 12);
ABI_OFFSET(MeshOperationRegistration, operation_id, 24, 16, 16);
ABI_OFFSET(MeshOperationRegistration, input_format_ids, 32, 20, 20);
ABI_OFFSET(MeshOperationRegistration, input_count, 40, 24, 24);
ABI_OFFSET(MeshOperationRegistration, output_format_id, 48, 28, 28);
ABI_OFFSET(MeshOperationRegistration, probe_work_upper, 56, 32, 32);
ABI_OFFSET(MeshOperationRegistration, guarantee, 64, 36, 36);
ABI_OFFSET(MeshOperationRegistration, user, 72, 40, 40);
ABI_OFFSET(MeshOperationRegistration, probe, 80, 44, 44);
ABI_OFFSET(MeshOperationRegistration, run, 88, 48, 48);
ABI_OFFSET(MeshOperationRegistration, signature, 96, 52, 52);
ABI_OFFSET(MeshOperationRegistration, documentation, 104, 56, 56);
ABI_LAYOUT(MeshProbePricingV2, 4, 4, 4, 4, 4, 4);
ABI_VALUE(MESH_PROBE_FIXED_V2, 1);
ABI_VALUE(MESH_PROBE_METERED_V2, 2);
ABI_LAYOUT(MeshCallbackContractV2, 16, 12, 12, 8, 4, 4);
ABI_OFFSET(MeshCallbackContractV2, version, 0, 0, 0);
ABI_OFFSET(MeshCallbackContractV2, pricing, 4, 4, 4);
ABI_OFFSET(MeshCallbackContractV2, probe_limit, 8, 8, 8);
