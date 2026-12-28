/* S03 — product rayleigh. */
/* Evaluate the Rayleigh quotient of a product vector for a sum of symmetric 2×2 operators acting
 * on separate axes. Each active vector must be nonzero. Inputs and resulting bounds must be
 * finite. */
/* O(g) local quotients for g groups. Each multiplicity scales one local result. */

#include <mesh/families/linear_algebra.h>

#include "core/interval.h"
#include "core/execution.h"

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
    parameters = mesh_core_callback_meter(parameters);
    MESH_CORE_WORK(parameters, 1);
    if (input == NULL) {
        return MESH_STATUS_INVALID_ARGUMENT;
    }
    const MeshLinearModel *model = input;
    MESH_CORE_WORK(parameters, 1);
    if (model->group_count != 0) {
        MESH_CORE_WORK(parameters, 1);
        if (model->groups == NULL) {
            return MESH_STATUS_INVALID_ARGUMENT;
        }
    }
    MESH_CORE_WORK(parameters, 1);
    if (model->group_count > (SIZE_MAX - 0) / GROUP_BYTES) {
        return MESH_STATUS_BUDGET_EXCEEDED;
    }
    if (parameters == NULL && model->group_count > (SIZE_MAX - 32) / PACK_WORK_PER_GROUP) {
        return MESH_STATUS_BUDGET_EXCEEDED;
    }
    MESH_CORE_WORK(parameters, 1);
    *plan = (MeshCodePlan){
        .cost = {.work = parameters == NULL ? 32 + PACK_WORK_PER_GROUP * model->group_count : 0},
        .code_bytes = GROUP_BYTES * model->group_count,
    };
    return MESH_STATUS_OK;
}

