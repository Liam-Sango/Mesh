#include "dense_poly_cases.h"

#define PIN "S98.taylor.advance.v1"
#define OP "taylor.advance"

static MeshValue *initial(MeshContext *ctx, uint32_t dt, uint32_t radius, uint32_t box,
                          bool backward, bool coupled)
{
    const uint32_t one = 1;
    MeshNumberInput numbers[5] = {0};
    size_t length = coupled ? 5 : 4;
    numbers[0].numerator = (MeshIntegerInput){backward ? -1 : 1, 1, &one};
    numbers[0].denominator = (MeshIntegerInput){1, 1, &dt};
    if (radius) {
        numbers[1].numerator = (MeshIntegerInput){1, 1, &one};
        numbers[1].denominator = (MeshIntegerInput){1, 1, &radius};
    }
    if (!coupled)
        numbers[2].numerator = (MeshIntegerInput){1, 1, &one};
    numbers[length - 1].numerator = (MeshIntegerInput){1, 1, &box};
    const MeshNumericVectorInput state = {MESH_DOMAIN_Q, length, NULL, numbers};
    MeshValue *v = NULL;
    assert(mesh_value_import(ctx, "vector.number@1", &state, sizeof state, &v) == MESH_OK);
    return v;
}

static void trajectories(MeshContext *ctx)
{
    MeshAttr steps = {"steps", MESH_ATTR_U64, {.u64 = 2}};
    /* x'=x. With r=1/8, h=1/4 and R=4, the center is (493/384)^2.
     * Radius recurrence e'=(4/3)e + 1/1536 gives 1031/4608. */
    const int linear[] = {1, 1, 1, 0};
    MeshValue *field = coordinates(ctx, 4, linear, NULL);
    MeshValue *state = initial(ctx, 4, 8, 4, false, false);
    MeshValue *box = invoke(ctx, PIN, OP, state, field, &steps, MESH_OK);
    expect_scalar(ctx, entry(ctx, box, 0), "70019/49152");
    expect_scalar(ctx, entry(ctx, box, 1), "276041/147456");
    mesh_value_release(box);
    mesh_value_release(state);
    mesh_value_release(field);

    /* x'=1, y'=x^2, both initially zero. The exact solution (t,t^3/3)
     * has no fourth-order tail. Exercise signed steps in both directions. */
    const int coupled[] = {1, 1, 0, 2, 1, 1, 1, 0};
    field = coordinates(ctx, 8, coupled, NULL);
    for (int back = 0; back < 2; ++back) {
        state = initial(ctx, 16, 0, 2, back != 0, true);
        box = invoke(ctx, back ? PIN : NULL, OP, state, field, &steps, MESH_OK);
        for (size_t i = 0; i < 2; ++i) {
            expect_scalar(ctx, entry(ctx, box, i), back ? "-1/8" : "1/8");
            expect_scalar(ctx, entry(ctx, box, i + 2), back ? "-1/1536" : "1/1536");
        }
        mesh_value_release(box);
        mesh_value_release(state);
    }
    mesh_value_release(field);

    /* x'=x^2, x(0)=1. Check the analytic value 16/15 and both edges.
     * The second error is (4/3+1)/2048, enclosing x(1/8)=8/7. */
    const int quadratic[] = {1, 1, 1, 1, 0};
    field = coordinates(ctx, 5, quadratic, NULL);
    state = initial(ctx, 16, 0, 2, false, false);
    steps.as.u64 = 1;
    box = invoke(ctx, NULL, OP, state, field, &steps, MESH_OK);
    expect_scalar(ctx, entry(ctx, box, 0), "4367/4096");
    expect_scalar(ctx, entry(ctx, box, 1), "4371/4096");
    assert(4367 * 15 < 16 * 4096 && 4371 * 15 > 16 * 4096);
    mesh_value_release(box);
    steps.as.u64 = 2;
    box = invoke(ctx, PIN, OP, state, field, &steps, MESH_OK);
    expect_scalar(ctx, entry(ctx, box, 0), "3948790380705865411/3458764513820540928");
    expect_scalar(ctx, entry(ctx, box, 1), "3956671680053763779/3458764513820540928");
    mesh_value_release(box);
    steps.as.u64 = 3;
    invoke(ctx, NULL, OP, state, field, &steps, MESH_BUDGET);
    mesh_value_release(field);
    mesh_value_release(state);
}

