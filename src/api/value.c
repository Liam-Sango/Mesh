/* Map storage kinds to public metadata and manage shared references. Final release follows the
 * ownership rules for encoded, tuple and native values. */
#include "specialists/legacy/routes.h"
#include "api/blob.h"
#include "api/native.h"
#include "registry/extension.h"
#include "core/numeric.h"

#include "core/execution.h"
#include "core/interval.h"

#include <assert.h>
#include <inttypes.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    const char *format;
    const char *semantics;
    MeshDomain domain;
    MeshPrecision guarantee;
    size_t context_bits;
} ValueFormat;

static const ValueFormat formats[] = {
    [MESH_KIND_AFFINE] = {"legacy.integer_affine@1", "map", MESH_DOMAIN_MODULAR, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_MOMENTS_MODEL] = {"legacy.fp_groups@1", "function", MESH_DOMAIN_Q, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_LINEAR_MODEL] = {"legacy.linear_groups@1", "system", MESH_DOMAIN_Q, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_NONLINEAR] = {"legacy.nonlinear_map@1", "map", MESH_DOMAIN_GF2, MESH_PRECISION_EXACT, 4},
    [MESH_KIND_PARITY_MODEL] = {"legacy.parity_groups@1", "distribution", MESH_DOMAIN_Q, MESH_PRECISION_EXACT,
                                0},
    [MESH_KIND_DYNAMICS_MODEL] = {"legacy.dynamics@1", "system", MESH_DOMAIN_GF2, MESH_PRECISION_EXACT, 3},
    [MESH_KIND_DYNAMICS_SUMMARY] = {"legacy.dynamics_summary@1", "sequence", MESH_DOMAIN_NAT,
                                    MESH_PRECISION_EXACT, 3},
    [MESH_KIND_CALCULUS_MODEL] = {"legacy.calculus_groups@1", "function", MESH_DOMAIN_Q, MESH_PRECISION_EXACT,
                                  0},
    [MESH_KIND_I64] = {"scalar.i64@1", "scalar", MESH_DOMAIN_Z, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_COUNT] = {"count.dyadic_sparse@1", "count", MESH_DOMAIN_Z, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_INTERVAL] = {"scalar.interval@1", "scalar", MESH_DOMAIN_INTERVAL, MESH_PRECISION_ENCLOSED, 0},
    [MESH_KIND_TUPLE] = {"tuple@1", "tuple", MESH_DOMAIN_Z, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_MOD_AFFINE] = {"map.modular_affine@1", "map", MESH_DOMAIN_MODULAR, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_NUM_Z] = {"scalar.bigint@1", "scalar", MESH_DOMAIN_Z, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_NUM_Q] = {"scalar.rational@1", "scalar", MESH_DOMAIN_Q, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_NUM_NAT] = {"scalar.natural@1", "scalar", MESH_DOMAIN_NAT, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_NUM_BOOL] = {"scalar.bool@1", "scalar", MESH_DOMAIN_BOOL, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_NUM_GF2] = {"scalar.gf2@1", "scalar", MESH_DOMAIN_GF2, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_NUM_MINPLUS] = {"scalar.minplus@1", "scalar", MESH_DOMAIN_MINPLUS, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_COUNT_SPARSE] = {"count.dyadic_sparse@1", "count", MESH_DOMAIN_Z, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_U64_VECTOR] = {"vector.u64@1", "vector", MESH_DOMAIN_NAT, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_UNARY] = {"bool.unary_product@1", "map", MESH_DOMAIN_GF2, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_AFFINE_GF2] = {"bool.affine@1", "map", MESH_DOMAIN_GF2, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_CONSTRAINTS] = {"bool.constraints@1", "set", MESH_DOMAIN_GF2, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_CONTROL_XOR] = {"bool.control_xor@1", "map", MESH_DOMAIN_GF2, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_PRODUCT_SET] = {"set.product@1", "set", MESH_DOMAIN_BOOL, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_RELATION] = {"relation.chain@1", "relation", MESH_DOMAIN_BOOL, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_CP] = {"function.cp@1", "function", MESH_DOMAIN_Z, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_CP_TROPICAL] = {"function.cp_tropical@1", "function", MESH_DOMAIN_MINPLUS,
                               MESH_PRECISION_EXACT, 0},
    [MESH_KIND_GROUPED_PRODUCT] = {"function.grouped_product@1", "function", MESH_DOMAIN_Z,
                                   MESH_PRECISION_EXACT, 0},
    [MESH_KIND_POLY_BOOL] = {"polynomial.boolean_sparse@1", "function", MESH_DOMAIN_Z, MESH_PRECISION_EXACT,
                             0},
    [MESH_KIND_WALSH] = {"function.walsh@1", "function", MESH_DOMAIN_Q, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_NUM_VECTOR] = {"vector.number@1", "vector", MESH_DOMAIN_Z, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_KRONECKER] = {"linear.kronecker_sum@1", "operator", MESH_DOMAIN_Z, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_TT] = {"function.tt@1", "function", MESH_DOMAIN_Z, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_MPO] = {"linear.mpo@1", "operator", MESH_DOMAIN_Z, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_LOW_RANK] = {"linear.low_rank@1", "operator", MESH_DOMAIN_Z, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_CSR] = {"linear.csr@1", "operator", MESH_DOMAIN_Z, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_BANDED] = {"linear.banded@1", "operator", MESH_DOMAIN_Z, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_BOX] = {"bounds.box@1", "set", MESH_DOMAIN_INTERVAL, MESH_PRECISION_ENCLOSED, 0},
    [MESH_KIND_AFFINE_BOUNDS] = {"bounds.affine_map@1", "operator", MESH_DOMAIN_INTERVAL,
                                 MESH_PRECISION_ENCLOSED, 0},
    [MESH_KIND_RECURRENCE] = {"sequence.linear_recurrence@1", "sequence", MESH_DOMAIN_Z, MESH_PRECISION_EXACT,
                              0},
    [MESH_KIND_AUTOMATON] = {"automata.weighted@1", "system", MESH_DOMAIN_BOOL, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_DAG] = {"graph.dag@1", "graph", MESH_DOMAIN_BOOL, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_MARKOV] = {"distribution.markov@1", "distribution", MESH_DOMAIN_Q, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_PGF] = {"distribution.bernoulli_pgf@1", "distribution", MESH_DOMAIN_Q, MESH_PRECISION_EXACT,
                       0},
    [MESH_KIND_STATS] = {"stats.weighted_summary@1", "statistics", MESH_DOMAIN_Q, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_UNIVARIATE] = {"polynomial.univariate@1", "function", MESH_DOMAIN_Z, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_CONTINUOUS_CP] = {"function.continuous_cp@1", "function", MESH_DOMAIN_Q, MESH_PRECISION_EXACT,
                                 0},
    [MESH_KIND_RANK1_FAMILY] = {"system.rank1_family@1", "system", MESH_DOMAIN_Q, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_RANK1_RESPONSE] = {"system.rank1_response@1", "function", MESH_DOMAIN_Q, MESH_PRECISION_EXACT,
                                  0},
    [MESH_KIND_RANK1_OBSERVABLE] = {"function.rank1_observable@1", "function", MESH_DOMAIN_Q,
                                    MESH_PRECISION_EXACT, 0},
    [MESH_KIND_NILPOTENT_FAMILY] = {"system.nilpotent_family@1", "system", MESH_DOMAIN_Q,
                                    MESH_PRECISION_EXACT, 0},
    [MESH_KIND_WEIGHTED_DAG] = {"graph.dag@1", "graph", MESH_DOMAIN_BOOL, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_POLYNOMIAL_VECTOR] = {"function.boolean_polynomial_vector@1", "function", MESH_DOMAIN_Q,
                                     MESH_PRECISION_EXACT, 0},
    [MESH_KIND_BDD] = {"bool.robdd@1", "predicate", MESH_DOMAIN_BOOL, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_FACTOR_GRAPH] = {"factor.graph@1", "function", MESH_DOMAIN_Q, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_GRAPH_CSR] = {"graph.csr@1", "graph", MESH_DOMAIN_BOOL, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_WOODBURY] = {"system.woodbury@1", "system", MESH_DOMAIN_Q, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_INTERPOLANT] = {"polynomial.newton@1", "function", MESH_DOMAIN_Q, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_FIELD_MOD] = {"signal.modular@1", "sequence", MESH_DOMAIN_MODULAR, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_DESIGN_LOW_RANK] = {"linear.design_low_rank@1", "system", MESH_DOMAIN_Q, MESH_PRECISION_EXACT,
                                   0},
    [MESH_KIND_RIDGE_MODEL] = {"linear.ridge_model@1", "model", MESH_DOMAIN_Q, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_PIECEWISE] = {"field.piecewise_polynomial@1", "function", MESH_DOMAIN_Q, MESH_PRECISION_EXACT,
                             0},
    [MESH_KIND_AFFINE3] = {"geometry.affine3@1", "map", MESH_DOMAIN_Q, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_AFFINE3_INSTANCES] = {"geometry.affine3_instances@1", "system", MESH_DOMAIN_Q,
                                     MESH_PRECISION_EXACT, 0},
    [MESH_KIND_FIELD_CP_TT] = {"field.cp_or_tt@1", "field", MESH_DOMAIN_Q, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_EXPRESSION] = {"expression.dag@1", "function", MESH_DOMAIN_Q, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_GRID_STENCIL] = {"linear.grid_stencil@1", "operator", MESH_DOMAIN_Q, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_SEPARABLE_FIELD] = {"field.separable_discrete@1", "field", MESH_DOMAIN_Q, MESH_PRECISION_EXACT,
                                   0},
    [MESH_KIND_INFERENCE_INPUT] = {"inference.input@1", "model", MESH_DOMAIN_NAT, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_DECOMPOSITION] = {"inference.tree@1", "certificate", MESH_DOMAIN_NAT, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_MESSAGES] = {"inference.messages@1", "messages", MESH_DOMAIN_NAT, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_CIRCUIT] = {"circuit@1", "circuit", MESH_DOMAIN_Q, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_FRONTIER] = {"frontier@1", "constraints", MESH_DOMAIN_Q, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_ZDD] = {"set.zdd@1", "set", MESH_DOMAIN_BOOL, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_SAMPLER] = {"circuit.sampler@1", "sampler", MESH_DOMAIN_Q, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_ADD] = {"function.add@1", "function", MESH_DOMAIN_Q, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_HISTOGRAM] = {"histogram@1", "function", MESH_DOMAIN_Q, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_LUMPING] = {"markov.partition@1", "distribution", MESH_DOMAIN_Q, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_ACTION] = {"group.action@1", "action", MESH_DOMAIN_NAT, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_POPULATION] = {"population@1", "population", MESH_DOMAIN_NAT, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_MOMENTS] = {"moments.raw@1", "moments", MESH_DOMAIN_Q, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_TRANSFER] = {"moments.transfer@1", "map", MESH_DOMAIN_Q, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_BLOCKS] = {"linear.blocks@1", "operator", MESH_DOMAIN_Q, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_PATTERN] = {"linear.pattern@1", "pattern", MESH_DOMAIN_Z, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_LDLT] = {"linear.ldlt@1", "factor", MESH_DOMAIN_Q, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_BAREISS] = {"linear.bareiss@1", "factor", MESH_DOMAIN_Q, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_SCHUR] = {"linear.schur@1", "operator", MESH_DOMAIN_Q, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_QR_SCHEDULE] = {"linear.qr_schedule@1", "schedule", MESH_DOMAIN_NAT, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_QR] = {"linear.qr@1", "factor", MESH_DOMAIN_Q, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_INVERSE] = {"linear.inverse@1", "operator", MESH_DOMAIN_Q, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_LAPLACIAN] = {"linear.laplacian@1", "network", MESH_DOMAIN_Q, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_PRODUCT_TREE] = {"polynomial.tree@1", "multipoint", MESH_DOMAIN_Q, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_JET] = {"algebra.jet@1", "jet", MESH_DOMAIN_Q, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_HAAR] = {"field.haar@1", "haar", MESH_DOMAIN_Q, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_SYLVESTER] = {"linear.spectrum@1", "sylvester", MESH_DOMAIN_Q, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_ROUNDING] = {"tensor.rounding@1", "rounding", MESH_DOMAIN_Q, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_HMATRIX] = {"linear.hmatrix@1", "hmatrix", MESH_DOMAIN_Q, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_REDUCED] = {"linear.reduced@1", "reduced", MESH_DOMAIN_Q, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_SUPPORT] = {"convex.support@1", "support", MESH_DOMAIN_Q, MESH_PRECISION_EXACT, 0},
    [MESH_KIND_FILTER_KERNEL] = {"signal.separable_kernel@1", "operator", MESH_DOMAIN_Q, MESH_PRECISION_EXACT,
                                 0},
};

