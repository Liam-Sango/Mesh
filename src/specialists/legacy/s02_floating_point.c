/* S02 — grouped bernoulli moments. */
/* Compute the mean and variance of a bias plus independent weighted Bernoulli trials. Supply
 * finite weights and bias, probabilities in [0,1] and independent trials. The floating-point
 * environment must support outward bounds. */
/* O(g) interval operations for g groups, independent of their repeat counts. */

#include <mesh/families/floating_point.h>

#include "core/interval.h"
#include "core/execution.h"

#include <math.h>
#include <string.h>

const MeshFamily mesh_family_floating_point = {
    .key = "floating_point",
    .name = "Floating-point arithmetic",
};

static const MeshFormat model_format = {"grouped binary64 Bernoulli sum"};
static const MeshFormat moments_format = {"binary64 moment enclosures"};
static const MeshFormat *const model_argument[] = {&model_format};

enum {
    BIAS_BYTES = sizeof(double),
    WEIGHT_OFFSET = sizeof(uint64_t),
    PROBABILITY_OFFSET = WEIGHT_OFFSET + sizeof(double),
    GROUP_BYTES = PROBABILITY_OFFSET + sizeof(double),
    PACK_WORK_PER_GROUP = 56,
    REDUCE_WORK_PER_GROUP = 256,
};

static MeshStatus floating_point_plan_model(const void *parameters, const void *input, MeshCodePlan *plan)
{
    parameters = mesh_core_callback_meter(parameters);
    MESH_CORE_WORK(parameters, 1);
    if (input == NULL) {
        return MESH_STATUS_INVALID_ARGUMENT;
    }
    const MeshFpModel *model = input;
    MESH_CORE_WORK(parameters, 1);
    if (model->group_count != 0) {
        MESH_CORE_WORK(parameters, 1);
        if (model->groups == NULL) {
            return MESH_STATUS_INVALID_ARGUMENT;
        }
    }
    MESH_CORE_WORK(parameters, 1);
    if (model->group_count > (SIZE_MAX - BIAS_BYTES) / GROUP_BYTES) {
        return MESH_STATUS_BUDGET_EXCEEDED;
    }
    if (parameters == NULL && model->group_count > (SIZE_MAX - BIAS_BYTES) / PACK_WORK_PER_GROUP) {
        return MESH_STATUS_BUDGET_EXCEEDED;
    }
    MESH_CORE_WORK(parameters, 2);
    *plan = (MeshCodePlan){
        .cost = {.work = parameters == NULL ? BIAS_BYTES + PACK_WORK_PER_GROUP * model->group_count : 0},
        .code_bytes = BIAS_BYTES + GROUP_BYTES * model->group_count,
    };
    return MESH_STATUS_OK;
}

static MeshStatus floating_point_encode_model(const void *parameters, const void *input, MeshBuffer output,
                               MeshBuffer scratch)
{
    parameters = mesh_core_callback_meter(parameters);
    (void)scratch;
    bool rounding;
    MESH_CORE_TRY(mesh_interval_metered_support(parameters, &rounding));
    if (!rounding) {
        return MESH_STATUS_UNSUPPORTED_ENVIRONMENT;
    }
    const MeshFpModel *model = input;
    MESH_CORE_WORK(parameters, 1);
    if (!isfinite(model->bias)) {
        return MESH_STATUS_INVALID_ARGUMENT;
    }

    unsigned char *data = output.data;
    MESH_CORE_COPY(parameters, BIAS_BYTES);
    memcpy(data, &model->bias, BIAS_BYTES);
    data += BIAS_BYTES;
    for (size_t i = 0; i < model->group_count; ++i) {
        MESH_CORE_WORK(parameters, 2);
        const MeshFpGroup *group = &model->groups[i];
        if (!isfinite(group->weight)) {
            return MESH_STATUS_INVALID_ARGUMENT;
        }
        MESH_CORE_WORK(parameters, 1);
        if (!isfinite(group->probability)) {
            return MESH_STATUS_INVALID_ARGUMENT;
        }
        MESH_CORE_WORK(parameters, 1);
        if (group->probability < 0.0) {
            return MESH_STATUS_INVALID_ARGUMENT;
        }
        MESH_CORE_WORK(parameters, 1);
        if (group->probability > 1.0) {
            return MESH_STATUS_INVALID_ARGUMENT;
        }
        MESH_CORE_COPY(parameters, GROUP_BYTES);
        memcpy(data, &group->count, sizeof group->count);
        memcpy(data + WEIGHT_OFFSET, &group->weight, sizeof group->weight);
        memcpy(data + PROBABILITY_OFFSET, &group->probability, sizeof group->probability);
        data += GROUP_BYTES;
    }
    return MESH_STATUS_OK;
}

