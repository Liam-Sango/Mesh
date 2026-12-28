#include "dense_poly_cases.h"

static void compare(MeshContext *ctx, size_t n)
{
    int data[64] = {0};
    for (size_t i = 0; i < n; ++i)
        data[i] = (int)((i * 7 + 3) % 13) - 6;
    MeshValue *a = coordinates(ctx, n, data, NULL);
    MeshValue *z = invoke(ctx, "S94.subset.zeta.v1", "subset.zeta", a, NULL, NULL, MESH_OK);
    MeshValue *r = invoke(ctx, "S94.subset.mobius.v1", "subset.mobius", z, NULL, NULL, MESH_OK);
    for (size_t mask = 0; mask < n; ++mask) {
        int sum = 0;
        for (size_t sub = mask; ; sub = (sub - 1) & mask) {
            sum += data[sub];
            if (!sub)
                break;
        }
        char text[32];
        snprintf(text, sizeof text, "%d", sum);
        expect_scalar(ctx, entry(ctx, z, mask), text);
        snprintf(text, sizeof text, "%d", data[mask]);
        expect_scalar(ctx, entry(ctx, r, mask), text);
    }
    mesh_value_release(r);
    mesh_value_release(z);
    mesh_value_release(a);
}

int main(void)
{
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    const size_t live = mesh_context_usage(ctx).live_bytes;
    compare(ctx, 4);
    for (size_t n = 1; n <= 64; n *= 2)
        compare(ctx, n);

    const int data[] = {2, 3, 4};
    const uint64_t ids[] = {1, 0};
    MeshValue *bad = coordinates(ctx, 3, data, NULL);
    invoke(ctx, NULL, "subset.zeta", bad, NULL, NULL, MESH_INVALID);
    mesh_value_release(bad);
    bad = coordinates(ctx, 2, data, ids);
    invoke(ctx, NULL, "subset.mobius", bad, NULL, NULL, MESH_INVALID);
    mesh_value_release(bad);
    const uint32_t one = 1, two = 2, three = 3;
    const MeshNumberInput fractions[] = {
        {.numerator = {1, 1, &one}, .denominator = {1, 1, &two}},
        {.numerator = {-1, 1, &one}, .denominator = {1, 1, &three}}
    };
    const MeshNumericVectorInput table = {MESH_DOMAIN_Q, 2, NULL, fractions};
    MeshValue *v = NULL;
    assert(mesh_value_import(ctx, "vector.number@1", &table, sizeof table, &v) == MESH_OK);
    MeshValue *z = invoke(ctx, NULL, "subset.zeta", v, NULL, NULL, MESH_OK);
    expect_scalar(ctx, entry(ctx, z, 1), "1/6");
    mesh_value_release(z);
    mesh_value_release(v);
    assert(mesh_context_usage(ctx).live_bytes == live);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    puts("registration_oracle S94.subset.zeta.v1 inputs=4 domain=4 case=submask-sums checks=128");
    puts("registration_oracle S94.subset.mobius.v1 inputs=4 domain=4 case=round-trip checks=127");
    return 0;
}
