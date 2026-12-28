/* S07 — grouped product sensitivity. */
/* For F(t) = ∏ (base_i + t slope_i)^m_i, enclose the normalized derivative F′(0)/F(0). Every
 * active group needs a finite positive base and finite slope. */
/* O(g) interval operations for g groups. The product itself is never formed. */

#include <mesh/families/calculus.h>

#include "core/interval.h"
#include "core/execution.h"

#include <math.h>
#include <string.h>

const MeshFamily mesh_family_calculus = {
    .key = "calculus",
    .name = "Calculus",
};

static const MeshFormat model_format = {"grouped affine factors"};
static const MeshFormat derivative_format = {"normalized directional derivative enclosure"};
static const MeshFormat *const model_argument[] = {&model_format};

enum {
    BASE_OFFSET = sizeof(uint64_t),
    SLOPE_OFFSET = BASE_OFFSET + sizeof(double),
    GROUP_BYTES = SLOPE_OFFSET + sizeof(double),
    PACK_WORK_PER_GROUP = 112,
    DERIVATIVE_WORK_PER_GROUP = 512,
};

static MeshStatus calculus_plan_model(const void *parameters, const void *input, MeshCodePlan *plan)
{
    parameters = mesh_core_callback_meter(parameters);
    MESH_CORE_WORK(parameters, 1);
    if (input == NULL) {
        return MESH_STATUS_INVALID_ARGUMENT;
    }
    const MeshCalculusModel *model = input;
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

static MeshStatus calculus_encode_model(const void *parameters, const void *input, MeshBuffer output,
                               MeshBuffer scratch)
{
    parameters = mesh_core_callback_meter(parameters);
    (void)scratch;
    bool rounding;
    MESH_CORE_TRY(mesh_interval_metered_support(parameters, &rounding));
    if (!rounding) {
        return MESH_STATUS_UNSUPPORTED_ENVIRONMENT;
    }
    const MeshCalculusModel *model = input;
    unsigned char *data = output.data;
    for (size_t i = 0; i < model->group_count; ++i) {
        MESH_CORE_WORK(parameters, 2);
        const MeshCalculusGroup *group = &model->groups[i];
        if (!isfinite(group->base)) {
            return MESH_STATUS_INVALID_ARGUMENT;
        }
        MESH_CORE_WORK(parameters, 1);
        if (!isfinite(group->slope)) {
            return MESH_STATUS_INVALID_ARGUMENT;
        }
        MESH_CORE_WORK(parameters, 1);
        if (group->count != 0) {
            MESH_CORE_WORK(parameters, 1);
            if (group->base <= 0.0) {
                return MESH_STATUS_INVALID_ARGUMENT;
            }
        }
        MESH_CORE_COPY(parameters, GROUP_BYTES);
        memcpy(data, &group->count, sizeof group->count);
        memcpy(data + BASE_OFFSET, &group->base, sizeof group->base);
        memcpy(data + SLOPE_OFFSET, &group->slope, sizeof group->slope);
        data += GROUP_BYTES;
    }
    return MESH_STATUS_OK;
}

const MeshEncoder mesh_calculus_model_encoder = {
    .output_format = &model_format,
    .planning_work = 16,
    .plan = calculus_plan_model,
    .run = calculus_encode_model,
};

static MeshStatus plan_derivative(const MeshOperation *operation, const MeshCode *const *inputs,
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
    if (meter == NULL && groups > (SIZE_MAX - 32) / DERIVATIVE_WORK_PER_GROUP) {
        return MESH_STATUS_BUDGET_EXCEEDED;
    }
    *plan = (MeshCodePlan){
        .cost = {.work = meter == NULL ? 32 + DERIVATIVE_WORK_PER_GROUP * groups : 0},
        .code_bytes = sizeof(MeshFpInterval),
    };
    return MESH_STATUS_OK;
}

static MeshStatus compute_derivative(const MeshOperation *operation, const MeshCode *const *inputs,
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
    /* The product rule gives F'(0)/F(0) = sum count * slope / base.
     * Enclose each term and accumulation using outward-rounded intervals. */
    MeshFpInterval total = mesh_interval_point(0.0);
    for (size_t i = 0; i < groups; ++i) {
        MeshCalculusGroup group;
        MESH_CORE_WORK(meter, 1);
        MESH_CORE_COPY(meter, GROUP_BYTES);
        memcpy(&group.count, data, sizeof group.count);
        memcpy(&group.base, data + BASE_OFFSET, sizeof group.base);
        memcpy(&group.slope, data + SLOPE_OFFSET, sizeof group.slope);
        data += GROUP_BYTES;
        MESH_CORE_WORK(meter, 1);
        if (group.count == 0) {
            continue;
        }

        MeshFpInterval ratio, count, contribution;
        bool finite;
        MESH_CORE_TRY(mesh_interval_metered_divide(meter, mesh_interval_point(group.slope),
                                                  mesh_interval_point(group.base), &ratio));
        MESH_CORE_TRY(mesh_interval_metered_finite(meter, ratio, &finite));
        if (!finite) {
            return MESH_STATUS_ARITHMETIC_OVERFLOW;
        }
        MESH_CORE_TRY(mesh_interval_metered_count(meter, group.count, &count));
        MESH_CORE_TRY(mesh_interval_metered_multiply(meter, ratio, count, &contribution));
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

const MeshOperation mesh_calculus_log_derivative = {
    .input_formats = model_argument,
    .input_count = 1,
    .output_format = &derivative_format,
    .planning_work = 16,
    .plan = plan_derivative,
    .run = compute_derivative,
};

static MeshStatus calculus_plan_decode(const MeshDecoder *decoder, const MeshCode *code, const void *query,
                              MeshCost *cost)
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

static MeshStatus decode_derivative(const MeshDecoder *decoder, const MeshCode *code, const void *query,
                                    MeshBuffer answer, MeshBuffer scratch)
{
    const void *meter = mesh_core_callback_meter(decoder->parameters);
    (void)query;
    (void)scratch;
    MESH_CORE_COPY(meter, answer.size);
    memcpy(answer.data, mesh_code_data(code), answer.size);
    return MESH_STATUS_OK;
}

const MeshDecoder mesh_calculus_decode_derivative = {
    .input_format = &derivative_format,
    .answer_bytes = sizeof(MeshFpInterval),
    .planning_work = 8,
    .plan = calculus_plan_decode,
    .run = decode_derivative,
};