const MeshEncoder mesh_fp_model_encoder = {
    .output_format = &model_format,
    .planning_work = 16,
    .plan = floating_point_plan_model,
    .run = floating_point_encode_model,
};

static MeshStatus complement(const void *meter, double probability, MeshFpInterval *result)
{
    MESH_CORE_WORK(meter, 2);
    const double rounded = 1.0 - probability;
    if (probability == 0.0) {
        *result = mesh_interval_point(rounded);
        return MESH_STATUS_OK;
    }
    MESH_CORE_WORK(meter, 1);
    if (probability == 1.0) {
        *result = mesh_interval_point(rounded);
        return MESH_STATUS_OK;
    }
    MESH_CORE_WORK(meter, 4);
    *result = (MeshFpInterval){
        fmax(0.0, nextafter(rounded, -INFINITY)),
        fmin(1.0, nextafter(rounded, INFINITY)),
    };
    return MESH_STATUS_OK;
}

static MeshStatus plan_moments(const MeshOperation *operation, const MeshCode *const *inputs,
                               MeshCodePlan *plan)
{
    const void *meter = mesh_core_callback_meter(operation->parameters);
    const size_t bytes = mesh_code_size(inputs[0]);
    MESH_CORE_WORK(meter, 1);
    if (bytes < BIAS_BYTES) {
        return MESH_STATUS_INVALID_ARGUMENT;
    }
    MESH_CORE_WORK(meter, 3);
    if ((bytes - BIAS_BYTES) % GROUP_BYTES != 0) {
        return MESH_STATUS_INVALID_ARGUMENT;
    }
    MESH_CORE_WORK(meter, 2);
    const size_t groups = (bytes - BIAS_BYTES) / GROUP_BYTES;
    if (meter == NULL && groups > (SIZE_MAX - 32) / REDUCE_WORK_PER_GROUP) {
        return MESH_STATUS_BUDGET_EXCEEDED;
    }
    *plan = (MeshCodePlan){
        .cost = {.work = meter == NULL ? 32 + REDUCE_WORK_PER_GROUP * groups : 0},
        .code_bytes = sizeof(MeshFpMoments),
    };
    return MESH_STATUS_OK;
}

