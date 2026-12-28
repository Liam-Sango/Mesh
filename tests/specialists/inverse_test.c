/* Replay S74 reports against exact solutions and a contraction boundary
 * closer to one than binary64 can distinguish. */
#include <mesh/formats/inverse.h>
#include <mesh/formats/vector.h>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PIN "S74.inverse.certify.v1"
#define Q MESH_DOMAIN_Q
static const MeshRequest request = {.operation_id = "linear.certify_inverse"};

static MeshNumberInput ratio(int numerator, int denominator)
{
    static const uint32_t digit[] = {0, 1, 2, 3, 4, 5, 6};
    assert(abs(numerator) <= 6 && denominator >= 1 && denominator <= 6);
    if (!numerator)
        return (MeshNumberInput){0};
    return (MeshNumberInput){.numerator = {numerator < 0 ? -1 : 1, 1, digit + abs(numerator)},
                             .denominator = {1, 1, digit + denominator}};
}

static MeshValue *vector(MeshContext *ctx, size_t n, const MeshNumberInput *x, const uint64_t *ids)
{
    MeshNumericVectorInput spec = {Q, n, ids, x};
    MeshValue *v = NULL;
    assert(mesh_value_import(ctx, "vector.number@1", &spec, sizeof spec, &v) == MESH_OK);
    return v;
}

static MeshValue *load(MeshContext *ctx, const MeshInverseInput *spec)
{
    MeshValue *v = NULL;
    assert(mesh_value_import(ctx, "linear.inverse@1", spec, sizeof *spec, &v) == MESH_OK);
    return v;
}

static MeshValue *call(MeshContext *ctx, MeshValue *p, MeshValue *b, MeshValue *x, MeshApiStatus expected)
{
    const MeshValue *args[] = {p, b, x};
    MeshValue *v = p;
    MeshAccounting before = mesh_context_usage(ctx);
    MeshApiStatus s = mesh_call_specialist(ctx, PIN, &request, args, 3, NULL, &v);
    assert(s == expected);
    if (s == MESH_OK)
        return v;
    MeshAccounting after = mesh_context_usage(ctx);
    assert(v == p && after.live_bytes == before.live_bytes && after.charged_work > before.charged_work);
    return NULL;
}

static void check(MeshContext *ctx, MeshValue *v, size_t index, const char *expected)
{
    const MeshAttr attr = {"index", MESH_ATTR_U64, {.u64 = index}};
    const MeshRequest entry = {"vector.entry", &attr, 1};
    const MeshValue *args[] = {v};
    MeshValue *cell = NULL;
    MeshBlob blob = {0};
    assert(mesh_call(ctx, &entry, args, 1, NULL, &cell) == MESH_OK);
    assert(mesh_value_export(ctx, cell, "text/canonical", NULL, 0, &blob) == MESH_OK);
    assert(!strcmp(blob.data, expected));
    mesh_blob_release(ctx, &blob);
    mesh_value_release(cell);
}