static bool has_code(MeshKind kind)
{
    return kind <= MESH_KIND_CALCULUS_MODEL || kind == MESH_KIND_MOD_AFFINE;
}

MeshMetadata mesh_api_metadata(MeshKind kind, size_t payload_bytes, uint64_t axes, size_t group_count)
{
    const ValueFormat format = formats[kind];
    size_t retained = sizeof(MeshValue);
    if (has_code(kind)) {
        size_t code_bytes;
        if (!mesh_execution_code_bytes(payload_bytes, &code_bytes) ||
            !mesh_api_add_size(retained, code_bytes, &retained)) {
            retained = SIZE_MAX;
        }
    } else if (mesh_native_owner(kind)) {
        if (!mesh_api_add_size(retained, payload_bytes ? payload_bytes : 1, &retained)) retained = SIZE_MAX;
    } else if (kind == MESH_KIND_TUPLE) {
        retained *= 4;
        payload_bytes = sizeof(((MeshValue *)0)->data.tuple);
    } else if (kind == MESH_KIND_COUNT) {
        payload_bytes = sizeof(((MeshValue *)0)->data.count);
    } else if (kind == MESH_KIND_INTERVAL) {
        payload_bytes = sizeof(MeshInterval);
    } else {
        payload_bytes = sizeof(int64_t);
    }
    return (MeshMetadata){
        .kind = kind,
        .info = {
            .format_id = format.format,
            .semantic_kind = format.semantics,
            .domain = format.domain,
            .guarantee = format.guarantee,
            .logical_axis_count = axes,
            .stored_bytes = payload_bytes,
            .coefficient_bits_upper = format.domain == MESH_DOMAIN_GF2 ? 1u : 64u,
            .terms_upper = kind == MESH_KIND_COUNT ? 2u : group_count,
            .rank_upper = kind == MESH_KIND_LINEAR_MODEL ? 1u : 0u,
            .context_bits_upper = format.context_bits,
            .bounds_known = retained != SIZE_MAX,
            .logical_axis_count_known = true,
        },
        .axis = { .count = axes, .arity = 2 },
        .group_count = group_count,
        .retained_bytes = retained,
    };
}