static MeshStatus linear_algebra_encode_model(const void *parameters, const void *input, MeshBuffer output,
                               MeshBuffer scratch)
{
    parameters = mesh_core_callback_meter(parameters);
    (void)scratch;
    bool rounding;
    MESH_CORE_TRY(mesh_interval_metered_support(parameters, &rounding));
    if (!rounding) {
        return MESH_STATUS_UNSUPPORTED_ENVIRONMENT;
    }
    const MeshLinearModel *model = input;
    unsigned char *data = output.data;
    for (size_t i = 0; i < model->group_count; ++i) {
        MESH_CORE_WORK(parameters, 1);
        const MeshLinearAxisGroup *group = &model->groups[i];
        for (size_t j = 0; j < 2; ++j) {
            MESH_CORE_WORK(parameters, 2);
            if (!isfinite(group->vector[j])) {
                return MESH_STATUS_INVALID_ARGUMENT;
            }
        }
        for (size_t j = 0; j < 2; ++j) {
            MESH_CORE_WORK(parameters, 2);
            if (!isfinite(group->diagonal[j])) {
                return MESH_STATUS_INVALID_ARGUMENT;
            }
        }
        MESH_CORE_WORK(parameters, 1);
        if (!isfinite(group->off_diagonal)) {
            return MESH_STATUS_INVALID_ARGUMENT;
        }
        MESH_CORE_WORK(parameters, 1);
        if (group->count != 0) {
            MESH_CORE_WORK(parameters, 1);
            if (group->vector[0] == 0.0) {
                MESH_CORE_WORK(parameters, 1);
                if (group->vector[1] == 0.0) {
                    return MESH_STATUS_INVALID_ARGUMENT;
                }
            }
        }
        MESH_CORE_COPY(parameters, GROUP_BYTES);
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

static MeshStatus normalize(const void *meter, double value, double scale, MeshFpInterval *result)
{
    MESH_CORE_WORK(meter, 2);
    if (fabs(value) == scale) {
        MESH_CORE_WORK(meter, 1);
        *result = mesh_interval_point(copysign(1.0, value));
        return MESH_STATUS_OK;
    }
    return mesh_interval_metered_divide(meter, mesh_interval_point(value), mesh_interval_point(scale),
                                       result);
}

static MeshStatus square(const void *meter, MeshFpInterval value, MeshFpInterval *result)
{
    MESH_CORE_TRY(mesh_interval_metered_multiply(meter, value, value, result));
    MESH_CORE_WORK(meter, 1);
    result->lower = fmax(0.0, result->lower);
    return MESH_STATUS_OK;
}

static MeshStatus local_quotient(const void *meter, const MeshLinearAxisGroup *group,
                                 MeshFpInterval *result)
{
    MESH_CORE_WORK(meter, 1);
    if (group->off_diagonal == 0.0) {
        MESH_CORE_WORK(meter, 1);
        if (group->diagonal[0] == group->diagonal[1]) {
            *result = mesh_interval_point(group->diagonal[0]);
            return MESH_STATUS_OK;
        }
    }
    /* The local quotient is invariant to nonzero rescaling of the vector.
     * Scaling the matrix keeps its quadratic form small until the final product. */
    MESH_CORE_WORK(meter, 8); /* Five magnitudes and three maxima. */
    const double vector_scale = fmax(fabs(group->vector[0]), fabs(group->vector[1]));
    const double matrix_scale =
        fmax(fabs(group->off_diagonal), fmax(fabs(group->diagonal[0]), fabs(group->diagonal[1])));
    MeshFpInterval x, y, xx, yy, xy, norm, normalized, first, second, cross, diagonal, off_diagonal;
    MeshFpInterval energy, quotient;
    MESH_CORE_TRY(normalize(meter, group->vector[0], vector_scale, &x));
    MESH_CORE_TRY(normalize(meter, group->vector[1], vector_scale, &y));
    MESH_CORE_TRY(square(meter, x, &xx));
    MESH_CORE_TRY(square(meter, y, &yy));
    MESH_CORE_TRY(mesh_interval_metered_multiply(meter, x, y, &xy));
    MESH_CORE_TRY(mesh_interval_metered_add(meter, xx, yy, &norm));
    MESH_CORE_TRY(normalize(meter, group->diagonal[0], matrix_scale, &normalized));
    MESH_CORE_TRY(mesh_interval_metered_multiply(meter, xx, normalized, &first));
    MESH_CORE_TRY(normalize(meter, group->diagonal[1], matrix_scale, &normalized));
    MESH_CORE_TRY(mesh_interval_metered_multiply(meter, yy, normalized, &second));
    MESH_CORE_TRY(normalize(meter, group->off_diagonal, matrix_scale, &normalized));
    MESH_CORE_TRY(mesh_interval_metered_multiply(meter, xy, normalized, &cross));
    MESH_CORE_TRY(mesh_interval_metered_add(meter, first, second, &diagonal));
    MESH_CORE_TRY(mesh_interval_metered_add(meter, cross, cross, &off_diagonal));
    MESH_CORE_TRY(mesh_interval_metered_add(meter, diagonal, off_diagonal, &energy));
    MESH_CORE_TRY(mesh_interval_metered_divide(meter, energy, norm, &quotient));
    return mesh_interval_metered_multiply(meter, quotient, mesh_interval_point(matrix_scale), result);
}

static MeshStatus plan_quotient(const MeshOperation *operation, const MeshCode *const *inputs,
                                MeshCodePlan *plan)
{
    const void *meter = mesh_core_callback_meter(operation->parameters);
    const size_t bytes = mesh_code_size(inputs[0]);
    MESH_CORE_WORK(meter, 2);
    if (bytes % GROUP_BYTES != 0) {
        return MESH_STATUS_INVALID_ARGUMENT;
    }
    MESH_CORE_WORK(meter, 1);
    const size_t groups = bytes / GROUP_BYTES;
    if (meter == NULL && groups > (SIZE_MAX - 32) / QUOTIENT_WORK_PER_GROUP) {
        return MESH_STATUS_BUDGET_EXCEEDED;
    }
    *plan = (MeshCodePlan){
        .cost = {.work = meter == NULL ? 32 + QUOTIENT_WORK_PER_GROUP * groups : 0},
        .code_bytes = sizeof(MeshFpInterval),
    };
    return MESH_STATUS_OK;
}

static MeshStatus rayleigh_quotient(const MeshOperation *operation, const MeshCode *const *inputs,
                                    MeshBuffer output, MeshBuffer scratch)
{
    const void *meter = mesh_core_callback_meter(operation->parameters);
    (void)scratch;
    bool rounding;
    MESH_CORE_TRY(mesh_interval_metered_support(meter, &rounding));
    if (!rounding) {
        return MESH_STATUS_UNSUPPORTED_ENVIRONMENT;
    }
    const unsigned char *data = mesh_code_data(inputs[0]);
    MESH_CORE_WORK(meter, 1);
    const size_t groups = mesh_code_size(inputs[0]) / GROUP_BYTES;
    MeshFpInterval total = mesh_interval_point(0.0);
    for (size_t i = 0; i < groups; ++i) {
        MeshLinearAxisGroup group;
        MESH_CORE_WORK(meter, 1);
        MESH_CORE_COPY(meter, GROUP_BYTES);
        memcpy(&group.count, data, sizeof group.count);
        memcpy(group.vector, data + VECTOR_OFFSET, sizeof group.vector);
        memcpy(group.diagonal, data + DIAGONAL_OFFSET, sizeof group.diagonal);
        memcpy(&group.off_diagonal, data + OFF_DIAGONAL_OFFSET, sizeof group.off_diagonal);
        data += GROUP_BYTES;
        MESH_CORE_WORK(meter, 1);
        if (group.count == 0) {
            continue;
        }

        MeshFpInterval quotient, count, contribution;
        bool finite;
        MESH_CORE_TRY(local_quotient(meter, &group, &quotient));
        MESH_CORE_TRY(mesh_interval_metered_finite(meter, quotient, &finite));
        if (!finite) {
            return MESH_STATUS_ARITHMETIC_OVERFLOW;
        }
        MESH_CORE_TRY(mesh_interval_metered_count(meter, group.count, &count));
        MESH_CORE_TRY(mesh_interval_metered_multiply(meter, quotient, count, &contribution));
        MESH_CORE_TRY(mesh_interval_metered_finite(meter, contribution, &finite));
        if (!finite) {
            return MESH_STATUS_ARITHMETIC_OVERFLOW;
        }
        MESH_CORE_TRY(mesh_interval_metered_add(meter, total, contribution, &total));
        MESH_CORE_TRY(mesh_interval_metered_finite(meter, total, &finite));
        if (!finite) {
            return MESH_STATUS_ARITHMETIC_OVERFLOW;
        }
    }

    MeshFpInterval *result = output.data;
    MESH_CORE_COPY(meter, sizeof *result);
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
    const void *meter = mesh_core_callback_meter(decoder->parameters);
    (void)query;
    MESH_CORE_WORK(meter, 1);
    if (mesh_code_size(code) != sizeof(MeshFpInterval)) {
        return MESH_STATUS_INVALID_ARGUMENT;
    }
    *cost = (MeshCost){.work = sizeof(MeshFpInterval)};
    return MESH_STATUS_OK;
}

static MeshStatus decode_quotient(const MeshDecoder *decoder, const MeshCode *code, const void *query,
                                  MeshBuffer answer, MeshBuffer scratch)
{
    const void *meter = mesh_core_callback_meter(decoder->parameters);
    (void)query;
    (void)scratch;
    MESH_CORE_COPY(meter, answer.size);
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
