/* Independent labelled enumeration, histogram DP, explicit orbit partition. */
#include <mesh/formats/symmetry.h>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>
#include <string.h>

static const char *const ops[] = {"histogram.sum", "histogram.min", "histogram.max",
                                  "histogram.argmin", "histogram.argmax", "group.orbits"};
static const char *const pins[] = {"S61.histogram.sum.v1", "S61.histogram.min.v1",
                                   "S61.histogram.max.v1", "S61.histogram.argmin.v1",
                                   "S61.histogram.argmax.v1", "S63.group.orbits.v1"};

static MeshValue *call(MeshContext *ctx, const MeshValue *input, size_t op)
{
    MeshRequest req = {.operation_id = ops[op]};
    MeshValue *out = NULL;
    assert(mesh_call_specialist(ctx, pins[op], &req, &input, 1, NULL, &out) == MESH_OK);
    return out;
}

static void scalar(MeshContext *ctx, MeshValue *value, const char *text)
{
    MeshBlob b = {0};
    assert(mesh_value_export(ctx, value, "text/canonical", NULL, 0, &b) == MESH_OK);
    assert(!strcmp(b.data, text));
    mesh_blob_release(ctx, &b);
    mesh_value_release(value);
}

static void replay(MeshContext *ctx, const MeshValue *input, size_t op, const char *text)
{
    scalar(ctx, call(ctx, input, op), text);
    MeshGraph *graph = NULL;
    MeshNodeId node;
    MeshRequest req = {.operation_id = ops[op]};
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    assert(mesh_graph_input(graph, 0, &node) == MESH_OK);
    assert(mesh_graph_add(graph, &req, &node, 1, &node) == MESH_OK);
    assert(mesh_graph_set_outputs(graph, &node, 1) == MESH_OK);
    MeshPlan *plan = NULL;
    assert(mesh_plan_compile(ctx, graph, &input, 1, NULL, &plan) == MESH_OK);
    mesh_graph_release(graph);
    for (size_t i = 0; i < 2; ++i) {
        MeshValue *out = NULL;
        assert(mesh_plan_run(ctx, plan, &input, 1, &out, 1) == MESH_OK);
        scalar(ctx, out, text);
    }
    mesh_plan_release(plan);
}

static void word(MeshContext *ctx, MeshValue *value, size_t n, size_t a, size_t b)
{
    MeshBlob blob = {0};
    assert(mesh_value_export(ctx, value, "array/row-major-u64", NULL, 0, &blob) == MESH_OK);
    assert(blob.size == n * sizeof(uint64_t));
    const uint64_t *p = blob.data;
    for (size_t i = 0; i < n; ++i)
        assert(p[i] == (i < a ? 0u : i < a + b ? 1u : 2u));
    mesh_blob_release(ctx, &blob);
    mesh_value_release(value);
}

static int score(size_t a, size_t b)
{
    return (int)((a * a + 5 * b + a * b) % 11) - 6;
}

static void half(MeshContext *ctx, MeshValue *v, int numerator)
{
    char text[32];
    if (numerator % 2)
        snprintf(text, sizeof text, "%d/2", numerator);
    else
        snprintf(text, sizeof text, "%d", numerator / 2);
    scalar(ctx, v, text);
}

