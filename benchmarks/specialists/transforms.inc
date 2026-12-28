/* Compare a complete transform followed by one observation with a
 * specialized coordinate formula and an independent full calculation. */
typedef enum { TREE_VALUES, SERIES_INVERSE, INTEGER_PRODUCT } TransformJob;

typedef struct {
    TransformJob job;
    size_t n, seed;
    uint64_t answer;
    uint32_t digits[32];
    MeshNumberInput terms[32], nodes[8];
    MeshNumericVectorInput input, points;
} TransformCase;

static const char *const transform_pins[] = {
    "S76.tree.evaluate.v1", "S77.series.reciprocal.v1", "S78.convolution.integer.v1"};

static void transform_fixture(TransformCase *c, TransformJob job, size_t n, size_t seed)
{
    *c = (TransformCase){.job = job, .n = n, .seed = seed};
    c->input = (MeshNumericVectorInput){job == INTEGER_PRODUCT ? MESH_DOMAIN_Z : MESH_DOMAIN_Q,
                                        n, NULL, c->terms};
    c->points = (MeshNumericVectorInput){MESH_DOMAIN_Q, n, NULL, c->nodes};
    c->digits[seed - 1] = (uint32_t)seed;
    for (size_t i = 0; i < n; ++i) {
        c->digits[i] = (uint32_t)(i + 1);
        if (job == TREE_VALUES)
            c->nodes[i] = reduction_number(&c->digits[i]);
    }
    if (job == SERIES_INVERSE) {
        c->terms[0] = reduction_number(&c->digits[0]);
        c->terms[1] = reduction_number(&c->digits[seed - 1]);
        c->terms[1].numerator.sign = -1;
        c->answer = 1;
        for (size_t i = 1; i < n; ++i)
            c->answer *= seed;
    } else {
        for (size_t i = 0; i < n; ++i) {
            c->terms[i] = reduction_number(&c->digits[seed - 1]);
            if (job == INTEGER_PRODUCT)
                c->terms[i].numerator.sign = -1;
        }
        c->answer = job == TREE_VALUES ? n * seed : n * seed * seed;
    }
}

static ReductionLimit transform_bound(const void *data, bool dense)
{
    const TransformCase *c = data;
    return (ReductionLimit){128 + (dense ? 48 * c->n * c->n : 16 * c->n),
                            sizeof *c + 128 + (dense ? 64 * sizeof(int64_t) : 0), sizeof(int64_t)};
}

static MeshApiStatus transform_reference(const void *data, bool dense, ReductionLimit cap)
{
    const TransformCase *c = data;
    const ReductionLimit need = transform_bound(c, dense);
    if (need.work > cap.work || need.bytes > cap.bytes || need.output > cap.output)
        return MESH_BUDGET;
    const size_t n = c->n;
    uint64_t answer;
    if (dense) {
        volatile int64_t values[64] = {0};
        if (c->job == TREE_VALUES) {
            for (size_t i = 0; i < n; ++i)
                for (size_t j = n; j; --j)
                    values[i] = values[i] * *c->nodes[i].numerator.limbs +
                                *c->terms[j - 1].numerator.limbs;
        } else if (c->job == SERIES_INVERSE) {
            values[0] = 1;
            for (size_t i = 1; i < n; ++i)
                for (size_t j = 1; j <= i; ++j) {
                    const MeshIntegerInput term = c->terms[j].numerator;
                    if (term.sign)
                        values[i] -= term.sign * (int64_t)*term.limbs * values[i - j];
                }
        } else {
            for (size_t i = 0; i < n; ++i)
                for (size_t j = 0; j < n; ++j)
                    values[i + j] += (int64_t)*c->terms[i].numerator.limbs * *c->terms[j].numerator.limbs;
        }
        answer = (uint64_t)values[c->job == TREE_VALUES ? 0 : n - 1];
    } else if (c->job == SERIES_INVERSE) {
        answer = 1;
        for (size_t i = 1; i < n; ++i)
            answer *= *c->terms[1].numerator.limbs;
    } else {
        uint64_t scale = *c->terms[0].numerator.limbs;
        answer = c->job == TREE_VALUES ? n * scale : n * scale * scale;
    }
    if (answer != c->answer)
        exit(2);
    return MESH_OK;
}

