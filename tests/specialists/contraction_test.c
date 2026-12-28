#include "dense_poly_cases.h"

#define ENCLOSE "S97.contraction.enclose.v1"
#define POINT "S97.contraction.point.v1"

static const MeshAttr degree = {"degree", MESH_ATTR_U64, {.u64 = 2}};

static void square_root(MeshContext *ctx)
{
    /* x^2 - 2 on [1,2], M=1/3. The exact midpoint image is 17/12
     * and the maximum distance from that image is bounded by 1/6. */
    const uint32_t one = 1, two = 2, three = 3;
    const MeshNumberInput cells[] = {
        {.numerator = {1, 1, &one}}, {.numerator = {1, 1, &two}},
        {.numerator = {1, 1, &one}, .denominator = {1, 1, &three}}
    };
    const MeshNumericVectorInput input = {MESH_DOMAIN_Q, 3, NULL, cells};
    MeshValue *box = NULL;
    assert(mesh_value_import(ctx, "vector.number@1", &input, sizeof input, &box) == MESH_OK);
    const int terms[] = {0, 1, 2, 0, -2, 0};
    MeshValue *f = coordinates(ctx, 6, terms, NULL);
    MeshValue *v = invoke(ctx, ENCLOSE, "contraction.enclose", f, box, &degree, MESH_OK);
    expect_scalar(ctx, entry(ctx, v, 0), "5/4");
    expect_scalar(ctx, entry(ctx, v, 1), "19/12");
    mesh_value_release(v);
    invoke(ctx, POINT, "contraction.point", f, box, &degree, MESH_GUARANTEE);
    const MeshAttr too_small = {"degree", MESH_ATTR_U64, {.u64 = 1}};
    invoke(ctx, NULL, "contraction.enclose", f, box, &too_small, MESH_INVALID);
    mesh_value_release(box);
    mesh_value_release(f);
}

static void coupled(MeshContext *ctx)
{
    /* (x+y-1,y+2) with inverse Jacobian [[1,-1],[0,1]]. */
    const int terms[] = {0,1,1,0, 0,1,0,1, 0,-1,0,0, 1,1,0,1, 1,2,0,0};
    int data[] = {2,4,-3,-1, 1,-1,0,1};
    MeshValue *f = coordinates(ctx, 20, terms, NULL);
    MeshValue *box = coordinates(ctx, 8, data, NULL);
    MeshValue *point = invoke(ctx, POINT, "contraction.point", f, box, &degree, MESH_OK);
    expect_scalar(ctx, entry(ctx, point, 0), "3");
    expect_scalar(ctx, entry(ctx, point, 1), "-2");
    mesh_value_release(point);
    mesh_value_release(box);
    data[7] = 0;
    box = coordinates(ctx, 8, data, NULL);
    invoke(ctx, NULL, "contraction.enclose", f, box, &degree, MESH_GUARANTEE);
    mesh_value_release(box);
    mesh_value_release(f);
}

static void scalar(MeshContext *ctx, int a, int b, int exponent, int l, int h, int m, MeshApiStatus expected)
{
    const int terms[] = {0,a,exponent, 0,b,0}, data[] = {l,h,m};
    MeshValue *f = coordinates(ctx, 6, terms, NULL);
    MeshValue *box = coordinates(ctx, 3, data, NULL);
    MeshValue *v = invoke(ctx, NULL, "contraction.enclose", f, box, &degree, expected);
    if (v) {
        expect_scalar(ctx, entry(ctx, v, 0), "1");
        expect_scalar(ctx, entry(ctx, v, 1), "1");
        mesh_value_release(v);
    }
    mesh_value_release(box);
    mesh_value_release(f);
}

#ifndef MESH_BENCH_PROBE
static void rational_box(MeshWorkPolicy policy)
{
    MeshContextConfigV2 config = {
        .version = MESH_CONTEXT_CONFIG_V2_VERSION, .config = mesh_config_default(),
        .work_model = MESH_WORK_MODEL_V2, .work_policy = policy, .work_limit = SIZE_MAX,
    };
    MeshContext *ctx = NULL;
    assert(mesh_context_create_v2(&config, &ctx) == MESH_OK);
    const uint32_t one = 1, three = 3, four = 4, five = 5, seven = 7;
    const MeshNumberInput terms[] = {
        {.numerator = {0}}, {.numerator = {1, 1, &one}, .denominator = {1, 1, &five}}, {.numerator = {1, 1, &one}},
        {.numerator = {0}}, {.numerator = {-1, 1, &one}, .denominator = {1, 1, &seven}}, {.numerator = {0}},
    };
    const MeshNumberInput box_cells[] = {
        {.numerator = {1, 1, &one}, .denominator = {1, 1, &three}},
        {.numerator = {1, 1, &four}, .denominator = {1, 1, &five}},
        {.numerator = {1, 1, &five}},
    };
    const MeshNumericVectorInput term_vector = {MESH_DOMAIN_Q, 6, NULL, terms};
    const MeshNumericVectorInput box_vector = {MESH_DOMAIN_Q, 3, NULL, box_cells};
    MeshValue *f = NULL, *box = NULL;
    assert(mesh_value_import(ctx, "vector.number@1", &term_vector, sizeof term_vector, &f) == MESH_OK);
    assert(mesh_value_import(ctx, "vector.number@1", &box_vector, sizeof box_vector, &box) == MESH_OK);
    MeshValue *result = invoke(ctx, ENCLOSE, "contraction.enclose", f, box, &degree, MESH_OK);
    expect_scalar(ctx, entry(ctx, result, 0), "5/7");
    expect_scalar(ctx, entry(ctx, result, 1), "5/7");
    mesh_value_release(result);
    mesh_value_release(box);
    mesh_value_release(f);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}
#endif

int main(void)
{
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    const size_t before = mesh_context_usage(ctx).live_bytes;
    square_root(ctx);
    coupled(ctx);
    scalar(ctx, 1, -1, 1, 1, 1, 1, MESH_OK);
    scalar(ctx, 1, -1, 1, 0, 1, 1, MESH_OK);
    scalar(ctx, 2, -2, 1, 0, 2, 1, MESH_GUARANTEE); /* norm exactly one */
    scalar(ctx, 1, -3, 1, 0, 2, 1, MESH_GUARANTEE); /* image outside */
    scalar(ctx, 1, -1, 1, 2, 0, 1, MESH_INVALID);
    scalar(ctx, 1, -1, -1, 0, 2, 1, MESH_INVALID);
    assert(mesh_context_usage(ctx).live_bytes == before);
    assert(mesh_context_destroy(ctx) == MESH_OK);
#ifndef MESH_BENCH_PROBE
    rational_box(MESH_WORK_GUARANTEED);
    rational_box(MESH_WORK_INCREMENTAL);
#endif
    puts("registration_oracle S97.contraction.enclose.v1 inputs=4,4 domain=4 case=sqrt-two checks=2");
    puts("registration_oracle S97.contraction.point.v1 inputs=4,4 domain=4 case=coupled-linear checks=2");
    return 0;
}