static void histograms(MeshContext *ctx)
{
    enum { N = 7 };
    int dp[N + 1][N + 1] = {{1}};
    size_t words = 1;
    for (size_t n = 0; n <= N; ++n, words *= 3) {
        if (n)
            for (size_t a = n + 1; a-- > 0;)
                for (size_t b = n + 1 - a; b-- > 0;)
                    dp[a][b] += (a ? dp[a - 1][b] : 0) + (b ? dp[a][b - 1] : 0);
        int total = 0, low = 99, high = -99;
        for (size_t w = 0; w < words; ++w) {
            size_t h[3] = {0}, x = w;
            for (size_t i = 0; i < n; ++i, x /= 3)
                ++h[x % 3];
            int y = score(h[0], h[1]);
            total += y;
            if (y < low)
                low = y;
            if (y > high)
                high = y;
        }
        uint32_t mag[64], two = 2;
        MeshNumberInput values[64] = {0};
        size_t count = 0, la = 0, lb = 0, ha = 0, hb = 0;
        int sum = 0;
        /* Reverse scan keeps the earliest histogram on ties. */
        for (size_t a = n + 1; a-- > 0;)
            for (size_t b = n + 1 - a; b-- > 0;) {
                int y = score(a, b);
                sum += y * dp[a][b];
                if (y == low) {
                    la = a;
                    lb = b;
                }
                if (y == high) {
                    ha = a;
                    hb = b;
                }
            }
        assert(sum == total);
        for (size_t a = 0; a <= n; ++a)
            for (size_t b = 0; a + b <= n; ++b) {
                int y = score(a, b);
                mag[count] = (uint32_t)(y < 0 ? -y : y);
                if (y)
                    values[count].numerator = (MeshIntegerInput){y < 0 ? -1 : 1, 1, mag + count};
                values[count++].denominator = (MeshIntegerInput){1, 1, &two};
            }
        MeshHistogramInput x = {n, 3, count, values};
        MeshValue *v = NULL;
        assert(mesh_value_import(ctx, "histogram@1", &x, sizeof x, &v) == MESH_OK);
        memset(mag, 0, sizeof mag);
        half(ctx, call(ctx, v, 0), total);
        half(ctx, call(ctx, v, 1), low);
        half(ctx, call(ctx, v, 2), high);
        word(ctx, call(ctx, v, 3), n, la, lb);
        word(ctx, call(ctx, v, 4), n, ha, hb);
        mesh_value_release(v);
    }
    for (size_t i = 0; i < 5; ++i)
        printf("registration_oracle %s inputs=%d domain=%d case=ternary-words checks=%d\n",
               pins[i], MESH_DOMAIN_Q, i < 3 ? MESH_DOMAIN_Q : MESH_DOMAIN_NAT, N + 1);
}

static size_t partition(const MeshActionInput *x)
{
    size_t domain = x->degree;
    if (x->colors) {
        domain = 1;
        for (size_t j = 0; j < x->degree; ++j)
            domain *= x->colors;
    }
    unsigned char visited[729] = {0};
    assert(domain <= sizeof visited);
    size_t orbits = 0;
    for (size_t i = 0; i < domain; ++i) {
        if (visited[i])
            continue;
        ++orbits;
        for (size_t g = 0; g < x->order; ++g) {
            const size_t *p = x->permutations + g * x->degree;
            if (!x->colors) {
                visited[p[i]] = 1;
                continue;
            }
            size_t digits[6], word_id = i, image = 0;
            for (size_t j = 0; j < x->degree; ++j, word_id /= x->colors)
                digits[j] = word_id % x->colors;
            for (size_t j = x->degree; j-- > 0;)
                image = x->colors * image + digits[p[j]];
            visited[image] = 1;
        }
    }
    return orbits;
}

static void groups(MeshContext *ctx)
{
    size_t rows[72], checks = 0;
    for (size_t n = 0; n <= 6; ++n) {
        for (size_t k = 0; k < n; ++k)
            for (size_t j = 0; j < n; ++j) {
                rows[k * n + j] = (j + n - 1 - k) % n;
                rows[(n + k) * n + j] = (n + k - j) % n;
            }
        for (size_t order = n ? n : 1; order <= (n >= 3 ? 2 * n : n ? n : 1); order *= 2)
            for (size_t c = 0; c <= 3; ++c) {
                MeshActionInput x = {c ? MESH_ACTION_COLORINGS : MESH_ACTION_POINTS, n, order, rows, c};
                MeshValue *v = NULL;
                assert(mesh_value_import(ctx, "group.action@1", &x, sizeof x, &v) == MESH_OK);
                char text[32];
                snprintf(text, sizeof text, "%zu", partition(&x));
                scalar(ctx, call(ctx, v, 5), text);
                ++checks;
                mesh_value_release(v);
            }
    }
    printf("registration_oracle %s inputs=%d domain=%d case=explicit-partitions checks=%zu\n",
           pins[5], MESH_DOMAIN_NAT, MESH_DOMAIN_NAT, checks);
}

/* The four binary words contribute 1/p - 2/q + 1/r. These pairwise
 * coprime denominators give a 96-bit LCM even after reduction. */
static void mixed_denominators(MeshContext *ctx)
{
    const uint32_t one = 1, den[] = {4294967291u, 4294967279u, 4294967231u};
    MeshNumberInput table[3] = {0};
    for (size_t i = 0; i < 3; ++i) {
        table[i].numerator = (MeshIntegerInput){i == 1 ? -1 : 1, 1, &one};
        table[i].denominator = (MeshIntegerInput){1, 1, den + i};
    }
    MeshHistogramInput h = {2, 2, 3, table};
    MeshValue *v = NULL;
    assert(mesh_value_import(ctx, "histogram@1", &h, sizeof h, &v) == MESH_OK);
    replay(ctx, v, 0, "154618823196/79228160909397609687688407659");
    mesh_value_release(v);
}

