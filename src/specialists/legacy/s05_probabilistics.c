/* S05 — independent parity probability. */
/* Enclose the probability of an odd number of successes across independent Bernoulli groups. Use
 * finite probabilities in [0,1] and independent trials. */
/* Binary powering processes at most 64 repeat-count bits per group. */

#include <mesh/families/probabilistics.h>

#include "core/interval.h"
#include "core/execution.h"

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
    parameters = mesh_core_callback_meter(parameters);
    MESH_CORE_WORK(parameters, 1);
    if (input == NULL) {
        return MESH_STATUS_INVALID_ARGUMENT;
    }
    const MeshProbabilityModel *model = input;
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
    if (parameters == NULL && model->group_count > (SIZE_MAX - 1) / PACK_WORK_PER_GROUP) {
        return MESH_STATUS_BUDGET_EXCEEDED;
    }
    MESH_CORE_WORK(parameters, 1);
    *plan = (MeshCodePlan){
        .cost = {.work = parameters == NULL ? 1 + PACK_WORK_PER_GROUP * model->group_count : 0},
        .code_bytes = GROUP_BYTES * model->group_count,
    };
    return MESH_STATUS_OK;
}

static MeshStatus probabilistics_encode_model(const void *parameters, const void *input, MeshBuffer output,
                               MeshBuffer scratch)
{
    parameters = mesh_core_callback_meter(parameters);
    (void)scratch;
    bool rounding;
    MESH_CORE_TRY(mesh_interval_metered_support(parameters, &rounding));
    if (!rounding) {
        return MESH_STATUS_UNSUPPORTED_ENVIRONMENT;
    }
    const MeshProbabilityModel *model = input;
    unsigned char *data = output.data;
    for (size_t i = 0; i < model->group_count; ++i) {
        MESH_CORE_WORK(parameters, 2);
        const MeshProbabilityGroup *group = &model->groups[i];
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
    const void *meter = mesh_core_callback_meter(operation->parameters);
    const size_t bytes = mesh_code_size(inputs[0]);
    MESH_CORE_WORK(meter, 2);
    if (bytes % GROUP_BYTES != 0) {
        return MESH_STATUS_INVALID_ARGUMENT;
    }
    MESH_CORE_WORK(meter, 1);
    const size_t groups = bytes / GROUP_BYTES;
    if (meter == NULL && groups > (SIZE_MAX - 32) / PARITY_WORK_PER_GROUP) {
        return MESH_STATUS_BUDGET_EXCEEDED;
    }
    *plan = (MeshCodePlan){
        .cost = {.work = meter == NULL ? 32 + PARITY_WORK_PER_GROUP * groups : 0},
        .code_bytes = sizeof(MeshFpInterval),
    };
    return MESH_STATUS_OK;
}

static MeshStatus complement(const void *meter, MeshFpInterval value, MeshFpInterval *result)
{
    MESH_CORE_WORK(meter, 6);
    *result = (MeshFpInterval){
        fmax(0.0, nextafter(1.0 - value.upper, -INFINITY)),
        fmin(1.0, nextafter(1.0 - value.lower, INFINITY)),
    };
    return MESH_STATUS_OK;
}

static MeshStatus combine_points(const void *meter, double x, double y, MeshFpInterval *result)
{
    const MeshFpInterval left = mesh_interval_point(x);
    const MeshFpInterval right = mesh_interval_point(y);
    MeshFpInterval complement_right, complement_left, first, second;
    MESH_CORE_TRY(complement(meter, right, &complement_right));
    MESH_CORE_TRY(mesh_interval_metered_nonnegative(meter, left, complement_right, &first));
    MESH_CORE_TRY(complement(meter, left, &complement_left));
    MESH_CORE_TRY(mesh_interval_metered_nonnegative(meter, right, complement_left, &second));
    return mesh_interval_metered_add(meter, first, second, result);
}

/* On [0, 1/2]^2, P(exactly one) = x(1-y) + y(1-x) is monotone in both
 * arguments. Its two nonnegative terms preserve small probabilities. */
static MeshStatus combine(const void *meter, MeshFpInterval x, MeshFpInterval y, MeshFpInterval *result)
{
    MESH_CORE_WORK(meter, 1);
    if (x.upper == 0.0) {
        *result = y;
        return MESH_STATUS_OK;
    }
    MESH_CORE_WORK(meter, 1);
    if (y.upper == 0.0) {
        *result = x;
        return MESH_STATUS_OK;
    }
    MESH_CORE_WORK(meter, 1);
    bool half = false;
    if (x.lower == 0.5) {
        MESH_CORE_WORK(meter, 1);
        half = x.upper == 0.5;
    }
    if (!half) {
        MESH_CORE_WORK(meter, 1);
        if (y.lower == 0.5) {
            MESH_CORE_WORK(meter, 1);
            half = y.upper == 0.5;
        }
    }
    if (half) {
        *result = mesh_interval_point(0.5);
        return MESH_STATUS_OK;
    }

    MeshFpInterval lower, upper;
    MESH_CORE_TRY(combine_points(meter, x.lower, y.lower, &lower));
    MESH_CORE_TRY(combine_points(meter, x.upper, y.upper, &upper));
    MESH_CORE_WORK(meter, 2);
    *result = (MeshFpInterval){fmax(0.0, lower.lower), fmin(0.5, upper.upper)};
    return MESH_STATUS_OK;
}

/* Independent groups combine by XOR. If their odd probabilities are
 * p and q, the combined probability is p(1-q) + (1-p)q. Start from the
 * even identity and accumulate the requested number of copies by squaring. */
static MeshStatus parity(const MeshOperation *operation, const MeshCode *const *inputs, MeshBuffer output,
                         MeshBuffer scratch)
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
    MeshFpInterval odd_probability = mesh_interval_point(0.0);
    bool flip = false;
    bool single_trial = false;
    double single_probability = 0.0;
    for (size_t i = 0; i < groups; ++i) {
        uint64_t count;
        double p;
        MESH_CORE_WORK(meter, 1);
        MESH_CORE_COPY(meter, GROUP_BYTES);
        memcpy(&count, data, sizeof count);
        memcpy(&p, data + sizeof count, sizeof p);
        data += GROUP_BYTES;
        MESH_CORE_WORK(meter, 1);
        if (groups == 1) {
            MESH_CORE_WORK(meter, 1);
            if (count == 1) {
                single_trial = true;
                single_probability = p;
            }
        }
        /* Sterbenz's lemma makes 1-p exact when p >= 1/2. Replacing each
         * trial by its complement flips total parity for odd group counts. */
        MESH_CORE_WORK(meter, 1);
        const bool reflected = p > 0.5;
        double q = p;
        if (reflected) {
            MESH_CORE_WORK(meter, 3);
            q = 1.0 - p;
            if ((count & 1u) != 0) {
                MESH_CORE_WORK(meter, 1);
                flip = !flip;
            }
        }
        MeshFpInterval base = mesh_interval_point(q);
        MeshFpInterval power = mesh_interval_point(0.0);
        for (unsigned bit = 0; bit < 64; ++bit) {
            MeshFpInterval candidate;
            MESH_CORE_WORK(meter, 1);
            MESH_CORE_TRY(combine(meter, power, base, &candidate));
            MESH_CORE_WORK(meter, 3);
            if (((count >> bit) & 1u) != 0) {
                power = candidate;
            }
            MESH_CORE_TRY(combine(meter, base, base, &base));
        }
        MESH_CORE_TRY(combine(meter, odd_probability, power, &odd_probability));
    }
    MeshFpInterval result = odd_probability;
    if (flip) {
        bool exact = false;
        MESH_CORE_WORK(meter, 1);
        if (odd_probability.lower == odd_probability.upper) {
            MESH_CORE_WORK(meter, 1);
            exact = odd_probability.lower == 0.0;
            if (!exact) {
                MESH_CORE_WORK(meter, 1);
                exact = odd_probability.lower == 0.5;
            }
        }
        if (exact) {
            MESH_CORE_WORK(meter, 1);
            result = mesh_interval_point(1.0 - odd_probability.lower);
        } else {
            MESH_CORE_TRY(complement(meter, odd_probability, &result));
        }
    }
    if (single_trial) {
        result = mesh_interval_point(single_probability);
    }
    MeshFpInterval *answer = output.data;
    MESH_CORE_COPY(meter, sizeof *answer);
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
    const void *meter = mesh_core_callback_meter(decoder->parameters);
    (void)query;
    MESH_CORE_WORK(meter, 1);
    if (mesh_code_size(code) != sizeof(MeshFpInterval)) {
        return MESH_STATUS_INVALID_ARGUMENT;
    }
    *cost = (MeshCost){.work = sizeof(MeshFpInterval)};
    return MESH_STATUS_OK;
}

static MeshStatus decode(const MeshDecoder *decoder, const MeshCode *code, const void *query,
                         MeshBuffer answer, MeshBuffer scratch)
{
    const void *meter = mesh_core_callback_meter(decoder->parameters);
    (void)query;
    (void)scratch;
    MESH_CORE_COPY(meter, answer.size);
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
