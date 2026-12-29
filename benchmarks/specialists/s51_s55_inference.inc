/* Binary pair factors on chains and stars. Compare direct and routed
 * end-to-end jobs against a two-state recurrence and exhaustive enumeration.
 * The fixed dimensions keep every oracle result exact in signed 64 bits. */
#include <mesh/formats/inference.h>

enum { INFER_AXES = 8, INFER_K = 3, INFER_WORDS = 1 + INFER_K * (INFER_AXES + 1) };
typedef enum { VALIDATE_TREE, PREPARE_TREE, CONDITION_TREE, TREE_STATS, TREE_TOPK } InferenceJob;

typedef struct {
    const char *selector, *operation, *pin, *follow, *follow_pin;
} InferenceCall;

static const InferenceCall inference_calls[] = {
    {"inference.input@1", "inference.validate", "S51.inference.validate.v1", "inference.bag", "S51.inference.bag.v1"},
    {"inference.tree@1", "inference.prepare", "S52.inference.prepare.v1", "inference.total", "S52.inference.total.v1"},
    {"inference.tree@1", "inference.condition", "S53.inference.condition.v1", NULL, NULL},
    {"inference.messages@1", "inference.statistics", "S54.inference.statistics.v1", NULL, NULL},
    {"inference.tree@1", "inference.topk", "S55.inference.topk.v1", NULL, NULL}
};

typedef struct {
    InferenceJob job;
    uint32_t topology;
    MeshInferenceInput input;
    uint64_t ids[INFER_AXES];
    size_t arities[INFER_AXES], scopes[INFER_AXES][2];
    MeshInferenceBag bags[INFER_AXES];
    MeshInferenceFactor factors[INFER_AXES];
    uint32_t weights[INFER_AXES][4];
    MeshNumberInput entries[INFER_AXES][4];
    int64_t statistics[INFER_AXES][4];
    uint64_t answer[INFER_WORDS];
    size_t words;
} InferenceCase;

static void inference_fixture(InferenceCase *c, InferenceJob job, size_t n, uint32_t seed)
{
    /* The full sweep varies both variable sharing and the shape of the
     * message tree. Star factors can use any tree over their shared axis. */
    *c = (InferenceCase){.job = job, .topology = seed};
    for (size_t i = 0; i < n; ++i) {
        c->ids[i] = 100 + i;
        c->arities[i] = 2;
    }
    for (size_t f = 0; f + 1 < n; ++f) {
        c->scopes[f][0] = c->topology == 1 ? f : 0;
        c->scopes[f][1] = f + 1;
        const size_t skip = job == CONDITION_TREE && c->scopes[f][0] == 0;
        const size_t parent = !f || c->topology == 2 ? 0 : c->topology == 1 ? f - 1 : (f - 1) / 2;
        c->bags[f] = (MeshInferenceBag){parent, 2 - skip, c->scopes[f] + skip};
        for (size_t j = 0; j < 4; ++j) {
            c->weights[f][j] = 1 + (matrix_word(&seed) >> 30);
            c->entries[f][j].numerator = (MeshIntegerInput){1, 1, &c->weights[f][j]};
            c->statistics[f][j] = (int64_t)j - 1;
        }
        c->factors[f] = (MeshInferenceFactor){f, 2, c->scopes[f], 4, c->entries[f],
                                             job == TREE_STATS ? c->statistics[f] : NULL};
    }
    c->input = (MeshInferenceInput){
        .domain = job == TREE_TOPK ? MESH_DOMAIN_MINPLUS : job == TREE_STATS ? MESH_DOMAIN_Q : MESH_DOMAIN_NAT,
        .axis_count = n, .axis_ids = c->ids, .arities = c->arities, .bag_count = n - 1, .bags = c->bags,
        .factor_count = n - 1, .factors = c->factors, .cutset_count = job == CONDITION_TREE,
        .cutset = job == CONDITION_TREE ? c->scopes[0] : NULL, .statistic_count = job == TREE_STATS
    };
    c->words = job == VALIDATE_TREE ? 6 : job == PREPARE_TREE ? 9 : job == TREE_STATS ? 2
             : job == TREE_TOPK ? 1 + INFER_K * (1 + n) : 1;
}