static void cancellation(MeshContext *ctx)
{
    /* M = adj(A)/6 gives MA = 5I/6. The exact solution is (0,1).
     * r = (1/3,7/2), so ||Mr|| = 10/9 and the bound 4/3 is attained. */
    const size_t rows[] = {0, 2, 4}, columns[] = {0, 1, 0, 1};
    MeshNumberInput a[] = {ratio(2, 1), ratio(1, 1), ratio(1, 1), ratio(3, 1)};
    MeshNumberInput m[] = {ratio(3, 6), ratio(-1, 6), ratio(-1, 6), ratio(2, 6)};
    MeshInverseInput spec = {{Q, 2, 2, 4, rows, columns, 3, 4, a, 4},
                             {Q, 2, 2, 4, rows, columns, 3, 4, m, 4}};
    MeshValue *pair = load(ctx, &spec), *b = vector(ctx, 2, a + 2, NULL);
    MeshNumberInput proposal[] = {ratio(1, 2), ratio(-1, 3)};
    MeshValue *x = vector(ctx, 2, proposal, NULL);
    m[1] = ratio(1, 1);
    MeshValue *corrupt = load(ctx, &spec);
    call(ctx, corrupt, b, x, MESH_GUARANTEE);
    mesh_value_release(corrupt);
    MeshValue *v = call(ctx, pair, b, x, MESH_OK);
    const char *want[] = {"1/2", "-1/3", "7/2", "1/6", "4/3"};
    for (size_t i = 0; i < 5; ++i)
        check(ctx, v, i, want[i]);
    mesh_value_release(v);
    MeshValue *wrong = vector(ctx, 2, proposal, (uint64_t[]){1, 0});
    call(ctx, pair, wrong, x, MESH_INVALID);
    call(ctx, pair, b, wrong, MESH_INVALID);
    mesh_value_release(wrong);
    spec.m.columns = 3;
    v = pair;
    assert(mesh_value_import(ctx, "linear.inverse@1", &spec, sizeof spec, &v) == MESH_INVALID && v == pair);
    spec.m.columns = 2;
    spec.m.column_indices = (size_t[]){0, 1, 1, 1};
    assert(mesh_value_import(ctx, "linear.inverse@1", &spec, sizeof spec, &v) == MESH_INVALID && v == pair);
    mesh_value_release(x);
    mesh_value_release(b);
    mesh_value_release(pair);
}

static void nonsymmetric(MeshContext *ctx)
{
    /* MA has an off-diagonal 1/2, while AM would give 1/3. */
    const size_t rows[] = {0, 2, 3}, columns[] = {0, 1, 1}, diag[] = {0, 1, 2};
    MeshNumberInput a[] = {ratio(2, 1), ratio(1, 1), ratio(3, 1)}, m[] = {ratio(1, 2), ratio(1, 3)};
    MeshInverseInput spec = {{Q, 2, 2, 3, rows, columns, 3, 3, a, 3},
                             {Q, 2, 2, 2, diag, diag, 3, 2, m, 2}};
    MeshValue *pair = load(ctx, &spec), *b = vector(ctx, 2, a + 1, NULL);
    MeshNumberInput proposal[] = {ratio(1, 1), ratio(-1, 1)};
    MeshValue *x = vector(ctx, 2, proposal, NULL);
    const MeshValue *args[] = {pair, b, x};
    MeshGraph *g = NULL;
    MeshPlan *plan = NULL;
    MeshNodeId nodes[3], output;
    assert(mesh_graph_create(ctx, &g) == MESH_OK);
    for (size_t i = 0; i < 3; ++i)
        assert(mesh_graph_input(g, i, nodes + i) == MESH_OK);
    assert(mesh_graph_add(g, &request, nodes, 3, &output) == MESH_OK);
    assert(mesh_graph_set_outputs(g, &output, 1) == MESH_OK);
    assert(mesh_plan_compile(ctx, g, args, 3, NULL, &plan) == MESH_OK);
    mesh_graph_release(g);
    MeshValue *v = NULL;
    assert(mesh_plan_run(ctx, plan, args, 3, &v, 1) == MESH_OK);
    check(ctx, v, 2, "6");
    check(ctx, v, 3, "1/2");
    check(ctx, v, 4, "4");
    mesh_value_release(v);
    /* Same metadata, different signs. Replay must redo the MA check. */
    m[0] = ratio(-1, 2);
    MeshValue *bad = load(ctx, &spec);
    args[0] = bad;
    v = pair;
    size_t live = mesh_context_usage(ctx).live_bytes;
    assert(mesh_plan_run(ctx, plan, args, 3, &v, 1) == MESH_GUARANTEE);
    assert(v == pair && mesh_context_usage(ctx).live_bytes == live);
    mesh_value_release(bad);
    mesh_plan_release(plan);
    mesh_value_release(x);
    mesh_value_release(b);
    mesh_value_release(pair);
}