bool mesh_api_same_metadata(const MeshMetadata *a, const MeshMetadata *b)
{
    return a->kind == b->kind && a->unit_mass == b->unit_mass &&
           a->normalized_enclosure == b->normalized_enclosure && a->integer_entries == b->integer_entries &&
           (mesh_inference_kind(a->kind) ? a->inference == b->inference
                                        : memcmp(a->layout, b->layout, sizeof a->layout) == 0) &&
           a->exponent_upper == b->exponent_upper && a->group_count == b->group_count && a->axis_count_high == b->axis_count_high &&
           a->axis.id_base == b->axis.id_base && a->axis.count == b->axis.count && a->axis.arity == b->axis.arity &&
           a->info.domain == b->info.domain && a->info.guarantee == b->info.guarantee &&
           a->info.logical_axis_count == b->info.logical_axis_count && a->info.stored_bytes == b->info.stored_bytes &&
           a->info.coefficient_bits_upper == b->info.coefficient_bits_upper && a->info.terms_upper == b->info.terms_upper &&
           a->info.rank_upper == b->info.rank_upper && a->info.context_bits_upper == b->info.context_bits_upper &&
           a->info.bounds_known == b->info.bounds_known && a->retained_bytes == b->retained_bytes &&
           a->factor_table_bits_upper == b->factor_table_bits_upper &&
           a->info.logical_axis_count_known == b->info.logical_axis_count_known;
}

