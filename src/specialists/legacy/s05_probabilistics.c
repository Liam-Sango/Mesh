/* S05 — independent parity probability. */
/* Enclose the probability of an odd number of successes across independent Bernoulli groups. Use
 * finite probabilities in [0,1] and independent trials. */
/* Binary powering processes at most 64 repeat-count bits per group. */

#include <mesh/families/probabilistics.h>

#include "core/interval.h"

#include <math.h>
#include <string.h>

const MeshFamily mesh_family_probabilistics = {
    .key = "probabilistics",
    .name = "Probability",
};

static const MeshFormat model_format = {"grouped Bernoulli probabilities"};
static const MeshFormat answer_format = {"odd parity probability enclosure"};
static const MeshFormat *const model_argument[] = {&model_format};

enum {
    GROUP_BYTES = sizeof(uint64_t) + sizeof(double),
    PACK_WORK_PER_GROUP = 40,
    PARITY_WORK_PER_GROUP = 16384,
};

static MeshStatus probabilistics_plan_model(const void *parameters, const void *input, MeshCodePlan *plan)
{
    (void)parameters;
    if (input == NULL) {
        return MESH_STATUS_INVALID_ARGUMENT;
    }
    const MeshProbabilityModel *model = input;
    if (model->group_count != 0 && model->groups == NULL) {
        return MESH_STATUS_INVALID_ARGUMENT;
    }
    if (model->group_count > SIZE_MAX / GROUP_BYTES ||
        model->group_count > (SIZE_MAX - 1) / PACK_WORK_PER_GROUP) {
        return MESH_STATUS_BUDGET_EXCEEDED;
    }
    *plan = (MeshCodePlan){
        .cost = {.work = 1 + PACK_WORK_PER_GROUP * model->group_count},
        .code_bytes = GROUP_BYTES * model->group_count,
    };
    return MESH_STATUS_OK;
}

static MeshStatus probabilistics_encode_model(const void *parameters, const void *input, MeshBuffer output,
                               MeshBuffer scratch)
{
    (void)parameters;
    (void)scratch;
    if (!mesh_interval_supports_rounding()) {
        return MESH_STATUS_UNSUPPORTED_ENVIRONMENT;
    }
    const MeshProbabilityModel *model = input;
    unsigned char *data = output.data;
    for (size_t i = 0; i < model->group_count; ++i) {
        const MeshProbabilityGroup *group = &model->groups[i];
        if (!isfinite(group->probability) || group->probability < 0.0 || group->probability > 1.0) {
            return MESH_STATUS_INVALID_ARGUMENT;
        }
        memcpy(data, &group->count, sizeof group->count);
        memcpy(data + sizeof group->count, &group->probability, sizeof group->probability);
        data += GROUP_BYTES;
    }
    return MESH_STATUS_OK;
}

const MeshEncoder mesh_probability_encoder = {
    .output_format = &model_format,
    .planning_work = 16,
    .plan = probabilistics_plan_model,
    .run = probabilistics_encode_model,
};

static MeshStatus plan_parity(const MeshOperation *operation, const MeshCode *const *inputs,
                              MeshCodePlan *plan)
{
    (void)operation;
    const size_t bytes = mesh_code_size(inputs[0]);
    if (bytes % GROUP_BYTES != 0) {
        return MESH_STATUS_INVALID_ARGUMENT;
    }
    const size_t groups = bytes / GROUP_BYTES;
    if (groups > (SIZE_MAX - 32) / PARITY_WORK_PER_GROUP) {
        return MESH_STATUS_BUDGET_EXCEEDED;
    }
    *plan = (MeshCodePlan){
        .cost = {.work = 32 + PARITY_WORK_PER_GROUP * groups},
        .code_bytes = sizeof(MeshFpInterval),
    };
    return MESH_STATUS_OK;
}

static MeshFpInterval complement(MeshFpInterval value)
{
    return (MeshFpInterval){
        fmax(0.0, nextafter(1.0 - value.upper, -INFINITY)),
        fmin(1.0, nextafter(1.0 - value.lower, INFINITY)),
    };
}