static void guards(MeshContext *ctx)
{
    MeshAttr steps = {"steps", MESH_ATTR_U64, {.u64 = 1}};
    MeshValue *state = initial(ctx, 4, 0, 2, false, false);
    const int rejected[][4] = {{1, -4, 1, 0}, {1, -100, 1, 0}, {1, 5, 0, 0},
                               {2, 1, 1, 0}, {1, 1, -1, 0}, {1, 1, 1, 1}};
    for (size_t i = 0; i < 6; ++i) {
        MeshValue *field = coordinates(ctx, i == 2 ? 3 : 4, rejected[i], NULL);
        size_t start = mesh_context_usage(ctx).charged_work;
        invoke(ctx, NULL, OP, state, field, &steps, i < 3 ? MESH_GUARANTEE : MESH_INVALID);
        assert(mesh_context_usage(ctx).charged_work > start);
        mesh_value_release(field);
    }
    const int constant[] = {1, 4, 0};
    MeshValue *field = coordinates(ctx, 3, constant, NULL);
    MeshValue *box = invoke(ctx, PIN, OP, state, field, &steps, MESH_OK);
    expect_scalar(ctx, entry(ctx, box, 0), "2");
    mesh_value_release(box);
    steps.as.u64 = 2; /* second step leaves the box */
    invoke(ctx, PIN, OP, state, field, &steps, MESH_GUARANTEE);
    steps.as.u64 = UINT64_MAX;
    invoke(ctx, PIN, OP, state, field, &steps, MESH_BUDGET);
    steps.as.u64 = 0;
    invoke(ctx, NULL, OP, state, field, &steps, MESH_INVALID);
    invoke(ctx, NULL, OP, state, field, NULL, MESH_INVALID);
    mesh_value_release(field);
    steps.as.u64 = 1;
    const uint64_t labels[] = {2, 1, 0};
    field = coordinates(ctx, 3, constant, labels);
    invoke(ctx, NULL, OP, state, field, &steps, MESH_INVALID);
    mesh_value_release(field);
    mesh_value_release(state);
}

static void default_budget(void)
{
    MeshConfig cfg = mesh_config_default();
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    const int quadratic[] = {1, 1, 1, 1, 0};
    MeshValue *field = coordinates(ctx, 5, quadratic, NULL);
    MeshValue *state = initial(ctx, 16, 0, 2, false, false);
    MeshAttr attrs[] = {{"steps", MESH_ATTR_U64, {.u64 = 1}},
                        {"arithmetic_work", MESH_ATTR_U64, {.u64 = 1}}};
    const MeshRequest req = {OP, attrs, 2};
    const MeshValue *args[] = {state, field};
    MeshValue *out = state;
    assert(mesh_call(ctx, &req, args, 2, NULL, &out) == MESH_BUDGET && out == state);
    attrs[1].as.u64 = 0;
    assert(mesh_call(ctx, &req, args, 2, NULL, &out) == MESH_INVALID && out == state);
    attrs[1].as.u64 = 1000000;
    assert(mesh_call(ctx, &req, args, 2, NULL, &out) == MESH_OK);
    expect_scalar(ctx, entry(ctx, out, 0), "4367/4096");
    mesh_value_release(out);
    out = invoke(ctx, NULL, OP, state, field, attrs, MESH_OK);
    expect_scalar(ctx, entry(ctx, out, 0), "4367/4096");
    mesh_value_release(out);
    mesh_value_release(state);
    mesh_value_release(field);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

int main(void)
{
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    const size_t live = mesh_context_usage(ctx).live_bytes;
    trajectories(ctx);
    default_budget();
    guards(ctx);
    assert(mesh_context_usage(ctx).live_bytes == live);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    puts("registration_oracle S98.taylor.advance.v1 inputs=4,4 domain=4 case=propagated-error checks=2");
    return 0;
}
