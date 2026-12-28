#include <mesh/formats/expression.h>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define PIN "S86.expression.hvp.v1"
static const uint64_t ids[] = {17, 4};
static const MeshRequest request = {.operation_id = "calculus.hvp"};

static MeshValue *vector(MeshContext *ctx, int x, int y, const uint64_t *labels)
{
    const int data[] = {x, y};
    uint32_t words[2];
    MeshNumberInput entries[2] = {0};
    for (size_t i = 0; i < 2; ++i) {
        if (data[i]) {
            words[i] = (uint32_t)(data[i] < 0 ? -data[i] : data[i]);
            entries[i].numerator = (MeshIntegerInput){data[i] < 0 ? -1 : 1, 1, words + i};
        }
    }
    const MeshNumericVectorInput input = {MESH_DOMAIN_Q, 2, labels, entries};
    MeshValue *out = NULL;
    assert(mesh_value_import(ctx, "vector.number@1", &input, sizeof input, &out) == MESH_OK);
    return out;
}

static MeshValue *expression(MeshContext *ctx, const MeshExpressionNode *nodes, size_t n, size_t root)
{
    const MeshExpressionInput input = {MESH_DOMAIN_Q, 2, n, root, ids, nodes};
    MeshValue *out = NULL;
    assert(mesh_value_import(ctx, "expression.dag@1", &input, sizeof input, &out) == MESH_OK);
    return out;
}

static void check(MeshContext *ctx, MeshValue *dag, MeshValue *x, MeshValue *v, MeshApiStatus want,
                  const char *first, const char *second)
{
    const MeshValue *args[] = {dag, x, v};
    const char *expected[] = {first, second};
    const size_t live = mesh_context_usage(ctx).live_bytes;
    for (size_t pinned = 0; pinned < 2; ++pinned) {
        MeshValue *out = dag;
        MeshApiStatus status = pinned ? mesh_call_specialist(ctx, PIN, &request, args, 3, NULL, &out)
                                      : mesh_call(ctx, &request, args, 3, NULL, &out);
        assert(status == want);
        if (status == MESH_OK) {
            MeshValueInfo info;
            assert(mesh_value_describe(out, &info) == MESH_OK);
            assert(info.domain == MESH_DOMAIN_Q && info.guarantee == MESH_PRECISION_EXACT);
            for (size_t i = 0; i < 2; ++i) {
                MeshAxisGroup axis;
                assert(mesh_value_axis_group(out, "domain", i, &axis) == MESH_OK && axis.id_base == ids[i]);
                const MeshAttr attr = {"index", MESH_ATTR_U64, {.u64 = i}};
                const MeshRequest entry = {"vector.entry", &attr, 1};
                const MeshValue *arg[] = {out};
                MeshValue *value = NULL;
                MeshBlob text = {0};
                assert(mesh_call(ctx, &entry, arg, 1, NULL, &value) == MESH_OK);
                assert(mesh_value_export(ctx, value, "text/canonical", NULL, 0, &text) == MESH_OK);
                assert(!strcmp(text.data, expected[i]));
                mesh_blob_release(ctx, &text);
                mesh_value_release(value);
            }
            mesh_value_release(out);
        } else {
            assert(out == dag);
        }
        assert(mesh_context_usage(ctx).live_bytes == live);
    }
}

/* Repeated input slots and two edges into a shared sum at x+y=0.
 * The sum has zero adjoint and nonzero directional adjoint. */
static void shared(MeshContext *ctx)
{
    const MeshExpressionNode nodes[] = {
        {.op = MESH_EXPR_INPUT, .slot = 0}, {.op = MESH_EXPR_INPUT, .slot = 1},
        {.op = MESH_EXPR_ADD, .left = 0, .right = 1},
        {.op = MESH_EXPR_MULTIPLY, .left = 2, .right = 2},
        {.op = MESH_EXPR_INPUT, .slot = 0},
        {.op = MESH_EXPR_POWER, .left = 4, .exponent = 2},
        {.op = MESH_EXPR_ADD, .left = 3, .right = 5},
        {.op = MESH_EXPR_DIVIDE, .left = 1, .right = 2}, /* unreachable pole */
    };
    MeshValue *dag = expression(ctx, nodes, 8, 6);
    MeshValue *x = vector(ctx, 1, -1, ids), *v = vector(ctx, 3, 2, ids);
    check(ctx, dag, x, v, MESH_OK, "16", "10");
    MeshValue *bad = vector(ctx, 1, -1, NULL);
    check(ctx, dag, x, bad, MESH_INVALID, NULL, NULL);
    check(ctx, dag, bad, v, MESH_INVALID, NULL, NULL);
    mesh_value_release(bad);
    mesh_value_release(v);
    mesh_value_release(x);
    mesh_value_release(dag);
}

