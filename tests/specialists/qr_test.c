/* S68. Compare sparse QR with dense Givens rotations and independent
 * integer normal equations, then exercise sparse fill and graph reuse. */
#include <mesh/formats/matrix.h>
#include <mesh/formats/qr.h>
#include <mesh/formats/vector.h>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#define FACTOR "S68.qr.factor.v1"
#define SOLVE "S68.qr.solve.v1"
#define APPLY "S68.qr.apply.v1"
#define TRANSPOSE "S68.qr.transpose.v1"
#define NORMS "S68.qr.norms.v1"

static MeshNumberInput number(int x)
{
    static const uint32_t digits[] = {0,1,2,3,4,5,6,7,8,9};
    assert(x >= -9 && x <= 9);
    return x ? (MeshNumberInput){.numerator = {x < 0 ? -1 : 1, 1, digits + (x < 0 ? -x : x)}}
             : (MeshNumberInput){0};
}

static MeshValue *load(MeshContext *ctx, const char *id, const void *data, size_t size)
{
    MeshValue *v = NULL;
    assert(mesh_value_import(ctx, id, data, size, &v) == MESH_OK);
    return v;
}

static MeshValue *vector(MeshContext *ctx, const int *x, size_t n)
{
    MeshNumberInput values[5];
    assert(n <= 5);
    for (size_t i = 0; i < n; ++i)
        values[i] = number(x[i]);
    MeshNumericVectorInput spec = {MESH_DOMAIN_Q, n, NULL, values};
    return load(ctx, "vector.number@1", &spec, sizeof spec);
}

static MeshValue *matrix(MeshContext *ctx, const int *a, size_t m, size_t n)
{
    size_t off[6] = {0}, col[15], nz = 0;
    MeshNumberInput values[15];
    assert(m <= 5 && n <= 3);
    for (size_t i = 0; i < m; ++i) {
        for (size_t j = 0; j < n; ++j)
            if (a[i * n + j]) {
                col[nz] = j;
                values[nz++] = number(a[i * n + j]);
            }
        off[i + 1] = nz;
    }
    MeshCsrInput spec = {MESH_DOMAIN_Q, m, n, nz, off, col, m + 1, nz, values, nz};
    return load(ctx, "linear.csr@1", &spec, sizeof spec);
}

static MeshValue *call(MeshContext *ctx, const char *pin, const char *op, MeshValue *a, MeshValue *b,
                       MeshApiStatus expected)
{
    MeshRequest req = {.operation_id = op};
    const MeshValue *args[] = {a, b};
    MeshValue *v = a;
    MeshAccounting before = mesh_context_usage(ctx);
    MeshApiStatus s = mesh_call_specialist(ctx, pin, &req, args, b ? 2 : 1, NULL, &v);
    if (s != expected)
        fprintf(stderr, "%s returned %d, expected %d (%s)\n", pin, s, expected,
                mesh_context_diagnostic(ctx).message);
    assert(s == expected);
    if (s != MESH_OK) {
        MeshAccounting after = mesh_context_usage(ctx);
        assert(v == a && before.live_bytes == after.live_bytes && after.charged_work > before.charged_work);
        return NULL;
    }
    return v;
}

static void check(MeshContext *ctx, MeshValue *v, size_t index, const char *want)
{
    MeshAttr attr = {"index", MESH_ATTR_U64, {.u64 = index}};
    MeshRequest req = {"vector.entry", &attr, 1};
    const MeshValue *args[] = {v};
    MeshValue *x = NULL;
    MeshBlob blob = {0};
    assert(mesh_call(ctx, &req, args, 1, NULL, &x) == MESH_OK);
    assert(mesh_value_export(ctx, x, "text/canonical", NULL, 0, &blob) == MESH_OK);
    assert(!strcmp(blob.data, want));
    mesh_blob_release(ctx, &blob);
    mesh_value_release(x);
}

