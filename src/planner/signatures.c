/* Capture the shape assumptions used for routing. Compare structural fields and axis groups while
 * allowing only explicitly bounded changes in numerical metadata. */
#include "planner/plan.h"
#include "specialists/discrete/discrete.h"
#include "specialists/linear/tensor.h"
#include "specialists/algebra/symbolic.h"

static void signature_spaces(const MeshMetadata *meta, InputSignature *signature)
{
    signature->first_space = "domain";
    switch (meta->kind) {
    case MESH_KIND_AFFINE_GF2:
        signature->first_space = "input";
        signature->first_count = meta->layout[MESH_AFFINE_INPUTS];
        signature->second_space = "output";
        signature->second_count = meta->layout[MESH_AFFINE_OUTPUTS];
        break;
    case MESH_KIND_KRONECKER:
    case MESH_KIND_MPO:
        signature->first_space = "input";
        signature->second_space = "output";
        signature->first_count = meta->layout[MESH_AXIS_COUNT];
        signature->second_count = meta->layout[MESH_AXIS_COUNT];
        break;
    case MESH_KIND_RELATION:
        signature->first_space = "input";
        signature->first_count = meta->layout[MESH_RELATION_ROWS];
        signature->second_space = "output";
        signature->second_count = meta->layout[MESH_RELATION_COLUMNS];
        break;
    case MESH_KIND_CONSTRAINTS:
    case MESH_KIND_UNARY:
        signature->first_count = meta->layout[MESH_AFFINE_INPUTS];
        break;
    case MESH_KIND_EXPRESSION:
        signature->first_count = meta->layout[MESH_EXPR_INPUTS];
        break;
    case MESH_KIND_CIRCUIT:
    case MESH_KIND_FRONTIER:
    case MESH_KIND_ZDD:
    case MESH_KIND_SAMPLER:
    case MESH_KIND_ADD:
    case MESH_KIND_GRID_STENCIL:
    case MESH_KIND_FILTER_KERNEL:
    case MESH_KIND_SEPARABLE_FIELD:
    case MESH_KIND_CONTROL_XOR:
    case MESH_KIND_PRODUCT_SET:
    case MESH_KIND_CP:
    case MESH_KIND_CONTINUOUS_CP:
    case MESH_KIND_NUM_VECTOR:
    case MESH_KIND_TT:
    case MESH_KIND_CP_TROPICAL:
    case MESH_KIND_GROUPED_PRODUCT:
    case MESH_KIND_POLY_BOOL:
    case MESH_KIND_WALSH:
        signature->first_count = meta->layout[MESH_AXIS_GROUP_COUNT];
        break;
    default:
        break;
    }
}

MeshApiStatus mesh_plan_copy_signatures(MeshPlan *plan, const MeshValue *const *inputs)
{
    if (!plan->slots)
        return MESH_OK;
    size_t bytes;
    if (!mesh_api_mul_size(plan->slots, sizeof *plan->signatures, &bytes))
        return MESH_BUDGET;
    MeshContext *ctx = plan->ctx;
    MeshApiStatus status = mesh_plan_charge_pass(ctx, bytes);
    if (status != MESH_OK)
        return status;
    plan->signatures = mesh_api_alloc_storage(ctx, bytes, &status);
    if (!plan->signatures)
        return status;
    for (size_t i = 0; i < plan->slots; ++i)
        plan->signatures[i] = (InputSignature){0};
    for (size_t i = 0; i < plan->slots; ++i) {
        status = mesh_plan_v2_charge(ctx, 2);
        if (status != MESH_OK)
            return status;
        InputSignature *signature = &plan->signatures[i];
        signature->metadata = inputs[i]->meta;
        /* Only live HVP consumers bind the second-order width during compilation. */
        if (signature->metadata.kind == MESH_KIND_EXPRESSION)
            signature->metadata.factor_table_bits_upper = 0;
        if (mesh_source_bound_kind(inputs[i]->meta.kind)) {
            /* Bind variable-length partitions, scopes and certificates to this exact input.
             * Retention also rules out address reuse during the lifetime of the plan. */
            signature->source = NULL;
            status = mesh_value_retain((MeshValue *)inputs[i]);
            if (status != MESH_OK)
                return status;
            signature->source = (MeshValue *)inputs[i];
            continue;
        }
        signature_spaces(&signature->metadata, signature);
        size_t groups;
        if (!mesh_api_add_size(signature->first_count, signature->second_count, &groups) ||
            !mesh_api_mul_size(groups, sizeof *signature->axes, &signature->bytes) ||
            !mesh_api_add_size(plan->signature_work, signature->bytes, &plan->signature_work))
            return MESH_BUDGET;
        if (!groups)
            continue;
        status = mesh_api_charge(ctx, mesh_api_v2(ctx) ? groups : signature->bytes);
        if (status != MESH_OK)
            return status;
        signature->axes = mesh_api_alloc_storage(ctx, signature->bytes, &status);
        if (!signature->axes)
            return status;
        for (size_t j = 0; j < groups; ++j) {
            const bool first = j < signature->first_count;
            status =
                mesh_value_axis_group(inputs[i], first ? signature->first_space : signature->second_space,
                                      first ? j : j - signature->first_count, &signature->axes[j]);
            if (status != MESH_OK)
                return status;
        }
    }
    return MESH_OK;
}

