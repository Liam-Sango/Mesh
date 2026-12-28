/* S77. Closed form coefficients and independent inverse recurrences. */
#include "dense_poly_cases.h"

#define SERIES(name) "S77.series." name ".v1", "series." name

static void check_series(MeshContext *ctx)
{
    MeshValue *one_plus_z = coordinates(ctx, 6, (int[]){1, 1, 0, 0, 0, 0}, NULL);
    MeshValue *z = coordinates(ctx, 6, (int[]){0, 1, 0, 0, 0, 0}, NULL);
    MeshValue *sum = invoke(ctx, SERIES("add"), one_plus_z, z, NULL, MESH_OK);
    MeshValue *square = invoke(ctx, SERIES("multiply"), one_plus_z, one_plus_z, NULL, MESH_OK);
    MeshValue *exp_z = invoke(ctx, SERIES("exp"), z, NULL, NULL, MESH_OK);
    MeshValue *log_one = invoke(ctx, SERIES("log"), one_plus_z, NULL, NULL, MESH_OK);
    MeshValue *recovered = invoke(ctx, NULL, "series.exp", log_one, NULL, NULL, MESH_OK);
    const char *exponential[] = {"1", "1", "1/2", "1/6", "1/24", "1/120"};
    const char *logarithm[] = {"0", "1", "-1/2", "1/3", "-1/4", "1/5"};
    for (size_t i = 0; i < 6; ++i) {
        expect_scalar(ctx, entry(ctx, sum, i), !i ? "1" : i == 1 ? "2" : "0");
        expect_scalar(ctx, entry(ctx, square, i), i == 1 ? "2" : i <= 2 ? "1" : "0");
        expect_scalar(ctx, entry(ctx, exp_z, i), exponential[i]);
        expect_scalar(ctx, entry(ctx, log_one, i), logarithm[i]);
        expect_scalar(ctx, entry(ctx, recovered, i), i <= 1 ? "1" : "0");
    }
    invoke(ctx, SERIES("log"), z, NULL, NULL, MESH_GUARANTEE);
    invoke(ctx, SERIES("exp"), one_plus_z, NULL, NULL, MESH_GUARANTEE);
    invoke(ctx, SERIES("reciprocal"), z, NULL, NULL, MESH_GUARANTEE);
    const MeshAttr bits = {"bits", MESH_ATTR_U64, {.u64 = 4}};
    invoke(ctx, SERIES("exp"), z, NULL, &bits, MESH_BUDGET);
    MeshValue *odd = coordinates(ctx, 2, (int[]){1, 2}, (uint64_t[]){1, 2});
    invoke(ctx, SERIES("add"), z, odd, NULL, MESH_INVALID);
    invoke(ctx, SERIES("log"), odd, NULL, NULL, MESH_INVALID);
    mesh_value_release(odd);
    mesh_value_release(recovered);
    mesh_value_release(log_one);
    mesh_value_release(exp_z);
    mesh_value_release(square);
    mesh_value_release(sum);
    mesh_value_release(z);
    mesh_value_release(one_plus_z);
}

static void inverse(MeshContext *ctx, size_t n)
{
    int a[13] = {1, -1, -1}, expected[13] = {1};
    MeshValue *f = coordinates(ctx, n, a, NULL);
    MeshValue *g = invoke(ctx, SERIES("reciprocal"), f, NULL, NULL, MESH_OK);
    MeshValue *product = invoke(ctx, NULL, "series.multiply", f, g, NULL, MESH_OK);
    for (size_t i = 0; i < n; ++i) {
        char text[32];
        for (size_t j = 1; j <= i; ++j)
            expected[i] -= a[j] * expected[i - j];
        snprintf(text, sizeof text, "%d", expected[i]);
        expect_scalar(ctx, entry(ctx, g, i), text);
        expect_scalar(ctx, entry(ctx, product, i), i ? "0" : "1");
    }
    mesh_value_release(product);
    mesh_value_release(g);
    mesh_value_release(f);
}

int main(void)
{
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    /* (1 - 2^32 z)^-1 has coefficient 2^64 at degree two. */
    const uint32_t limbs[] = {0, 1};
    const MeshNumberInput terms[3] = {{.numerator = {1, 1, limbs + 1}}, {.numerator = {-1, 2, limbs}}};
    const MeshNumericVectorInput input = {MESH_DOMAIN_Q, 3, NULL, terms};
    MeshValue *v = NULL;
    assert(mesh_value_import(ctx, "vector.number@1", &input, sizeof input, &v) == MESH_OK);
    const MeshAttr bits = {"bits", MESH_ATTR_U64, {.u64 = 65}};
    MeshValue *wide = invoke(ctx, SERIES("reciprocal"), v, NULL, &bits, MESH_OK);
    expect_scalar(ctx, entry(ctx, wide, 2), "18446744073709551616");
    mesh_value_release(wide);
    invoke(ctx, SERIES("reciprocal"), v, NULL, NULL, MESH_BUDGET);
    mesh_value_release(v);
    check_series(ctx);
#if SIZE_MAX > UINT32_MAX
    const int difference[256] = {1, -1};
    MeshValue *den = coordinates(ctx, 256, difference, NULL);
    MeshValue *prefix = invoke(ctx, SERIES("reciprocal"), den, NULL, NULL, MESH_OK);
    for (size_t i = 0; i < 256; ++i)
        expect_scalar(ctx, entry(ctx, prefix, i), "1");
    mesh_value_release(prefix);
    mesh_value_release(den);
#endif
    for (size_t n = 1; n <= 13; ++n)
        inverse(ctx, n);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    puts("registration_oracle S77.series.add.v1 inputs=4,4 domain=4 case=coefficient-sum checks=6");
    puts("registration_oracle S77.series.multiply.v1 inputs=4,4 domain=4 case=binomial-square checks=6");
    puts("registration_oracle S77.series.reciprocal.v1 inputs=4 domain=4 case=recurrence checks=91");
#if SIZE_MAX > UINT32_MAX
    puts("registration_oracle S77.series.reciprocal.v1 inputs=4 domain=4 case=prefix-series checks=256");
#endif
    puts("registration_oracle S77.series.log.v1 inputs=4 domain=4 case=log-one-plus-z checks=6");
    puts("registration_oracle S77.series.exp.v1 inputs=4 domain=4 case=taylor-factorials checks=6");
    return 0;
}