MeshApiStatus mesh_api_check_metadata(const MeshContext *ctx, const MeshMetadata *meta)
{
    const MeshBudget *budget = &ctx->config.budget;
    if (!meta->info.bounds_known || meta->info.coefficient_bits_upper > budget->max_coefficient_bits ||
        meta->info.terms_upper > budget->max_terms || meta->info.rank_upper > budget->max_rank ||
        meta->info.context_bits_upper > budget->max_context_bits) {
        return MESH_BUDGET;
    }
    return MESH_OK;
}

MeshApiStatus mesh_api_new_value(MeshContext *ctx, const MeshMetadata *meta, MeshValue **out)
{
    if (ctx->handles == SIZE_MAX) {
        return MESH_BUDGET;
    }
    void *storage = NULL;
    MeshApiStatus status = mesh_api_check_metadata(ctx, meta);
    if (status == MESH_OK) {
        status = mesh_api_alloc(ctx, sizeof(MeshValue), &storage);
    } else if (mesh_api_v2(ctx)) {
        const MeshBudget *budget = &ctx->config.budget;
        if (meta->info.coefficient_bits_upper > budget->max_coefficient_bits)
            mesh_api_resource_failure(ctx, MESH_RESOURCE_COEFFICIENT_WIDTH,
                                      meta->info.coefficient_bits_upper, budget->max_coefficient_bits);
        else if (meta->info.terms_upper > budget->max_terms)
            mesh_api_resource_failure(ctx, MESH_RESOURCE_TERMS, meta->info.terms_upper, budget->max_terms);
        else if (meta->info.rank_upper > budget->max_rank)
            mesh_api_resource_failure(ctx, MESH_RESOURCE_RANK, meta->info.rank_upper, budget->max_rank);
        else if (meta->info.context_bits_upper > budget->max_context_bits)
            mesh_api_resource_failure(ctx, MESH_RESOURCE_CONTEXT_WIDTH,
                                      meta->info.context_bits_upper, budget->max_context_bits);
    }
    if (status != MESH_OK) {
        return status;
    }
    if (mesh_api_v2(ctx)) {
        status = mesh_api_charge(ctx, mesh_api_byte_work(sizeof(MeshValue)));
        if (status != MESH_OK) {
            mesh_api_free(ctx, storage, sizeof(MeshValue));
            return status;
        }
    }
    MeshValue *value = storage;
    *value = (MeshValue){ .context = ctx, .references = 1, .meta = *meta };
    if (meta->kind == MESH_KIND_TUPLE)
        value->data.tuple.count = 0;
    else if (meta->kind == MESH_KIND_COUNT)
        value->data.count.count = 0;
    ++ctx->handles;
    *out = value;
    return MESH_OK;
}

static MeshApiStatus mesh_value_import_impl(MeshContext *ctx, const char *format_id,
                                const void *input, size_t size, MeshValue **out)
{
    if (ctx == NULL || format_id == NULL || input == NULL || out == NULL) {
        return mesh_api_fail(ctx, MESH_INVALID, UINT32_MAX, NULL, NULL, NULL);
    }
    mesh_api_clear_diagnostic(ctx);
    MeshApiStatus status = mesh_api_charge(ctx, mesh_api_v2(ctx) ? 1 : 256);
    if (status == MESH_OK) {
        /* Only an unsupported descriptor permits another importer to try. Preserve malformed-input,
         * allocation and budget errors from the first matching handler. */
        status = mesh_api_import_builtin(ctx, format_id, input, size, out);
        if (status == MESH_UNSUPPORTED)
            status = mesh_native_import(ctx, format_id, input, size, out);
        if (status == MESH_UNSUPPORTED)
            status = mesh_extension_import(ctx, format_id, input, size, out);
    }
    return status == MESH_OK ? status : mesh_api_fail(ctx, status, UINT32_MAX, NULL, NULL, NULL);
}

