/* S51–S55. The reference enumerates complete assignments in coordinate
 * order. No tree operation, separator or Mesh arithmetic enters the oracle. */
#include <mesh/formats/inference.h>

#include <assert.h>
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#define VALIDATE "S51.inference.validate.v1"
#define BAG "S51.inference.bag.v1"
#define PREPARE "S52.inference.prepare.v1"
#define TOTAL "S52.inference.total.v1"
#define MARGINAL "S52.inference.marginal.v1"
#define CONDITION "S53.inference.condition.v1"
#define WITNESS "S53.inference.witness.v1"
#define STATISTICS "S54.inference.statistics.v1"
#define NORMALIZE "S54.inference.normalize.v1"
#define TOPK "S55.inference.topk.v1"

static MeshContext *new_context(void)
{
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    return ctx;
}

static MeshValue *load(MeshContext *ctx, const char *selector, const MeshInferenceInput *input)
{
    MeshValue *v = NULL;
    assert(mesh_value_import(ctx, selector, input, sizeof *input, &v) == MESH_OK);
    return v;
}

static MeshValue *invoke(MeshContext *ctx, const MeshValue *input, const char *pin,
                         const char *op, const MeshAttr *attrs, size_t count)
{
    const MeshRequest req = {op, attrs, count};
    MeshValue *v = NULL;
    MeshApiStatus status = pin ? mesh_call_specialist(ctx, pin, &req, &input, 1, NULL, &v)
                               : mesh_call(ctx, &req, &input, 1, NULL, &v);
    if (status != MESH_OK)
        fprintf(stderr, "%s: %s\n", op, mesh_status_string(status));
    assert(status == MESH_OK && v);
    return v;
}

static void reject(MeshContext *ctx, MeshValue *input, const char *pin, const char *op,
                   const MeshAttr *attrs, size_t count)
{
    const MeshRequest req = {op, attrs, count};
    const MeshValue *operand = input;
    MeshValue *out = input;
    const size_t before = mesh_context_usage(ctx).live_bytes;
    assert(mesh_call_specialist(ctx, pin, &req, &operand, 1, NULL, &out) != MESH_OK);
    assert(out == input && before == mesh_context_usage(ctx).live_bytes);
}

static void receipt(const char *pin, MeshDomain input, MeshDomain output, const char *name, size_t checks)
{
    printf("registration_oracle %s inputs=%d domain=%d case=%s checks=%zu\n",
           pin, (int)input, (int)output, name, checks);
}

static void fraction(MeshContext *ctx, MeshValue *v, int64_t num, int64_t den)
{
    assert(den > 0);
    int64_t a = den, b = num < 0 ? -num : num;
    while (b) {
        const int64_t rem = a % b;
        a = b;
        b = rem;
    }
    char expected[64];
    if (den == a)
        snprintf(expected, sizeof expected, "%" PRId64, num / a);
    else
        snprintf(expected, sizeof expected, "%" PRId64 "/%" PRId64, num / a, den / a);
    MeshBlob blob = {0};
    assert(mesh_value_export(ctx, v, "text/canonical", NULL, 0, &blob) == MESH_OK);
    assert(!strcmp(expected, blob.data));
    mesh_blob_release(ctx, &blob);
    mesh_value_release(v);
}

static void vector(MeshContext *ctx, MeshValue *v, const int64_t *numerators, size_t n, int64_t den)
{
    MeshValueInfo info;
    assert(mesh_value_describe(v, &info) == MESH_OK && info.logical_axis_count == n);
    for (size_t i = 0; i < n; ++i) {
        const MeshAttr index = {.key = "index", .kind = MESH_ATTR_U64, .as.u64 = i};
        fraction(ctx, invoke(ctx, v, NULL, "vector.entry", &index, 1), numerators[i], den);
    }
    mesh_value_release(v);
}