static bool inference_contains(const MeshInferenceBag *bag, size_t axis)
{
    for (size_t i = 0; i < bag->axis_count; ++i)
        if (bag->axes[i] == axis)
            return true;
    return false;
}

/* Either walk each occurrence back to its first bag or check one parent
 * per occurrence. Both methods observe the final bag's separator. */
static void inference_certificate(const MeshInferenceInput *in, bool exhaustive, uint64_t *out)
{
    size_t first[INFER_AXES] = {0};
    for (size_t i = 0; i < in->bag_count; ++i) {
        const MeshInferenceBag *bag = in->bags + i;
        const MeshInferenceFactor *factor = in->factors + i;
        if ((i ? bag->parent >= i : bag->parent != 0) || factor->owner != i || factor->entry_count != 4 ||
            bag->axis_count != 2 || factor->axis_count != 2) exit(2);
        size_t product = 1;
        for (size_t j = 0; j < 2; ++j) {
            size_t axis = bag->axes[j];
            if (axis >= in->axis_count || axis != factor->axes[j] || (j && axis <= bag->axes[0])) exit(2);
            if (!first[axis]) first[axis] = i + 1;
            else if (exhaustive) {
                for (size_t pos = i; pos != first[axis] - 1;) {
                    if (!pos) exit(2);
                    pos = in->bags[pos].parent;
                    if (!inference_contains(in->bags + pos, axis)) exit(2);
                }
            } else if (!inference_contains(in->bags + bag->parent, axis)) exit(2);
            product *= in->arities[axis];
        }
        out[0] = bag->axis_count - 1;
        if (product > out[1]) out[1] = product;
        out[2] = product;
    }
    for (size_t i = 0; i < in->axis_count; ++i)
        if (!first[i]) exit(2);
    const MeshInferenceBag *bag = in->bags + in->bag_count - 1;
    out[3] = 1;
    for (size_t j = 0; j < bag->axis_count; ++j)
        if (inference_contains(in->bags + bag->parent, bag->axes[j])) {
            out[3] *= in->arities[bag->axes[j]];
            out[5 + out[4]++] = bag->axes[j];
        }
}

typedef struct { uint64_t cost, bits; } InferencePath;
typedef struct { size_t count; InferencePath paths[INFER_K]; } InferenceBest;

static void inference_keep(InferenceBest *best, InferencePath path)
{
    size_t i = 0;
    while (i < best->count && (best->paths[i].cost < path.cost ||
           (best->paths[i].cost == path.cost && best->paths[i].bits < path.bits)))
        ++i;
    if (i == INFER_K) return;
    if (best->count < INFER_K) ++best->count;
    for (size_t j = best->count - 1; j > i; --j)
        best->paths[j] = best->paths[j - 1];
    best->paths[i] = path;
}

static void inference_pack(InferenceBest best, size_t n, uint64_t *out)
{
    *out++ = best.count;
    for (size_t k = 0; k < best.count; ++k) {
        *out++ = best.paths[k].cost;
        for (size_t i = n; i; --i)
            *out++ = (best.paths[k].bits >> (i - 1)) & 1;
    }
}

static void inference_enumerate(const InferenceCase *c, uint64_t *out)
{
    const size_t n = c->input.axis_count;
    InferenceBest best = {0};
    int64_t total = 0, moment = 0;
    for (uint64_t bits = 0; bits < (UINT64_C(1) << n); ++bits) {
        int64_t weight = 1, sum = 0;
        uint64_t cost = 0;
        size_t pair[2] = {0};
        for (size_t f = 0; f + 1 < n; ++f) {
            const size_t left = c->factors[f].axes[0], right = c->factors[f].axes[1];
            const size_t index = 2 * ((bits >> (n - left - 1)) & 1) + ((bits >> (n - right - 1)) & 1);
            if (!f) pair[0] = index;
            if (f + 2 == n) pair[1] = index;
            const uint32_t value = *c->factors[f].entries[index].numerator.limbs;
            if (c->job == TREE_TOPK) cost += value;
            else {
                weight *= value;
                if (c->job == TREE_STATS) sum += c->factors[f].statistics[index];
            }
        }
        if (c->job == TREE_TOPK) inference_keep(&best, (InferencePath){cost, bits});
        else {
            total += weight;
            moment += weight * sum;
            if (c->job == PREPARE_TREE)
                for (size_t j = 0; j < 2; ++j)
                    out[1 + 4 * j + pair[j]] += (uint64_t)weight;
        }
    }
    if (c->job == TREE_TOPK) inference_pack(best, n, out);
    else {
        out[0] = (uint64_t)total;
        if (c->job == TREE_STATS) out[1] = (uint64_t)moment;
    }
}