MeshApiStatus mesh_value_retain(MeshValue *value)
{
    if (value == NULL) {
        return MESH_INVALID;
    }
    if (value->references == SIZE_MAX) {
        return MESH_RANGE;
    }
    ++value->references;
    return MESH_OK;
}

void mesh_value_release(MeshValue *value)
{
    if (value == NULL) {
        return;
    }
    assert(value->references != 0);
    if (--value->references != 0) {
        return;
    }
    MeshContext *ctx = value->context;
    if (has_code(value->meta.kind)) {
        mesh_code_destroy(ctx->execution, value->data.code);
    } else if (value->meta.kind == MESH_KIND_TUPLE) {
        for (size_t i = 0; i < value->data.tuple.count; ++i) {
            mesh_value_release(value->data.tuple.items[i]);
        }
    } else if (mesh_extension_kind(value->meta.kind)) {
        mesh_api_free(ctx, value->data.native.payload, value->data.native.bytes);
    } else {
        const MeshNativeModule *module = mesh_native_owner(value->meta.kind);
        if (module && value->data.native.payload) {
            if (module->destroy)
                module->destroy(value);
            mesh_api_free(ctx, value->data.native.payload, value->data.native.bytes);
        }
    }
    mesh_api_free(ctx, value, sizeof *value);
    assert(ctx->handles != 0);
    --ctx->handles;
}

MeshApiStatus mesh_value_describe(const MeshValue *value, MeshValueInfo *out)
{
    if (value == NULL || out == NULL) {
        return MESH_INVALID;
    }
    *out = value->meta.info;
    return MESH_OK;
}

MeshApiStatus mesh_value_axis_group(const MeshValue *value, const char *axis_space,
                                    size_t index, MeshAxisGroup *out)
{
    if (value == NULL || axis_space == NULL || out == NULL) {
        return MESH_INVALID;
    }
    const MeshNativeModule *module = mesh_native_owner(value->meta.kind);
    if (module && module->axis) return module->axis(value, axis_space, index, out);
    if (index != 0) return MESH_INVALID;
    if (!value->meta.info.logical_axis_count_known) {
        return value->meta.axis_count_high != 0 ? MESH_RANGE : MESH_UNSUPPORTED;
    }
    if (value->meta.axis.count == 0) {
        return MESH_INVALID;
    }
    const bool map = strcmp(value->meta.info.semantic_kind, "map") == 0;
    if (strcmp(axis_space, "domain") != 0 &&
        !(map && (strcmp(axis_space, "input") == 0 || strcmp(axis_space, "output") == 0))) {
        return MESH_INVALID;
    }
    *out = value->meta.axis;
    return MESH_OK;
}

static uint64_t abs_i64(int64_t value)
{
    return value < 0 ? UINT64_C(0) - (uint64_t)value : (uint64_t)value;
}

/* G1 counts are nonnegative multiples of powers of two, or differences
 * 2^n - 2^r with r < n. A nonzero term outside uint64_t in those canonical
 * forms cannot cancel enough to make the result fit int64_t. */
static MeshApiStatus scalar_i64(MeshContext *ctx, const MeshValue *value, int64_t *out)
{
    if (value->meta.kind == MESH_KIND_I64) {
        *out = value->data.integer;
        return MESH_OK;
    }
    if (value->meta.kind == MESH_KIND_COUNT_SPARSE) return mesh_native_count_i64(ctx, value, out);
    if (value->meta.kind != MESH_KIND_COUNT) {
        MeshNum number;
        MeshApiStatus status = mesh_native_read_number(value, &number);
        return status == MESH_OK ? mesh_num_get_i64(value->meta.info.domain, &number, out) : status;
    }
    const bool v2 = mesh_api_v2(ctx);
    uint64_t positive = 0;
    uint64_t negative = 0;
    MeshApiStatus status;
    for (size_t i = 0; i < value->data.count.count; ++i) {
        if (v2 && (status = mesh_api_charge(ctx, 2)) != MESH_OK)
            return status;
        const MeshCountTerm term = value->data.count.terms[i];
        if (term.coefficient == 0)
            continue;
        if (v2 && (status = mesh_api_charge(ctx, 2)) != MESH_OK)
            return status;
        const bool minus = term.coefficient < 0;
        if (term.exponent >= 64)
            return MESH_RANGE;
        if (v2 && (status = mesh_api_charge(ctx, minus ? 3 : 2)) != MESH_OK)
            return status;
        const uint64_t magnitude = minus ? UINT64_C(0) - (uint64_t)term.coefficient
                                         : (uint64_t)term.coefficient;
        if (magnitude > (UINT64_MAX >> term.exponent))
            return MESH_RANGE;
        if (v2 && (status = mesh_api_charge(ctx, 3)) != MESH_OK)
            return status;
        const uint64_t scaled = magnitude << term.exponent;
        uint64_t *total = minus ? &negative : &positive;
        if (scaled > UINT64_MAX - *total)
            return MESH_RANGE;
        if (v2 && (status = mesh_api_charge(ctx, 1)) != MESH_OK)
            return status;
        *total += scaled;
    }
    if (v2 && (status = mesh_api_charge(ctx, 3)) != MESH_OK)
        return status;
    if (positive >= negative) {
        const uint64_t magnitude = positive - negative;
        if (magnitude > INT64_MAX)
            return MESH_RANGE;
        *out = (int64_t)magnitude;
    } else {
        const uint64_t magnitude = negative - positive;
        if (magnitude > (UINT64_C(1) << 63))
            return MESH_RANGE;
        if (v2 && (status = mesh_api_charge(ctx, 3)) != MESH_OK)
            return status;
        *out = -(int64_t)(magnitude - 1) - 1;
    }
    return MESH_OK;
}

