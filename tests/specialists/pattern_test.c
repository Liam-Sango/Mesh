/* Independent clique fill and exact checks against S21, S22 and S71. */
#include <mesh/formats/blocks.h>
#include <mesh/formats/matrix.h>
#include <mesh/formats/vector.h>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define ANALYZE "S66.pattern.analyze.v1"
#define DESCRIBE "S66.pattern.describe.v1"
#define FACTOR "S67.ldlt.factor.v1"
#define SOLVE "S67.ldlt.solve.v1"

static MeshNumberInput number(int x)
{
    static const uint32_t digits[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9};
    assert(-9 <= x && x <= 9);
    return x ? (MeshNumberInput){.numerator = {x < 0 ? -1 : 1, 1, digits + (x < 0 ? -x : x)}}
             : (MeshNumberInput){0};
}

static MeshValue *csr(MeshContext *ctx, size_t n, const int *a)
{
    size_t offsets[5] = {0}, columns[16], nnz = 0;
    MeshNumberInput values[16];
    assert(n <= 4);
    for (size_t i = 0; i < n; ++i) {
        for (size_t j = 0; j < n; ++j)
            if (a[i * n + j]) {
                columns[nnz] = j;
                values[nnz++] = number(a[i * n + j]);
            }
        offsets[i + 1] = nnz;
    }
    MeshCsrInput input = {MESH_DOMAIN_Q, n, n, nnz, offsets, columns, n + 1, nnz, values, nnz};
    MeshValue *v = NULL;
    assert(mesh_value_import(ctx, "linear.csr@1", &input, sizeof input, &v) == MESH_OK);
    return v;
}

static MeshValue *call(MeshContext *ctx, const char *op, MeshValue *a, MeshValue *b,
                       const MeshAttr *attrs, size_t count, MeshApiStatus expected)
{
    MeshRequest req = {op, attrs, count};
    const MeshValue *args[] = {a, b};
    MeshValue *v = a;
    MeshAccounting before = mesh_context_usage(ctx);
    const char *pin = NULL;
    if (!strcmp(op, "linear.elimination_pattern"))
        pin = ANALYZE;
    else if (!strcmp(op, "linear.describe_pattern"))
        pin = DESCRIBE;
    else if (!strcmp(op, "linear.ldlt"))
        pin = FACTOR;
    else if (!strcmp(op, "linear.solve")) {
        MeshValueInfo info;
        assert(mesh_value_describe(a, &info) == MESH_OK);
        if (!strcmp(info.format_id, "linear.ldlt@1"))
            pin = SOLVE;
    }
    MeshApiStatus s = pin ? mesh_call_specialist(ctx, pin, &req, args, b ? 2 : 1, NULL, &v)
                          : mesh_call(ctx, &req, args, b ? 2 : 1, NULL, &v);
    if (s != expected)
        fprintf(stderr, "%s returned %d, expected %d (%s)\n", op, s, expected,
                mesh_context_diagnostic(ctx).message);
    assert(s == expected);
    if (s != MESH_OK) {
        MeshAccounting after = mesh_context_usage(ctx);
        assert(v == a && before.live_bytes == after.live_bytes && after.charged_work > before.charged_work);
        return NULL;
    }
    return v;
}

static int64_t entry(MeshContext *ctx, MeshValue *v, size_t i)
{
    MeshAttr attr = {.key = "index", .kind = MESH_ATTR_U64, .as.u64 = i};
    MeshValue *x = call(ctx, "vector.entry", v, NULL, &attr, 1, MESH_OK);
    int64_t y;
    assert(mesh_value_get_i64(ctx, x, &y) == MESH_OK);
    mesh_value_release(x);
    return y;
}

static MeshValue *pattern(MeshContext *ctx, MeshValue *a, const uint64_t *order, size_t n,
                          size_t width, MeshApiStatus expected)
{
    const MeshAttr attrs[] = {{.key = "order", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {order, n}},
                              {.key = "width", .kind = MESH_ATTR_U64, .as.u64 = width}};
    return call(ctx, "linear.elimination_pattern", a, NULL, attrs, width == SIZE_MAX ? 1 : 2, expected);
}

/* Compare every simple four-vertex graph against explicit clique completion.
 * Include disconnected graphs and both center-first and center-last stars. */