static void inference_transfer(const InferenceCase *c, uint64_t *out)
{
    InferenceBest best[2] = {{.count = 1}, {.count = 1}};
    best[1].paths[0].bits = 1;
    int64_t z[2] = {1, 1}, h[2] = {0};
    uint64_t endpoints[2][8] = {{0}};
    for (size_t f = 0; f < c->input.factor_count; ++f) {
        InferenceBest next[2] = {0};
        int64_t mass[2] = {0}, moment[2] = {0};
        uint64_t marginals[2][8] = {{0}};
        for (size_t i = 0; i < 4; ++i) {
            size_t a = i >> 1, b = i & 1;
            const size_t frontier = c->topology == 1 ? b : a;
            uint32_t value = *c->factors[f].entries[i].numerator.limbs;
            if (c->job == TREE_TOPK) {
                for (size_t k = 0; k < best[a].count; ++k) {
                    InferencePath path = best[a].paths[k];
                    inference_keep(&next[frontier], (InferencePath){path.cost + value, 2 * path.bits + b});
                }
            } else {
                mass[frontier] += z[a] * value;
                if (c->job == PREPARE_TREE) {
                    /* Propagate the four first-bag indicators, then observe
                     * the final bag on the last transition. */
                    for (size_t j = 0; j < 4; ++j)
                        marginals[frontier][j] += value * (f ? endpoints[a][j] : (uint64_t)(i == j));
                    if (f + 1 == c->input.factor_count)
                        marginals[frontier][4 + i] += (uint64_t)z[a] * value;
                }
                if (c->job == TREE_STATS)
                    moment[frontier] += (h[a] + z[a] * c->factors[f].statistics[i]) * value;
            }
        }
        memcpy(best, next, sizeof best);
        if (c->job == PREPARE_TREE) memcpy(endpoints, marginals, sizeof endpoints);
        memcpy(z, mass, sizeof z);
        memcpy(h, moment, sizeof h);
    }
    if (c->job == TREE_TOPK) {
        for (size_t i = 0; i < best[1].count; ++i)
            inference_keep(&best[0], best[1].paths[i]);
        inference_pack(best[0], c->input.axis_count, out);
    } else {
        out[0] = (uint64_t)(z[0] + z[1]);
        if (c->job == PREPARE_TREE)
            for (size_t j = 0; j < 8; ++j)
                out[1 + j] = endpoints[0][j] + endpoints[1][j];
        if (c->job == TREE_STATS) out[1] = (uint64_t)(h[0] + h[1]);
    }
}

typedef struct { size_t work, bytes, output; } InferenceCap;
typedef struct {
    MeshApiStatus status;
    const char *stage;
    size_t work, peak, setup_work, query_work;
    double setup_time, query_time;
} InferenceTrial;

static InferenceCap inference_reference_limit(const InferenceCase *c, bool exhaustive)
{
    size_t n = c->input.axis_count;
    /* Charge for the shared descriptor, each visited factor entry, ordered
     * top-three updates and the explicit result. The validation alternative
     * checks all intermediate bags for every pair. Private workspace includes
     * both chain frontiers, moments, path copies and the result buffer. */
    size_t visits = exhaustive ? ((size_t)1 << n) * n : 4 * n;
    if (c->job == VALIDATE_TREE) visits = exhaustive ? n * n * n : 4 * n;
    const size_t bytes = c->words * sizeof(uint64_t);
    return (InferenceCap){sizeof *c + (c->job == TREE_TOPK ? 512 : 128) * visits + bytes,
                          sizeof *c + sizeof c->answer + 6 * sizeof(InferenceBest) + 1024, bytes};
}

static MeshApiStatus inference_reference(const InferenceCase *c, bool exhaustive, InferenceCap cap)
{
    const InferenceCap need = inference_reference_limit(c, exhaustive);
    if (cap.work < need.work || cap.bytes < need.bytes || cap.output < need.output) return MESH_BUDGET;
    uint64_t result[INFER_WORDS] = {0};
    if (c->job == VALIDATE_TREE) inference_certificate(&c->input, exhaustive, result);
    else if (exhaustive) inference_enumerate(c, result);
    else inference_transfer(c, result);
    if (memcmp(result, c->answer, need.output)) exit(2);
    return MESH_OK;
}

