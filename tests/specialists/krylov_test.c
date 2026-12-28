/* Exact small systems, independently computed iterates and residual bounds. */
#include <mesh/formats/inverse.h>
#include <mesh/formats/vector.h>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define CG "S69.cg.solve.v1"
#define GMRES "S70.gmres.solve.v1"
#define U(key, value) {key, MESH_ATTR_U64, {.u64 = value}}

static MeshNumberInput number(int x)
{
    static const uint32_t digits[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9};
    assert(-9 <= x && x <= 9);
    return x ? (MeshNumberInput){.numerator = {x < 0 ? -1 : 1, 1, digits + (x < 0 ? -x : x)}}
             : (MeshNumberInput){0};
}

typedef struct {
    size_t row[4], col[9];
    MeshNumberInput data[9];
} Storage;

static MeshCsrInput csr(Storage *s, size_t n, const int *a, int denominator)
{
    size_t z = 0;
    s->row[0] = 0;
    assert(n <= 3);
    for (size_t i = 0; i < n; ++i) {
        for (size_t j = 0; j < n; ++j) {
            int x = a[i * n + j];
            if (x) {
                s->col[z] = j;
                s->data[z] = number(x);
                s->data[z++].denominator = number(denominator).numerator;
            }
        }
        s->row[i + 1] = z;
    }
    return (MeshCsrInput){MESH_DOMAIN_Q, n, n, z, s->row, s->col, n + 1, z, s->data, z};
}

static MeshValue *system_value(MeshContext *ctx, size_t n, const int *a, const int *m, int denominator)
{
    Storage sa, sm;
    MeshValue *v = NULL;
    MeshCsrInput matrix = csr(&sa, n, a, 1);
    if (m) {
        MeshInverseInput pair = {matrix, csr(&sm, n, m, denominator)};
        assert(mesh_value_import(ctx, "linear.inverse@1", &pair, sizeof pair, &v) == MESH_OK);
    } else
        assert(mesh_value_import(ctx, "linear.csr@1", &matrix, sizeof matrix, &v) == MESH_OK);
    return v;
}

static MeshValue *rhs(MeshContext *ctx, size_t n, const int *b, const uint64_t *ids)
{
    MeshNumberInput data[3];
    for (size_t i = 0; i < n; ++i)
        data[i] = number(b[i]);
    MeshNumericVectorInput input = {MESH_DOMAIN_Q, n, ids, data};
    MeshValue *v = NULL;
    assert(mesh_value_import(ctx, "vector.number@1", &input, sizeof input, &v) == MESH_OK);
    return v;
}

static void check(MeshContext *ctx, MeshValue *v, size_t i, const char *expected)
{
    const MeshAttr index = U("index", i);
    const MeshRequest entry = {"vector.entry", &index, 1};
    const MeshValue *args[] = {v};
    MeshValue *x = NULL;
    MeshBlob blob = {0};
    assert(mesh_call(ctx, &entry, args, 1, NULL, &x) == MESH_OK);
    assert(mesh_value_export(ctx, x, "text/canonical", NULL, 0, &blob) == MESH_OK);
    if (strcmp(blob.data, expected))
        fprintf(stderr, "cell %zu got %s expected %s\n", i, (const char *)blob.data, expected);
    assert(!strcmp(blob.data, expected));
    mesh_blob_release(ctx, &blob);
    mesh_value_release(x);
}

static size_t solve(MeshContext *ctx, const char *pin, MeshValue *a, MeshValue *b,
                    const MeshAttr *attrs, size_t count, MeshApiStatus expected, const char *const *want)
{
    const MeshRequest req = {!strcmp(pin, CG) ? "linear.cg" : "linear.gmres", attrs, count};
    const MeshValue *args[] = {a, b};
    MeshValue *v = a;
    MeshAccounting before = mesh_context_usage(ctx);
    MeshApiStatus status = mesh_call_specialist(ctx, pin, &req, args, 2, NULL, &v);
    if (status != expected)
        fprintf(stderr, "%s returned %d expected %d (%s)\n", pin, status, expected,
                mesh_context_diagnostic(ctx).message);
    assert(status == expected);
    size_t work = mesh_context_usage(ctx).charged_work - before.charged_work;
    assert(work > 0);
    if (status == MESH_OK) {
        MeshValueInfo info;
        assert(mesh_value_describe(v, &info) == MESH_OK && info.domain == MESH_DOMAIN_Q);
        MeshValueInfo input;
        assert(mesh_value_describe(b, &input) == MESH_OK);
        assert(info.logical_axis_count == input.logical_axis_count + 3);
        for (size_t i = 0; i < info.logical_axis_count; ++i)
            check(ctx, v, i, want[i]);
        mesh_value_release(v);
    } else
        assert(v == a);
    assert(mesh_context_usage(ctx).live_bytes == before.live_bytes);
    return work;
}

