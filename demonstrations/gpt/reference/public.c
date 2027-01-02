/* Pinned interval routes. A result can enter a binary32 observation
 * only when the complete enclosure rounds to a single finite value. */
#include "core.h"
#include <fenv.h>
#include <float.h>

Meter meter;

void *space(size_t count, size_t width)
{
    CHECK(width && count && count <= SIZE_MAX / width);
    void *p = calloc(count, width);
    CHECK(p);
    return p;
}

static void ok(MeshApiStatus s)
{
    if (s != MESH_OK) {
        fprintf(stderr, "Mesh %s\n", mesh_status_string(s));
        exit(EXIT_FAILURE);
    }
}

void start_meter(void)
{
    start_meter_budget(256u << 20);
}

void start_meter_budget(size_t output)
{
    CHECK(FLT_RADIX == 2 && FLT_MANT_DIG == 24 && DBL_MANT_DIG == 53);
    CHECK(fegetround() == FE_TONEAREST && sizeof(size_t) >= 8);
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = UINT64_C(10000000000000000);
    cfg.budget.live_bytes = 128u << 20;
    cfg.budget.output_bytes = output;
    meter = (Meter){0};
    ok(mesh_context_create(&cfg, &meter.ctx));
    meter.baseline = mesh_context_usage(meter.ctx).live_bytes;
}

void stop_meter(void)
{
    MeshAccounting a = mesh_context_usage(meter.ctx);
    CHECK(a.live_bytes == meter.baseline+meter.registration);
    ok(mesh_context_destroy(meter.ctx));
    printf("S17.apply=%zu S15.contract=%zu S15.evaluate=%zu certified=%zu "
           "max_width=%.9g peak=%zu charged=%zu emitted=%zu restored=yes\n",
           meter.applied, meter.contracted, meter.evaluated, meter.rounded,
           meter.max_width, a.peak_bytes, a.charged_work, a.emitted_bytes);
}

static void verify(MeshValue *v, const char *fmt)
{
    MeshValueInfo info;
    ok(mesh_value_describe(v, &info));
    CHECK(!strcmp(info.format_id, fmt) && info.domain == MESH_DOMAIN_INTERVAL);
    CHECK(info.guarantee == MESH_PRECISION_ENCLOSED);
}

static const uint64_t labels[] = {1, 2, 3, 4, 5};
static MeshNumberInput *cells(const double *a, size_t n)
{
    MeshNumberInput *v = space(n, sizeof *v);
    for (size_t i = 0; i < n; ++i) {
        CHECK(isfinite(a[i]));
        v[i].interval = (MeshInterval){a[i], a[i]};
    }
    return v;
}

MeshValue *matrix(const double *a, int axes, int terms,
                  const uint64_t *out, const uint64_t *in)
{
    size_t n = 0;
    CHECK(axes > 0 && axes <= 5 && terms > 0 && terms <= MAXR);
    for (int i = 0; i < axes; ++i)
        n += terms * out[i] * in[i];
    MeshNumberInput *v = cells(a, n);
    MeshKroneckerInput d = {MESH_DOMAIN_INTERVAL, labels, labels, out, in,
                            (size_t)axes, (size_t)terms, v, n};
    MeshValue *w = NULL;
    ok(mesh_value_import(meter.ctx, "linear.kronecker_sum@1", &d, sizeof d, &w));
    verify(w, "linear.kronecker_sum@1");
    free(v);
    return w;
}

MeshValue *cp(const double *a, int axes, int terms, const uint64_t *shape)
{
    size_t n = 0;
    CHECK(axes > 0 && axes <= 5 && terms > 0 && terms <= 24);
    for (int i = 0; i < axes; ++i)
        n += terms * shape[i];
    MeshNumberInput *v = cells(a, n);
    MeshCpInput d = {MESH_DOMAIN_INTERVAL, labels, shape, (size_t)axes, (size_t)terms, v, n};
    MeshValue *x = NULL;
    ok(mesh_value_import(meter.ctx, "function.cp@1", &d, sizeof d, &x));
    verify(x, "function.cp@1");
    free(v);
    return x;
}

static MeshValue *call(const char *impl, const char *name, MeshValue *a, MeshValue *b,
                       const MeshAttr *attr, const char *format)
{
    MeshPolicy p = mesh_policy_default();
    p.precision = MESH_PRECISION_ENCLOSED;
    MeshValue *v = NULL;
    const MeshRequest req = {name, attr, attr ? 1u : 0u};
    const MeshValue *in[] = {a, b};
    ok(mesh_call_specialist(meter.ctx, impl, &req, in, b ? 2 : 1, &p, &v));
    verify(v, format);
    return v;
}

MeshValue *apply(MeshValue *w, MeshValue *x)
{
    ++meter.applied;
    return call("S17.kronecker.apply.v1", "linear.apply", w, x, NULL, "function.cp@1");
}

static MeshInterval read_scalar(MeshValue *v)
{
    MeshInterval b;
    ok(mesh_value_get_interval(meter.ctx, v, &b));
    mesh_value_release(v);
    CHECK(isfinite(b.lower) && isfinite(b.upper) && b.lower <= b.upper);
    meter.max_width = fmax(meter.max_width, b.upper - b.lower);
    return b;
}

MeshInterval contract(MeshValue *x, MeshValue *y)
{
    ++meter.contracted;
    return read_scalar(call("S15.cp.contract.v1", "function.contract", x, y,
                            NULL, "scalar.interval@1"));
}

MeshInterval entry(MeshValue *x, int axes, const uint64_t *index)
{
    MeshAttr a = {.key="indices", .kind=MESH_ATTR_U64_LIST,
                  .as.u64_list={index,(size_t)axes}};
    ++meter.evaluated;
    return read_scalar(call("S15.cp.evaluate.v1", "function.evaluate", x, NULL,
                            &a, "scalar.interval@1"));
}

int fits_cell(MeshInterval b)
{
    return b.lower >= -FLT_MAX && b.upper <= FLT_MAX && b.lower <= b.upper &&
           (float)b.lower == (float)b.upper;
}

double certified(MeshInterval b)
{
    CHECK(fits_cell(b));
    float l = (float)b.lower, h = (float)b.upper;
    CHECK(l == h);
    ++meter.rounded;
    return l == 0 ? 0 : l;
}