static void rational(MeshContext *ctx)
{
    /* x/y + y^-2 has Hxy=-1/y² and Hyy=2x/y³+6/y⁴. */
    const MeshExpressionNode nodes[] = {
        {.op = MESH_EXPR_INPUT, .slot = 0}, {.op = MESH_EXPR_INPUT, .slot = 1},
        {.op = MESH_EXPR_DIVIDE, .left = 0, .right = 1},
        {.op = MESH_EXPR_POWER, .left = 1, .exponent = -2},
        {.op = MESH_EXPR_ADD, .left = 2, .right = 3},
        {.op = MESH_EXPR_SUBTRACT, .left = 2, .right = 2},
    };
    MeshValue *dag = expression(ctx, nodes, 6, 4);
    MeshValue *x = vector(ctx, 3, 2, ids), *v = vector(ctx, 1, 2, ids);
    check(ctx, dag, x, v, MESH_OK, "-1/2", "2");
    MeshValue *zero = vector(ctx, 0, 0, ids);
    check(ctx, dag, x, zero, MESH_OK, "0", "0");
    mesh_value_release(dag);
    for (size_t root = 3; root <= 5; ++root) {
        dag = expression(ctx, nodes, 6, root);
        check(ctx, dag, zero, zero, MESH_INVALID, NULL, NULL);
        mesh_value_release(dag);
    }
    mesh_value_release(zero);
    mesh_value_release(v);
    mesh_value_release(x);
}

static void powers(MeshContext *ctx)
{
    MeshExpressionNode nodes[] = {{.op = MESH_EXPR_INPUT}, {.op = MESH_EXPR_POWER}};
    MeshValue *zero = vector(ctx, 0, 0, ids), *v = vector(ctx, 1, 0, ids);
    for (int64_t e = 0; e <= 3; ++e) {
        nodes[1].exponent = e;
        MeshValue *dag = expression(ctx, nodes, 2, 1);
        check(ctx, dag, zero, v, MESH_OK, e == 2 ? "2" : "0", "0");
        mesh_value_release(dag);
    }
    nodes[1].exponent = INT64_MIN;
    MeshValue *dag = expression(ctx, nodes, 2, 1);
    check(ctx, dag, v, v, MESH_OK, "85070591730234615875067023894796828672", "0");
    MeshValue *large = vector(ctx, 2, 0, ids);
    check(ctx, dag, large, v, MESH_BUDGET, NULL, NULL);
    mesh_value_release(large);
    mesh_value_release(dag);
    mesh_value_release(v);
    mesh_value_release(zero);
}

/* Both DAGs have identical first-order bounds but distinct HVP widths. */
static void plan_reuse(MeshContext *ctx)
{
    MeshExpressionNode nodes[] = {
        {.op = MESH_EXPR_INPUT, .slot = 0}, {.op = MESH_EXPR_INPUT, .slot = 1},
        {.op = MESH_EXPR_MULTIPLY, .left = 1, .right = 0},
        {.op = MESH_EXPR_ADD, .left = 2, .right = 2},
        {.op = MESH_EXPR_MULTIPLY, .left = 3, .right = 1},
    };
    MeshValue *first = expression(ctx, nodes, 5, 4);
    nodes[3].op = MESH_EXPR_MULTIPLY;
    nodes[4].op = MESH_EXPR_ADD;
    nodes[4].right = 0;
    MeshValue *second = expression(ctx, nodes, 5, 4);
    MeshValue *x = vector(ctx, 1, 2, ids);
    const MeshRequest gradient = {.operation_id = "calculus.gradient"};
    for (size_t n = 2; n <= 3; ++n) {
        MeshGraph *graph = NULL;
        MeshPlan *plan = NULL;
        MeshNodeId slots[3], root;
        assert(mesh_graph_create(ctx, &graph) == MESH_OK);
        for (size_t i = 0; i < n; ++i)
            assert(mesh_graph_input(graph, i, slots + i) == MESH_OK);
        assert(mesh_graph_add(graph, n == 2 ? &gradient : &request, slots, n, &root) == MESH_OK);
        assert(mesh_graph_set_outputs(graph, &root, 1) == MESH_OK);
        const MeshValue *args[] = {first, x, x};
        assert(mesh_plan_compile(ctx, graph, args, n, NULL, &plan) == MESH_OK);
        args[0] = second;
        MeshValue *out = NULL;
        assert(mesh_plan_run(ctx, plan, args, n, &out, 1) == (n == 2 ? MESH_OK : MESH_STALE_PLAN));
        if (out)
            mesh_value_release(out);
        mesh_plan_release(plan);
        mesh_graph_release(graph);
    }
    mesh_value_release(x);
    mesh_value_release(second);
    mesh_value_release(first);
}

int main(void)
{
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    const size_t before = mesh_context_usage(ctx).live_bytes;
    plan_reuse(ctx);
    shared(ctx);
    rational(ctx);
    powers(ctx);
    assert(mesh_context_usage(ctx).live_bytes == before);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    puts("registration_oracle S86.expression.hvp.v1 inputs=4,4,4 domain=4 case=shared-zero-adjoint checks=2");
    puts("registration_oracle S86.expression.hvp.v1 inputs=4,4,4 domain=4 case=rational-curvature checks=4");
    puts("registration_oracle S86.expression.hvp.v1 inputs=4,4,4 domain=4 case=signed-powers checks=10");
    return 0;
}