static void cg(MeshContext *ctx)
{
    MeshAttr attrs[] = {U("iterations", 1), U("jacobi", 0), U("bits", 2)};
    MeshValue *a = system_value(ctx, 2, (int[]){3, 1, 1, 3}, NULL, 1);
    MeshValue *b = rhs(ctx, 2, (int[]){1, 0}, NULL);
    /* The exact inverse is [[3,-1],[-1,3]]/8. At one step the maximum
     * coordinate error is 1/8, enclosed by the reported 1/6. */
    const char *first[] = {"1/3", "0", "1/3", "2", "1/6"};
    const char *exact[] = {"3/8", "-1/8", "0", "2", "0"};
    size_t one = solve(ctx, CG, a, b, attrs, 2, MESH_OK, first);
    solve(ctx, CG, a, b, attrs, 3, MESH_BUDGET, NULL);
    attrs[0].as.u64 = 2;
    assert(solve(ctx, CG, a, b, attrs, 2, MESH_OK, exact) > one);
    attrs[1].as.u64 = 1;
    solve(ctx, CG, a, b, attrs, 2, MESH_OK, exact);
    attrs[0].as.u64 = 3;
    solve(ctx, CG, a, b, attrs, 2, MESH_INVALID, NULL);
    attrs[0].as.u64 = 1;
    mesh_value_release(a);
    mesh_value_release(b);
    a = system_value(ctx, 2, (int[]){2, 0, 0, 5}, NULL, 1);
    b = rhs(ctx, 2, (int[]){4, -5}, NULL);
    solve(ctx, CG, a, b, attrs, 2, MESH_OK, (const char *[]){"2", "-1", "0", "2", "0"});
    mesh_value_release(b);
    b = rhs(ctx, 2, (int[]){0, 0}, NULL);
    solve(ctx, CG, a, b, attrs, 2, MESH_OK, (const char *[]){"0", "0", "0", "2", "0"});
    mesh_value_release(a);
    a = system_value(ctx, 2, (int[]){2, 1, -1, 2}, NULL, 1);
    solve(ctx, CG, a, b, attrs, 2, MESH_INVALID, NULL);
    mesh_value_release(a);
    a = system_value(ctx, 2, (int[]){1, 1, 1, 2}, NULL, 1);
    solve(ctx, CG, a, b, attrs, 2, MESH_GUARANTEE, NULL);
    mesh_value_release(a);
    mesh_value_release(b);
}

static void gmres(MeshContext *ctx)
{
    MeshAttr attrs[] = {U("restart", 1), U("cycles", 1), U("reorthogonalize", 0), U("bits", 3)};
    const int identity[] = {1, 0, 0, 1};
    MeshValue *a = system_value(ctx, 2, (int[]){2, 1, 0, 2}, identity, 2);
    MeshValue *b = rhs(ctx, 2, (int[]){0, 1}, NULL);
    /* Direct line minimization gives lengths 2/5 and 8/13. */
    const char *first[] = {"0", "2/5", "2/5", "1/2", "2/5"};
    const char *second[] = {"-16/65", "34/65", "3/65", "1/2", "3/65"};
    const char *exact[] = {"-1/4", "1/2", "0", "1/2", "0"};
    solve(ctx, GMRES, a, b, attrs, 3, MESH_OK, first);
    attrs[1].as.u64 = 2;
    solve(ctx, GMRES, a, b, attrs, 3, MESH_OK, second);
    attrs[0].as.u64 = 2;
    attrs[1].as.u64 = 1;
    size_t once = solve(ctx, GMRES, a, b, attrs, 3, MESH_OK, exact);
    attrs[2].as.u64 = 1;
    assert(solve(ctx, GMRES, a, b, attrs, 3, MESH_OK, exact) > once);
    solve(ctx, GMRES, a, b, attrs, 4, MESH_BUDGET, NULL);
    attrs[2].as.u64 = 2;
    solve(ctx, GMRES, a, b, attrs, 3, MESH_INVALID, NULL);
    attrs[2].as.u64 = 0;
    /* A representable cycle count whose work bound overflows size_t. */
    attrs[1].as.u64 = SIZE_MAX;
    solve(ctx, GMRES, a, b, attrs, 3, MESH_RANGE, NULL);
#if SIZE_MAX < UINT64_MAX
    attrs[1].as.u64 = (uint64_t)SIZE_MAX + 1;
    solve(ctx, GMRES, a, b, attrs, 3, MESH_INVALID, NULL);
#endif
    attrs[1].as.u64 = 1;
    MeshValue *bad = rhs(ctx, 2, (int[]){1, 0}, (uint64_t[]){1, 2});
    solve(ctx, GMRES, a, bad, attrs, 3, MESH_INVALID, NULL);
    mesh_value_release(bad);
    mesh_value_release(a);
    /* Rotation: restart=1 stagnates forever, but the next power recovers
     * the missing direction. A zero image with nonzero RHS breaks down. */
    a = system_value(ctx, 2, (int[]){0, -1, 1, 0}, (int[]){0, 1, -1, 0}, 1);
    attrs[0].as.u64 = 1;
    attrs[1].as.u64 = 3;
    solve(ctx, GMRES, a, b, attrs, 3, MESH_OK, (const char *[]){"0", "0", "1", "0", "1"});
    attrs[0].as.u64 = 2;
    solve(ctx, GMRES, a, b, attrs, 3, MESH_OK, (const char *[]){"1", "0", "0", "0", "0"});
    mesh_value_release(a);
    a = system_value(ctx, 2, (int[]){1, 0, 0, 0}, identity, 1);
    solve(ctx, GMRES, a, b, attrs, 3, MESH_GUARANTEE, NULL);
    mesh_value_release(a);
    a = system_value(ctx, 2, identity, identity, 1);
    solve(ctx, GMRES, a, b, attrs, 3, MESH_OK, (const char *[]){"0", "1", "0", "0", "0"});
    mesh_value_release(a);
    mesh_value_release(b);
    const int eye3[] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    a = system_value(ctx, 3, (int[]){2, 1, 0, 0, 2, 1, 0, 0, 2}, eye3, 2);
    b = rhs(ctx, 3, (int[]){3, 3, 2}, NULL);
    attrs[0].as.u64 = 3;
    attrs[1].as.u64 = 1;
    attrs[3].as.u64 = 256;
    solve(ctx, GMRES, a, b, attrs, 4, MESH_OK, (const char *[]){"1", "1", "1", "0", "1/2", "0"});
    mesh_value_release(a);
    mesh_value_release(b);
}

