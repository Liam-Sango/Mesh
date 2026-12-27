/* S02 — grouped bernoulli moments. */
/* Compute the mean and variance of a bias plus independent weighted Bernoulli trials. Supply
 * finite weights and bias, probabilities in [0,1] and independent trials. The floating-point
 * environment must support outward bounds. */
/* O(g) interval operations for g groups, independent of their repeat counts. */

#include <mesh/families/floating_point.h>

#include "core/interval.h"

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
    (void)parameters;
    if (input == NULL) {
        return MESH_STATUS_INVALID_ARGUMENT;
    }
    const MeshFpModel *model = input;
    if (model->group_count != 0 && model->groups == NULL) {
        return MESH_STATUS_INVALID_ARGUMENT;
    }
    if (model->group_count > (SIZE_MAX - BIAS_BYTES) / PACK_WORK_PER_GROUP) {
        return MESH_STATUS_BUDGET_EXCEEDED;
    }
    *plan = (MeshCodePlan){
        .cost = {.work = BIAS_BYTES + PACK_WORK_PER_GROUP * model->group_count},
        .code_bytes = BIAS_BYTES + GROUP_BYTES * model->group_count,
    };
    return MESH_STATUS_OK;
}

static MeshStatus floating_point_encode_model(const void *parameters, const void *input, MeshBuffer output,
                               MeshBuffer scratch)
{
    (void)parameters;
    (void)scratch;
    if (!mesh_interval_supports_rounding()) {
        return MESH_STATUS_UNSUPPORTED_ENVIRONMENT;
    }
    const MeshFpModel *model = input;
    if (!isfinite(model->bias)) {
        return MESH_STATUS_INVALID_ARGUMENT;
    }

    unsigned char *data = output.data;
    memcpy(data, &model->bias, BIAS_BYTES);
    data += BIAS_BYTES;
    for (size_t i = 0; i < model->group_count; ++i) {
        const MeshFpGroup *group = &model->groups[i];
        if (!isfinite(group->weight) || !isfinite(group->probability) || group->probability < 0.0 ||
            group->probability > 1.0) {
            return MESH_STATUS_INVALID_ARGUMENT;
        }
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

static MeshFpInterval complement(double probability)
{
    const double rounded = 1.0 - probability;
    if (probability == 0.0 || probability == 1.0) {
        return mesh_interval_point(rounded);
    }
    return (MeshFpInterval){
        fmax(0.0, nextafter(rounded, -INFINITY)),
        fmin(1.0, nextafter(rounded, INFINITY)),
    };
}

static MeshStatus plan_moments(const MeshOperation *operation, const MeshCode *const *inputs,
                               MeshCodePlan *plan)
{
    (void)operation;
    const size_t bytes = mesh_code_size(inputs[0]);
    if (bytes < BIAS_BYTES || (bytes - BIAS_BYTES) % GROUP_BYTES != 0) {
        return MESH_STATUS_INVALID_ARGUMENT;
    }
    const size_t groups = (bytes - BIAS_BYTES) / GROUP_BYTES;
    if (groups > (SIZE_MAX - 32) / REDUCE_WORK_PER_GROUP) {
        return MESH_STATUS_BUDGET_EXCEEDED;
    }
    *plan = (MeshCodePlan){
        .cost = {.work = 32 + REDUCE_WORK_PER_GROUP * groups},
        .code_bytes = sizeof(MeshFpMoments),
    };
    return MESH_STATUS_OK;
}

static MeshStatus compute_moments(const MeshOperation *operation, const MeshCode *const *inputs,
                                  MeshBuffer output, MeshBuffer scratch)
{
    (void)operation;
    (void)scratch;
    if (!mesh_interval_supports_rounding()) {
        return MESH_STATUS_UNSUPPORTED_ENVIRONMENT;
    }
    const unsigned char *data = mesh_code_data(inputs[0]);
    const size_t groups = (mesh_code_size(inputs[0]) - BIAS_BYTES) / GROUP_BYTES;
    double bias;
    memcpy(&bias, data, BIAS_BYTES);
    data += BIAS_BYTES;
    MeshFpInterval mean = mesh_interval_point(bias);
    MeshFpInterval variance = mesh_interval_point(0.0);

    for (size_t i = 0; i < groups; ++i) {
        MeshFpGroup group;
        memcpy(&group.count, data, sizeof group.count);
        memcpy(&group.weight, data + WEIGHT_OFFSET, sizeof group.weight);
        memcpy(&group.probability, data + PROBABILITY_OFFSET, sizeof group.probability);
        data += GROUP_BYTES;

        /* Group mean is m*p*w. Group variance is (m*p*|w|)*(1-p)*|w|.
         * Apply probabilities before multiplying the weighted factors. */
        const MeshFpInterval weight = mesh_interval_point(fabs(group.weight));
        const MeshFpInterval success =
            mesh_interval_multiply_nonnegative(weight, mesh_interval_point(group.probability));
        const MeshFpInterval magnitude =
            mesh_interval_multiply_nonnegative(mesh_interval_from_count(group.count), success);
        if (!mesh_interval_is_finite(magnitude)) {
            return MESH_STATUS_ARITHMETIC_OVERFLOW;
        }
        const MeshFpInterval contribution =
            group.weight < 0.0 ? (MeshFpInterval){-magnitude.upper, -magnitude.lower} : magnitude;
        mean = mesh_interval_add(mean, contribution);

        const MeshFpInterval failure =
            mesh_interval_multiply_nonnegative(weight, complement(group.probability));
        const MeshFpInterval group_variance = mesh_interval_multiply_nonnegative(magnitude, failure);
        variance = mesh_interval_add(variance, group_variance);
        if (!mesh_interval_is_finite(mean) || !mesh_interval_is_finite(variance)) {
            return MESH_STATUS_ARITHMETIC_OVERFLOW;
        }
    }

    MeshFpMoments *result = output.data;
    memset(result, 0, sizeof *result);
    result->mean.lower = mean.lower;
    result->mean.upper = mean.upper;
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
    (void)decoder;
    (void)query;
    if (mesh_code_size(code) != sizeof(MeshFpMoments)) {
        return MESH_STATUS_INVALID_ARGUMENT;
    }
    *cost = (MeshCost){.work = sizeof(MeshFpMoments)};
    return MESH_STATUS_OK;
}

static MeshStatus decode_moments(const MeshDecoder *decoder, const MeshCode *code, const void *query,
                                 MeshBuffer answer, MeshBuffer scratch)
{
    (void)decoder;
    (void)query;
    (void)scratch;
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