static void fill_oracle(MeshContext *ctx)
{
    for (unsigned mask = 0; mask < 64; ++mask) {
        const uint64_t order[] = {2, 0, 3, 1};
        int a[16] = {0};
        unsigned bit = 1;
        for (size_t i = 0; i < 4; ++i)
            for (size_t j = i + 1; j < 4; ++j, bit <<= 1)
                if (mask & bit)
                    a[4 * i + j] = a[4 * j + i] = 1;
        MeshValue *matrix = csr(ctx, 4, a);
        MeshValue *p = pattern(ctx, matrix, order, 4, SIZE_MAX, MESH_OK);
        MeshValue *report = call(ctx, "linear.describe_pattern", p, NULL, NULL, 0, MESH_OK);
        size_t want[23] = {4};
        for (size_t i = 0; i < 4; ++i) {
            size_t c = 0, parent = 4;
            for (size_t j = i + 1; j < 4; ++j) {
                if (!a[4 * order[i] + order[j]])
                    continue;
                if (!c++)
                    parent = j;
                want[17 + want[1]++] = j;
                for (size_t k = j + 1; k < 4; ++k)
                    if (a[4 * order[i] + order[k]] && !a[4 * order[j] + order[k]]) {
                        a[4 * order[j] + order[k]] = a[4 * order[k] + order[j]] = 1;
                        ++want[2];
                    }
            }
            if (c > want[3])
                want[3] = c;
            want[4] += c * c;
            want[5 + 3 * i] = order[i];
            want[6 + 3 * i] = parent;
            want[7 + 3 * i] = c;
        }
        MeshValueInfo info;
        assert(mesh_value_describe(report, &info) == MESH_OK && info.logical_axis_count_known &&
               info.logical_axis_count == 17 + want[1]);
        for (size_t i = 0; i < 17 + want[1]; ++i)
            assert(entry(ctx, report, i) == (int64_t)want[i]);
        mesh_value_release(report);
        mesh_value_release(p);
        mesh_value_release(matrix);
    }
}

static void invalid_inputs(MeshContext *ctx)
{
    const uint64_t order[] = {0, 1, 2, 3};
    const int star[] = {4, 1, 1, 1, 1, 2, 0, 0, 1, 0, 2, 0, 1, 0, 0, 2};
    MeshValue *a = csr(ctx, 4, star);
    pattern(ctx, a, order, 4, 2, MESH_GUARANTEE);
    pattern(ctx, a, (uint64_t[]){1, 2, 1, 0}, 4, 3, MESH_INVALID);
    pattern(ctx, a, (uint64_t[]){1, 2, 4, 0}, 4, 3, MESH_INVALID);
    MeshValue *p = pattern(ctx, a, (uint64_t[]){1, 2, 3, 0}, 4, 1, MESH_OK);
    MeshValue *f = call(ctx, "linear.ldlt", a, p, NULL, 0, MESH_OK);
    mesh_value_release(f);
    mesh_value_release(p);
    mesh_value_release(a);

    MeshValue *diag = csr(ctx, 2, (int[]){1, 0, 0, 1});
    p = pattern(ctx, diag, order, 2, 0, MESH_OK);
    a = csr(ctx, 2, (int[]){2, 1, 1, 2});
    call(ctx, "linear.ldlt", a, p, NULL, 0, MESH_INVALID);
    mesh_value_release(p);
    mesh_value_release(diag);
    p = pattern(ctx, a, order, 2, 1, MESH_OK);
    mesh_value_release(a);
    const int cases[][4] = {{2, 1, 0, 2}, {3, 1, 2, 3}, {1, 1, 1, 1}, {1, 2, 2, 1}, {0, 1, 1, 1}};
    for (size_t i = 0; i < 5; ++i) {
        a = csr(ctx, 2, cases[i]);
        if (!i)
            pattern(ctx, a, order, 2, 1, MESH_INVALID);
        call(ctx, "linear.ldlt", a, p, NULL, 0, i < 2 ? MESH_INVALID : MESH_GUARANTEE);
        mesh_value_release(a);
    }
    mesh_value_release(p);
}

