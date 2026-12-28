/* Graded Taylor arithmetic checked against explicit derivatives, geometric
 * series, a first-order S45 directional pass and a wide rational identity. */
#include <mesh/formats/expression.h>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define U(k, v) {k, MESH_ATTR_U64, {.u64 = (v)}}

static MeshValue *call(MeshContext *ctx, const char *suffix, MeshValue *a, const MeshValue *b,
                       const MeshAttr *attrs, size_t count, MeshApiStatus want)
{
    char op[48], pin[64];
    snprintf(op, sizeof op, "jet.%s", suffix);
    snprintf(pin, sizeof pin, "S79.jet.%s.v1", suffix);
    const MeshRequest req = {op, attrs, count};
    const MeshValue *args[] = {a, b};
    MeshValue *marker = a;
    const size_t live = mesh_context_usage(ctx).live_bytes;
    MeshValue *out = marker;
    const MeshApiStatus s = mesh_call_specialist(ctx, pin, &req, args, b ? 2 : 1, NULL, &out);
    if (s != want)
        fprintf(stderr, "%s got %s expected %s (%s)\n", pin, mesh_status_string(s),
                mesh_status_string(want), mesh_context_diagnostic(ctx).message);
    assert(s == want);
    if (s != MESH_OK)
        assert(out == marker && mesh_context_usage(ctx).live_bytes == live);
    return s == MESH_OK ? out : NULL;
}

static MeshValue *vector(MeshContext *ctx, size_t n, const int *a, const uint64_t *ids)
{
    MeshNumberInput x[45] = {0};
    uint32_t words[45];
    assert(n <= 45);
    for (size_t i = 0; i < n; ++i)
        if (a[i]) {
            words[i] = (uint32_t)(a[i] < 0 ? -a[i] : a[i]);
            x[i] = (MeshNumberInput){.numerator = {a[i] < 0 ? -1 : 1, 1, &words[i]}};
        }
    MeshNumericVectorInput input = {MESH_DOMAIN_Q, n, ids, x};
    MeshValue *v = NULL;
    assert(mesh_value_import(ctx, "vector.number@1", &input, sizeof input, &v) == MESH_OK);
    return v;
}

static MeshValue *jet(MeshContext *ctx, size_t d, size_t p, size_t n, const int *a)
{
    MeshValue *v = vector(ctx, n, a, NULL);
    const MeshAttr shape[] = {U("dimensions", d), U("order", p)};
    MeshValue *out = call(ctx, "build", v, NULL, shape, 2, MESH_OK);
    mesh_value_release(v);
    MeshValueInfo info;
    assert(mesh_value_describe(out, &info) == MESH_OK);
    assert(info.terms_upper == n && info.domain == MESH_DOMAIN_Q);
    return out;
}

static MeshValue *derivative(MeshContext *ctx, MeshValue *f, size_t i)
{
    const MeshAttr index = U("index", i);
    return call(ctx, "derivative", f, NULL, &index, 1, MESH_OK);
}

static void derivatives(MeshContext *ctx, MeshValue *f, size_t n, const int *want)
{
    for (size_t i = 0; i < n; ++i) {
        MeshValue *value = derivative(ctx, f, i);
        int64_t x;
        assert(mesh_value_get_i64(ctx, value, &x) == MESH_OK);
        assert(x == want[i]);
        mesh_value_release(value);
    }
}

static void expect_text(MeshContext *ctx, MeshValue *f, size_t i, const char *want)
{
    MeshValue *value = derivative(ctx, f, i);
    MeshBlob text = {0};
    assert(mesh_value_export(ctx, value, "text/canonical", NULL, 0, &text) == MESH_OK);
    assert(!strcmp(text.data, want));
    mesh_blob_release(ctx, &text);
    mesh_value_release(value);
}

