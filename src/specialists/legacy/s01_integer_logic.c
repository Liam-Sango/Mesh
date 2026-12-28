/* S01 — modular affine pipeline. */
/* Compose x ↦ ax+b modulo 2^n or count where two maps agree. The legacy comparison takes bits as
 * a query. A modular pipeline stores its width. Composed coefficients must fit signed 64-bit
 * integers. Width-bound maps must have equal widths. */
/* A pipeline of p stages takes O(p) work. Comparison uses fixed-width differences and returns
 * symbolic counts. */

#include <mesh/families/integer_logic.h>
#include "core/execution.h"

#include <string.h>

const MeshFamily mesh_family_integer_logic = {
    .key = "integer_logic",
    .name = "Integer arithmetic and logic",
};

static const MeshFormat affine_format = {"signed integer affine map"};
static const MeshFormat agreement_format = {"power-of-two affine agreement profile"};
static const MeshFormat *const affine_pair[] = {&affine_format, &affine_format};

enum {
    AFFINE_BYTES = 2 * sizeof(int64_t),
    WORD_BITS = 64,
};

/* The width-independent profile stores the trailing-zero counts of the two
 * coefficient differences. WORD_BITS represents a zero difference. */
enum { PROFILE_SCALE_ZEROS, PROFILE_OFFSET_ZEROS, PROFILE_BYTES };

static void write_affine(MeshBuffer destination, MeshIntegerAffine affine)
{
    unsigned char *bytes = destination.data;
    memcpy(bytes, &affine.scale, sizeof affine.scale);
    memcpy(bytes + sizeof affine.scale, &affine.offset, sizeof affine.offset);
}

static MeshIntegerAffine read_affine(const MeshCode *code)
{
    const unsigned char *bytes = mesh_code_data(code);
    MeshIntegerAffine affine;
    memcpy(&affine.scale, bytes, sizeof affine.scale);
    memcpy(&affine.offset, bytes + sizeof affine.scale, sizeof affine.offset);
    return affine;
}

static MeshStatus plan_affine(const void *parameters, const void *input, MeshCodePlan *plan)
{
    parameters = mesh_core_callback_meter(parameters);
    MESH_CORE_WORK(parameters, 1);
    if (input == NULL) {
        return MESH_STATUS_INVALID_ARGUMENT;
    }
    *plan = (MeshCodePlan){.cost = {.work = AFFINE_BYTES}, .code_bytes = AFFINE_BYTES};
    return MESH_STATUS_OK;
}

static MeshStatus encode_affine(const void *parameters, const void *input, MeshBuffer output,
                                MeshBuffer scratch)
{
    parameters = mesh_core_callback_meter(parameters);
    (void)scratch;
    MESH_CORE_COPY(parameters, AFFINE_BYTES);
    write_affine(output, *(const MeshIntegerAffine *)input);
    return MESH_STATUS_OK;
}

const MeshEncoder mesh_integer_affine_encoder = {
    .output_format = &affine_format,
    .planning_work = 8,
    .plan = plan_affine,
    .run = encode_affine,
};

static MeshStatus magnitude(const void *meter, int64_t value, uint64_t *result)
{
    MESH_CORE_WORK(meter, 1);
    if (value < 0) {
        MESH_CORE_WORK(meter, 1);
        *result = UINT64_C(0) - (uint64_t)value;
    } else {
        *result = (uint64_t)value;
    }
    return MESH_STATUS_OK;
}

/* Work in unsigned magnitudes to preserve INT64_MIN and cancellation. A
 * product of magnitude >= 2^64 cannot be brought into range by an int64_t. */
static MeshStatus checked_multiply_add(const void *meter, int64_t left, int64_t right,
                                       int64_t offset, int64_t *result)
{
    uint64_t left_magnitude, right_magnitude, offset_magnitude;
    MESH_CORE_TRY(magnitude(meter, left, &left_magnitude));
    MESH_CORE_TRY(magnitude(meter, right, &right_magnitude));
    MESH_CORE_TRY(magnitude(meter, offset, &offset_magnitude));
    MESH_CORE_WORK(meter, 1);
    if (right_magnitude != 0) {
        MESH_CORE_WORK(meter, 2);
        if (left_magnitude > UINT64_MAX / right_magnitude) {
            return MESH_STATUS_ARITHMETIC_OVERFLOW;
        }
    }
    MESH_CORE_WORK(meter, 6);
    const uint64_t product = left_magnitude * right_magnitude;
    const bool offset_negative = offset < 0;
    bool result_negative = (left < 0) != (right < 0);
    uint64_t result_magnitude;
    if (result_negative == offset_negative) {
        MESH_CORE_WORK(meter, 2);
        if (offset_magnitude > UINT64_MAX - product) {
            return MESH_STATUS_ARITHMETIC_OVERFLOW;
        }
        MESH_CORE_WORK(meter, 1);
        result_magnitude = product + offset_magnitude;
    } else {
        MESH_CORE_WORK(meter, 2);
        if (product >= offset_magnitude) {
            result_magnitude = product - offset_magnitude;
        } else {
            result_magnitude = offset_magnitude - product;
            result_negative = offset_negative;
        }
    }
    MESH_CORE_WORK(meter, 2);
    if (result_magnitude > (uint64_t)INT64_MAX + (uint64_t)result_negative) {
        return MESH_STATUS_ARITHMETIC_OVERFLOW;
    }
    /* Subtract before converting so the magnitude of INT64_MIN fits the cast. */
    if (result_negative) {
        MESH_CORE_WORK(meter, 1);
        if (result_magnitude != 0) {
            MESH_CORE_WORK(meter, 3);
            *result = -(int64_t)(result_magnitude - 1) - 1;
            return MESH_STATUS_OK;
        }
    }
    *result = (int64_t)result_magnitude;
    return MESH_STATUS_OK;
}