static void repeated_rhs(MeshContext *ctx)
{
    const int data[] = {3, -1, 0, -1, 3, -1, 0, -1, 3};
    MeshNumberInput cells[9], bands[9] = {0};
    for (size_t i = 0; i < 9; ++i) {
        cells[i] = number(data[i]);
        if (data[i])
            bands[3 * (i / 3) + i % 3 + 1 - i / 3] = cells[i];
    }
    MeshBareissInput dense = {3, cells, 9};
    MeshBandedInput band = {MESH_DOMAIN_Q, 3, 1, 1, bands, 9};
    MeshValue *a = csr(ctx, 3, data), *s71 = NULL, *s22 = NULL;
    assert(mesh_value_import(ctx, "linear.bareiss@1", &dense, sizeof dense, &s71) == MESH_OK);
    assert(mesh_value_import(ctx, "linear.banded@1", &band, sizeof band, &s22) == MESH_OK);
    /* Center first induces a fill edge between the two endpoints. */
    MeshValue *p = pattern(ctx, a, (uint64_t[]){1, 2, 0}, 3, 2, MESH_OK);
    MeshValue *f = call(ctx, "linear.ldlt", a, p, NULL, 0, MESH_OK);
    mesh_value_release(p);
    mesh_value_release(a);
    a = csr(ctx, 3, data);
    const int answers[][3] = {{1, 2, 3}, {-1, 0, 2}};
    for (size_t r = 0; r < 2; ++r) {
        MeshNumberInput rhs[3];
        int b[3] = {0};
        for (size_t i = 0; i < 3; ++i) {
            for (size_t j = 0; j < 3; ++j)
                b[i] += data[3 * i + j] * answers[r][j];
            rhs[i] = number(b[i]);
        }
        MeshNumericVectorInput input = {MESH_DOMAIN_Q, 3, NULL, rhs};
        MeshValue *v = NULL;
        assert(mesh_value_import(ctx, "vector.number@1", &input, sizeof input, &v) == MESH_OK);
        MeshValue *x = call(ctx, "linear.solve", f, v, NULL, 0, MESH_OK);
        MeshValue *y = call(ctx, "linear.solve_tridiagonal", s22, v, NULL, 0, MESH_OK);
        MeshValue *z = call(ctx, "linear.solve", s71, v, NULL, 0, MESH_OK);
        MeshValue *ax = call(ctx, "linear.apply", a, x, NULL, 0, MESH_OK);
        for (size_t i = 0; i < 3; ++i) {
            int64_t value = entry(ctx, x, i);
            assert(value == answers[r][i] && value == entry(ctx, y, i) && value == entry(ctx, z, i));
            assert(entry(ctx, ax, i) == b[i]);
        }
        mesh_value_release(ax);
        mesh_value_release(z);
        mesh_value_release(y);
        mesh_value_release(x);
        mesh_value_release(v);
    }
    mesh_value_release(f);
    mesh_value_release(a);
    mesh_value_release(s71);
    mesh_value_release(s22);
}

/* Plan against the width envelope, then tighten both the report and
 * factor to a single edge. The first rational needs heap storage. */