/* Rounding diag(N,N+1) to binary64 makes it N I. A recursive residual
 * on that system can vanish after one step. The exact line minimizer
 * (2N+1)/(N^2+(N+1)^2) leaves a strictly positive true residual. */
static void lost_residual(MeshContext *ctx)
{
    const uint32_t n[] = {0, 1u << 22}, next[] = {1, 1u << 22};
    Storage sa, sm;
    const int eye[] = {1, 0, 0, 1};
    MeshInverseInput pair = {csr(&sa, 2, eye, 1), csr(&sm, 2, eye, 1)};
    sa.data[0].numerator = (MeshIntegerInput){1, 2, n};
    sa.data[1].numerator = (MeshIntegerInput){1, 2, next};
    sm.data[0].denominator = sm.data[1].denominator = sa.data[0].numerator;
    MeshValue *a = NULL, *b = rhs(ctx, 2, (int[]){1, 1}, NULL);
    assert(mesh_value_import(ctx, "linear.inverse@1", &pair, sizeof pair, &a) == MESH_OK);
    MeshAttr attrs[] = {U("restart", 1), U("cycles", 1), U("reorthogonalize", 0), U("bits", 128)};
    const char *x = "36028797018963969/649037107316853489595109060116481";
    const char *report[] = {x, x, "18014398509481985/649037107316853489595109060116481",
                            "1/18014398509481984",
                            "18014398509481985/11692013098647223345629478661730246142848950861823"};
    solve(ctx, GMRES, a, b, attrs, 4, MESH_OK, report);
    mesh_value_release(a);
    mesh_value_release(b);
}

/* The same small solves fit together under default ceilings. Very little
 * work, or a live limit below the reserved wide workspace, must reject
 * them before publication even though the exact answer is small. */
static void budgets(void)
{
    for (unsigned mode = 0; mode < 3; ++mode) {
        MeshConfig cfg = mesh_config_default();
        if (mode == 1)
            cfg.budget.work_units = 1000000;
        if (mode == 2) {
            /* Keep the work envelope representable on ILP32 while the
             * 1024-bit cap requires more than 8 KiB of scratch. */
            cfg.budget.work_units = SIZE_MAX;
            cfg.budget.live_bytes = SIZE_MAX == UINT32_MAX ? 8192 : 65536;
        }
        MeshContext *ctx = NULL;
        assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
        const MeshApiStatus expected = mode ? MESH_BUDGET : MESH_OK;
        MeshAttr c[] = {U("iterations", 2), U("jacobi", 1), U("bits", SIZE_MAX == UINT32_MAX ? 1024 : 16384)};
        MeshAttr g[] = {U("restart", 2), U("cycles", 1), U("reorthogonalize", 1), U("bits", SIZE_MAX == UINT32_MAX ? 1024 : 16384)};
        MeshValue *b = rhs(ctx, 2, (int[]){5, 4}, NULL);
        MeshValue *a = system_value(ctx, 2, (int[]){4, 1, 1, 3}, NULL, 1);
        solve(ctx, CG, a, b, c, mode == 2 ? 3 : 2, expected,
              (const char *[]){"1", "1", "0", "2", "0"});
        mesh_value_release(a);
        mesh_value_release(b);
        b = rhs(ctx, 2, (int[]){3, 2}, NULL);
        a = system_value(ctx, 2, (int[]){2, 1, 0, 2}, (int[]){1, 0, 0, 1}, 2);
        solve(ctx, GMRES, a, b, g, mode == 2 ? 4 : 3, expected,
              (const char *[]){"1", "1", "0", "1/2", "0"});
        mesh_value_release(a);
        mesh_value_release(b);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
}

int main(void)
{
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    cg(ctx);
    gmres(ctx);
    lost_residual(ctx);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    budgets();
    puts("registration_oracle " CG " inputs=4,4 domain=4 case=exact-spd-and-margin checks=12");
    puts("registration_oracle " GMRES " inputs=4,4 domain=4 case=restart-and-true-residual checks=17");
    return 0;
}
