#include <mesh/families/integer_logic.h>

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>

static MeshCode *profile(MeshExecution *execution,
                         const MeshIntegerAffine *left, size_t left_count,
                         const MeshIntegerAffine *right, size_t right_count)
{
    MeshCode *a = NULL;
    MeshCode *b = NULL;
    MeshCode *comparison = NULL;
    assert(mesh_integer_compile_pipeline(execution, left, left_count, &a) == MESH_STATUS_OK);
    assert(mesh_integer_compile_pipeline(execution, right, right_count, &b) == MESH_STATUS_OK);
    const MeshCode *const inputs[] = { a, b };
    assert(mesh_apply(execution, &mesh_integer_affine_compare, inputs, 2, &comparison) == MESH_STATUS_OK);
    mesh_code_destroy(execution, b);
    mesh_code_destroy(execution, a);
    return comparison;
}

static MeshIntegerAgreement query(MeshExecution *execution, const MeshCode *comparison, uint64_t width)
{
    MeshIntegerAgreement answer;
    assert(mesh_decode(execution, &mesh_integer_agreement, comparison, &width, &answer) == MESH_STATUS_OK);
    assert(answer.input_bits == width);
    return answer;
}

static uint64_t evaluate(const MeshIntegerAffine *stages, size_t count, uint64_t x, uint64_t mask)
{
    for (size_t i = 0; i < count; ++i) {
        x = ((uint64_t)stages[i].scale * x + (uint64_t)stages[i].offset) & mask;
    }
    return x;
}

static void check_small_widths(MeshExecution *execution,
                               const MeshIntegerAffine *left, size_t left_count,
                               const MeshIntegerAffine *right, size_t right_count)
{
    MeshCode *comparison = profile(execution, left, left_count, right, right_count);
    for (uint64_t n = 0; n <= 8; ++n) {
        const uint64_t domain = UINT64_C(1) << n;
        uint64_t expected = 0;
        uint64_t first_difference = domain;
        for (uint64_t x = 0; x < domain; ++x) {
            if (evaluate(left, left_count, x, domain - 1) == evaluate(right, right_count, x, domain - 1)) {
                ++expected;
            } else if (first_difference == domain) {
                first_difference = x;
            }
        }
        const MeshIntegerAgreement answer = query(execution, comparison, n);
        assert(answer.agreement_exponent <= n);
        assert((answer.has_agreement ? UINT64_C(1) << answer.agreement_exponent : 0) == expected);
        assert(answer.has_counterexample == (expected != domain));
        if (answer.has_counterexample) {
            assert(answer.counterexample == first_difference);
        }
    }
    mesh_code_destroy(execution, comparison);
}

static int64_t coefficient(uint32_t *seed)
{
    *seed = (*seed * UINT32_C(1664525)) + UINT32_C(1013904223);
    return (int64_t)((*seed >> 16) % 17u) - 8;
}

static void test_exhaustive(MeshExecution *execution)
{
    uint32_t seed = 28117;
    for (unsigned i = 0; i < 128; ++i) {
        MeshIntegerAffine left[3];
        MeshIntegerAffine right[3];
        for (size_t j = 0; j < 3; ++j) {
            left[j].scale = coefficient(&seed);
            left[j].offset = coefficient(&seed);
            right[j].scale = coefficient(&seed);
            right[j].offset = coefficient(&seed);
        }
        check_small_widths(execution, left, i % 4, right, (i / 4) % 4);
    }
}

static void test_large_widths(MeshExecution *execution)
{
    const MeshIntegerAffine minimum_scale = { INT64_MIN, 0 };
    const MeshIntegerAffine zero = { 0, 0 };
    MeshCode *comparison = profile(execution, &minimum_scale, 1, &zero, 1);
    MeshIntegerAgreement answer = query(execution, comparison, 63);
    assert(answer.has_agreement && answer.agreement_exponent == 63 && !answer.has_counterexample);
    answer = query(execution, comparison, UINT64_MAX);
    assert(answer.has_agreement && answer.agreement_exponent == 63 && answer.counterexample == 1);
    assert(answer.has_counterexample);
    mesh_code_destroy(execution, comparison);

    const MeshIntegerAffine min_offset = { 0, INT64_MIN };
    const MeshIntegerAffine max_offset = { 0, INT64_MAX };
    comparison = profile(execution, &min_offset, 1, &max_offset, 1);
    answer = query(execution, comparison, UINT64_MAX);
    assert(!answer.has_agreement && answer.has_counterexample && answer.counterexample == 0);
    mesh_code_destroy(execution, comparison);

    comparison = profile(execution, &minimum_scale, 1, &minimum_scale, 1);
    answer = query(execution, comparison, UINT64_MAX);
    assert(answer.has_agreement && answer.agreement_exponent == UINT64_MAX && !answer.has_counterexample);
    mesh_code_destroy(execution, comparison);
}

static void test_composition_boundaries(MeshExecution *execution)
{
    const MeshIntegerAffine left[] = { { 1, INT64_MAX }, { 2, INT64_MIN } };
    const MeshIntegerAffine expected = { 2, INT64_MAX - 1 };
    MeshCode *comparison = profile(execution, left, 2, &expected, 1);
    assert(!query(execution, comparison, UINT64_MAX).has_counterexample);
    mesh_code_destroy(execution, comparison);

    const MeshIntegerAffine negative[] = { { 1, INT64_MIN }, { -1, -1 } };
    const MeshIntegerAffine expected_negative = { -1, INT64_MAX };
    comparison = profile(execution, negative, 2, &expected_negative, 1);
    assert(!query(execution, comparison, UINT64_MAX).has_counterexample);
    mesh_code_destroy(execution, comparison);

    const MeshIntegerAffine overflow[] = { { INT64_MAX, 0 }, { 2, 0 } };
    const size_t live_bytes = mesh_execution_usage(execution).live_bytes;
    MeshCode *output = NULL;
    assert(mesh_integer_compile_pipeline(execution, overflow, 2, &output) == MESH_STATUS_ARITHMETIC_OVERFLOW);
    assert(output == NULL);
    assert(mesh_execution_usage(execution).live_bytes == live_bytes);
}

int main(void)
{
    MeshExecution *execution = NULL;
    assert(mesh_execution_create((MeshLimits){ SIZE_MAX, 2048 }, 1024, &execution) == MESH_STATUS_OK);
    test_exhaustive(execution);
    test_large_widths(execution);
    test_composition_boundaries(execution);
    assert(mesh_execution_destroy(execution) == MESH_STATUS_OK);
    puts("Integer tests passed (1,152 exhaustive comparisons, large widths, witnesses, and overflow).");
    return 0;
}