static MeshApiStatus inference_request(MeshContext *ctx, const MeshValue *value, const char *pin,
                                        const char *operation, const MeshAttr *attr, MeshValue **out)
{
    const MeshRequest request = {operation, attr, attr != NULL};
    const MeshValue *operands[] = {value};
    return pin ? mesh_call_specialist(ctx, pin, &request, operands, 1, NULL, out)
               : mesh_call(ctx, &request, operands, 1, NULL, out);
}

static MeshApiStatus inference_marginal(MeshContext *ctx, MeshValue *messages, bool pinned, size_t bag,
                                         const uint64_t *expected)
{
    const MeshAttr attrs[] = {{.key = "bag", .kind = MESH_ATTR_U64, .as.u64 = bag},
                              {.key = "length", .kind = MESH_ATTR_U64, .as.u64 = 4}};
    const MeshRequest request = {"inference.marginal", attrs, 2};
    MeshValue *result = NULL;
    const MeshValue *args[] = {messages};
    MeshApiStatus status = pinned ? mesh_call_specialist(ctx, "S52.inference.marginal.v1", &request,
                                                         args, 1, NULL, &result)
                                  : mesh_call(ctx, &request, args, 1, NULL, &result);
    if (status != MESH_OK && result) exit(2);
    if (status == MESH_OK) {
        MeshBlob out = {0};
        status = mesh_value_export(ctx, result, "array/row-major-i64", NULL, 0, &out);
        if (status == MESH_OK) {
            if (out.size != 4 * sizeof *expected || memcmp(out.data, expected, out.size)) exit(2);
            mesh_blob_release(ctx, &out);
        } else if (out.data || out.size || out._owned) exit(2);
        mesh_value_release(result);
    }
    return status;
}

static InferenceTrial inference_trial(const InferenceCase *c, bool pinned, InferenceCap cap)
{
    const InferenceCall *route = &inference_calls[c->job];
    const MeshAttr k = {.key = "k", .kind = MESH_ATTR_U64, .as.u64 = INFER_K};
    const MeshAttr bag = {.key = "bag", .kind = MESH_ATTR_U64, .as.u64 = c->input.bag_count - 1};
    MeshConfig cfg = mesh_config_default();
    cfg.budget.resident_bytes = sizeof *c;
    cfg.budget.work_units = cap.work;
    cfg.budget.live_bytes = cap.bytes;
    cfg.budget.output_bytes = cap.output;
    MeshContext *ctx = NULL;
    MeshValue *input = NULL, *value = NULL, *observation = NULL;
    const double start = c->job == PREPARE_TREE ? now() : 0;
    double query_start = 0;
    size_t emitted = 0;
    InferenceTrial t = {.stage = "context", .status = mesh_context_create(&cfg, &ctx)};
    if (t.status == MESH_OK) {
        t.stage = "import";
        t.status = mesh_value_import(ctx, route->selector, &c->input, sizeof c->input, &input);
        if (t.status != MESH_OK && input) exit(2);
    }
    if (t.status == MESH_OK) {
        t.stage = route->operation;
        t.status = inference_request(ctx, input, pinned ? route->pin : NULL, route->operation,
                                     c->job == TREE_TOPK ? &k : NULL, &value);
        if (t.status != MESH_OK && value) exit(2);
    }
    if (t.status == MESH_OK && c->job == PREPARE_TREE) {
        t.setup_work = mesh_context_usage(ctx).charged_work;
        query_start = now();
        t.setup_time = query_start - start;
    }
    if (t.status == MESH_OK && route->follow) {
        t.stage = route->follow;
        t.status = inference_request(ctx, value, pinned ? route->follow_pin : NULL, route->follow,
                                     c->job == VALIDATE_TREE ? &bag : NULL, &observation);
        if (t.status != MESH_OK && observation) exit(2);
    }
    if (t.status == MESH_OK) {
        MeshValue *answer = observation ? observation : value;
        t.stage = "decode";
        if (c->words == 1 || c->job == PREPARE_TREE) {
            int64_t decoded = INT64_MIN;
            t.status = mesh_value_get_i64(ctx, answer, &decoded);
            if (t.status == MESH_OK ? (uint64_t)decoded != c->answer[0] : decoded != INT64_MIN) exit(2);
            if (t.status == MESH_OK) emitted += sizeof decoded;
            if (c->job == PREPARE_TREE) {
                for (size_t j = 0; j < 2 && t.status == MESH_OK; ++j) {
                    t.stage = "marginal";
                    t.status = inference_marginal(ctx, value, pinned, j ? c->input.bag_count - 1 : 0,
                                                  c->answer + 1 + 4 * j);
                    if (t.status == MESH_OK) emitted += 4 * sizeof decoded;
                }
                t.query_time = now() - query_start;
                t.query_work = mesh_context_usage(ctx).charged_work - t.setup_work;
            }
        } else {
            MeshBlob out = {0};
            const char *format = c->job == TREE_STATS ? "array/row-major-i64" : "array/row-major-u64";
            t.status = mesh_value_export(ctx, answer, format, NULL, 0, &out);
            if (t.status == MESH_OK) {
                if (out.size != c->words * sizeof(uint64_t) || memcmp(out.data, c->answer, out.size)) exit(2);
                emitted += out.size;
                mesh_blob_release(ctx, &out);
            } else if (out.data || out.size || out._owned) exit(2);
        }
    }
    if (t.status != MESH_BUDGET) CHECK(t.status);
    if (t.status == MESH_OK) t.stage = "complete";
    if (ctx) {
        MeshAccounting used = mesh_context_usage(ctx);
        t.work = used.charged_work;
        t.peak = used.peak_bytes;
        if (t.work > cap.work || t.peak > cap.bytes ||
            used.emitted_bytes != emitted || (t.status == MESH_OK && emitted != c->words * sizeof(uint64_t))) exit(2);
        mesh_value_release(observation);
        mesh_value_release(value);
        mesh_value_release(input);
        CHECK(mesh_context_destroy(ctx));
    }
    return t;
}