static void dense_qr(const int *a, const int *b, double *x)
{
    double p[3][3];
    for (int i = 0; i < 3; ++i) {
        p[i][0] = a[2 * i];
        p[i][1] = a[2 * i + 1];
        p[i][2] = b[i];
    }
    for (int j = 0; j < 2; ++j)
        for (int i = j + 1; i < 3; ++i) {
            double r = hypot(p[j][j], p[i][j]);
            if (!r)
                continue;
            double c = p[j][j] / r, s = p[i][j] / r;
            for (int k = j; k < 3; ++k) {
                double u = p[j][k], v = p[i][k];
                p[j][k] = c * u + s * v;
                p[i][k] = c * v - s * u;
            }
        }
    x[1] = p[1][2] / p[1][1];
    x[0] = (p[0][2] - p[0][1] * x[1]) / p[0][0];
}

static void exhaustive(MeshContext *ctx)
{
    const size_t order[] = {1,0}, off[] = {0,3,6}, rows[] = {0,1,2,0,1,2}, po[] = {0,0,1};
    MeshQrScheduleInput spec = {3,2,order,off,rows,po,rows,6,1};
    MeshValue *p = load(ctx, "linear.qr_schedule@1", &spec, sizeof spec);
    const int rhs[] = {-2,3,1};
    MeshValue *b = vector(ctx, rhs, 3);
    int solved = 0;
    for (unsigned mask = 0; mask < 64; ++mask) {
        int a[6], h = 0, k = 0, l = 0, g = 0, f = 0;
        for (int i = 0; i < 3; ++i) {
            int u = a[2 * i] = (mask >> (2 * i)) & 1u;
            int v = a[2 * i + 1] = (mask >> (2 * i + 1)) & 1u;
            h += u * u;
            k += u * v;
            l += v * v;
            g += u * rhs[i];
            f += v * rhs[i];
        }
        int det = h * l - k * k;
        MeshValue *m = matrix(ctx, a, 3, 2);
        MeshValue *z = call(ctx, FACTOR, "linear.qr_factor", m, p, det ? MESH_OK : MESH_GUARANTEE);
        mesh_value_release(m);
        if (!det)
            continue;
        ++solved;
        MeshValue *x = call(ctx, SOLVE, "linear.qr_solve", z, b, MESH_OK);
        double reference[2];
        dense_qr(a, rhs, reference);
        int numerators[] = {g * l - f * k, h * f - g * k};
        for (size_t j = 0; j < 2; ++j) {
            int num = numerators[j], den = det;
            assert(fabs((double)num / den - reference[j]) < 1e-12);
            for (int d = den; d >= 2; --d)
                if (!(num % d) && !(den % d)) {
                    num /= d;
                    den /= d;
                }
            char text[32];
            if (den == 1)
                snprintf(text, sizeof text, "%d", num);
            else
                snprintf(text, sizeof text, "%d/%d", num, den);
            check(ctx, x, j, text);
        }
        mesh_value_release(x);
        mesh_value_release(z);
    }
    assert(solved == 42);
    mesh_value_release(p);
    mesh_value_release(b);
}

/* The third front needs a fill row from the second, but its original
 * column does not intersect the first. The last physical row is empty. */