static MeshApiStatus mesh_value_get_i64_impl(MeshContext *ctx, const MeshValue *value, int64_t *out)
{
    if (ctx == NULL || value == NULL || value->context != ctx || out == NULL) {
        return mesh_api_fail(ctx, MESH_INVALID, UINT32_MAX, NULL, NULL, NULL);
    }
    mesh_api_clear_diagnostic(ctx);
    MeshApiStatus status = mesh_api_charge(ctx, mesh_api_v2(ctx) ? 1 : 32);
    int64_t result = 0;
    if (status == MESH_OK) {
        status = scalar_i64(ctx, value, &result);
    }
    if (status == MESH_OK) {
        status = mesh_api_emit(ctx, sizeof result);
    }
    if (status != MESH_OK) {
        return mesh_api_fail(ctx, status, UINT32_MAX, NULL, NULL, NULL);
    }
    *out = result;
    return MESH_OK;
}

static MeshApiStatus mesh_value_get_interval_impl(MeshContext *ctx, const MeshValue *value, MeshInterval *out)
{
    if (ctx == NULL || value == NULL || value->context != ctx || out == NULL) {
        return mesh_api_fail(ctx, MESH_INVALID, UINT32_MAX, NULL, NULL, NULL);
    }
    mesh_api_clear_diagnostic(ctx);
    MeshApiStatus status = mesh_api_v2(ctx) ? mesh_api_charge(ctx, 1) : MESH_OK;
    if (status != MESH_OK)
        return mesh_api_fail(ctx, status, UINT32_MAX, NULL, NULL, NULL);
    if (value->meta.kind != MESH_KIND_INTERVAL) {
        return mesh_api_fail(ctx, MESH_UNSUPPORTED, UINT32_MAX, NULL, NULL, "value is not an interval");
    }
    status = mesh_api_emit(ctx, sizeof *out);
    if (status != MESH_OK) {
        return mesh_api_fail(ctx, status, UINT32_MAX, NULL, NULL, NULL);
    }
    *out = value->data.interval;
    return MESH_OK;
}

MeshApiStatus mesh_tuple_size(const MeshValue *tuple, size_t *out)
{
    if (tuple == NULL || tuple->meta.kind != MESH_KIND_TUPLE || out == NULL) {
        return MESH_INVALID;
    }
    *out = tuple->data.tuple.count;
    return MESH_OK;
}

static MeshApiStatus mesh_tuple_get_impl(MeshContext *ctx, const MeshValue *tuple, size_t index, MeshValue **out)
{
    if (ctx == NULL || tuple == NULL || tuple->context != ctx || out == NULL ||
        tuple->meta.kind != MESH_KIND_TUPLE || index >= tuple->data.tuple.count) {
        return mesh_api_fail(ctx, MESH_INVALID, UINT32_MAX, NULL, NULL, NULL);
    }
    mesh_api_clear_diagnostic(ctx);
    MeshApiStatus status = mesh_api_charge(ctx, 1);
    if (status == MESH_OK && mesh_api_v2(ctx))
        status = mesh_api_charge(ctx, 1);
    if (status != MESH_OK)
        return mesh_api_fail(ctx, status, UINT32_MAX, NULL, NULL, NULL);
    MeshValue *child = tuple->data.tuple.items[index];
    status = mesh_value_retain(child);
    if (status != MESH_OK) {
        return mesh_api_fail(ctx, status, UINT32_MAX, NULL, NULL, NULL);
    }
    if (mesh_api_v2(ctx)) {
        status = mesh_api_charge(ctx, mesh_api_byte_work(sizeof *out));
        if (status != MESH_OK) {
            mesh_value_release(child);
            return mesh_api_fail(ctx, status, UINT32_MAX, NULL, NULL, NULL);
        }
    }
    *out = child;
    return MESH_OK;
}

typedef struct {
    MeshContext *context;
    MeshApiStatus status;
    char *text;
    size_t capacity;
    size_t length;
} TextOutput;