static MeshStatus compute_moments(const MeshOperation *operation, const MeshCode *const *inputs,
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
    MESH_CORE_WORK(meter, 2);
    const size_t groups = (mesh_code_size(inputs[0]) - BIAS_BYTES) / GROUP_BYTES;
    double bias;
    MESH_CORE_COPY(meter, BIAS_BYTES);
    memcpy(&bias, data, BIAS_BYTES);
    data += BIAS_BYTES;
    MeshFpInterval mean = mesh_interval_point(bias);
    MeshFpInterval variance = mesh_interval_point(0.0);

    for (size_t i = 0; i < groups; ++i) {
        MeshFpGroup group;
        MESH_CORE_WORK(meter, 1);
        MESH_CORE_COPY(meter, GROUP_BYTES);
        memcpy(&group.count, data, sizeof group.count);
        memcpy(&group.weight, data + WEIGHT_OFFSET, sizeof group.weight);
        memcpy(&group.probability, data + PROBABILITY_OFFSET, sizeof group.probability);
        data += GROUP_BYTES;

        /* Group mean is m*p*w. Group variance is (m*p*|w|)*(1-p)*|w|.
         * Apply probabilities before multiplying the weighted factors. */
        MESH_CORE_WORK(meter, 1);
        const MeshFpInterval weight = mesh_interval_point(fabs(group.weight));
        MeshFpInterval success, count, magnitude, contribution, miss, failure, group_variance;
        MESH_CORE_TRY(mesh_interval_metered_nonnegative(meter, weight,
                                                       mesh_interval_point(group.probability), &success));
        MESH_CORE_TRY(mesh_interval_metered_count(meter, group.count, &count));
        MESH_CORE_TRY(mesh_interval_metered_nonnegative(meter, count, success, &magnitude));
        bool finite;
        MESH_CORE_TRY(mesh_interval_metered_finite(meter, magnitude, &finite));
        if (!finite) {
            return MESH_STATUS_ARITHMETIC_OVERFLOW;
        }
        MESH_CORE_WORK(meter, 1);
        contribution = magnitude;
        if (group.weight < 0.0) {
            MESH_CORE_WORK(meter, 2);
            contribution = (MeshFpInterval){ -magnitude.upper, -magnitude.lower };
        }
        MESH_CORE_TRY(mesh_interval_metered_add(meter, mean, contribution, &mean));

        MESH_CORE_TRY(complement(meter, group.probability, &miss));
        MESH_CORE_TRY(mesh_interval_metered_nonnegative(meter, weight, miss, &failure));
        MESH_CORE_TRY(mesh_interval_metered_nonnegative(meter, magnitude, failure, &group_variance));
        MESH_CORE_TRY(mesh_interval_metered_add(meter, variance, group_variance, &variance));
        MESH_CORE_TRY(mesh_interval_metered_finite(meter, mean, &finite));
        if (finite) {
            MESH_CORE_TRY(mesh_interval_metered_finite(meter, variance, &finite));
        }
        if (!finite) {
            return MESH_STATUS_ARITHMETIC_OVERFLOW;
        }
    }

    MeshFpMoments *result = output.data;
    MESH_CORE_COPY(meter, sizeof *result);
    memset(result, 0, sizeof *result);
    result->mean.lower = mean.lower;
    result->mean.upper = mean.upper;
    MESH_CORE_WORK(meter, 1);
    result->variance.lower = fmax(0.0, variance.lower);
    result->variance.upper = variance.upper;
    return MESH_STATUS_OK;
}

const MeshOperation mesh_fp_compute_moments = {
    .input_formats = model_argument,
    .input_count = 1,
    .output_format = &moments_format,
    .planning_work = 16,
    .plan = plan_moments,
    .run = compute_moments,
};

static MeshStatus floating_point_plan_decode(const MeshDecoder *decoder, const MeshCode *code,
                                             const void *query, MeshCost *cost)
{
    const void *meter = mesh_core_callback_meter(decoder->parameters);
    (void)query;
    MESH_CORE_WORK(meter, 1);
    if (mesh_code_size(code) != sizeof(MeshFpMoments)) {
        return MESH_STATUS_INVALID_ARGUMENT;
    }
    *cost = (MeshCost){.work = sizeof(MeshFpMoments)};
    return MESH_STATUS_OK;
}

static MeshStatus decode_moments(const MeshDecoder *decoder, const MeshCode *code, const void *query,
                                 MeshBuffer answer, MeshBuffer scratch)
{
    const void *meter = mesh_core_callback_meter(decoder->parameters);
    (void)query;
    (void)scratch;
    MESH_CORE_COPY(meter, answer.size);
    memcpy(answer.data, mesh_code_data(code), answer.size);
    return MESH_STATUS_OK;
}

const MeshDecoder mesh_fp_decode_moments = {
    .input_format = &moments_format,
    .answer_bytes = sizeof(MeshFpMoments),
    .planning_work = 8,
    .plan = floating_point_plan_decode,
    .run = decode_moments,
};