static void words(MeshContext *ctx, MeshValue *v, const uint64_t *expected, size_t count)
{
    MeshBlob blob = {0};
    assert(mesh_value_export(ctx, v, "array/row-major-u64", NULL, 0, &blob) == MESH_OK);
    assert(blob.size == count * sizeof *expected && !memcmp(blob.data, expected, blob.size));
    mesh_blob_release(ctx, &blob);
    mesh_value_release(v);
}

static const size_t left[] = {0, 1}, right[] = {1, 2}, shape[] = {2, 3, 2};
static const uint64_t labels[] = {17, 4, UINT64_MAX};
static const MeshInferenceBag bags[] = {{0, 2, left}, {0, 2, right}};
static const int64_t observations[24] = {
    2, -4, 1, -2, 0, -1, -2, 3, -4, 2, -1, 2,
    -1, 0, 2, 0, 0, 3, 4, -1, 2, -1, 3, 2,
};

typedef struct {
    MeshInferenceInput input;
    MeshInferenceFactor factors[2];
    MeshNumberInput entries[12];
    uint32_t magnitudes[12];
    int64_t coefficients[12];
} Model;

static void model_init(Model *m, MeshDomain d)
{
    static const int64_t raw[] = {2, 0, 3, 1, 2, 1, 0, 2, 1, 1, 3, 1};
    static const uint32_t two = 2;
    *m = (Model){0};
    for (size_t i = 0; i < 12; ++i) {
        int64_t x = d == MESH_DOMAIN_BOOL ? raw[i] != 0 : raw[i];
        if (d == MESH_DOMAIN_MINPLUS)
            x -= 2;
        m->coefficients[i] = x;
        m->magnitudes[i] = (uint32_t)(x < 0 ? -x : x);
        if (x)
            m->entries[i].numerator = (MeshIntegerInput){x < 0 ? -1 : 1, 1, &m->magnitudes[i]};
        if (d == MESH_DOMAIN_Q)
            m->entries[i].denominator = (MeshIntegerInput){1, 1, &two};
    }
    for (size_t i = 0; i < 2; ++i)
        m->factors[i] = (MeshInferenceFactor){i, 2, bags[i].axes, 6, m->entries + 6 * i,
                                             d == MESH_DOMAIN_Q ? observations + 12 * i : NULL};
    m->input = (MeshInferenceInput){d, 3, labels, shape, 2, bags, 2, m->factors,
                                    0, NULL, d == MESH_DOMAIN_Q ? 2 : 0};
}

typedef struct {
    int64_t total, marginals[2][6], moments[2];
    size_t choices;
    int64_t costs[12];
    uint64_t coordinates[12][3];
} Oracle;

static void accumulate(MeshDomain d, int64_t *target, int64_t term)
{
    if (d == MESH_DOMAIN_BOOL)
        *target = *target || term;
    else if (d == MESH_DOMAIN_MINPLUS)
        *target = term < *target ? term : *target;
    else
        *target += term;
}

static Oracle enumerate(const Model *model)
{
    Oracle o = {0};
    const MeshDomain d = model->input.domain;
    if (d == MESH_DOMAIN_MINPLUS) {
        o.total = INT64_MAX;
        for (size_t i = 0; i < 6; ++i)
            o.marginals[0][i] = o.marginals[1][i] = INT64_MAX;
    }
    for (size_t x = 0; x < 2; ++x)
        for (size_t y = 0; y < 3; ++y)
            for (size_t z = 0; z < 2; ++z) {
                const size_t i = x * 3 + y, j = y * 2 + z;
                const int64_t a = model->coefficients[i], b = model->coefficients[6 + j];
                const int64_t term = d == MESH_DOMAIN_MINPLUS ? a + b : a * b;
                accumulate(d, &o.total, term);
                accumulate(d, &o.marginals[0][i], term);
                accumulate(d, &o.marginals[1][j], term);
                for (size_t h = 0; h < 2; ++h)
                    o.moments[h] += term * (observations[2 * i + h] + observations[12 + 2 * j + h]);
                if (d == MESH_DOMAIN_BOOL && !term)
                    continue;
                /* Stable insertion keeps ties in input-axis lexicographic order. */
                const int64_t cost = d == MESH_DOMAIN_BOOL ? 0 : term;
                size_t pos = o.choices++;
                while (pos && cost < o.costs[pos - 1]) {
                    o.costs[pos] = o.costs[pos - 1];
                    memcpy(o.coordinates[pos], o.coordinates[pos - 1], sizeof o.coordinates[pos]);
                    --pos;
                }
                o.costs[pos] = cost;
                o.coordinates[pos][0] = x;
                o.coordinates[pos][1] = y;
                o.coordinates[pos][2] = z;
            }
    return o;
}