static bool append(TextOutput *out, const char *format, ...)
{
    va_list args;
    va_start(args, format);
    const size_t available = out->capacity - out->length;
    if (mesh_api_v2(out->context)) {
        va_list measure;
        va_copy(measure, args);
        const int length = vsnprintf(NULL, 0, format, measure);
        va_end(measure);
        if (length < 0 || (size_t)length >= available) {
            va_end(args);
            return false;
        }
        const size_t end = out->length + (size_t)length;
        out->status = mesh_api_charge(out->context, mesh_api_byte_work(end) - mesh_api_byte_work(out->length));
        if (out->status != MESH_OK) {
            va_end(args);
            return false;
        }
    }
    const int written = vsnprintf(out->text + out->length, available, format, args);
    va_end(args);
    if (written < 0 || (size_t)written >= available) {
        return false;
    }
    out->length += (size_t)written;
    return true;
}

static MeshApiStatus print_value(const MeshValue *value, TextOutput *out)
{
    if (mesh_api_v2(out->context)) {
        out->status = mesh_api_charge(out->context, 1);
        if (out->status != MESH_OK)
            return out->status;
    }
    bool ok = true;
    switch (value->meta.kind) {
    case MESH_KIND_I64:
        ok = append(out, "%" PRId64, value->data.integer);
        break;
    case MESH_KIND_INTERVAL:
        ok = append(out, "[%a,%a]", value->data.interval.lower, value->data.interval.upper);
        break;
    case MESH_KIND_COUNT:
        if (value->data.count.count == 0) {
            ok = append(out, "0");
        }
        for (size_t i = 0; ok && i < value->data.count.count; ++i) {
            if (mesh_api_v2(out->context)) {
                out->status = mesh_api_charge(out->context, 1);
                if (out->status != MESH_OK)
                    return out->status;
            }
            const MeshCountTerm term = value->data.count.terms[i];
            const char *prefix = i == 0 ? (term.coefficient < 0 ? "-" : "")
                : (term.coefficient < 0 ? " - " : " + ");
            ok = append(out, "%s%" PRIu64 "*2^%" PRIu64, prefix, abs_i64(term.coefficient), term.exponent);
        }
        break;
    case MESH_KIND_TUPLE:
        ok = append(out, "(");
        for (size_t i = 0; ok && i < value->data.tuple.count; ++i) {
            if (mesh_api_v2(out->context)) {
                out->status = mesh_api_charge(out->context, 2);
                if (out->status != MESH_OK)
                    return out->status;
            }
            if (i != 0 && !append(out, ", ")) {
                return out->status == MESH_OK ? MESH_INTERNAL : out->status;
            }
            const MeshApiStatus status = print_value(value->data.tuple.items[i], out);
            if (status != MESH_OK) {
                return status;
            }
        }
        ok = ok && append(out, ")");
        break;
    default:
        return MESH_UNSUPPORTED;
    }
    return ok ? MESH_OK : out->status == MESH_OK ? MESH_INTERNAL : out->status;
}

static MeshApiStatus export_text(MeshContext *ctx, const MeshValue *value, MeshBlob *out)
{
    if (has_code(value->meta.kind)) {
        return MESH_UNSUPPORTED;
    }
    if (ctx->emitted_bytes == ctx->config.budget.output_bytes) {
        mesh_api_resource_failure(ctx, MESH_RESOURCE_OUTPUT, 1, 0);
        return MESH_BUDGET;
    }
    const size_t capacity = 384;
    MeshApiStatus status = mesh_api_v2(ctx) ? MESH_OK : mesh_api_charge(ctx, capacity);
    void *text = NULL;
    if (status == MESH_OK) {
        status = mesh_api_alloc(ctx, capacity, &text);
    }
    if (status != MESH_OK) {
        return status;
    }
    TextOutput writer = { .context = ctx, .text = text, .capacity = capacity };
    status = print_value(value, &writer);
    if (status == MESH_OK) {
        status = mesh_api_blob(ctx, writer.text, writer.length, out);
    }
    mesh_api_free(ctx, text, capacity);
    return status;
}