static void sparse(void)
{
    MeshContext *ctx = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    const int a[] = {1,0,0, 1,1,0, 0,1,1, 0,0,1, 0,0,0};
    size_t order[] = {0,1,2}, off[] = {0,2,5,9}, rows[] = {0,1,0,1,2,0,1,2,3};
    size_t po[] = {0,0,1,2}, prior[] = {0,1};
    MeshQrScheduleInput spec = {5,3,order,off,rows,po,prior,9,2};
    MeshValue *m = matrix(ctx, a, 5, 3);
    MeshValue *p = load(ctx, "linear.qr_schedule@1", &spec, sizeof spec);
    MeshValue *z = call(ctx, FACTOR, "linear.qr_factor", m, p, MESH_OK);
    mesh_value_release(p);
    prior[1] = 0;
    p = load(ctx, "linear.qr_schedule@1", &spec, sizeof spec);
    call(ctx, FACTOR, "linear.qr_factor", m, p, MESH_INVALID);
    mesh_value_release(p);
    prior[1] = 1;
    rows[5] = 1;
    rows[6] = 2;
    rows[7] = 3;
    rows[8] = 4;
    p = load(ctx, "linear.qr_schedule@1", &spec, sizeof spec);
    call(ctx, FACTOR, "linear.qr_factor", m, p, MESH_INVALID);
    mesh_value_release(p);
    p = m;
    order[2] = 0;
    assert(mesh_value_import(ctx, "linear.qr_schedule@1", &spec, sizeof spec, &p) == MESH_INVALID && p == m);
    order[2] = 2;
    po[2] = 3;
    assert(mesh_value_import(ctx, "linear.qr_schedule@1", &spec, sizeof spec, &p) == MESH_INVALID && p == m);
    mesh_value_release(m);
    MeshValue *b = vector(ctx, (int[]){2,2,6,2,4}, 5);
    MeshValue *x = call(ctx, SOLVE, "linear.qr_solve", z, b, MESH_OK);
    MeshValue *y = call(ctx, APPLY, "linear.qr_apply", z, x, MESH_OK);
    MeshValue *t = call(ctx, TRANSPOSE, "linear.qr_transpose", z, y, MESH_OK);
    MeshValue *d = call(ctx, NORMS, "linear.qr_norms", z, NULL, MESH_OK);
    const char *want[] = {"1","2","3","4"};
    for (size_t i = 0; i < 3; ++i) {
        check(ctx, x, i, want[i]);
        check(ctx, t, i, want[i + 1]);
        check(ctx, d, i, ((const char *[]){"2","3/2","4/3"})[i]);
    }
    for (size_t i = 0; i < 5; ++i)
        check(ctx, y, i, ((const char *[]){"1","1","3","3","0"})[i]);
    MeshValue *again = call(ctx, SOLVE, "linear.qr_solve", z, y, MESH_OK);
    check(ctx, again, 0, "1");
    check(ctx, again, 1, "0");
    check(ctx, again, 2, "3");
    mesh_value_release(again);
    mesh_value_release(d);
    mesh_value_release(t);
    mesh_value_release(y);
    mesh_value_release(x);
    mesh_value_release(b);
    mesh_value_release(z);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

/* Exact rank separation with a gap below binary64 relative precision.
 * Replay an identical shape and sparsity with equal columns. */
static void replay(MeshContext *ctx)
{
    const uint32_t denominator[] = {0,0,65536};
    MeshNumberInput small = number(1);
    small.denominator = (MeshIntegerInput){1,3,denominator};
    MeshNumberInput values[] = {number(1),number(1),small,small};
    const size_t offset[] = {0,2,4,4}, columns[] = {0,1,0,1};
    MeshCsrInput matrix_spec = {MESH_DOMAIN_Q,3,2,4,offset,columns,4,4,values,4};
    MeshValue *bad = load(ctx, "linear.csr@1", &matrix_spec, sizeof matrix_spec);
    values[3].numerator.sign = -1;
    MeshValue *good = load(ctx, "linear.csr@1", &matrix_spec, sizeof matrix_spec);
    const size_t prior[] = {0,0,1};
    MeshQrScheduleInput spec = {3,2,columns,offset,columns,prior,columns,4,1};
    MeshValue *p = load(ctx, "linear.qr_schedule@1", &spec, sizeof spec);
    MeshNumberInput rhs[] = {number(1),small,number(0)};
    MeshNumericVectorInput vector_spec = {MESH_DOMAIN_Q,3,NULL,rhs};
    MeshValue *b = load(ctx, "vector.number@1", &vector_spec, sizeof vector_spec);
    MeshGraph *graph = NULL;
    MeshPlan *plan = NULL;
    MeshNodeId pair[2], args[2], result;
    MeshRequest factor = {.operation_id = "linear.qr_factor"}, solve = {.operation_id = "linear.qr_solve"};
    const MeshValue *inputs[] = {good,p,b};
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    assert(mesh_graph_input(graph, 0, pair) == MESH_OK);
    assert(mesh_graph_input(graph, 1, pair + 1) == MESH_OK);
    assert(mesh_graph_input(graph, 2, args + 1) == MESH_OK);
    assert(mesh_graph_add(graph, &factor, pair, 2, args) == MESH_OK);
    assert(mesh_graph_add(graph, &solve, args, 2, &result) == MESH_OK);
    assert(mesh_graph_set_outputs(graph, &result, 1) == MESH_OK);
    assert(mesh_plan_compile(ctx, graph, inputs, 3, NULL, &plan) == MESH_OK);
    mesh_graph_release(graph);
    MeshValue *x = NULL;
    assert(mesh_plan_run(ctx, plan, inputs, 3, &x, 1) == MESH_OK);
    check(ctx, x, 0, "1");
    check(ctx, x, 1, "0");
    inputs[0] = bad;
    MeshValue *saved = x;
    size_t before = mesh_context_usage(ctx).live_bytes;
    assert(mesh_plan_run(ctx, plan, inputs, 3, &x, 1) == MESH_GUARANTEE);
    assert(x == saved && mesh_context_usage(ctx).live_bytes == before);
    const size_t missing[] = {0,1,0,2};
    spec.row_indices = missing;
    MeshValue *invalid = load(ctx, "linear.qr_schedule@1", &spec, sizeof spec);
    inputs[0] = good;
    inputs[1] = invalid;
    before = mesh_context_usage(ctx).live_bytes;
    assert(mesh_plan_run(ctx, plan, inputs, 3, &x, 1) == MESH_INVALID);
    assert(x == saved && mesh_context_usage(ctx).live_bytes == before);
    mesh_value_release(invalid);
    mesh_value_release(x);
    mesh_plan_release(plan);
    mesh_value_release(b);
    mesh_value_release(p);
    mesh_value_release(good);
    mesh_value_release(bad);
}

static void resource_limits(void)
{
    const size_t order[] = {0,1}, off[] = {0,2,5}, rows[] = {0,1,0,1,2}, po[] = {0,0,1};
    MeshQrScheduleInput spec = {3,2,order,off,rows,po,order,5,1};
    for (int test = 0; test < 4; ++test) {
        MeshConfig config = mesh_config_default();
        config.budget.max_terms = test == 1 ? 7 : 8;
        config.budget.max_rank = test == 2 ? 1 : 2;
        config.budget.max_coefficient_bits = test == 3 ? 15 : 16;
        MeshContext *ctx = NULL;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        MeshValue *p = NULL;
        MeshApiStatus status = mesh_value_import(ctx, "linear.qr_schedule@1", &spec, sizeof spec, &p);
        if (test == 1) {
            assert(status == MESH_BUDGET && !p);
        } else {
            assert(status == MESH_OK);
            MeshValue *m = matrix(ctx, (int[]){1,1,1,0,0,1}, 3, 2);
            MeshValue *z = call(ctx, FACTOR, "linear.qr_factor", m, p, test ? MESH_BUDGET : MESH_OK);
            mesh_value_release(z);
            mesh_value_release(m);
            mesh_value_release(p);
        }
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
}

int main(void)
{
    resource_limits();
    sparse();
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    exhaustive(ctx);
    replay(ctx);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    puts("registration_oracle " FACTOR " inputs=4,1 domain=4 case=binary-rank checks=64");
    puts("registration_oracle " SOLVE " inputs=4,4 domain=4 case=givens-and-normal-equations checks=84");
    puts("registration_oracle " APPLY " inputs=4,4 domain=4 case=sparse-orthogonal-columns checks=5");
    puts("registration_oracle " TRANSPOSE " inputs=4,4 domain=4 case=diagonal-gram checks=3");
    puts("registration_oracle " NORMS " inputs=4 domain=4 case=exact-pivots checks=3");
    return 0;
}
