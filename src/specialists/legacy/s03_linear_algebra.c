/* S03 — product rayleigh. */
/* Evaluate the Rayleigh quotient of a product vector for a sum of symmetric 2×2 operators acting
 * on separate axes. Each active vector must be nonzero. Inputs and resulting bounds must be
 * finite. */
/* O(g) local quotients for g groups. Each multiplicity scales one local result. */

#include <mesh/families/linear_algebra.h>

#include "core/interval.h"

#include <math.h>
#include <string.h>

const MeshFamily mesh_family_linear_algebra = {
    .key = "linear_algebra",
    .name = "Linear algebra",
};

static const MeshFormat model_format = {"grouped product vector and Kronecker-sum operator"};
static const MeshFormat quotient_format = {"binary64 Rayleigh quotient enclosure"};
static const MeshFormat *const model_argument[] = {&model_format};

enum {
    VECTOR_OFFSET = sizeof(uint64_t),
    DIAGONAL_OFFSET = VECTOR_OFFSET + 2 * sizeof(double),
    OFF_DIAGONAL_OFFSET = DIAGONAL_OFFSET + 2 * sizeof(double),
    GROUP_BYTES = OFF_DIAGONAL_OFFSET + sizeof(double),
    PACK_WORK_PER_GROUP = 112,
    QUOTIENT_WORK_PER_GROUP = 512,
};

static MeshStatus linear_algebra_plan_model(const void *parameters, const void *input, MeshCodePlan *plan)
{
    (void)parameters;
    if (input == NULL) {
        return MESH_STATUS_INVALID_ARGUMENT;
    }
    const MeshLinearModel *model = input;
    if (model->group_count != 0 && model->groups == NULL) {
        return MESH_STATUS_INVALID_ARGUMENT;
    }
    if (model->group_count > SIZE_MAX / GROUP_BYTES ||
        model->group_count > (SIZE_MAX - 32) / PACK_WORK_PER_GROUP) {
        return MESH_STATUS_BUDGET_EXCEEDED;
    }
    *plan = (MeshCodePlan){
        .cost = {.work = 32 + PACK_WORK_PER_GROUP * model->group_count},
        .code_bytes = GROUP_BYTES * model->group_count,
    };
    return MESH_STATUS_OK;
}

static MeshStatus linear_algebra_encode_model(const void *parameters, const void *input, MeshBuffer output,
                               MeshBuffer scratch)
{
    (void)parameters;
    (void)scratch;
    if (!mesh_interval_supports_rounding()) {
        return MESH_STATUS_UNSUPPORTED_ENVIRONMENT;
    }
    const MeshLinearModel *model = input;
    unsigned char *data = output.data;
    for (size_t i = 0; i < model->group_count; ++i) {
        const MeshLinearAxisGroup *group = &model->groups[i];
        if (!isfinite(group->vector[0]) || !isfinite(group->vector[1]) || !isfinite(group->diagonal[0]) ||
            !isfinite(group->diagonal[1]) || !isfinite(group->off_diagonal) ||
            (group->count != 0 && group->vector[0] == 0.0 && group->vector[1] == 0.0)) {
            return MESH_STATUS_INVALID_ARGUMENT;
        }
        memcpy(data, &group->count, sizeof group->count);
        memcpy(data + VECTOR_OFFSET, group->vector, sizeof group->vector);
        memcpy(data + DIAGONAL_OFFSET, group->diagonal, sizeof group->diagonal);
        memcpy(data + OFF_DIAGONAL_OFFSET, &group->off_diagonal, sizeof group->off_diagonal);
        data += GROUP_BYTES;
    }
    return MESH_STATUS_OK;
}

const MeshEncoder mesh_linear_model_encoder = {
    .output_format = &model_format,
    .planning_work = 16,
    .plan = linear_algebra_plan_model,
    .run = linear_algebra_encode_model,
};

static MeshFpInterval normalize(double value, double scale)
{
    if (fabs(value) == scale) {
        return mesh_interval_point(copysign(1.0, value));
    }
    return mesh_interval_divide_positive(mesh_interval_point(value), mesh_interval_point(scale));
}

static MeshFpInterval square(MeshFpInterval value)
{
    MeshFpInterval result = mesh_interval_multiply(value, value);
    result.lower = fmax(0.0, result.lower);
    return result;
}