static void graph_solve(MeshContext *ctx)
{
    const uint32_t limbs[] = {1, 0, 1};
    MeshNumberInput large = {.numerator = {1, 3, limbs}, .denominator = number(3).numerator};
    const size_t offsets[] = {0, 2, 4, 5}, columns[] = {0, 1, 0, 1, 2};
    MeshNumberInput values[] = {large, number(1), number(1), number(2), number(3)};
    MeshCsrInput matrix = {MESH_DOMAIN_Q, 3, 3, 5, offsets, columns, 4, 5, values, 5};
    MeshNumericVectorInput rhs = {MESH_DOMAIN_Q, 3, NULL, values + 2};
    MeshValue *a = NULL, *b = NULL;
    assert(mesh_value_import(ctx, "linear.csr@1", &matrix, sizeof matrix, &a) == MESH_OK);
    assert(mesh_value_import(ctx, "vector.number@1", &rhs, sizeof rhs, &b) == MESH_OK);
    const MeshValue *inputs[] = {a, b};
    const uint64_t order[] = {0, 2, 1};
    MeshAttr attr = {.key = "order", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {order, 3}};
    MeshRequest analyze = {"linear.elimination_pattern", &attr, 1};
    MeshRequest desc = {"linear.describe_pattern", NULL, 0};
    MeshRequest factor = {"linear.ldlt", NULL, 0}, solve = {"linear.solve", NULL, 0};
    MeshGraph *g = NULL;
    MeshPlan *plan = NULL;
    MeshNodeId pair[2], args[2], results[2];
    assert(mesh_graph_create(ctx, &g) == MESH_OK);
    assert(mesh_graph_input(g, 0, pair) == MESH_OK);
    assert(mesh_graph_input(g, 1, args + 1) == MESH_OK);
    assert(mesh_graph_add(g, &analyze, pair, 1, pair + 1) == MESH_OK);
    assert(mesh_graph_add(g, &desc, pair + 1, 1, results) == MESH_OK);
    assert(mesh_graph_add(g, &factor, pair, 2, args) == MESH_OK);
    assert(mesh_graph_add(g, &solve, args, 2, results + 1) == MESH_OK);
    assert(mesh_graph_set_outputs(g, results, 2) == MESH_OK);
    assert(mesh_plan_compile(ctx, g, inputs, 2, NULL, &plan) == MESH_OK);
    mesh_graph_release(g);
    MeshValue *outputs[2];
    assert(mesh_plan_run(ctx, plan, inputs, 2, outputs, 2) == MESH_OK);
    assert(entry(ctx, outputs[0], 1) == 1);
    for (size_t i = 0; i < 3; ++i)
        assert(entry(ctx, outputs[1], i) == (i != 0));
    mesh_value_release(outputs[0]);
    mesh_value_release(outputs[1]);
    mesh_plan_release(plan);
    mesh_value_release(b);
    MeshNumberInput rational_rhs[] = {large, number(1), number(3)};
    rhs.entries = rational_rhs;
    assert(mesh_value_import(ctx, "vector.number@1", &rhs, sizeof rhs, &b) == MESH_OK);
    MeshValue *p = pattern(ctx, a, order, 3, 1, MESH_OK);
    MeshValue *factor_value = call(ctx, "linear.ldlt", a, p, NULL, 0, MESH_OK);
    MeshValue *x = call(ctx, "linear.solve", factor_value, b, NULL, 0, MESH_OK);
    for (size_t i = 0; i < 3; ++i)
        assert(entry(ctx, x, i) == (i != 1));
    mesh_value_release(x);
    mesh_value_release(factor_value);
    mesh_value_release(p);
    mesh_value_release(a);
    mesh_value_release(b);
}

/* A conservative minor bound on the solved vector makes even this
 * identity residual exceed the default cumulative work budget. */
static void default_budget_residual(void)
{
    MeshContext *ctx = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    size_t offsets[11];
    uint64_t order[10];
    MeshNumberInput ones[10];
    for (size_t i = 0; i < 10; ++i) {
        offsets[i] = i;
        order[i] = i;
        ones[i] = number(1);
    }
    offsets[10] = 10;
    MeshCsrInput identity = {MESH_DOMAIN_Q, 10, 10, 10, offsets, offsets, 11, 10, ones, 10};
    MeshNumericVectorInput rhs = {MESH_DOMAIN_Q, 10, NULL, ones};
    MeshValue *a = NULL, *b = NULL;
    assert(mesh_value_import(ctx, "linear.csr@1", &identity, sizeof identity, &a) == MESH_OK);
    assert(mesh_value_import(ctx, "vector.number@1", &rhs, sizeof rhs, &b) == MESH_OK);
    MeshValue *p = pattern(ctx, a, order, 10, 0, MESH_OK);
    MeshValue *f = call(ctx, "linear.ldlt", a, p, NULL, 0, MESH_OK);
    MeshValue *x = call(ctx, "linear.solve", f, b, NULL, 0, MESH_OK);
    MeshValue *ax = call(ctx, "linear.apply", a, x, NULL, 0, MESH_OK);
    MeshValueInfo info;
    assert(mesh_value_describe(x, &info) == MESH_OK && info.coefficient_bits_upper == 1);
    for (size_t i = 0; i < 10; ++i)
        assert(entry(ctx, ax, i) == 1);
    mesh_value_release(ax);
    mesh_value_release(x);
    mesh_value_release(f);
    mesh_value_release(p);
    mesh_value_release(b);
    mesh_value_release(a);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

int main(void)
{
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    fill_oracle(ctx);
    invalid_inputs(ctx);
    repeated_rhs(ctx);
    graph_solve(ctx);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    default_budget_residual();
    puts("registration_oracle " ANALYZE " inputs=4 domain=3 case=all-four-vertex-graphs checks=64");
    puts("registration_oracle " DESCRIBE " inputs=3 domain=3 case=clique-fill-and-tree checks=1088");
    puts("registration_oracle " FACTOR " inputs=4,3 domain=4 case=pivot-and-symmetry checks=5");
    puts("registration_oracle " SOLVE " inputs=4,4 domain=4 case=band-and-dense-residual checks=6");
    return 0;
}