static void check_bags(MeshContext *ctx, MeshValue *tree)
{
    for (size_t i = 0; i < 2; ++i) {
        const MeshAttr bag = {.key = "bag", .kind = MESH_ATTR_U64, .as.u64 = i};
        /* The separator is the three-valued axis at position one. */
        const uint64_t expected[] = {1, 6, 6, i ? 3 : 1, i, 1};
        words(ctx, invoke(ctx, tree, BAG, "inference.bag", &bag, 1), expected, 5 + i);
    }
}

static void marginal(MeshContext *ctx, MeshValue *messages, size_t bag, const int64_t *expected,
                     size_t length, int64_t den)
{
    const MeshAttr attrs[] = {{.key = "bag", .kind = MESH_ATTR_U64, .as.u64 = bag},
                              {.key = "length", .kind = MESH_ATTR_U64, .as.u64 = length}};
    vector(ctx, invoke(ctx, messages, MARGINAL, "inference.marginal", attrs, 2), expected, length, den);
}

static void check_marginals(MeshContext *ctx, MeshValue *messages, const Oracle *oracle, int64_t den)
{
    for (size_t i = 0; i < 2; ++i)
        marginal(ctx, messages, i, oracle->marginals[i], 6, den);
}

/* The first child sends zero at x=0. Both children need the other
 * child's contribution, even when the product at the root vanishes. */