static ReductionTrial transform_trial(const void *data, bool pinned, ReductionLimit cap)
{
    const TransformCase *c = data;
    MeshConfig cfg = mesh_config_default();
    cfg.budget.resident_bytes = sizeof *c;
    cfg.budget.work_units = cap.work;
    cfg.budget.live_bytes = cap.bytes;
    cfg.budget.output_bytes = cap.output;
    MeshContext *ctx = NULL;
    MeshValue *input = NULL, *nodes = NULL, *tree = NULL, *result = NULL, *scalar = NULL;
    ReductionTrial t = {.stage = "context", .status = mesh_context_create(&cfg, &ctx)};
    if (t.status == MESH_OK) {
        t.stage = "import";
        t.status = mesh_value_import(ctx, "vector.number@1", &c->input, sizeof c->input, &input);
    }
    if (t.status == MESH_OK && c->job == TREE_VALUES) {
        t.status = mesh_value_import(ctx, "vector.number@1", &c->points, sizeof c->points, &nodes);
        if (t.status == MESH_OK)
            t.status = exact_step(&t, ctx, pinned ? "S76.tree.build.v1" : NULL,
                                  "polynomial.tree_build", nodes, NULL, NULL, &tree);
    }
    if (t.status == MESH_OK) {
        static const char *const names[] = {
            "polynomial.tree_evaluate", "series.reciprocal", "signal.convolve_integer"};
        t.status = exact_step(&t, ctx, pinned ? transform_pins[c->job] : NULL, names[c->job],
                              tree ? tree : input, c->job == SERIES_INVERSE ? NULL : input, NULL, &result);
    }
    if (t.status == MESH_OK) {
        const MeshAttr index = {"index", MESH_ATTR_U64, {.u64 = tree ? 0 : c->n - 1}};
        t.status = exact_step(&t, ctx, pinned ? "mesh.vector.entry.v1" : NULL, "vector.entry",
                              result, NULL, &index, &scalar);
    }
    if (t.status == MESH_OK) {
        int64_t answer = INT64_MIN;
        t.stage = "decode";
        t.status = mesh_value_get_i64(ctx, scalar, &answer);
        if (t.status == MESH_OK ? (uint64_t)answer != c->answer : answer != INT64_MIN)
            exit(2);
    }
    if (t.status != MESH_BUDGET)
        CHECK(t.status);
    if (t.status == MESH_OK)
        t.stage = "complete";
    if (ctx) {
        MeshAccounting used = mesh_context_usage(ctx);
        t.work = used.charged_work;
        t.peak = used.peak_bytes;
        if (t.work > cap.work || t.peak > cap.bytes ||
            used.emitted_bytes != (t.status == MESH_OK ? sizeof(int64_t) : 0))
            exit(2);
        mesh_value_release(scalar);
        mesh_value_release(result);
        mesh_value_release(tree);
        mesh_value_release(nodes);
        mesh_value_release(input);
        CHECK(mesh_context_destroy(ctx));
    }
    return t;
}

static void transform_sweep(TransformJob job)
{
    const size_t start = job == INTEGER_PRODUCT ? 8 : 2;
    for (size_t seed = 1; seed <= seed_count; ++seed)
        for (size_t n = start; n <= start * 4; n *= 2) {
            TransformCase c;
            transform_fixture(&c, job, n, seed);
            const ScalarObservation observation = {&c, transform_pins[job], n, seed, c.answer,
                                                   transform_bound, transform_reference, transform_trial};
            measure_observation(&observation);
        }
}

static void run_s76(void) { transform_sweep(TREE_VALUES); }
static void run_s77(void) { transform_sweep(SERIES_INVERSE); }
static void run_s78(void) { transform_sweep(INTEGER_PRODUCT); }