static size_t inference_minimum(const InferenceCase *c, bool pinned, InferenceCap cap, bool memory)
{
    size_t *limit = memory ? &cap.bytes : &cap.work;
    size_t lo = 0, hi = *limit;
    CHECK(inference_trial(c, pinned, cap).status);
    while (hi - lo > 1) {
        *limit = lo + (hi - lo) / 2;
        if (inference_trial(c, pinned, cap).status == MESH_OK) hi = *limit;
        else lo = *limit;
    }
    return hi;
}

static void inference_probe_limit(const InferenceCase *c, const char *label, InferenceCap cap, const char *limit)
{
    if (!strcmp(limit, "bytes")) --cap.bytes;
    else if (!strcmp(limit, "work")) --cap.work;
    else --cap.output;
    const bool fixed = !strcmp(limit, "work") && bench_fixed_limits(&cap.work, &cap.bytes);
    const InferenceTrial direct = inference_trial(c, true, cap), routed = inference_trial(c, false, cap);
    const MeshApiStatus chain = inference_reference(c, false, cap);
    const MeshApiStatus exhaustive = inference_reference(c, true, cap);
    if (fixed) bench_finish_probe();
    if (!fixed && chain == MESH_OK && exhaustive == MESH_OK && direct.status == MESH_OK && routed.status == MESH_OK) exit(2);
    if (!strcmp(limit, "output") && (direct.status != MESH_BUDGET || routed.status != MESH_BUDGET)) exit(2);
    printf("work_caps_inference_adjacent %s limit=%s work_cap=%zu byte_cap=%zu output_cap=%zu"
           " specialized=%s explicit=%s direct=%s routed=%s direct_stage=%s routed_stage=%s\n",
           label, limit, cap.work, cap.bytes, cap.output, recurrence_cap_status(chain),
           recurrence_cap_status(exhaustive), recurrence_cap_status(direct.status),
           recurrence_cap_status(routed.status), direct.stage, routed.stage);
}

