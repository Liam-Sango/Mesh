/* Fixed, successful calls own one handle each. Fail fast on regression.
 * Only installed Mesh headers and the stable public v1 context are used. */
#include "check.h"

MeshContext *ctx;
static size_t initial, used;
static uint32_t words[8192][2];

void begin(void)
{
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = UINT64_C(100000000000000000);
    cfg.budget.output_bytes = 16u << 20;
    cfg.budget.live_bytes = 128u << 20;
    cfg.budget.max_coefficient_bits = 1u << 20;
    OK(mesh_context_create(&cfg, &ctx));
    initial = mesh_context_usage(ctx).live_bytes;
}

void finish(void)
{
    const MeshAccounting a = mesh_context_usage(ctx);
    CHECK(a.live_bytes == initial);
    OK(mesh_context_destroy(ctx));
    printf("context peak=%zu charged=%zu emitted=%zu live-restored=yes\n",
           a.peak_bytes, a.charged_work, a.emitted_bytes);
}

/* Each tiny descriptor gets fresh, process-lifetime backing words. */
MeshNumberInput ratio(int a, unsigned b)
{
    MeshNumberInput v = {0};
    CHECK(b && used < COUNT(words));
    uint32_t *p = words[used++];
    p[0] = (uint32_t)(a < 0 ? -(int64_t)a : a);
    p[1] = b;
    if (a)
        v.numerator = (MeshIntegerInput){a < 0 ? -1 : 1, 1, p};
    v.denominator = (MeshIntegerInput){1, 1, p+1};
    return v;
}

static void verify(MeshValue *v, const char *format)
{
    MeshValueInfo info;
    OK(mesh_value_describe(v, &info));
    CHECK(!strcmp(info.format_id, format) && info.guarantee == MESH_PRECISION_EXACT);
    if (strcmp(format, "linear.pattern@1"))
        CHECK(info.domain == MESH_DOMAIN_Q);
}

MeshValue *import_value(const char *format, const void *raw, size_t size)
{
    MeshValue *v = NULL;
    OK(mesh_value_import(ctx, format, raw, size, &v));
    verify(v, format);
    return v;
}

MeshValue *vector(const int *a, size_t n)
{
    MeshNumberInput cells[32];
    CHECK(n <= COUNT(cells));
    for (size_t i = 0; i < n; ++i)
        cells[i] = ratio(a[i], 1);
    const MeshNumericVectorInput v = {MESH_DOMAIN_Q, n, NULL, cells};
    return import_value("vector.number@1", &v, sizeof v);
}

MeshValue *run(const char *id, const char *op, MeshValue *a, MeshValue *b,
               const MeshAttr *attr, const char *format)
{
    const MeshRequest req = {op, attr, attr ? 1u : 0u};
    MeshValue *v = NULL;
    const MeshValue *in[] = {a,b};
    MeshApiStatus rc = mesh_call_specialist(ctx, id, &req, in, b ? 2 : 1, NULL, &v);
    if (rc != MESH_OK)
        fprintf(stderr, "%s: %s\n", id, mesh_status_string(rc));
    CHECK(rc == MESH_OK);
    verify(v, format);
    return v;
}

void scalar(MeshValue *x, const char *expected)
{
    MeshBlob b = {0};
    OK(mesh_value_export(ctx, x, "text/canonical", NULL, 0, &b));
    if (b.size != strlen(expected) || memcmp(b.data, expected, b.size)) {
        fprintf(stderr, "expected %s, got %.*s\n", expected, (int)b.size, (const char *)b.data);
        exit(EXIT_FAILURE);
    }
    mesh_blob_release(ctx, &b);
}

void entries(MeshValue *x, size_t n, const char *const *expected)
{
    for (size_t i = 0; i < n; ++i) {
        MeshAttr index = {.key="index", .kind=MESH_ATTR_U64, .as.u64=i};
        MeshValue *v = run("mesh.vector.entry.v1","vector.entry",x,NULL,&index,"scalar.rational@1");
        scalar(v,expected[i]);
        mesh_value_release(v);
    }
}

MeshValue *csr(const int *a, size_t n)
{
    size_t offset[33] = {0}, col[1024], k = 0;
    MeshNumberInput cell[1024];
    CHECK(n && n <= 32);
    for (size_t i = 0; i < n; ++i) {
        for (size_t j = 0; j < n; ++j)
            if (a[i*n+j]) {
                col[k] = j;
                cell[k++] = ratio(a[i*n+j],1);
            }
        offset[i+1] = k;
    }
    MeshCsrInput m = {MESH_DOMAIN_Q,n,n,k,offset,col,n+1,k,cell,k};
    return import_value("linear.csr@1",&m,sizeof m);
}

MeshValue *ldlt(MeshValue *mat, size_t n, MeshValue **pattern)
{
    uint64_t perm[32];
    CHECK(n <= COUNT(perm));
    for (size_t i = 0; i < n; ++i)
        perm[i] = n-1-i;
    const MeshAttr a = {.key="order",.kind=MESH_ATTR_U64_LIST,.as.u64_list={perm,n}};
    *pattern = run("S66.pattern.analyze.v1","linear.elimination_pattern",mat,NULL,&a,"linear.pattern@1");
    return run("S67.ldlt.factor.v1","linear.ldlt",mat,*pattern,NULL,"linear.ldlt@1");
}

MeshValue *solve(MeshValue *factor, MeshValue *load)
{
    return run("S67.ldlt.solve.v1","linear.solve",factor,load,NULL,"vector.number@1");
}

MeshValue *family(const MeshRankOneFamilyInput *model)
{
    MeshValue *f = import_value("system.rank1_family@1",model,sizeof *model);
    MeshValue *r = run("S27.solve.v1","system.solve_family",f,NULL,NULL,"system.rank1_response@1");
    mesh_value_release(f);
    return r;
}

MeshValue *observe(MeshValue *response, MeshValue *row)
{
    return run("S27.observe.v1","system.observe",response,row,NULL,"function.rank1_observable@1");
}

MeshValue *evaluate(MeshValue *v, const uint64_t *z, size_t n, bool probe)
{
    MeshAttr a = {.key="configuration",.kind=MESH_ATTR_U64_LIST,.as.u64_list={z,n}};
    return run(probe ? "S27.observation.evaluate.v1" : "S27.response.evaluate.v1",
               "function.evaluate",v,NULL,&a,probe ? "scalar.rational@1" : "vector.number@1");
}
