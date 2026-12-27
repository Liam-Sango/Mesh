#include <mesh/families/floating_point.h>

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <fenv.h>
#include <float.h>
#include <math.h>
#include <stdio.h>

static MeshStatus evaluate(MeshExecution *execution, const MeshFpModel *model, MeshFpMoments *answer)
{
    MeshCode *encoded = NULL;
    MeshCode *moments = NULL;
    MeshStatus status = mesh_encode(execution, &mesh_fp_model_encoder, model, &encoded);
    if (status == MESH_STATUS_OK) {
        const MeshCode *const inputs[] = { encoded };
        status = mesh_apply(execution, &mesh_fp_compute_moments, inputs, 1, &moments);
    }
    if (status == MESH_STATUS_OK) {
        status = mesh_decode(execution, &mesh_fp_decode_moments, moments, NULL, answer);
    }
    mesh_code_destroy(execution, moments);
    mesh_code_destroy(execution, encoded);
    return status;
}

/* The reference expands each group into individual choices. Probabilities,
 * weights, and bias are quarter units, so accumulation is exact integer work. */
static void check_exhaustive(MeshExecution *execution, const MeshFpModel *model)
{
    int weights[9];
    int probabilities[9];
    unsigned choices = 0;
    for (size_t i = 0; i < model->group_count; ++i) {
        const MeshFpGroup *group = &model->groups[i];
        for (uint64_t j = 0; j < group->count; ++j) {
            assert(choices < sizeof weights / sizeof weights[0]);
            weights[choices] = (int)(group->weight * 4);
            probabilities[choices] = (int)(group->probability * 4);
            ++choices;
        }
    }

    int64_t first = 0;
    int64_t second = 0;
    for (unsigned mask = 0; mask < (1u << choices); ++mask) {
        int64_t mass = 1;
        int64_t value = (int64_t)(model->bias * 4);
        for (unsigned i = 0; i < choices; ++i) {
            if ((mask & (1u << i)) != 0) {
                value += weights[i];
                mass *= probabilities[i];
            } else {
                mass *= 4 - probabilities[i];
            }
        }
        first += mass * value;
        second += mass * value * value;
    }
    const int64_t mass_denominator = INT64_C(1) << (2 * choices);
    const int64_t variance_numerator = second * mass_denominator - first * first;
    /* The integer ranges for these fixtures fit exactly in binary64. */
    const double mean = ldexp((double)first, -(int)(2 * choices + 2));
    const double variance = ldexp((double)variance_numerator, -(int)(4 * choices + 4));
    MeshFpMoments answer;
    assert(evaluate(execution, model, &answer) == MESH_STATUS_OK);
    assert(answer.mean.lower <= mean && mean <= answer.mean.upper);
    assert(answer.variance.lower >= 0.0);
    assert(answer.variance.lower <= variance && variance <= answer.variance.upper);
}

static uint32_t sample(uint32_t *seed)
{
    *seed = *seed * UINT32_C(1664525) + UINT32_C(1013904223);
    return *seed >> 16;
}

static void test_enumeration(MeshExecution *execution)
{
    uint32_t seed = UINT32_C(4073);
    for (size_t i = 0; i < 128; ++i) {
        MeshFpGroup groups[3];
        for (size_t j = 0; j < 3; ++j) {
            groups[j].count = sample(&seed) % 4u;
            groups[j].weight = ((int)(sample(&seed) % 17u) - 8) * 0.25;
            groups[j].probability = (sample(&seed) % 5u) * 0.25;
        }
        const MeshFpModel model = { ((int)(i % 13) - 6) * 0.25, groups, i % 4 };
        check_exhaustive(execution, &model);
    }
}

static void test_precision_boundaries(MeshExecution *execution)
{
    MeshFpGroup group = { UINT64_MAX, 1.0, 1.0 };
    const MeshFpModel model = { 0.0, &group, 1 };
    MeshFpMoments answer;
    assert(evaluate(execution, &model, &answer) == MESH_STATUS_OK);
    /* The exact mass UINT64_MAX lies strictly inside this adjacent pair. */
    assert(answer.mean.lower <= nextafter(0x1p64, -INFINITY));
    assert(answer.mean.upper >= 0x1p64);
    assert(answer.variance.lower == 0.0 && answer.variance.upper == 0.0);

    const double smallest = nextafter(0.0, INFINITY);
    group = (MeshFpGroup){ 1, smallest, 0.5 };
    assert(evaluate(execution, &model, &answer) == MESH_STATUS_OK);
    /* Both moments here are positive and smaller than the first subnormal. */
    assert(answer.mean.lower == 0.0 && answer.mean.upper >= smallest);
    assert(answer.variance.lower == 0.0 && answer.variance.upper >= smallest);

    const MeshFpGroup cancel[] = { { 1, DBL_MAX, 1.0 }, { 1, -DBL_MAX, 1.0 } };
    const MeshFpModel cancellation = { 0.0, cancel, 2 };
    assert(evaluate(execution, &cancellation, &answer) == MESH_STATUS_OK);
    assert(answer.mean.lower == -smallest && answer.mean.upper == smallest);
    assert(answer.variance.lower == 0.0 && answer.variance.upper == 0.0);
}

static void test_rejections(MeshExecution *execution)
{
    const size_t base = mesh_execution_usage(execution).live_bytes;
    MeshFpGroup group = { 1, 1.0, 1.1 };
    const MeshFpModel model = { 0.0, &group, 1 };
    MeshFpMoments answer = { .mean = { 23.0, 42.0 } };
    assert(evaluate(execution, &model, &answer) == MESH_STATUS_INVALID_ARGUMENT);
    assert(answer.mean.lower == 23.0 && answer.mean.upper == 42.0);

    group = (MeshFpGroup){ 2, DBL_MAX, 1.0 };
    assert(evaluate(execution, &model, &answer) == MESH_STATUS_ARITHMETIC_OVERFLOW);
    assert(answer.mean.lower == 23.0 && answer.mean.upper == 42.0);

    group = (MeshFpGroup){ 1, 1.0, 0.5 };
    MeshCode *encoded = NULL;
    assert(mesh_encode(execution, &mesh_fp_model_encoder, &model, &encoded) == MESH_STATUS_OK);
    assert(fesetround(FE_DOWNWARD) == 0);
    const MeshCode *const inputs[] = { encoded };
    MeshCode *moments = NULL;
    assert(mesh_apply(execution, &mesh_fp_compute_moments, inputs, 1, &moments) ==
           MESH_STATUS_UNSUPPORTED_ENVIRONMENT);
    assert(moments == NULL);
    assert(fesetround(FE_TONEAREST) == 0);
    mesh_code_destroy(execution, encoded);
    assert(mesh_execution_usage(execution).live_bytes == base);
}

int main(void)
{
    MeshExecution *execution = NULL;
    assert(mesh_execution_create((MeshLimits){ SIZE_MAX, 2048 }, 1024, &execution) == MESH_STATUS_OK);
    test_enumeration(execution);
    test_precision_boundaries(execution);
    test_rejections(execution);
    assert(mesh_execution_destroy(execution) == MESH_STATUS_OK);
    puts("Floating-point tests passed (128 exact enumerations, precision and error boundaries).");
    return 0;
}
