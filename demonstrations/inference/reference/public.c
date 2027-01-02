/* Fixed descriptors and public exact routes shared by the witnesses. */
#include "check.h"
#include <inttypes.h>
#include <string.h>

Fixture job;
MeshContext *ctx;

void start(size_t n, bool statistics)
{
    REQUIRE(n && n <= AXES);
    memset(&job, 0, sizeof job);
    job.input = (MeshInferenceInput){MESH_DOMAIN_Q, n, job.labels, job.arity,
        0, job.bags, 0, job.factors, 0, NULL, statistics ? 1u : 0u};
    for (size_t i = 0; i < n; ++i) {
        job.labels[i] = 100 + i;
        job.pos[i] = i;
        job.arity[i] = 2;
    }
}

size_t factor(size_t owner, size_t rank, const size_t *axes, const uint32_t *num, uint32_t den)
{
    const size_t f = job.input.factor_count++, first = job.used;
    REQUIRE(f < FACTORS && rank <= 10 && den);
    size_t count = 1;
    for (size_t i = 0; i < rank; ++i) {
        REQUIRE(axes[i] < job.input.axis_count);
        job.scope[f][i] = axes[i];
        count *= job.arity[axes[i]];
    }
    REQUIRE(count <= ENTRIES - first);
    for (size_t i = 0; i < count; ++i) {
        const size_t k = job.used++;
        job.num[k] = num[i];
        job.den[k] = den;
        if (num[i])
            job.values[k].numerator = (MeshIntegerInput){1, 1, job.num + k};
        job.values[k].denominator = (MeshIntegerInput){1, 1, job.den + k};
    }
    job.factors[f] = (MeshInferenceFactor){owner, rank, job.scope[f], count, job.values + first,
        job.input.statistic_count ? job.scores + first : NULL};
    return f;
}

void observe(size_t axis, size_t owner, size_t state)
{
    uint32_t mask[3] = {0};
    REQUIRE(axis < job.input.axis_count && state < job.arity[axis] && job.arity[axis] <= 3);
    mask[state] = 1;
    factor(owner, 1, &axis, mask, 1);
}

void fraction(char *out, uint64_t a, uint64_t b)
{
    uint64_t x = a, y = b;
    REQUIRE(b);
    while (y) {
        const uint64_t r = x % y;
        x = y;
        y = r;
    }
    if (b == x)
        snprintf(out, 64, "%" PRIu64, a / x);
    else
        snprintf(out, 64, "%" PRIu64 "/%" PRIu64, a / x, b / x);
}

static void check_status(MeshApiStatus s, const char *op)
{
    if (s != MESH_OK)
        fprintf(stderr, "%s: %s\n", op, mesh_status_string(s));
    REQUIRE(s == MESH_OK);
}

static void describe(const MeshValue *v, const char *format)
{
    MeshValueInfo meta;
    REQUIRE(mesh_value_describe(v, &meta) == MESH_OK);
    REQUIRE(!strcmp(meta.format_id, format) && meta.guarantee == MESH_PRECISION_EXACT);
    REQUIRE(meta.domain == (!strcmp(format, "vector.u64@1") ? MESH_DOMAIN_NAT : MESH_DOMAIN_Q));
}

static MeshValue *call(const MeshValue *in, const char *pin, const char *operation,
                       const MeshAttr *attrs, size_t count, const char *format)
{
    MeshValue *v = NULL;
    const MeshRequest req = {operation, attrs, count};
    check_status(mesh_call_specialist(ctx, pin, &req, &in, 1, NULL, &v), pin);
    describe(v, format);
    return v;
}

static void read_text(const MeshValue *v, const char *expected, char *out)
{
    MeshBlob text = {0};
    check_status(mesh_value_export(ctx, v, "text/canonical", NULL, 0, &text), "text");
    if (expected) {
        if (text.size != strlen(expected) || memcmp(text.data, expected, text.size)) {
            fprintf(stderr, "expected %s, received ", expected);
            fwrite(text.data, 1, text.size, stderr);
            fputc('\n', stderr);
            exit(EXIT_FAILURE);
        }
    } else {
        REQUIRE(text.size < 64);
        memcpy(out, text.data, text.size);
        out[text.size] = 0;
    }
    mesh_blob_release(ctx, &text);
}