static MeshFpInterval combine_points(double x, double y)
{
    const MeshFpInterval left = mesh_interval_point(x);
    const MeshFpInterval right = mesh_interval_point(y);
    return mesh_interval_add(mesh_interval_multiply_nonnegative(left, complement(right)),
                             mesh_interval_multiply_nonnegative(right, complement(left)));
}

/* On [0, 1/2]^2, P(exactly one) = x(1-y) + y(1-x) is monotone in both
 * arguments. Its two nonnegative terms preserve small probabilities. */
static MeshFpInterval combine(MeshFpInterval x, MeshFpInterval y)
{
    if (x.upper == 0.0) {
        return y;
    }
    if (y.upper == 0.0) {
        return x;
    }
    if ((x.lower == 0.5 && x.upper == 0.5) || (y.lower == 0.5 && y.upper == 0.5)) {
        return mesh_interval_point(0.5);
    }

    const MeshFpInterval lower = combine_points(x.lower, y.lower);
    const MeshFpInterval upper = combine_points(x.upper, y.upper);
    return (MeshFpInterval){fmax(0.0, lower.lower), fmin(0.5, upper.upper)};
}

static MeshStatus parity(const MeshOperation *operation, const MeshCode *const *inputs, MeshBuffer output,
                         MeshBuffer scratch)
{
    (void)operation;
    (void)scratch;
    if (!mesh_interval_supports_rounding()) {
        return MESH_STATUS_UNSUPPORTED_ENVIRONMENT;
    }
    const unsigned char *data = mesh_code_data(inputs[0]);
    const size_t groups = mesh_code_size(inputs[0]) / GROUP_BYTES;
    MeshFpInterval odd_probability = mesh_interval_point(0.0);
    bool flip = false;
    bool single_trial = false;
    double single_probability = 0.0;
    for (size_t i = 0; i < groups; ++i) {
        uint64_t count;
        double p;
        memcpy(&count, data, sizeof count);
        memcpy(&p, data + sizeof count, sizeof p);
        data += GROUP_BYTES;
        if (groups == 1 && count == 1) {
            single_trial = true;
            single_probability = p;
        }
        /* Sterbenz's lemma makes 1-p exact when p >= 1/2. Replacing each
         * trial by its complement flips total parity for odd group counts. */
        if (p > 0.5 && (count & 1u) != 0) {
            flip = !flip;
        }
        const double q = p > 0.5 ? 1.0 - p : p;
        MeshFpInterval base = mesh_interval_point(q);
        MeshFpInterval power = mesh_interval_point(0.0);
        for (unsigned bit = 0; bit < 64; ++bit) {
            const MeshFpInterval candidate = combine(power, base);
            if (((count >> bit) & 1u) != 0) {
                power = candidate;
            }
            base = combine(base, base);
        }
        odd_probability = combine(odd_probability, power);
    }
    MeshFpInterval result = odd_probability;
    if (flip) {
        if (odd_probability.lower == odd_probability.upper &&
            (odd_probability.lower == 0.0 || odd_probability.lower == 0.5)) {
            result = mesh_interval_point(1.0 - odd_probability.lower);
        } else {
            result = complement(odd_probability);
        }
    }
    if (single_trial) {
        result = mesh_interval_point(single_probability);
    }
    MeshFpInterval *answer = output.data;
    memset(answer, 0, sizeof *answer);
    answer->lower = result.lower;
    answer->upper = result.upper;
    return MESH_STATUS_OK;
}

const MeshOperation mesh_probability_parity = {
    .input_formats = model_argument,
    .input_count = 1,
    .output_format = &answer_format,
    .planning_work = 16,
    .plan = plan_parity,
    .run = parity,
};

static MeshStatus probabilistics_plan_decode(const MeshDecoder *decoder, const MeshCode *code,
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

static MeshStatus decode(const MeshDecoder *decoder, const MeshCode *code, const void *query,
                         MeshBuffer answer, MeshBuffer scratch)
{
    (void)decoder;
    (void)query;
    (void)scratch;
    memcpy(answer.data, mesh_code_data(code), sizeof(MeshFpInterval));
    return MESH_STATUS_OK;
}

const MeshDecoder mesh_probability_decode = {
    .input_format = &answer_format,
    .answer_bytes = sizeof(MeshFpInterval),
    .planning_work = 8,
    .plan = probabilistics_plan_decode,
    .run = decode,
};