static void branching_tree(void)
{
    const size_t arities[] = {2, 2, 2}, xz[] = {0, 2};
    const MeshInferenceBag star[] = {{0, 1, left}, {0, 2, left}, {0, 2, xz}};
    const uint32_t weights[] = {0, 0, 2, 3, 1, 2, 3, 4};
    MeshNumberInput entries[8] = {0};
    for (size_t i = 2; i < 8; ++i)
        entries[i].numerator = (MeshIntegerInput){1, 1, weights + i};
    const MeshInferenceFactor factors[] = {{1, 2, left, 4, entries, NULL},
                                           {2, 2, xz, 4, entries + 4, NULL}};
    const MeshInferenceInput input = {MESH_DOMAIN_NAT, 3, labels, arities, 3, star, 2, factors, 0, NULL, 0};
    int64_t expected[3][4] = {0};
    for (size_t x = 0; x < 2; ++x)
        for (size_t y = 0; y < 2; ++y)
            for (size_t z = 0; z < 2; ++z) {
                const int64_t w = weights[2 * x + y] * weights[4 + 2 * x + z];
                expected[0][x] += w;
                expected[1][2 * x + y] += w;
                expected[2][2 * x + z] += w;
            }
    MeshContext *ctx = new_context();
    MeshValue *messages = load(ctx, "inference.messages@1", &input);
    for (size_t i = 0; i < 3; ++i)
        marginal(ctx, messages, i, expected[i], i ? 4 : 2, 1);
    mesh_value_release(messages);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

/* Eliminate the axis outside each bag and compare every S33 table
 * entry against the same exhaustive sums used for the prepared tree. */
static void fresh_marginals(MeshContext *ctx, MeshFactorGraphInput graph, const Oracle *oracle)
{
    for (size_t i = 0; i < 2; ++i) {
        const size_t eliminate = i ? 0 : 2;
        graph.elimination_count = 1;
        graph.elimination_order = &eliminate;
        MeshValue *source = NULL;
        assert(mesh_value_import(ctx, "factor.graph@1", &graph, sizeof graph, &source) == MESH_OK);
        MeshValue *table = invoke(ctx, source, NULL, "function.marginal", NULL, 0);
        mesh_value_release(source);
        const size_t cols = shape[bags[i].axes[1]];
        for (size_t j = 0; j < 6; ++j) {
            const uint64_t coordinates[] = {j / cols, j % cols};
            const MeshAttr attr = {.key = "input", .kind = MESH_ATTR_U64_LIST,
                                   .as.u64_list = {coordinates, 2}};
            fraction(ctx, invoke(ctx, table, NULL, "function.evaluate", &attr, 1),
                     oracle->marginals[i][j], 1);
        }
        mesh_value_release(table);
    }
}

static void check_topk(MeshContext *ctx, MeshValue *tree, const Oracle *oracle)
{
    const size_t limits[] = {1, 5, 13};
    for (size_t i = 0; i < 3; ++i) {
        const MeshAttr k = {.key = "k", .kind = MESH_ATTR_U64, .as.u64 = limits[i]};
        uint64_t expected[1 + 4 * 12];
        const size_t count = limits[i] < oracle->choices ? limits[i] : oracle->choices;
        expected[0] = count;
        for (size_t j = 0; j < count; ++j) {
            expected[1 + 4 * j] = (uint64_t)oracle->costs[j];
            memcpy(&expected[2 + 4 * j], oracle->coordinates[j], sizeof oracle->coordinates[j]);
        }
        words(ctx, invoke(ctx, tree, TOPK, "inference.topk", &k, 1), expected, 1 + 4 * count);
    }
    const MeshAttr zero = {.key = "k", .kind = MESH_ATTR_U64, .as.u64 = 0};
    reject(ctx, tree, TOPK, "inference.topk", &zero, 1);
}

static void check_witness(MeshContext *ctx, MeshValue *tree, const Oracle *oracle)
{
    MeshValue *result = invoke(ctx, tree, WITNESS, "inference.witness", NULL, 0);
    MeshBlob blob = {0};
    assert(mesh_value_export(ctx, result, "array/row-major-u64", NULL, 0, &blob) == MESH_OK);
    uint64_t actual[5];
    assert(blob.size == sizeof actual);
    memcpy(actual, blob.data, sizeof actual);
    assert(actual[0] == 1 && actual[1] == (uint64_t)oracle->costs[0]);
    bool optimal = false;
    for (size_t i = 0; i < oracle->choices && oracle->costs[i] == oracle->costs[0]; ++i)
        if (!memcmp(actual + 2, oracle->coordinates[i], sizeof oracle->coordinates[i]))
            optimal = true;
    assert(optimal);
    mesh_blob_release(ctx, &blob);
    mesh_value_release(result);
}

static void check_model(MeshDomain domain)
{
    Model m;
    model_init(&m, domain);
    const Oracle oracle = enumerate(&m);
    const int64_t den = domain == MESH_DOMAIN_Q ? 4 : 1;
    MeshContext *ctx = new_context();
    const size_t initial = mesh_context_usage(ctx).live_bytes;
    MeshValue *raw = load(ctx, "inference.input@1", &m.input);
    MeshValue *tree = invoke(ctx, raw, VALIDATE, "inference.validate", NULL, 0);
    mesh_value_release(raw);
    check_bags(ctx, tree);
    receipt(VALIDATE, domain, domain, "validated-overlap", 2);
    receipt(BAG, domain, MESH_DOMAIN_NAT, "separator-and-width", 11);

    MeshValue *messages = invoke(ctx, tree, PREPARE, "inference.prepare", NULL, 0);
    if (domain == MESH_DOMAIN_MINPLUS) {
        check_topk(ctx, tree, &oracle);
        receipt(TOPK, domain, MESH_DOMAIN_NAT, "signed-costs-and-ties", 18);
    }
    mesh_value_release(tree);
    fraction(ctx, invoke(ctx, messages, TOTAL, "inference.total", NULL, 0), oracle.total, den);
    check_marginals(ctx, messages, &oracle, den);
    check_marginals(ctx, messages, &oracle, den);
    receipt(PREPARE, domain, domain, "both-message-directions", 13);
    receipt(TOTAL, domain, domain, "enumerated-total", 1);
    receipt(MARGINAL, domain, domain, "both-bags-twice", 24);
    if (domain == MESH_DOMAIN_Q) {
        const int64_t weighted[] = {oracle.total, oracle.moments[0], oracle.moments[1]};
        vector(ctx, invoke(ctx, messages, STATISTICS, "inference.statistics", NULL, 0), weighted, 3, den);
        vector(ctx, invoke(ctx, messages, NORMALIZE, "inference.normalize", NULL, 0),
               oracle.moments, 2, oracle.total);
        receipt(STATISTICS, domain, domain, "signed-additive-observations", 3);
        receipt(NORMALIZE, domain, domain, "weighted-means", 2);
    }
    const MeshAttr wrong[] = {{.key = "bag", .kind = MESH_ATTR_U64, .as.u64 = 0},
                              {.key = "length", .kind = MESH_ATTR_U64, .as.u64 = 5}};
    reject(ctx, messages, MARGINAL, "inference.marginal", wrong, 2);
    mesh_value_release(messages);

    /* Condition away the overlap and stream three residual products. */
    const size_t cut = 1;
    const MeshInferenceBag residual[] = {{0, 1, left}, {0, 1, right + 1}};
    m.input.bags = residual;
    m.input.cutset_count = 1;
    m.input.cutset = &cut;
    tree = load(ctx, "inference.tree@1", &m.input);
    reject(ctx, tree, PREPARE, "inference.prepare", NULL, 0);
    fraction(ctx, invoke(ctx, tree, CONDITION, "inference.condition", NULL, 0), oracle.total, den);
    receipt(CONDITION, domain, domain, "conditioned-total", 1);
    if (domain == MESH_DOMAIN_BOOL || domain == MESH_DOMAIN_MINPLUS) {
        check_witness(ctx, tree, &oracle);
        receipt(WITNESS, domain, MESH_DOMAIN_NAT, "optimal-conditioned-witness", 3);
    }
    mesh_value_release(tree);
    assert(mesh_context_usage(ctx).live_bytes == initial);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

/* S33 uses masks instead of positions, and elimination order instead of a
 * decomposition. Check that both descriptions preserve the same tables. */
static void bridge(void)
{
    Model m;
    model_init(&m, MESH_DOMAIN_NAT);
    const Oracle oracle = enumerate(&m);
    const MeshFactorInput factors[] = {{3, 6, m.entries}, {6, 6, m.entries + 6}};
    const size_t owners[] = {0, 1}, order[] = {0, 2, 1};
    const MeshFactorGraphInput graph = {MESH_DOMAIN_NAT, 3, 2, 3, labels, shape, order, factors};
    const MeshInferenceGraphInput bridge = {&graph, 2, bags, owners};
    MeshContext *ctx = new_context();
    MeshValue *original = NULL, *raw = NULL;
    assert(mesh_value_import(ctx, "factor.graph@1", &graph, sizeof graph, &original) == MESH_OK);
    assert(mesh_value_import(ctx, "inference.input@1/from-factor-graph", &bridge, sizeof bridge, &raw) == MESH_OK);
    const size_t cut = 1;
    const MeshInferenceBag residual[] = {{0, 1, left}, {0, 1, right + 1}};
    m.input.bags = residual;
    m.input.cutset_count = 1;
    m.input.cutset = &cut;
    MeshValue *conditioned = load(ctx, "inference.tree@1", &m.input);
    fresh_marginals(ctx, graph, &oracle);
    /* Destroy the source coefficients to expose accidental borrowed storage. */
    memset(m.magnitudes, 0, sizeof m.magnitudes);
    fraction(ctx, invoke(ctx, original, NULL, "function.sum", NULL, 0), oracle.total, 1);
    fraction(ctx, invoke(ctx, conditioned, CONDITION, "inference.condition", NULL, 0), oracle.total, 1);
    mesh_value_release(conditioned);
    MeshValue *tree = invoke(ctx, raw, VALIDATE, "inference.validate", NULL, 0);
    mesh_value_release(raw);
    MeshValue *messages = invoke(ctx, tree, PREPARE, "inference.prepare", NULL, 0);
    mesh_value_release(tree);
    for (size_t i = 0; i < 2; ++i) {
        fraction(ctx, invoke(ctx, original, NULL, "function.sum", NULL, 0), oracle.total, 1);
        fraction(ctx, invoke(ctx, messages, TOTAL, "inference.total", NULL, 0), oracle.total, 1);
        check_marginals(ctx, messages, &oracle, 1);
    }
    mesh_value_release(original);
    mesh_value_release(messages);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void reject_tree(MeshContext *ctx, const MeshInferenceInput *input, MeshValue *marker)
{
    const size_t before = mesh_context_usage(ctx).live_bytes;
    MeshValue *v = marker;
    assert(mesh_value_import(ctx, "inference.tree@1", input, sizeof *input, &v) != MESH_OK);
    assert(v == marker && mesh_context_usage(ctx).live_bytes == before);
}

/* Two costs per assignment, one on either side of a separator. */
static void trace_limits(void)
{
    const MeshInferenceBag pair[] = {{0, 1, left}, {0, 1, left}};
    const uint32_t one = 1, two = 2;
    const MeshNumberInput infinity = {.positive_infinity = true};
    const MeshNumberInput unit = {.numerator = {1, 1, &one}};
    MeshNumberInput entries[] = {unit, unit, infinity, infinity};
    const MeshInferenceFactor factors[] = {{0, 1, left, 2, entries, NULL},
                                           {1, 1, left, 2, entries + 2, NULL}};
    const MeshInferenceInput input = {MESH_DOMAIN_MINPLUS, 1, labels, shape, 2, pair, 2,
                                      factors, 0, NULL, 0};
    MeshContext *ctx = new_context();
    const MeshAttr k = {.key = "k", .kind = MESH_ATTR_U64, .as.u64 = 3};
    const uint64_t none[] = {0}, only_second[] = {1, 2, 1};
    for (size_t i = 0; i < 2; ++i) {
        if (i)
            entries[3] = entries[1];
        MeshValue *tree = load(ctx, "inference.tree@1", &input);
        words(ctx, invoke(ctx, tree, TOPK, "inference.topk", &k, 1), i ? only_second : none, i ? 3 : 1);
        words(ctx, invoke(ctx, tree, WITNESS, "inference.witness", NULL, 0), i ? only_second : none, i ? 3 : 1);
        mesh_value_release(tree);
    }

    /* INT64_MAX is a valid factor. Its sum with the child's one is not. */
    const uint32_t maximum[] = {UINT32_MAX, INT32_MAX};
    entries[1].numerator = (MeshIntegerInput){1, 2, maximum};
    MeshValue *tree = load(ctx, "inference.tree@1", &input);
    const MeshValue *operand = tree;
    MeshValue *out = tree;
    const MeshRequest request = {"inference.topk", &k, 1};
    const size_t before = mesh_context_usage(ctx).live_bytes;
    assert(mesh_call_specialist(ctx, TOPK, &request, &operand, 1, NULL, &out) == MESH_RANGE);
    assert(out == tree && mesh_context_usage(ctx).live_bytes == before);
    const uint32_t oversized[] = {0, UINT32_C(1) << 31};
    entries[1].numerator = (MeshIntegerInput){1, 2, oversized};
    reject_tree(ctx, &input, tree);
    entries[1] = entries[0];
    entries[1].denominator = (MeshIntegerInput){1, 1, &two};
    reject_tree(ctx, &input, tree);
    mesh_value_release(tree);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void invalid_models(void)
{
    MeshContext *ctx = new_context();
    Model m;
    model_init(&m, MESH_DOMAIN_NAT);
    MeshValue *marker = load(ctx, "inference.tree@1", &m.input);
    m.factors[1].owner = 0;
    reject_tree(ctx, &m.input, marker);
    m.factors[1].owner = 1;
    m.factors[0].entry_count = 5;
    reject_tree(ctx, &m.input, marker);
    m.factors[0].entry_count = 6;
    const uint64_t repeated[] = {4, 4, 2};
    m.input.axis_ids = repeated;
    reject_tree(ctx, &m.input, marker);
    m.input.axis_ids = labels;
    const size_t unsorted[] = {1, 0};
    m.factors[0].axes = unsorted;
    reject_tree(ctx, &m.input, marker);
    m.factors[0].axes = left;
    const size_t missing[] = {0, 2};
    MeshInferenceBag bad[] = {{0, 2, left}, {0, 2, right}, {1, 2, missing}};
    m.input.bags = bad;
    m.input.bag_count = 3;
    /* Axis zero disappears at bag one and reappears at its child. */
    reject_tree(ctx, &m.input, marker);
    m.input.bag_count = 2;
    bad[1].parent = 1;
    reject_tree(ctx, &m.input, marker);
    bad[1].parent = 0;
    m.input.cutset = left;
    m.input.cutset_count = 1;
    reject_tree(ctx, &m.input, marker);
    mesh_value_release(marker);

    model_init(&m, MESH_DOMAIN_Q);
    m.entries[0].numerator.sign = -1;
    reject_tree(ctx, &m.input, NULL);
    for (size_t i = 0; i < 6; ++i)
        m.entries[i].numerator = (MeshIntegerInput){0};
    MeshValue *zero = load(ctx, "inference.messages@1", &m.input);
    fraction(ctx, invoke(ctx, zero, TOTAL, "inference.total", NULL, 0), 0, 1);
    reject(ctx, zero, NORMALIZE, "inference.normalize", NULL, 0);
    mesh_value_release(zero);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

/* Each binary equality transmits the initial bit to the next axis.
 * The final unary factor forces one, including the axis beyond bit 63. */
static void wide_chain(void)
{
    enum { AXES = 65 };
    const uint32_t one = 1;
    const MeshNumberInput eq[4] = {
        [0] = {.numerator = {1, 1, &one}}, [3] = {.numerator = {1, 1, &one}},
    };
    uint64_t ids[AXES], expected[AXES + 2] = {1, 0};
    size_t arities[AXES], positions[AXES];
    MeshInferenceBag chain[AXES - 1];
    MeshInferenceFactor factors[AXES];
    for (size_t i = 0; i < AXES; ++i) {
        positions[i] = i;
        ids[i] = 200 + i;
        arities[i] = 2;
        expected[i + 2] = 1;
        if (i + 1 < AXES) {
            chain[i] = (MeshInferenceBag){i ? i - 1 : 0, 2, positions + i};
            factors[i] = (MeshInferenceFactor){i, 2, positions + i, 4, eq, NULL};
        }
    }
    factors[AXES - 1] = (MeshInferenceFactor){AXES - 2, 1, positions + AXES - 1, 2, eq + 2, NULL};
    const MeshInferenceInput model = {MESH_DOMAIN_BOOL, AXES, ids, arities, AXES - 1, chain,
                                      AXES, factors, 0, NULL, 0};
    MeshContext *ctx = new_context();
    /* Exercise the last short sort and the first radix sort with
     * descending 64-bit labels, then put a duplicate at opposite ends. */
    for (size_t n = 16; n <= 17; ++n) {
        MeshInferenceInput prefix = {MESH_DOMAIN_BOOL, n, ids, arities, n - 1, chain,
                                     n - 1, factors, 0, NULL, 0};
        for (size_t i = 0; i < n; ++i)
            ids[i] = UINT64_MAX - (i << 8);
        MeshValue *valid = load(ctx, "inference.tree@1", &prefix);
        ids[n - 1] = ids[0];
        reject_tree(ctx, &prefix, valid);
        mesh_value_release(valid);
        for (size_t i = 0; i < n; ++i)
            ids[i] = 200 + i;
    }
    MeshValue *tree = load(ctx, "inference.tree@1", &model);
    words(ctx, invoke(ctx, tree, WITNESS, "inference.witness", NULL, 0), expected, AXES + 2);
    receipt(WITNESS, MESH_DOMAIN_BOOL, MESH_DOMAIN_NAT, "wide-equality-chain", AXES + 2);
    MeshValue *messages = invoke(ctx, tree, PREPARE, "inference.prepare", NULL, 0);
    mesh_value_release(tree);
    const int64_t forced[] = {0, 0, 0, 1};
    marginal(ctx, messages, 0, forced, 4, 1);
    marginal(ctx, messages, AXES - 2, forced, 4, 1);
    mesh_value_release(messages);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

/* Bind every possible graph entry point to the exact model used to compile
 * it. A second import has identical metadata, but a distinct identity. */
static void plan_identity(void)
{
    Model m;
    model_init(&m, MESH_DOMAIN_NAT);
    const Oracle oracle = enumerate(&m);
    const char *selectors[] = {"inference.input@1", "inference.tree@1", "inference.messages@1"};
    const char *operations[] = {"inference.validate", "inference.prepare", "inference.total"};
    MeshContext *ctx = new_context();
    const size_t initial = mesh_context_usage(ctx).live_bytes;
    for (size_t start = 0; start < 3; ++start) {
        MeshValue *value = load(ctx, selectors[start], &m.input);
        MeshValue *other = load(ctx, selectors[start], &m.input);
        MeshGraph *g = NULL;
        MeshNodeId last;
        assert(mesh_graph_create(ctx, &g) == MESH_OK);
        assert(mesh_graph_input(g, 0, &last) == MESH_OK);
        for (size_t i = start; i < 3; ++i) {
            const MeshRequest request = {.operation_id = operations[i]};
            assert(mesh_graph_add(g, &request, &last, 1, &last) == MESH_OK);
        }
        assert(mesh_graph_set_outputs(g, &last, 1) == MESH_OK);
        MeshPlan *plan = NULL;
        const MeshValue *operand = value;
        assert(mesh_plan_compile(ctx, g, &operand, 1, NULL, &plan) == MESH_OK);
        mesh_graph_release(g);
        const MeshValue *replacement = other;
        MeshValue *out = value;
        assert(mesh_plan_run(ctx, plan, &replacement, 1, &out, 1) == MESH_STALE_PLAN && out == value);
        for (int run = 0; run < 2; ++run) {
            out = NULL;
            assert(mesh_plan_run(ctx, plan, &operand, 1, &out, 1) == MESH_OK);
            fraction(ctx, out, oracle.total, 1);
        }
        mesh_value_release(value);
        mesh_value_release(other);
        mesh_plan_release(plan);
        assert(mesh_context_usage(ctx).live_bytes == initial);
    }
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

int main(void)
{
    check_model(MESH_DOMAIN_NAT);
    check_model(MESH_DOMAIN_Q);
    check_model(MESH_DOMAIN_BOOL);
    check_model(MESH_DOMAIN_MINPLUS);
    bridge();
    branching_tree();
    trace_limits();
    invalid_models();
    wide_chain();
    plan_identity();
    puts("Inference checks passed for all four domains, the S33 bridge and reusable plans.");
    return 0;
}