static void large(MeshContext *ctx)
{
    size_t identity[70];
    uint32_t one = 1;
    MeshNumberInput table[71] = {0};
    for (size_t i = 0; i < 70; ++i)
        identity[i] = i;
    for (size_t i = 0; i < 71; ++i)
        table[i].numerator = (MeshIntegerInput){1, 1, &one};
    MeshActionInput action = {MESH_ACTION_COLORINGS, 70, 1, identity, 2};
    MeshHistogramInput h = {70, 2, 71, table};
    MeshValue *v = NULL;
    assert(mesh_value_import(ctx, "histogram@1", &h, sizeof h, &v) == MESH_OK);
    replay(ctx, v, 0, "1180591620717411303424");
    mesh_value_release(v);
    assert(mesh_value_import(ctx, "group.action@1", &action, sizeof action, &v) == MESH_OK);
    memset(identity, 0, sizeof identity);
    replay(ctx, v, 5, "1180591620717411303424");
    mesh_value_release(v);
}

static void reject(MeshContext *ctx)
{
    size_t bad[][6] = {{0, 1, 2, 1, 2, 0}, {0, 1, 2, 0, 1, 2},
                       {0, 1, 2, 0, 0, 1}, {0, 1, 2, 0, 1, 3}};
    MeshValue *v = NULL;
    for (size_t i = 0; i < 4; ++i) {
        MeshActionInput x = {MESH_ACTION_POINTS, 3, 2, bad[i], 0};
        assert(mesh_value_import(ctx, "group.action@1", &x, sizeof x, &v) == MESH_INVALID && !v);
    }
    MeshActionInput x = {(MeshActionKind)99, 3, 1, bad[0], 0};
    assert(mesh_value_import(ctx, "group.action@1", &x, sizeof x, &v) == MESH_UNSUPPORTED && !v);
    MeshNumberInput zero = {0};
    MeshHistogramInput h = {2, 2, 1, &zero};
    assert(mesh_value_import(ctx, "histogram@1", &h, sizeof h, &v) == MESH_INVALID && !v);
    h.n = SIZE_MAX;
    assert(mesh_value_import(ctx, "histogram@1", &h, sizeof h, &v) == MESH_BUDGET && !v);
}

static void budget(void)
{
    MeshConfig cfg = mesh_config_default();
    cfg.budget.max_coefficient_bits = 8;
    cfg.budget.max_terms = 12;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    MeshNumberInput zero[10] = {0};
    MeshHistogramInput h = {9, 2, 10, zero};
    size_t row[] = {0, 1, 2, 3, 4, 5, 6, 7, 8};
    MeshActionInput x = {MESH_ACTION_COLORINGS, 9, 1, row, 2};
    MeshValue *v = NULL;
    for (size_t i = 0; i < 2; ++i) {
        if (i)
            assert(mesh_value_import(ctx, "group.action@1", &x, sizeof x, &v) == MESH_OK);
        else
            assert(mesh_value_import(ctx, "histogram@1", &h, sizeof h, &v) == MESH_OK);
        const MeshValue *input = v;
        const MeshRequest req = {.operation_id = ops[i ? 5 : 0]};
        MeshValue *out = v;
        size_t before = mesh_context_usage(ctx).live_bytes;
        assert(mesh_call(ctx, &req, &input, 1, NULL, &out) == MESH_BUDGET);
        assert(out == v && mesh_context_usage(ctx).live_bytes == before);
        mesh_value_release(v);
        v = NULL;
    }
    h = (MeshHistogramInput){SIZE_MAX, 1, 1, zero};
    assert(mesh_value_import(ctx, "histogram@1", &h, sizeof h, &v) == MESH_OK);
    scalar(ctx, call(ctx, v, 0), "0");
    const MeshValue *input = v;
    const MeshRequest req = {.operation_id = "histogram.argmin"};
    MeshValue *out = NULL;
    assert(mesh_call(ctx, &req, &input, 1, NULL, &out) == MESH_BUDGET && !out);
    mesh_value_release(v);
    h = (MeshHistogramInput){6, 3, 10, zero};
    assert(mesh_value_import(ctx, "histogram@1", &h, sizeof h, &out) == MESH_BUDGET && !out);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

int main(void)
{
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    size_t initial = mesh_context_usage(ctx).live_bytes;
    mixed_denominators(ctx);
    large(ctx);
    histograms(ctx);
    groups(ctx);
    reject(ctx);
    assert(mesh_context_usage(ctx).live_bytes == initial);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    budget();
    return 0;
}