static MeshFpInterval local_quotient(const MeshLinearAxisGroup *group)
{
    if (group->off_diagonal == 0.0 && group->diagonal[0] == group->diagonal[1]) {
        return mesh_interval_point(group->diagonal[0]);
    }
    /* The local quotient is invariant to nonzero rescaling of the vector.
     * Scaling the matrix keeps its quadratic form small until the final product. */
    const double vector_scale = fmax(fabs(group->vector[0]), fabs(group->vector[1]));
    const double matrix_scale =
        fmax(fabs(group->off_diagonal), fmax(fabs(group->diagonal[0]), fabs(group->diagonal[1])));
    const MeshFpInterval x = normalize(group->vector[0], vector_scale);
    const MeshFpInterval y = normalize(group->vector[1], vector_scale);
    const MeshFpInterval xx = square(x);
    const MeshFpInterval yy = square(y);
    const MeshFpInterval xy = mesh_interval_multiply(x, y);
    const MeshFpInterval norm = mesh_interval_add(xx, yy);

    const MeshFpInterval first = mesh_interval_multiply(xx, normalize(group->diagonal[0], matrix_scale));
    const MeshFpInterval second = mesh_interval_multiply(yy, normalize(group->diagonal[1], matrix_scale));
    const MeshFpInterval cross = mesh_interval_multiply(xy, normalize(group->off_diagonal, matrix_scale));
    const MeshFpInterval energy =
        mesh_interval_add(mesh_interval_add(first, second), mesh_interval_add(cross, cross));
    const MeshFpInterval quotient = mesh_interval_divide_positive(energy, norm);
    return mesh_interval_multiply(quotient, mesh_interval_point(matrix_scale));
}

static MeshStatus plan_quotient(const MeshOperation *operation, const MeshCode *const *inputs,
                                MeshCodePlan *plan)
{
    (void)operation;
    const size_t bytes = mesh_code_size(inputs[0]);
    if (bytes % GROUP_BYTES != 0) {
        return MESH_STATUS_INVALID_ARGUMENT;
    }
    const size_t groups = bytes / GROUP_BYTES;
    if (groups > (SIZE_MAX - 32) / QUOTIENT_WORK_PER_GROUP) {
        return MESH_STATUS_BUDGET_EXCEEDED;
    }
    *plan = (MeshCodePlan){
        .cost = {.work = 32 + QUOTIENT_WORK_PER_GROUP * groups},
        .code_bytes = sizeof(MeshFpInterval),
    };
    return MESH_STATUS_OK;
}

static MeshStatus rayleigh_quotient(const MeshOperation *operation, const MeshCode *const *inputs,
                                    MeshBuffer output, MeshBuffer scratch)
{
    (void)operation;
    (void)scratch;
    if (!mesh_interval_supports_rounding()) {
        return MESH_STATUS_UNSUPPORTED_ENVIRONMENT;
    }
    const unsigned char *data = mesh_code_data(inputs[0]);
    const size_t groups = mesh_code_size(inputs[0]) / GROUP_BYTES;
    MeshFpInterval total = mesh_interval_point(0.0);
    for (size_t i = 0; i < groups; ++i) {
        MeshLinearAxisGroup group;
        memcpy(&group.count, data, sizeof group.count);
        memcpy(group.vector, data + VECTOR_OFFSET, sizeof group.vector);
        memcpy(group.diagonal, data + DIAGONAL_OFFSET, sizeof group.diagonal);
        memcpy(&group.off_diagonal, data + OFF_DIAGONAL_OFFSET, sizeof group.off_diagonal);
        data += GROUP_BYTES;
        if (group.count == 0) {
            continue;
        }

        const MeshFpInterval quotient = local_quotient(&group);
        if (!mesh_interval_is_finite(quotient)) {
            return MESH_STATUS_ARITHMETIC_OVERFLOW;
        }
        const MeshFpInterval contribution =
            mesh_interval_multiply(quotient, mesh_interval_from_count(group.count));
        if (!mesh_interval_is_finite(contribution)) {
            return MESH_STATUS_ARITHMETIC_OVERFLOW;
        }
        total = mesh_interval_add(total, contribution);
        if (!mesh_interval_is_finite(total)) {
            return MESH_STATUS_ARITHMETIC_OVERFLOW;
        }
    }

    MeshFpInterval *result = output.data;
    memset(result, 0, sizeof *result);
    result->lower = total.lower;
    result->upper = total.upper;
    return MESH_STATUS_OK;
}

const MeshOperation mesh_linear_rayleigh_quotient = {
    .input_formats = model_argument,
    .input_count = 1,
    .output_format = &quotient_format,
    .planning_work = 16,
    .plan = plan_quotient,
    .run = rayleigh_quotient,
};

static MeshStatus linear_algebra_plan_decode(const MeshDecoder *decoder, const MeshCode *code,
                                             const void *query, MeshCost *cost)
{
    (void)decoder;
    (void)query;
    if (mesh_code_size(code) != sizeof(MeshFpInterval)) {
        return MESH_STATUS_INVALID_ARGUMENT;
    }
    *cost = (MeshCost){.work = sizeof(MeshFpInterval)};
    return MESH_STATUS_OK;
}

static MeshStatus decode_quotient(const MeshDecoder *decoder, const MeshCode *code, const void *query,
                                  MeshBuffer answer, MeshBuffer scratch)
{
    (void)decoder;
    (void)query;
    (void)scratch;
    memcpy(answer.data, mesh_code_data(code), answer.size);
    return MESH_STATUS_OK;
}

const MeshDecoder mesh_linear_decode_rayleigh = {
    .input_format = &quotient_format,
    .answer_bytes = sizeof(MeshFpInterval),
    .planning_work = 8,
    .plan = linear_algebra_plan_decode,
    .run = decode_quotient,
};
