#include "workflow.h"

static const MeshAttr bits = {"bits", MESH_ATTR_U64, {.u64 = 128}};

static void newton_prepare(const WfCase *job, WfReferenceSetup differences)
{
    const WfFraction *points = job->shared.entries;
    for (size_t i = 0; i < job->scale; ++i)
        for (size_t j = 0; j < i; ++j)
            differences[i][j] = points[i].num - points[j].num;
}

/* Classical integer recurrence, Horner evaluation, and Newton divided
 * differences. Divided differences of an integer-coefficient polynomial
 * at distinct integer points are integral. The documented fixture range
 * keeps all intermediate values within signed 64-bit. */
static void classical(const WfCase *job, WfReferenceSetup differences, size_t dataset, WfResult out)
{
    const size_t n = job->scale;
    const WfFraction *f = job->inputs[dataset][1].entries, *points = job->shared.entries;
    int64_t reciprocal[WF_MAX_SIZE] = {1}, divided[WF_MAX_SIZE];
    int64_t monomial[WF_MAX_SIZE] = {0};
    for (size_t k = 1; k < n; ++k)
        for (size_t j = 1; j <= k; ++j)
            reciprocal[k] -= f[j].num * reciprocal[k - j];
    for (size_t i = 0; i < n; ++i) {
        int64_t y = 0;
        for (size_t k = n; k-- > 0;)
            y = y * points[i].num + reciprocal[k];
        out[0][i] = (WfFraction){y, 1};
        divided[i] = y;
    }
    for (size_t order = 1; order < n; ++order)
        for (size_t i = n; i-- > order;) {
            const int64_t numerator = divided[i] - divided[i - 1];
            const int64_t denominator = differences[i][i - order];
            wf_require(numerator % denominator == 0, "nonintegral Newton divided difference");
            divided[i] = numerator / denominator;
        }
    for (size_t i = n; i-- > 0;) {
        for (size_t k = n - 1 - i; k > 0; --k)
            monomial[k] = monomial[k - 1] - points[i].num * monomial[k];
        monomial[0] = divided[i] - points[i].num * monomial[0];
    }
    for (size_t i = 0; i < n; ++i)
        out[1][i] = (WfFraction){monomial[i], 1};
}

static void polynomial_case(size_t n)
{
    WfFraction points[WF_MAX_SIZE] = {0}, duplicate[WF_MAX_SIZE];
    WfFraction denominator[WF_DATASETS + 1][WF_MAX_SIZE];
    for (size_t i = 0; i < n; ++i) {
        points[i] = (WfFraction){(int64_t)((5 * i + 1) % n) - (int64_t)(n / 2), 1};
        duplicate[i] = points[i];
    }
    /* Preserve the product tree's signature so the bad input reaches S76
     * interpolation with an actual repeated point. */
    duplicate[0] = points[n == 4 ? 1 : 6];
    const int64_t coefficients[WF_DATASETS + 1][6] = {
        {1, 1, 2, -1, 0, 1},
        {1, -2, -1, 1, 0, -1},
        {1, 1, -2, -1, 0, 0},
        {1, 1, 2, -1, 0, 1}
    };
    const size_t count = sizeof coefficients[0] / sizeof coefficients[0][0];
    for (size_t v = 0; v <= WF_BAD_DATASET; ++v)
        for (size_t i = 0; i < n; ++i)
            denominator[v][i] = (WfFraction){i < count ? coefficients[v][i] : 0, 1};
    WfCase job = {
        .name = "reciprocal-multipoint", .scale = n,
        .fixture_bytes = sizeof job + sizeof points + sizeof duplicate + sizeof denominator,
        .reference_scratch_bytes = 3 * WF_MAX_SIZE * sizeof(int64_t),
        .input_count = 2, .stage_count = 3, .output_count = 2, .fail_stage = 2,
        .outputs = {3, 4}, .lengths = {n, n},
        .stages = {
            {"S77.series.reciprocal.v1", {"series.reciprocal", &bits, 1}, 1, {1}},
            {"S76.tree.evaluate.v1", {"polynomial.tree_evaluate", &bits, 1}, 2, {0, 2}},
            {"S76.tree.interpolate.v1", {"polynomial.tree_interpolate", &bits, 1}, 2, {0, 3}}
        },
        .shared = {points, n}, .bad_shared = {duplicate, n},
        .prepare_registration = "S76.tree.build.v1",
        .prepare_request = {"polynomial.tree_build", &bits, 1},
        .reference_prepare = newton_prepare,
        .reference_run = classical
    };
    for (size_t v = 0; v <= WF_BAD_DATASET; ++v)
        job.inputs[v][1] = (WfInput){denominator[v], n};
    wf_measure(&job);
}

void wf_polynomial(void)
{
    for (size_t n = 4; n <= WF_MAX_SIZE; n *= 2)
        polynomial_case(n);
}