static void entry(const MeshValue *v, size_t index, const char *expected, char *out)
{
    const MeshAttr a = {.key = "index", .kind = MESH_ATTR_U64, .as.u64 = index};
    MeshValue *scalar = call(v, "mesh.vector.entry.v1", "vector.entry", &a, 1, "scalar.rational@1");
    read_text(scalar, expected, out);
    mesh_value_release(scalar);
}

static MeshValue *validate(void)
{
    MeshValue *input = NULL;
    check_status(mesh_value_import(ctx, "inference.input@1", &job.input, sizeof job.input, &input),
                 "inference.input");
    describe(input, "inference.input@1");
    MeshValue *tree = call(input, "S51.inference.validate.v1", "inference.validate",
                           NULL, 0, "inference.tree@1");
    mesh_value_release(input);
    return tree;
}

MeshValue *prepare(size_t max_product)
{
    MeshValue *tree = validate();
    const MeshAttr attr = {.key = "bag", .kind = MESH_ATTR_U64, .as.u64 = 0};
    MeshValue *bag = call(tree, "S51.inference.bag.v1", "inference.bag", &attr, 1, "vector.u64@1");
    MeshBlob buffer = {0};
    check_status(mesh_value_export(ctx, bag, "array/row-major-u64", NULL, 0, &buffer), "bag");
    uint64_t words[5];
    REQUIRE(buffer.size == sizeof words);
    memcpy(words, buffer.data, sizeof words);
    REQUIRE(words[1] == max_product && words[3] == 1 && words[4] == 0);
    mesh_blob_release(ctx, &buffer);
    mesh_value_release(bag);
    MeshValue *m = call(tree, "S52.inference.prepare.v1", "inference.prepare",
                        NULL, 0, "inference.messages@1");
    mesh_value_release(tree);
    return m;
}

void total(const MeshValue *messages, const char *expected)
{
    MeshValue *z = call(messages, "S52.inference.total.v1", "inference.total",
                        NULL, 0, "scalar.rational@1");
    read_text(z, expected, NULL);
    mesh_value_release(z);
}

/* Small investigation models use a common denominator per factor.
 * Round-trip the canonical blob to reject malformed or out-of-range input. */
unsigned units(const char *text, unsigned scale)
{
    char *end;
    unsigned long a = strtoul(text, &end, 10), b = 1;
    if (*end == '/')
        b = strtoul(end + 1, &end, 10);
    REQUIRE(!*end && scale && scale <= 65536 && a <= 65536 && b && scale % b == 0);
    char check[64];
    fraction(check, a, b);
    REQUIRE(!strcmp(check, text) && a <= 65536 / (scale / b));
    return (unsigned)(a * (scale / b));
}

unsigned mass_units(const MeshValue *messages, unsigned scale)
{
    char value[64];
    MeshValue *z = call(messages, "S52.inference.total.v1", "inference.total",
                        NULL, 0, "scalar.rational@1");
    read_text(z, NULL, value);
    mesh_value_release(z);
    return units(value, scale);
}

void marginal(const MeshValue *messages, size_t bag, size_t length, char (*out)[64])
{
    const MeshAttr a[] = {{.key = "bag", .kind = MESH_ATTR_U64, .as.u64 = bag},
                          {.key = "length", .kind = MESH_ATTR_U64, .as.u64 = length}};
    MeshValue *v = call(messages, "S52.inference.marginal.v1", "inference.marginal",
                        a, 2, "vector.number@1");
    for (size_t i = 0; i < length; ++i)
        entry(v, i, NULL, out[i]);
    mesh_value_release(v);
}

