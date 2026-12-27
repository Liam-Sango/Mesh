#include <mesh/families/linear_algebra.h>

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <float.h>
#include <math.h>
#include <stdio.h>

static MeshStatus evaluate(MeshExecution *execution, const MeshLinearModel *model,
                           MeshFpInterval *answer)
{
    MeshCode *encoded = NULL;
    MeshCode *quotient = NULL;
    MeshStatus status = mesh_encode(execution, &mesh_linear_model_encoder, model, &encoded);
    if (status == MESH_STATUS_OK) {
        const MeshCode *const inputs[] = { encoded };
        status = mesh_apply(execution, &mesh_linear_rayleigh_quotient, inputs, 1, &quotient);
    }
    if (status == MESH_STATUS_OK) {
        status = mesh_decode(execution, &mesh_linear_decode_rayleigh, quotient, NULL, answer);
    }
    mesh_code_destroy(execution, quotient);
    mesh_code_destroy(execution, encoded);
    return status;
}

static void check_dense(MeshExecution *execution, const MeshLinearModel *model)
{
    const MeshLinearAxisGroup *axes[6];
    unsigned axis_count = 0;
    for (size_t i = 0; i < model->group_count; ++i) {
        for (uint64_t j = 0; j < model->groups[i].count; ++j) {
            assert(axis_count < sizeof axes / sizeof axes[0]);
            axes[axis_count++] = &model->groups[i];
        }
    }

    /* Construct the small dense vector and every matrix entry directly.
     * All reference inputs in these fixtures are small exact integers. */
    int64_t vector[1u << 6];
    const unsigned size = 1u << axis_count;
    int64_t norm = 0;
    for (unsigned row = 0; row < size; ++row) {
        int64_t value = 1;
        for (unsigned i = 0; i < axis_count; ++i) {
            value *= (int64_t)axes[i]->vector[(row >> i) & 1u];
        }
        vector[row] = value;
        norm += value * value;
    }
    int64_t energy = 0;
    for (unsigned row = 0; row < size; ++row) {
        for (unsigned column = 0; column < size; ++column) {
            int64_t entry = 0;
            for (unsigned i = 0; i < axis_count; ++i) {
                if (((row ^ column) & ~(1u << i)) == 0) {
                    entry += (int64_t)(row == column
                        ? axes[i]->diagonal[(row >> i) & 1u] : axes[i]->off_diagonal);
                }
            }
            energy += vector[row] * entry * vector[column];
        }
    }

    MeshFpInterval answer;
    assert(evaluate(execution, model, &answer) == MESH_STATUS_OK);
    assert((long double)answer.lower * norm <= energy);
    assert((long double)answer.upper * norm >= energy);
}

static unsigned sample(uint32_t *seed)
{
    *seed = *seed * UINT32_C(1664525) + UINT32_C(1013904223);
    return (unsigned)(*seed >> 16);
}

static double coefficient(uint32_t *seed)
{
    return (int)(sample(seed) % 7u) - 3;
}

static void test_dense(MeshExecution *execution)
{
    uint32_t seed = UINT32_C(11871);
    for (size_t i = 0; i < 128; ++i) {
        MeshLinearAxisGroup groups[3];
        for (size_t j = 0; j < sizeof groups / sizeof groups[0]; ++j) {
            groups[j].count = sample(&seed) % 3u;
            groups[j].vector[0] = coefficient(&seed);
            groups[j].vector[1] = coefficient(&seed);
            if (groups[j].vector[0] == 0.0 && groups[j].vector[1] == 0.0) {
                groups[j].vector[0] = 1.0;
            }
            groups[j].diagonal[0] = coefficient(&seed);
            groups[j].diagonal[1] = coefficient(&seed);
            groups[j].off_diagonal = coefficient(&seed);
        }
        const MeshLinearModel model = { groups, i % 4 };
        check_dense(execution, &model);
    }
}

static void test_boundaries(MeshExecution *execution)
{
    const size_t base = mesh_execution_usage(execution).live_bytes;
    MeshFpInterval answer;
    MeshLinearAxisGroup group = { .count = 1, .vector = { DBL_MAX, DBL_MAX },
                                  .diagonal = { 2, 4 }, .off_diagonal = 1 };
    const MeshLinearModel model = { &group, 1 };
    assert(evaluate(execution, &model, &answer) == MESH_STATUS_OK);
    assert(answer.lower <= 4.0 && 4.0 <= answer.upper);

    const double tiny = nextafter(0.0, INFINITY);
    group = (MeshLinearAxisGroup){ .count = 2, .vector = { tiny, -tiny },
                                  .diagonal = { 1, 1 }, .off_diagonal = -1 };
    assert(evaluate(execution, &model, &answer) == MESH_STATUS_OK);
    assert(answer.lower <= 4.0 && 4.0 <= answer.upper);

    group = (MeshLinearAxisGroup){ .count = UINT64_MAX, .vector = { 1, 0 }, .diagonal = { 1, 1 } };
    assert(evaluate(execution, &model, &answer) == MESH_STATUS_OK);
    assert(answer.lower <= nextafter(0x1p64, -INFINITY) && answer.upper >= 0x1p64);

    group = (MeshLinearAxisGroup){ .count = 0, .vector = { 0, 0 }, .diagonal = { 2, 3 } };
    assert(evaluate(execution, &model, &answer) == MESH_STATUS_OK);
    assert(answer.lower == 0.0 && answer.upper == 0.0);
    group.count = 1;
    assert(evaluate(execution, &model, &answer) == MESH_STATUS_INVALID_ARGUMENT);
    assert(answer.lower == 0.0 && answer.upper == 0.0);

    group = (MeshLinearAxisGroup){ .count = 1, .vector = { 1, 1 },
                                  .diagonal = { DBL_MAX, DBL_MAX }, .off_diagonal = DBL_MAX };
    assert(evaluate(execution, &model, &answer) == MESH_STATUS_ARITHMETIC_OVERFLOW);
    assert(answer.lower == 0.0 && answer.upper == 0.0);
    assert(mesh_execution_usage(execution).live_bytes == base);
}

int main(void)
{
    MeshExecution *execution = NULL;
    assert(mesh_execution_create((MeshLimits){ SIZE_MAX, 2048 }, 1024, &execution) == MESH_STATUS_OK);
    test_dense(execution);
    test_boundaries(execution);
    assert(mesh_execution_destroy(execution) == MESH_STATUS_OK);
    puts("Linear algebra tests passed (128 dense references, normalization and range boundaries).");
    return 0;
}