static MeshStatus plan_compose(const MeshOperation *operation, const MeshCode *const *inputs,
                               MeshCodePlan *plan)
{
    const void *meter = mesh_core_callback_meter(operation->parameters);
    MESH_CORE_WORK(meter, 1);
    if (mesh_code_size(inputs[0]) != AFFINE_BYTES) {
        return MESH_STATUS_INVALID_ARGUMENT;
    }
    MESH_CORE_WORK(meter, 1);
    if (mesh_code_size(inputs[1]) != AFFINE_BYTES) {
        return MESH_STATUS_INVALID_ARGUMENT;
    }
    *plan = (MeshCodePlan){.cost = {.work = 96}, .code_bytes = AFFINE_BYTES};
    return MESH_STATUS_OK;
}

static MeshStatus compose(const MeshOperation *operation, const MeshCode *const *inputs, MeshBuffer output,
                          MeshBuffer scratch)
{
    const void *meter = mesh_core_callback_meter(operation->parameters);
    (void)scratch;
    MESH_CORE_COPY(meter, 2 * AFFINE_BYTES);
    const MeshIntegerAffine outer = read_affine(inputs[0]);
    const MeshIntegerAffine inner = read_affine(inputs[1]);
    MeshIntegerAffine combined;
    MESH_CORE_TRY(checked_multiply_add(meter, outer.scale, inner.scale, 0, &combined.scale));
    MESH_CORE_TRY(checked_multiply_add(meter, outer.scale, inner.offset, outer.offset, &combined.offset));
    MESH_CORE_COPY(meter, AFFINE_BYTES);
    write_affine(output, combined);
    return MESH_STATUS_OK;
}

const MeshOperation mesh_integer_affine_compose = {
    .input_formats = affine_pair,
    .input_count = 2,
    .output_format = &affine_format,
    .planning_work = 8,
    .plan = plan_compose,
    .run = compose,
};

static uint64_t difference_magnitude(int64_t left, int64_t right)
{
    /* In this order the unsigned subtraction yields the exact distance. */
    return left < right ? (uint64_t)right - (uint64_t)left : (uint64_t)left - (uint64_t)right;
}

static uint8_t trailing_zero_bits(uint64_t value)
{
    /* Count until the first set bit, using all 64 rounds for every value. */
    unsigned seen = 0;
    unsigned zeros = 0;
    for (unsigned i = 0; i < WORD_BITS; ++i) {
        seen |= (unsigned)(value & 1u);
        zeros += seen ^ 1u;
        value >>= 1;
    }
    return (uint8_t)zeros;
}

static MeshStatus plan_compare(const MeshOperation *operation, const MeshCode *const *inputs,
                               MeshCodePlan *plan)
{
    const void *meter = mesh_core_callback_meter(operation->parameters);
    MESH_CORE_WORK(meter, 1);
    if (mesh_code_size(inputs[0]) != AFFINE_BYTES) {
        return MESH_STATUS_INVALID_ARGUMENT;
    }
    MESH_CORE_WORK(meter, 1);
    if (mesh_code_size(inputs[1]) != AFFINE_BYTES) {
        return MESH_STATUS_INVALID_ARGUMENT;
    }
    *plan = (MeshCodePlan){.cost = {.work = 16 * WORD_BITS + 48}, .code_bytes = PROFILE_BYTES};
    return MESH_STATUS_OK;
}

static MeshStatus compare(const MeshOperation *operation, const MeshCode *const *inputs, MeshBuffer output,
                          MeshBuffer scratch)
{
    const void *meter = mesh_core_callback_meter(operation->parameters);
    (void)scratch;
    MESH_CORE_COPY(meter, 2 * AFFINE_BYTES);
    const MeshIntegerAffine left = read_affine(inputs[0]);
    const MeshIntegerAffine right = read_affine(inputs[1]);
    uint8_t *profile = output.data;
    /* Two comparisons and subtractions, plus two unconditional 64-round loops. */
    MESH_CORE_WORK(meter, 2 * (2 + 6 * WORD_BITS));
    MESH_CORE_COPY(meter, PROFILE_BYTES);
    profile[PROFILE_SCALE_ZEROS] = trailing_zero_bits(difference_magnitude(left.scale, right.scale));
    profile[PROFILE_OFFSET_ZEROS] = trailing_zero_bits(difference_magnitude(left.offset, right.offset));
    return MESH_STATUS_OK;
}