static void width_limit(void)
{
    const size_t diag[] = {0, 1};
    MeshNumberInput one = ratio(1, 1);
    MeshCsrInput identity = {Q, 1, 1, 1, diag, diag, 2, 1, &one, 1};
    MeshInverseInput spec = {identity, identity};
    /* This probe reserves nine bits even though the exact report is tiny. */
    for (size_t cap = 8; cap <= 9; ++cap) {
        MeshContext *ctx = NULL;
        MeshConfig config = mesh_config_default();
        config.budget.max_coefficient_bits = cap;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        MeshValue *pair = load(ctx, &spec), *b = vector(ctx, 1, &one, NULL);
        MeshValue *v = call(ctx, pair, b, b, cap == 9 ? MESH_OK : MESH_BUDGET);
        if (v) {
            MeshValueInfo info;
            assert(mesh_value_describe(v, &info) == MESH_OK && info.coefficient_bits_upper == 1);
            mesh_value_release(v);
        }
        mesh_value_release(b);
        mesh_value_release(pair);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
}

typedef struct { size_t calls, fail, live; } Fault;

static void *allocate(void *state, size_t bytes)
{
    Fault *f = state;
    void *ptr = ++f->calls == f->fail ? NULL : malloc(bytes);
    if (ptr)
        ++f->live;
    return ptr;
}

static void *resize(void *state, void *ptr, size_t bytes)
{
    Fault *f = state;
    if (!ptr)
        return allocate(state, bytes);
    return ++f->calls == f->fail ? NULL : realloc(ptr, bytes);
}

static void release(void *state, void *ptr)
{
    Fault *f = state;
    assert(ptr && f->live);
    --f->live;
    free(ptr);
}

static void boundary(MeshContext *ctx, Fault *fault)
{
    const size_t diag[] = {0, 1};
    const uint32_t large[] = {1, 0, 1};
    MeshNumberInput a = ratio(1, 1), m = a, zero = {0};
    m.denominator = (MeshIntegerInput){1, 3, large};
    MeshInverseInput spec = {{Q, 1, 1, 1, diag, diag, 2, 1, &a, 1},
                             {Q, 1, 1, 1, diag, diag, 2, 1, &m, 1}};
    MeshValue *b = vector(ctx, 1, &a, NULL), *x = vector(ctx, 1, &zero, NULL);
    size_t before = fault->calls;
    MeshValue *pair = load(ctx, &spec);
    size_t count = fault->calls - before;
    for (size_t i = 1; i <= count; ++i) {
        size_t live = mesh_context_usage(ctx).live_bytes;
        MeshValue *sentinel = b;
        fault->fail = fault->calls + i;
        assert(mesh_value_import(ctx, "linear.inverse@1", &spec, sizeof spec, &sentinel) == MESH_NOMEM);
        fault->fail = 0;
        assert(sentinel == b && mesh_context_usage(ctx).live_bytes == live);
    }
    before = fault->calls;
    MeshValue *v = call(ctx, pair, b, x, MESH_OK);
    count = fault->calls - before;
    check(ctx, v, 1, "1");
    check(ctx, v, 2, "18446744073709551616/18446744073709551617");
    check(ctx, v, 3, "1");
    mesh_value_release(v);
    for (size_t i = 1; i <= count; ++i) {
        fault->fail = fault->calls + i;
        call(ctx, pair, b, x, MESH_NOMEM);
        fault->fail = 0;
    }
    mesh_value_release(pair);
    /* Even a zero residual cannot certify q = 1 or q > 1. */
    for (int scale = 2; scale <= 3; ++scale) {
        m = ratio(scale, 1);
        pair = load(ctx, &spec);
        call(ctx, pair, b, b, MESH_GUARANTEE);
        mesh_value_release(pair);
    }
    mesh_value_release(x);
    mesh_value_release(b);
}

int main(void)
{
    Fault fault = {0};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    config.allocator = (MeshAllocator){&fault, allocate, resize, release};
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    cancellation(ctx);
    nonsymmetric(ctx);
    boundary(ctx, &fault);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    assert(!fault.live);
    width_limit();
    puts("registration_oracle " PIN " inputs=4,4,4 domain=4 case=exact-left-inverse-and-gap checks=11");
    return 0;
}