static void inference_case(InferenceJob job, size_t n, uint32_t seed)
{
    InferenceCase c;
    inference_fixture(&c, job, n, seed);
    if (job == VALIDATE_TREE) inference_certificate(&c.input, true, c.answer);
    else inference_enumerate(&c, c.answer);
    const InferenceCap chain = inference_reference_limit(&c, false);
    const InferenceCap exhaustive = inference_reference_limit(&c, true);
    InferenceCap cap = {UINT32_MAX, 32 * 1024 * 1024, chain.output};
    CHECK(inference_reference(&c, false, cap));
    const size_t work = recurrence_cap_max(inference_minimum(&c, true, cap, false),
                                            inference_minimum(&c, false, cap, false));
    cap.work = recurrence_cap_max(work, recurrence_cap_max(chain.work, exhaustive.work));
    const size_t bytes = recurrence_cap_max(inference_minimum(&c, true, cap, true),
                                             inference_minimum(&c, false, cap, true));
    cap.bytes = recurrence_cap_max(bytes, recurrence_cap_max(chain.bytes, exhaustive.bytes));
    BenchTimes times = {0};
    InferenceTrial direct = {0}, routed = {0};
    MeshApiStatus structured = MESH_INTERNAL, explicit_status = MESH_INTERNAL;
    BenchSeries phases[2][2] = {0};
    MEASURE_SET(true,
        MEASURE_PHASES(&times.direct, phases[0], job == PREPARE_TREE ? 2 : 0, direct, direct.status,
                       inference_trial(&c, true, cap), direct.setup_time, direct.query_time),
        MEASURE_PHASES(&times.routed, phases[1], job == PREPARE_TREE ? 2 : 0, routed, routed.status,
                       inference_trial(&c, false, cap), routed.setup_time, routed.query_time),
        MEASURE(times.structured, structured, inference_reference(&c, false, cap)),
        MEASURE(times.explicit_job, explicit_status, inference_reference(&c, true, cap)));
    CHECK(direct.status);
    CHECK(routed.status);
    CHECK(structured);
    CHECK(explicit_status);
    char label[192];
    int written = snprintf(label, sizeof label,
                           "implementation=%s axes=%zu bags=%zu topology=%s seed=%u output=%s:%zu",
                           inference_calls[job].pin, n, n - 1, seed == 1 ? "chain" : seed == 2 ? "star" : "binary",
                           (unsigned)seed, job == VALIDATE_TREE || job == TREE_TOPK ? "u64" : "i64", cap.output);
    if (written < 0 || (size_t)written >= sizeof label) exit(2);
    print_times(&times, true);
    printf("work_caps_inference %s model=mesh.work.v1 work_cap=%zu byte_cap=%zu output_cap=%zu"
           " specialized=ok explicit=ok direct=ok routed=ok specialized_upper_work=%zu explicit_upper_work=%zu"
           " specialized_upper_bytes=%zu explicit_upper_bytes=%zu direct_charged_work=%zu routed_charged_work=%zu"
           " direct_peak=%zu routed_peak=%zu", label, cap.work, cap.bytes, cap.output,
           chain.work, exhaustive.work, chain.bytes, exhaustive.bytes,
           direct.work, routed.work, direct.peak, routed.peak);
    if (job == PREPARE_TREE) {
        printf(" query_count=3 setup_direct_work=%zu setup_routed_work=%zu"
               " queries_direct_work=%zu queries_routed_work=%zu", direct.setup_work, routed.setup_work,
               direct.query_work, routed.query_work);
        report_series("setup_direct", &phases[0][0]);
        report_series("setup_routed", &phases[1][0]);
        report_series("queries_direct", &phases[0][1]);
        report_series("queries_routed", &phases[1][1]);
    }
    puts("");
    bench_timing_next_row();
    inference_probe_limit(&c, label, cap, "work");
    inference_probe_limit(&c, label, cap, "bytes");
    inference_probe_limit(&c, label, cap, "output");
}

static void inference_sweep(InferenceJob job)
{
    for (uint32_t seed = 1; seed <= seed_count; ++seed)
        for (size_t axes = 4; axes <= INFER_AXES; axes += 2)
            inference_case(job, axes, seed);
}

static void run_inference_validate(void) { inference_sweep(VALIDATE_TREE); }
static void run_inference_prepare(void) { inference_sweep(PREPARE_TREE); }
static void run_inference_condition(void) { inference_sweep(CONDITION_TREE); }
static void run_inference_statistics(void) { inference_sweep(TREE_STATS); }
static void run_inference_topk(void) { inference_sweep(TREE_TOPK); }
