#include <mesh/families/probabilistics.h>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <fenv.h>
#include <float.h>
#include <math.h>
#include <stdio.h>

static MeshStatus evaluate(MeshExecution *e, const MeshProbabilityModel *m, MeshFpInterval *answer)
{
    MeshCode *encoded = NULL, *result = NULL;
    MeshStatus status = mesh_encode(e, &mesh_probability_encoder, m, &encoded);
    if (status == MESH_STATUS_OK) {
        const MeshCode *inputs[] = { encoded };
        status = mesh_apply(e, &mesh_probability_parity, inputs, 1, &result);
    }
    if (status == MESH_STATUS_OK) status = mesh_decode(e, &mesh_probability_decode, result, NULL, answer);
    mesh_code_destroy(e, result); mesh_code_destroy(e, encoded);
    return status;
}
static void enumeration(MeshExecution *e)
{
    for (unsigned a = 0; a <= 4; ++a) for (unsigned b = 0; b <= 4; ++b)
    for (unsigned n = 0; n <= 3; ++n) for (unsigned m = 0; m <= 3; ++m) {
        MeshProbabilityGroup groups[] = { { n, a * 0.25 }, { m, b * 0.25 } };
        MeshProbabilityModel model = { groups, 2 };
        unsigned total = n + m, numerator = 0;
        for (unsigned mask = 0; mask < (1u << total); ++mask) {
            unsigned mass = 1, parity = 0;
            for (unsigned bit = 0; bit < total; ++bit) {
                unsigned p = bit < n ? a : b, success = (mask >> bit) & 1u;
                parity ^= success; mass *= success ? p : 4 - p;
            }
            if (parity) numerator += mass;
        }
        double expected = ldexp((double)numerator, -(int)(2 * total));
        MeshFpInterval result;
        assert(evaluate(e, &model, &result) == MESH_STATUS_OK);
        assert(result.lower >= 0 && result.upper <= 1);
        assert(result.lower <= expected && expected <= result.upper);
    }
}
static void boundaries(MeshExecution *e)
{
    MeshProbabilityGroup group = { UINT64_MAX, 1.0 };
    MeshProbabilityModel model = { &group, 1 }; MeshFpInterval result;
    assert(evaluate(e, &model, &result) == MESH_STATUS_OK && result.lower == 1 && result.upper == 1);
    group.count--; assert(evaluate(e, &model, &result) == MESH_STATUS_OK && result.lower == 0 && result.upper == 0);
    group.count = UINT64_MAX; group.probability = 0.5;
    assert(evaluate(e, &model, &result) == MESH_STATUS_OK && result.lower == 0.5 && result.upper == 0.5);
    group.probability = 0.0; assert(evaluate(e, &model, &result) == MESH_STATUS_OK && result.upper == 0);
    group.probability = nextafter(0.0, 1.0); group.count = 1;
    assert(evaluate(e, &model, &result) == MESH_STATUS_OK && result.lower == group.probability && result.upper == group.probability);
    group.count = UINT64_C(1000000000000);
    assert(evaluate(e, &model, &result) == MESH_STATUS_OK && result.upper < 1e-300 && result.lower >= 0.0);
    group.count = 1;
    group.probability = nextafter(1.0, 0.0);
    assert(evaluate(e, &model, &result) == MESH_STATUS_OK && result.lower == group.probability && result.upper == group.probability);
    group.probability = 0.25; group.count = UINT64_MAX;
    assert(evaluate(e, &model, &result) == MESH_STATUS_OK && result.lower <= 0.5 && result.upper >= 0.5 && result.upper - result.lower < 1e-12);
    model.group_count = 0; model.groups = NULL;
    assert(evaluate(e, &model, &result) == MESH_STATUS_OK && result.lower == 0 && result.upper == 0);
    model.group_count = 1; model.groups = &group; group.probability = NAN;
    assert(evaluate(e, &model, &result) == MESH_STATUS_INVALID_ARGUMENT);
    group.probability = 0.25;
    assert(fesetround(FE_DOWNWARD) == 0);
    assert(evaluate(e, &model, &result) == MESH_STATUS_UNSUPPORTED_ENVIRONMENT);
    assert(fesetround(FE_TONEAREST) == 0);
}
int main(void)
{
    MeshExecution *e = NULL;
    assert(mesh_execution_create((MeshLimits){ SIZE_MAX, 2048 }, 1024, &e) == MESH_STATUS_OK);
    enumeration(e); boundaries(e);
    assert(mesh_execution_destroy(e) == MESH_STATUS_OK);
    puts("Probability tests passed (400 exact enumerations and numerical boundaries).");
    return 0;
}