bool mesh_plan_relation_bounds_fit(const MeshMetadata *value, const MeshMetadata *limit)
{
    return value->layout[RELATION_MAGNITUDE] <= limit->layout[RELATION_MAGNITUDE] &&
           value->layout[RELATION_DENOMINATOR] <= limit->layout[RELATION_DENOMINATOR];
}

bool mesh_plan_tt_bounds_fit(const MeshMetadata *value, const MeshMetadata *limit)
{
    if (!limit->layout[MESH_TT_LIFTED_WIDTH])
        return true;
    size_t required, available;
    return mesh_tensor_tt_effective_bits(value, &required) &&
           mesh_tensor_tt_effective_bits(limit, &available) && required <= available;
}

MeshApiStatus mesh_plan_validate_signature(MeshContext *ctx, const MeshValue *value, const InputSignature *signature)
{
    if (mesh_source_bound_kind(signature->metadata.kind))
        return value == signature->source ? MESH_OK : MESH_STALE_PLAN;
    if (value->meta.kind == MESH_KIND_TUPLE) {
        /* The visit bound is an output admission detail, not tuple identity. */
        MeshMetadata compatible = value->meta;
        compatible.layout[MESH_TUPLE_TOLERANCE_ITEMS] =
            signature->metadata.layout[MESH_TUPLE_TOLERANCE_ITEMS];
        if (!mesh_api_same_metadata(&compatible, &signature->metadata))
            return MESH_STALE_PLAN;
    } else if (value->meta.kind == MESH_KIND_RELATION && value->meta.info.domain == MESH_DOMAIN_Q) {
        if (!mesh_plan_relation_bounds_fit(&value->meta, &signature->metadata))
            return MESH_STALE_PLAN;
        MeshMetadata compatible = value->meta;
        compatible.layout[RELATION_MAGNITUDE] = signature->metadata.layout[RELATION_MAGNITUDE];
        compatible.layout[RELATION_DENOMINATOR] = signature->metadata.layout[RELATION_DENOMINATOR];
        if (!mesh_api_same_metadata(&compatible, &signature->metadata))
            return MESH_STALE_PLAN;
    } else if (value->meta.kind == MESH_KIND_TT &&
               (value->meta.info.domain == MESH_DOMAIN_Q || value->meta.info.domain == MESH_DOMAIN_Z ||
                value->meta.info.domain == MESH_DOMAIN_NAT)) {
        if (!mesh_plan_tt_bounds_fit(&value->meta, &signature->metadata))
            return MESH_STALE_PLAN;
        MeshMetadata compatible = value->meta;
        compatible.layout[MESH_TT_LIFTED_WIDTH] = signature->metadata.layout[MESH_TT_LIFTED_WIDTH];
        if (!mesh_api_same_metadata(&compatible, &signature->metadata))
            return MESH_STALE_PLAN;
    } else if (value->meta.kind == MESH_KIND_POLY_BOOL || value->meta.kind == MESH_KIND_WALSH) {
        const size_t limit = signature->metadata.layout[MESH_SYMBOLIC_CANDIDATES];
        if (value->meta.layout[MESH_SYMBOLIC_CANDIDATES] > limit)
            return MESH_STALE_PLAN;
        const size_t denominator = signature->metadata.factor_table_bits_upper;
        if (denominator &&
            (!value->meta.factor_table_bits_upper || value->meta.factor_table_bits_upper > denominator))
            return MESH_STALE_PLAN;
        MeshMetadata compatible = value->meta;
        compatible.layout[MESH_SYMBOLIC_CANDIDATES] = limit;
        compatible.factor_table_bits_upper = denominator;
        if (!mesh_api_same_metadata(&compatible, &signature->metadata))
            return MESH_STALE_PLAN;
    } else if (value->meta.kind == MESH_KIND_EXPRESSION &&
               !signature->metadata.factor_table_bits_upper) {
        MeshMetadata compatible = value->meta;
        compatible.factor_table_bits_upper = 0;
        if (!mesh_api_same_metadata(&compatible, &signature->metadata))
            return MESH_STALE_PLAN;
    } else if (!mesh_api_same_metadata(&value->meta, &signature->metadata))
        return MESH_STALE_PLAN;
    for (size_t j = 0; j < signature->first_count + signature->second_count; ++j) {
        const MeshApiStatus status = mesh_plan_v2_charge(ctx, 1);
        if (status != MESH_OK)
            return status;
        const bool first = j < signature->first_count;
        MeshAxisGroup axis;
        const MeshAxisGroup expected = signature->axes[j];
        if (mesh_value_axis_group(value, first ? signature->first_space : signature->second_space,
                                  first ? j : j - signature->first_count, &axis) != MESH_OK ||
            axis.id_base != expected.id_base || axis.count != expected.count || axis.arity != expected.arity)
            return MESH_STALE_PLAN;
    }
    return MESH_OK;
}