static void mixed(MeshContext *ctx)
{
    /* Graded within each row, with x before y. The cubic terms in the
     * inverse of 1-x-y all have derivative 6, including the mixed terms. */
    MeshValue *f = jet(ctx, 2, 3, 10, (int[10]){1, -1, -1});
    MeshValue *g = jet(ctx, 2, 3, 10, (int[10]){0, 1, 2});
    derivatives(ctx, f, 10, (int[10]){1, -1, -1});
    MeshValue *sum = call(ctx, "add", f, g, NULL, 0, MESH_OK);
    derivatives(ctx, sum, 10, (int[10]){1, 0, 1});
    MeshValue *recip = call(ctx, "reciprocal", f, NULL, NULL, 0, MESH_OK);
    derivatives(ctx, recip, 10, (int[]){1, 1, 1, 2, 2, 2, 6, 6, 6, 6});
    MeshValue *one = call(ctx, "multiply", f, recip, NULL, 0, MESH_OK);
    derivatives(ctx, one, 10, (int[10]){1});
    const MeshAttr axis = U("axis", 1);
    /* y -> x+2y gives the geometric series in 2(x+y). */
    MeshValue *q = call(ctx, "compose", recip, g, &axis, 1, MESH_OK);
    derivatives(ctx, q, 10, (int[]){1, 2, 2, 8, 8, 8, 48, 48, 48, 48});
    call(ctx, "reciprocal", g, NULL, NULL, 0, MESH_INVALID);
    call(ctx, "compose", g, f, &axis, 1, MESH_INVALID);
    call(ctx, "compose", g, g, &(MeshAttr)U("axis", 2), 1, MESH_INVALID);
    call(ctx, "derivative", f, NULL, &(MeshAttr)U("index", 10), 1, MESH_INVALID);
    mesh_value_release(q);
    mesh_value_release(one);
    mesh_value_release(recip);
    mesh_value_release(sum);
    mesh_value_release(g);
    mesh_value_release(f);
}

/* Exercise heap-owned coefficients first so registration fault injection
 * reaches limb allocation during published and temporary arithmetic. */
static void wide(MeshContext *ctx)
{
    const uint32_t limbs[] = {0, 0, 65536}, one = 1;
    const MeshNumberInput data[] = {{.numerator = {1, 3, limbs}}, {.numerator = {1, 1, &one}}};
    const MeshNumericVectorInput input = {MESH_DOMAIN_Q, 2, NULL, data};
    MeshValue *v = NULL;
    assert(mesh_value_import(ctx, "vector.number@1", &input, sizeof input, &v) == MESH_OK);
    const MeshAttr shape[] = {U("dimensions", 1), U("order", 1)};
    MeshValue *f = call(ctx, "build", v, NULL, shape, 2, MESH_OK);
    MeshValue *sum = call(ctx, "add", f, f, NULL, 0, MESH_OK);
    expect_text(ctx, sum, 0, "2417851639229258349412352");
    MeshValue *square = call(ctx, "multiply", f, f, NULL, 0, MESH_OK);
    expect_text(ctx, square, 1, "2417851639229258349412352");
    MeshValue *inverse = call(ctx, "reciprocal", f, NULL, NULL, 0, MESH_OK);
    expect_text(ctx, inverse, 1, "-1/1461501637330902918203684832716283019655932542976");
    MeshValue *g = jet(ctx, 1, 1, 2, (int[]){0, -1});
    const MeshAttr axis = U("axis", 0);
    MeshValue *composed = call(ctx, "compose", square, g, &axis, 1, MESH_OK);
    expect_text(ctx, composed, 1, "-2417851639229258349412352");
    mesh_value_release(composed);
    mesh_value_release(g);
    mesh_value_release(inverse);
    mesh_value_release(square);
    mesh_value_release(sum);
    mesh_value_release(f);
    mesh_value_release(v);
}

