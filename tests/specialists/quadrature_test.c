#include "dense_poly_cases.h"

#define PIN "S96.quadrature.integrate.v1"
#define OP "quadrature.integrate"

static void quadrature(MeshContext *ctx, MeshValue *h, MeshValue *c, uint64_t dims,
                       MeshApiStatus expected, const char *lo, const char *hi)
{
    const MeshAttr attr = {"dimensions", MESH_ATTR_U64, {.u64 = dims}};
    for (int pinned = 0; pinned <= 1; ++pinned) {
        MeshValue *result = invoke(ctx, pinned ? PIN : NULL, OP, h, c, &attr, expected);
        if (result) {
            expect_scalar(ctx, entry(ctx, result, 0), lo);
            expect_scalar(ctx, entry(ctx, result, 1), hi);
            mesh_value_release(result);
        }
    }
}

static void grid(MeshContext *ctx)
{
    int h[] = {-1,1,0,0, -1,1,0,0, -1,1,0,0, -1,1,0,0};
    const int c[] = {2,0,0,0,3,0, 4,0,1,0,0,0, -2,0,1,0,0,0, 2,0,0,0,3,0};
    MeshValue *headers = coordinates(ctx, 16, h, NULL);
    MeshValue *pairs = coordinates(ctx, 24, c, NULL);
    /* Product Simpson rule integrates this biquadratic exactly. */
    int sum = 0;
    for (int x = -1; x <= 1; ++x)
        for (int y = -1; y <= 1; ++y) {
            const int f = (6*x*x - 1)*(4+y) + (x-2)*(6*y*y - 1);
            sum += (x ? 1 : 4) * (y ? 1 : 4) * f;
        }
    assert(sum == 9 * 8);
    quadrature(ctx, headers, pairs, 2, MESH_OK, "8", "8");
    mesh_value_release(headers);
    h[9] = 2;
    headers = coordinates(ctx, 16, h, NULL);
    quadrature(ctx, headers, pairs, 2, MESH_GUARANTEE, NULL, NULL);
    mesh_value_release(headers);
    mesh_value_release(pairs);
}

static void analytic(MeshContext *ctx)
{
    const uint32_t one = 1, two = 2;
    MeshNumberInput data[8] = {0};
    data[1].numerator = data[2].numerator = data[3].numerator = (MeshIntegerInput){1,1,&one};
    data[3].denominator = (MeshIntegerInput){1,1,&two};
    data[5].numerator = (MeshIntegerInput){1,1,&two};
    const MeshNumericVectorInput headers = {MESH_DOMAIN_Q, 8, NULL, data};
    for (int i = 0; i < 2; ++i) {
        MeshValue *h = NULL;
        assert(mesh_value_import(ctx, "vector.number@1", &headers, sizeof headers, &h) == MESH_OK);
        /* First mean in [0,2], second integral -6. Then both means
         * in [-2,2] with the second interval twice as long. */
        const int c[] = {1-i,i, i ? 0 : -3,i};
        MeshValue *pairs = coordinates(ctx, 4, c, NULL);
        quadrature(ctx, h, pairs, 2, MESH_OK, i ? "-8" : "-12", i ? "8" : "0");
        mesh_value_release(pairs);
        const int bad[] = {0,0,0,0};
        pairs = coordinates(ctx, 4, bad, NULL);
        quadrature(ctx, h, pairs, 2, MESH_GUARANTEE, NULL, NULL);
        mesh_value_release(pairs);
        mesh_value_release(h);
        data[6] = data[2];
        data[7] = data[3];
    }
}

int main(void)
{
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    const size_t live = mesh_context_usage(ctx).live_bytes;
    const int h[] = {0,2,0,0, -2,1,0,0}, c[] = {2,0,3,0, -1,0,1,0};
    MeshValue *headers = coordinates(ctx, 8, h, NULL);
    MeshValue *pairs = coordinates(ctx, 8, c, NULL);
    quadrature(ctx, headers, pairs, 2, MESH_OK, "-12", "-12");
    quadrature(ctx, headers, pairs, 0, MESH_INVALID, NULL, NULL);
    quadrature(ctx, headers, pairs, UINT64_MAX, MESH_INVALID, NULL, NULL);
    invoke(ctx, NULL, OP, headers, pairs, NULL, MESH_INVALID);
    mesh_value_release(pairs);
    pairs = coordinates(ctx, 6, c, NULL);
    quadrature(ctx, headers, pairs, 2, MESH_INVALID, NULL, NULL);
    mesh_value_release(pairs);
    mesh_value_release(headers);
    grid(ctx);
    analytic(ctx);
    assert(mesh_context_usage(ctx).live_bytes == live);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    puts("registration_oracle S96.quadrature.integrate.v1 inputs=4,4 domain=4 case=separable-moments checks=16");
    return 0;
}