void statistic(const MeshValue *messages, const char *mass, const char *weighted,
               const char *posterior)
{
    MeshValue *v = call(messages, "S54.inference.statistics.v1", "inference.statistics",
                        NULL, 0, "vector.number@1");
    entry(v, 0, mass, NULL);
    entry(v, 1, weighted, NULL);
    mesh_value_release(v);
    if (posterior) {
        v = call(messages, "S54.inference.normalize.v1", "inference.normalize",
                 NULL, 0, "vector.number@1");
        entry(v, 0, posterior, NULL);
        mesh_value_release(v);
    } else {
        const MeshRequest req = {"inference.normalize", NULL, 0};
        v = NULL;
        REQUIRE(mesh_call_specialist(ctx, "S54.inference.normalize.v1", &req, &messages,
                                     1, NULL, &v) == MESH_INVALID && !v);
    }
}

void score_vector(const MeshValue *messages, const char *const *weighted,
                  const char *const *means)
{
    const size_t n = job.input.statistic_count;
    MeshValue *v = call(messages, "S54.inference.statistics.v1", "inference.statistics",
                        NULL, 0, "vector.number@1");
    for (size_t i = 0; i <= n; ++i)
        entry(v, i, weighted[i], NULL);
    mesh_value_release(v);
    v = call(messages, "S54.inference.normalize.v1", "inference.normalize",
             NULL, 0, "vector.number@1");
    for (size_t i = 0; i < n; ++i)
        entry(v, i, means[i], NULL);
    mesh_value_release(v);
}

unsigned cutset(unsigned scale)
{
    MeshValue *tree = validate();
    MeshValue *z = call(tree, "S53.inference.condition.v1", "inference.condition",
                        NULL, 0, "scalar.rational@1");
    char value[64];
    read_text(z, NULL, value);
    mesh_value_release(z);
    mesh_value_release(tree);
    return units(value, scale);
}

void graph_sum(const char *expected)
{
    MeshFactorInput factors[FACTORS];
    const MeshInferenceInput *m = &job.input;
    REQUIRE(m->axis_count <= 63);
    for (size_t i = 0; i < m->factor_count; ++i) {
        const MeshInferenceFactor *f = job.factors + i;
        uint64_t mask = 0;
        for (size_t j = 0; j < f->axis_count; ++j)
            mask |= UINT64_C(1) << f->axes[j];
        factors[i] = (MeshFactorInput){mask, f->entry_count, f->entries};
    }
    const MeshFactorGraphInput g = {MESH_DOMAIN_Q, m->axis_count, m->factor_count,
        m->axis_count, job.labels, job.arity, job.pos, factors};
    MeshValue *v = NULL;
    check_status(mesh_value_import(ctx, "factor.graph@1", &g, sizeof g, &v), "factor.graph");
    describe(v, "factor.graph@1");
    MeshValue *z = call(v, "S33.factor_graph.sum.v1", "function.sum", NULL, 0, "scalar.rational@1");
    read_text(z, expected, NULL);
    mesh_value_release(z);
    mesh_value_release(v);
}

int main(void)
{
    _Static_assert(SIZE_MAX >= UINT64_C(1000000000000000), "wide counters required");
    MeshConfig cfg = mesh_config_default();
    cfg.budget.live_bytes = 128u * 1024 * 1024;
    cfg.budget.work_units = (size_t)UINT64_C(1000000000000000);
    cfg.budget.output_bytes = 8u * 1024 * 1024;
    check_status(mesh_context_create(&cfg, &ctx), "context");
    size_t initial = mesh_context_usage(ctx).live_bytes;
#if defined(INFERENCE_MIGRATION)
    migration_cases();
#elif defined(INFERENCE_OPERATIONS)
    investigations();
#else
    feeder_cases();
    other_cases();
#endif
    MeshAccounting all = mesh_context_usage(ctx);
    REQUIRE(all.live_bytes == initial && mesh_context_destroy(ctx) == MESH_OK);
    printf("ok context-peak=%zu charged=%zu emitted=%zu\n",
           all.peak_bytes, all.charged_work, all.emitted_bytes);
    return EXIT_SUCCESS;
}