const MeshOperation mesh_integer_affine_compare = {
    .input_formats = affine_pair,
    .input_count = 2,
    .output_format = &agreement_format,
    .planning_work = 8,
    .plan = plan_compare,
    .run = compare,
};

static MeshStatus plan_agreement(const MeshDecoder *decoder, const MeshCode *code, const void *query,
                                 MeshCost *cost)
{
    const void *meter = mesh_core_callback_meter(decoder->parameters);
    MESH_CORE_WORK(meter, 1);
    if (query == NULL) {
        return MESH_STATUS_INVALID_ARGUMENT;
    }
    MESH_CORE_WORK(meter, 1);
    if (mesh_code_size(code) != PROFILE_BYTES) {
        return MESH_STATUS_INVALID_ARGUMENT;
    }
    *cost = (MeshCost){.work = 24 + sizeof(MeshIntegerAgreement)};
    return MESH_STATUS_OK;
}

static MeshStatus agreement(const MeshDecoder *decoder, const MeshCode *code, const void *query,
                            MeshBuffer answer, MeshBuffer scratch)
{
    const void *meter = mesh_core_callback_meter(decoder->parameters);
    (void)scratch;
    const uint8_t *profile = mesh_code_data(code);
    const uint64_t width = *(const uint64_t *)query;
    const uint64_t scale_zeros = profile[PROFILE_SCALE_ZEROS];
    const uint64_t offset_zeros = profile[PROFILE_OFFSET_ZEROS];
    /* The kernel exponent is the scale difference's valuation capped at width. */
    MESH_CORE_WORK(meter, 1);
    uint64_t kernel_exponent = width;
    if (scale_zeros != WORD_BITS) {
        MESH_CORE_WORK(meter, 1);
        kernel_exponent = scale_zeros < width ? scale_zeros : width;
    }
    MESH_CORE_WORK(meter, 1);
    bool has_agreement = offset_zeros == WORD_BITS;
    if (!has_agreement) {
        MESH_CORE_WORK(meter, 1);
        has_agreement = kernel_exponent <= offset_zeros;
    }
    MESH_CORE_WORK(meter, 1);
    bool has_counterexample = !has_agreement;
    if (!has_counterexample) {
        MESH_CORE_WORK(meter, 1);
        has_counterexample = kernel_exponent != width;
    }

    MeshIntegerAgreement *result = answer.data;
    MESH_CORE_COPY(meter, sizeof *result);
    memset(result, 0, sizeof *result);
    result->input_bits = width;
    result->agreement_exponent = has_agreement ? kernel_exponent : 0;
    result->has_agreement = has_agreement;
    result->has_counterexample = has_counterexample;
    /* Unequal offsets disagree at x = 0. Otherwise the scales differ at x = 1. */
    if (has_counterexample) {
        MESH_CORE_WORK(meter, 1);
        result->counterexample = offset_zeros == WORD_BITS;
        if (!result->counterexample) {
            MESH_CORE_WORK(meter, 1);
            result->counterexample = width <= offset_zeros;
        }
    }
    return MESH_STATUS_OK;
}

const MeshDecoder mesh_integer_agreement = {
    .input_format = &agreement_format,
    .answer_bytes = sizeof(MeshIntegerAgreement),
    .planning_work = 8,
    .plan = plan_agreement,
    .run = agreement,
};

MeshStatus mesh_integer_compile_pipeline(MeshExecution *execution, const MeshIntegerAffine *stages,
                                         size_t stage_count, MeshCode **code)
{
    MeshContext *meter = mesh_core_facade_context(execution);
    MESH_CORE_WORK(meter, 1);
    if (code == NULL || (stage_count != 0 && stages == NULL)) {
        return MESH_STATUS_INVALID_ARGUMENT;
    }
    const MeshIntegerAffine identity = {1, 0};
    MeshCode *current = NULL;
    MeshStatus status =
        mesh_encode(execution, &mesh_integer_affine_encoder, stage_count == 0 ? &identity : stages, &current);
    /* Fold stages in execution order, keeping only the compiled prefix. */
    for (size_t i = 1; i < stage_count && status == MESH_STATUS_OK; ++i) {
        MeshCode *outer = NULL;
        status = mesh_core_facade_charge(meter, 1);
        if (status == MESH_STATUS_OK) {
            status = mesh_encode(execution, &mesh_integer_affine_encoder, &stages[i], &outer);
        }
        if (status == MESH_STATUS_OK) {
            const MeshCode *const inputs[] = {outer, current};
            MeshCode *combined = NULL;
            status = mesh_apply(execution, &mesh_integer_affine_compose, inputs, 2, &combined);
            mesh_code_destroy(execution, current);
            current = combined;
        }
        mesh_code_destroy(execution, outer);
    }
    if (status == MESH_STATUS_OK) {
        *code = current;
    } else {
        mesh_code_destroy(execution, current);
    }
    return status;
}