static void compare_forward(MeshContext *ctx)
{
    /* The coefficient of t in (2+3t)^2 is the S45 tangent at 2 along 3. */
    const MeshExpressionNode nodes[] = {{.op = MESH_EXPR_INPUT, .slot = 0},
                                        {.op = MESH_EXPR_MULTIPLY, .left = 0, .right = 0}};
    const MeshExpressionInput program = {MESH_DOMAIN_Q, 1, 2, 1, NULL, nodes};
    MeshValue *expr = NULL, *dual = NULL, *tangent = NULL;
    assert(mesh_value_import(ctx, "expression.dag@1", &program, sizeof program, &expr) == MESH_OK);
    MeshValue *point = vector(ctx, 1, (int[]){2}, NULL);
    MeshValue *direction = vector(ctx, 1, (int[]){3}, NULL);
    const MeshValue *args[] = {expr, point, direction};
    const MeshRequest forward = {.operation_id = "calculus.directional_derivative"};
    assert(mesh_call(ctx, &forward, args, 3, NULL, &dual) == MESH_OK);
    assert(mesh_tuple_get(ctx, dual, 1, &tangent) == MESH_OK);
    int64_t dx;
    assert(mesh_value_get_i64(ctx, tangent, &dx) == MESH_OK && dx == 12);
    MeshValue *f = jet(ctx, 1, 1, 2, (int[]){2, 3});
    MeshValue *square = call(ctx, "multiply", f, f, NULL, 0, MESH_OK);
    derivatives(ctx, square, 2, (int[]){4, (int)dx});
    mesh_value_release(square);
    mesh_value_release(f);
    mesh_value_release(tangent);
    mesh_value_release(dual);
    mesh_value_release(direction);
    mesh_value_release(point);
    mesh_value_release(expr);
}

static void guards(MeshContext *ctx)
{
    const MeshAttr shape[] = {U("dimensions", 1), U("order", 1)};
    MeshValue *v = vector(ctx, 2, (int[]){1, 2}, (uint64_t[]){1, 0});
    call(ctx, "build", v, NULL, shape, 2, MESH_INVALID);
    call(ctx, "build", v, NULL, shape, 1, MESH_INVALID);
    const MeshAttr huge[] = {U("dimensions", 100), U("order", 100)};
    call(ctx, "build", v, NULL, huge, 2, MESH_BUDGET);
    mesh_value_release(v);
    MeshValue *f = jet(ctx, 2, 0, 1, (int[]){2});
    MeshValue *inverse = call(ctx, "reciprocal", f, NULL, NULL, 0, MESH_OK);
    expect_text(ctx, inverse, 0, "1/2");
    MeshValue *g = jet(ctx, 1, 0, 1, (int[]){1});
    call(ctx, "add", f, g, NULL, 0, MESH_INVALID);
    mesh_value_release(g);
    mesh_value_release(inverse);
    mesh_value_release(f);
}

int main(void)
{
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    const size_t before = mesh_context_usage(ctx).live_bytes;
    wide(ctx);
    mixed(ctx);
    compare_forward(ctx);
    /* (x1 + ... + x8)^2 has every second partial equal to two. */
    const int linear[45] = {0, 1, 1, 1, 1, 1, 1, 1, 1};
    MeshValue *f = jet(ctx, 8, 2, 45, linear);
    MeshValue *square = call(ctx, "multiply", f, f, NULL, 0, MESH_OK);
    int expected[45] = {0};
    for (size_t i = 9; i < 45; ++i)
        expected[i] = 2;
    derivatives(ctx, square, 45, expected);
    mesh_value_release(square);
    mesh_value_release(f);
    guards(ctx);
    assert(mesh_context_usage(ctx).live_bytes == before);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    puts("registration_oracle S79.jet.build.v1 inputs=4 domain=4 case=graded-basis checks=10");
    puts("registration_oracle S79.jet.add.v1 inputs=4,4 domain=4 case=linear-sum checks=10");
    puts("registration_oracle S79.jet.multiply.v1 inputs=4,4 domain=4 case=truncated-identity checks=10");
    puts("registration_oracle S79.jet.multiply.v1 inputs=4,4 domain=4 case=eight-axis-hessian checks=45");
    puts("registration_oracle S79.jet.reciprocal.v1 inputs=4 domain=4 case=geometric-series checks=10");
    puts("registration_oracle S79.jet.compose.v1 inputs=4,4 domain=4 case=variable-substitution checks=10");
    puts("registration_oracle S79.jet.derivative.v1 inputs=4 domain=4 case=mixed-factorials checks=10");
    return 0;
}