static MeshApiStatus mesh_value_export_impl(MeshContext *ctx, const MeshValue *value,
                                const char *target, const MeshAttr *attrs, size_t attr_count, MeshBlob *out)
{
    if (ctx == NULL || value == NULL || value->context != ctx || target == NULL || out == NULL ||
        (attr_count && !attrs) || attr_count > SIZE_MAX / sizeof *attrs) {
        return mesh_api_fail(ctx, MESH_INVALID, UINT32_MAX, NULL, NULL, NULL);
    }
    mesh_api_clear_diagnostic(ctx);
    MeshApiStatus status = mesh_api_v2(ctx) ? mesh_api_charge(ctx, 1) : MESH_OK;
    if (status != MESH_OK)
        return mesh_api_fail(ctx, status, UINT32_MAX, NULL, NULL, NULL);
    status = MESH_UNSUPPORTED;
    if (mesh_extension_kind(value->meta.kind) && !attr_count && !strcmp(target, "application/octet-stream")) {
        status = mesh_api_make_blob(ctx, value->data.native.payload, value->meta.info.stored_bytes, false, out);
        return status == MESH_OK ? status : mesh_api_fail(ctx, status, UINT32_MAX, NULL, NULL, NULL);
    }
    const MeshNativeModule *module = mesh_native_owner(value->meta.kind);
    if (module && module->export_value) {
        status = module->export_value(ctx, value, target, attrs, attr_count, out);
    }
    if (status != MESH_UNSUPPORTED) {
        return status == MESH_OK ? status : mesh_api_fail(ctx, status, UINT32_MAX, NULL, NULL, NULL);
    }
    if (strcmp(target, "array/row-major-f64") == 0) {
        MeshNum number;
        const MeshRequest request = {"export", attrs, attr_count};
        status = mesh_native_read_number(value, &number);
        if (status == MESH_OK && (attr_count != 1 || !mesh_native_nearest_even(&request)))
            status = MESH_INVALID;
        const size_t remaining = ctx->config.budget.output_bytes - ctx->emitted_bytes;
        if (status == MESH_OK && sizeof(double) > remaining) {
            mesh_api_resource_failure(ctx, MESH_RESOURCE_OUTPUT, sizeof(double), remaining);
            status = MESH_BUDGET;
        }
        double scalar;
        if (status == MESH_OK)
            status = mesh_num_to_f64(ctx, value->meta.info.domain, &number, &scalar);
        if (status == MESH_OK)
            status = mesh_api_make_blob(ctx, &scalar, sizeof scalar, false, out);
        return status == MESH_OK ? status : mesh_api_fail(ctx, status, UINT32_MAX, NULL, NULL, NULL);
    }
    if (attr_count) return mesh_api_fail(ctx, MESH_UNSUPPORTED, UINT32_MAX, NULL, NULL, NULL);
    if (!module && strcmp(target, "text/canonical") == 0) {
        status = export_text(ctx, value, out);
    } else if (strcmp(target, "array/row-major-i64") == 0) {
        int64_t scalar;
        status = mesh_api_v2(ctx) ? MESH_OK : mesh_api_charge(ctx, 32);
        if (status == MESH_OK) {
            status = scalar_i64(ctx, value, &scalar);
        }
        if (status == MESH_OK) {
            status = mesh_api_make_blob(ctx, &scalar, sizeof scalar, false, out);
        }
    }
    return status == MESH_OK ? status : mesh_api_fail(ctx, status, UINT32_MAX, NULL, NULL, NULL);
}

MeshApiStatus mesh_value_import(MeshContext *ctx, const char *format_id,
                                const void *input, size_t size, MeshValue **out)
{
    MeshValue *result = NULL;
    mesh_api_work_enter(ctx);
    mesh_api_work_phase(ctx, UINT32_MAX, "value import");
    MeshApiStatus status = mesh_value_import_impl(ctx, format_id, input, size, out ? &result : NULL);
    status = mesh_api_work_leave(ctx, status);
    if (status == MESH_OK)
        *out = result;
    else
        mesh_value_release(result);
    return status;
}

MeshApiStatus mesh_value_get_i64(MeshContext *ctx, const MeshValue *value, int64_t *out)
{
    mesh_api_work_enter(ctx);
    mesh_api_work_phase(ctx, UINT32_MAX, "integer query");
    return mesh_api_work_leave(ctx, mesh_value_get_i64_impl(ctx, value, out));
}

MeshApiStatus mesh_value_get_interval(MeshContext *ctx, const MeshValue *value, MeshInterval *out)
{
    mesh_api_work_enter(ctx);
    mesh_api_work_phase(ctx, UINT32_MAX, "interval query");
    return mesh_api_work_leave(ctx, mesh_value_get_interval_impl(ctx, value, out));
}

MeshApiStatus mesh_tuple_get(MeshContext *ctx, const MeshValue *tuple, size_t index, MeshValue **out)
{
    mesh_api_work_enter(ctx);
    mesh_api_work_phase(ctx, UINT32_MAX, "tuple lookup");
    return mesh_api_work_leave(ctx, mesh_tuple_get_impl(ctx, tuple, index, out));
}

MeshApiStatus mesh_value_export(MeshContext *ctx, const MeshValue *value,
                                const char *target, const MeshAttr *attrs, size_t attr_count, MeshBlob *out)
{
    MeshBlob result = {0};
    const size_t emitted_before = ctx ? ctx->emitted_bytes : 0;
    mesh_api_work_enter(ctx);
    mesh_api_work_phase(ctx, UINT32_MAX, "value export");
    MeshApiStatus status = mesh_value_export_impl(ctx, value, target, attrs, attr_count, out ? &result : NULL);
    status = mesh_api_work_leave(ctx, status);
    if (status == MESH_OK) {
        *out = result;
    } else if (result._owned) {
        mesh_blob_release(ctx, &result);
        ctx->emitted_bytes = emitted_before;
    }
    return status;
}
