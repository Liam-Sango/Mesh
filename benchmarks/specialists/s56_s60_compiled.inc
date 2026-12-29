/* Each job returns one integer except sampling, which also observes the
 * stream position, expected-cost bound and every sampled coordinate. */
#include <mesh/formats/circuit.h>
#include <mesh/formats/diagrams.h>

enum { COMPILED_AXES = 10 };
typedef enum { WEIGHTED_OR, PATH_COUNT, FAMILY_UNION, DRAW, FIRST_SET } CompiledJob;
typedef struct {
    const char *selector, *operation, *pin, *follow, *follow_pin;
} CompiledRoute;

static const CompiledRoute compiled_routes[] = {
    {"circuit@1", "circuit.total", "S56.circuit.total.v1", NULL, NULL},
    {"frontier@1", "frontier.compile", "S57.frontier.compile.v1", "circuit.total", "S56.circuit.total.v1"},
    {"set.zdd@1", "set.union", "S58.zdd.union.v1", "set.count", "S58.zdd.count.v1"},
    {"circuit@1", "circuit.prepare", "S59.circuit.prepare.v1", "circuit.sample", "S59.circuit.sample.v1"},
    {"function.add@1", "function.sum", "S60.add.sum.v1", NULL, NULL}
};

typedef struct {
    CompiledJob job;
    size_t n, seed, words, bit_count;
    uint64_t ids[COMPILED_AXES], bits[4 * COMPILED_AXES], answer[2 + COMPILED_AXES];
    size_t arities[COMPILED_AXES], pairs[COMPILED_AXES][2], forget[COMPILED_AXES];
    uint32_t numbers[2 * COMPILED_AXES];
    MeshNumberInput entries[2 * COMPILED_AXES];
    MeshCircuitNode nodes[2 + COMPILED_AXES];
    uint8_t allowed[COMPILED_AXES][4];
    MeshFrontierConstraint constraints[COMPILED_AXES];
    MeshBddNode decisions[2][COMPILED_AXES];
    MeshCircuitInput circuit;
    MeshFrontierInput frontier;
    MeshZddInput families[2];
    MeshAddInput function;
    const void *descriptor;
    size_t length;
} CompiledCase;

static void compiled_fixture(CompiledCase *c, CompiledJob job, size_t n, size_t seed)
{
    *c = (CompiledCase){.job = job, .n = n, .seed = seed, .words = job == DRAW ? n + 2 : 1};
    for (size_t i = 0; i < n; ++i) {
        c->ids[i] = 100 + i;
        c->arities[i] = 2;
    }
    for (size_t i = 0; i < 2 * n; ++i) {
        c->numbers[i] = job == FIRST_SET ? (uint32_t)i + 1 : job == DRAW ? 1u + (seed != 2 && i % 2)
                        : 1 + (uint32_t)((i + seed) % 3);
        c->entries[i].numerator = (MeshIntegerInput){1, 1, c->numbers + i};
    }
    const size_t depth = n - seed;
    if (job == WEIGHTED_OR || job == DRAW) {
        if (job == WEIGHTED_OR) {
            c->nodes[0].op = MESH_CIRCUIT_FALSE;
            c->nodes[1].op = MESH_CIRCUIT_TRUE;
            for (size_t i = 0; i < depth; ++i) {
                c->pairs[i][0] = i ? i + 1 : 0;
                c->pairs[i][1] = 1;
                c->nodes[i + 2] = (MeshCircuitNode){MESH_CIRCUIT_DECISION, depth - i - 1, 2, c->pairs[i]};
            }
        } else {
            c->nodes[0].op = MESH_CIRCUIT_TRUE;
            for (size_t i = 0; i < n; ++i) {
                /* Each biased draw on seed one first rejects 11. */
                if (seed == 1) {
                    c->bits[c->bit_count++] = 1;
                    c->bits[c->bit_count++] = 1;
                }
                if (seed != 2) c->bits[c->bit_count++] = (i % 3) >> 1;
                c->bits[c->bit_count++] = seed == 2 ? i % 2 : (i % 3) & 1;
            }
        }
        c->circuit = (MeshCircuitInput){n, c->ids, c->arities, c->entries,
                                        job == DRAW ? 1 : depth + 2, c->nodes};
        c->descriptor = &c->circuit;
        c->length = sizeof c->circuit;
    } else if (job == PATH_COUNT) {
        for (size_t i = 0; i + 1 < n; ++i) {
            c->pairs[i][0] = i;
            c->pairs[i][1] = c->forget[i] = i + 1;
            for (size_t j = 0; j < 4; ++j)
                c->allowed[i][j] = j != (seed + i) % 4;
            c->constraints[i] = (MeshFrontierConstraint){2, c->pairs[i], 4, c->allowed[i]};
        }
        c->forget[n - 1] = n - 1;
        c->frontier = (MeshFrontierInput){n, c->ids, c->arities, NULL, c->forget, n - 1, c->constraints};
        c->descriptor = &c->frontier;
        c->length = sizeof c->frontier;
    } else if (job == FAMILY_UNION) {
        for (size_t side = 0; side < 2; ++side) {
            for (size_t i = 0; i < depth; ++i)
                c->decisions[side][i] = (MeshBddNode){depth - i - 1 + side * seed, i + 1, i + 1};
            c->families[side] = (MeshZddInput){n, depth, depth + 1, c->ids, c->decisions[side]};
        }
        c->descriptor = c->families;
        c->length = sizeof c->families[0];
    } else {
        /* The first set bit among depth levels selects its own leaf.
         * All-zero prefixes return 1. The trailing axes are skipped. */
        for (size_t i = 0; i < depth; ++i)
            c->decisions[0][i] = (MeshBddNode){depth - i - 1, i ? depth + i : 0, depth - i};
        c->function = (MeshAddInput){MESH_DOMAIN_Z, n, depth + 1, depth, 2 * depth,
                                     c->ids, c->entries, c->decisions[0]};
        c->descriptor = &c->function;
        c->length = sizeof c->function;
    }
}

static uint64_t compiled_weight(const CompiledCase *c, size_t bits)
{
    uint64_t product = 1;
    for (size_t i = 0; i < c->n; ++i)
        product *= c->numbers[2 * i + ((bits >> i) & 1)];
    return product;
}

/* For the dense oracle, sum all extensions of the sampled prefix before
 * reducing the two masses. The independent-axis reference uses the input
 * weights directly. All ratios here have unit numerator on branch zero. */
static void compiled_sample(const CompiledCase *c, bool dense, uint64_t *out)
{
    size_t prefix = 0, pos = 0;
    for (size_t i = 0; i < c->n; ++i) {
        uint64_t mass[2] = {0};
        if (dense) {
            for (size_t bits = 0; bits < ((size_t)1 << c->n); ++bits)
                if ((bits & (((size_t)1 << i) - 1)) == prefix)
                    mass[(bits >> i) & 1] += compiled_weight(c, bits);
        } else {
            mass[0] = c->numbers[2 * i];
            mass[1] = c->numbers[2 * i + 1];
        }
        if (!mass[0] || mass[1] % mass[0]) exit(2);
        const size_t total = 1 + mass[1] / mass[0], width = total == 2 ? 1 : 2;
        size_t draw;
        do {
            if (pos + width > c->bit_count) exit(2);
            draw = 0;
            for (size_t bit = 0; bit < width; ++bit) draw = 2 * draw + c->bits[pos++];
        } while (draw >= total);
        out[1] += 2 * width;
        out[2 + i] = draw != 0;
        prefix |= (size_t)(draw != 0) << i;
    }
    out[0] = pos;
}

static uint64_t compiled_dense(const CompiledCase *c)
{
    const size_t n = c->n, depth = n - c->seed, mask = ((size_t)1 << depth) - 1;
    uint64_t sum = 0;
    for (size_t bits = 0; bits < ((size_t)1 << n); ++bits) {
        if (c->job == WEIGHTED_OR) {
            if (bits & mask) sum += compiled_weight(c, bits);
        } else if (c->job == PATH_COUNT) {
            bool valid = true;
            for (size_t i = 0; i + 1 < n; ++i)
                valid &= c->allowed[i][2 * ((bits >> i) & 1) + ((bits >> (i + 1)) & 1)];
            sum += valid;
        } else if (c->job == FAMILY_UNION) {
            sum += !(bits & ~mask) || !(bits & ~(mask << c->seed));
        } else {
            size_t i = 0;
            while (i < depth && !(bits & ((size_t)1 << i))) ++i;
            sum += i == depth ? 1 : i + 2;
        }
    }
    return sum;
}

static uint64_t compiled_specialized(const CompiledCase *c)
{
    const size_t n = c->n, depth = n - c->seed;
    if (c->job == WEIGHTED_OR) {
        uint64_t all = 1, none = 1;
        for (size_t i = 0; i < n; ++i) {
            uint64_t total = c->numbers[2 * i] + c->numbers[2 * i + 1];
            all *= total;
            none *= i < depth ? c->numbers[2 * i] : total;
        }
        return all - none;
    }
    if (c->job == PATH_COUNT) {
        uint64_t a = 1, b = 1;
        for (size_t i = 0; i + 1 < n; ++i) {
            const uint8_t *pair = c->allowed[i];
            const uint64_t next = a * pair[0] + b * pair[2];
            b = a * pair[1] + b * pair[3];
            a = next;
        }
        return a + b;
    }
    if (c->job == FAMILY_UNION) {
        const size_t overlap = depth > c->seed ? depth - c->seed : 0;
        return (UINT64_C(2) << depth) - (UINT64_C(1) << overlap);
    }
    uint64_t sum = UINT64_C(1) << c->seed;
    for (size_t i = 0; i < depth; ++i)
        sum += (uint64_t)c->numbers[i + 1] << (n - i - 1);
    return sum;
}

typedef struct { size_t work, bytes, output; } CompiledCap;
typedef struct {
    MeshApiStatus status;
    const char *stage;
    size_t work, peak, setup_work;
    double setup_time, draw_time;
} CompiledTrial;

static CompiledCap compiled_bound(const CompiledCase *c, bool dense)
{
    /* At most n complete assignment scans for the prefix sampler. Per
     * coordinate charge both weight reads, scalar operations and bit tests.
     * The fixed scratch bound includes the result and both DP states. */
    const size_t rows = dense ? (size_t)1 << c->n : 1;
    const size_t scans = dense && c->job == DRAW ? c->n : 1;
    const size_t bytes = c->words * sizeof(uint64_t);
    return (CompiledCap){sizeof *c + rows * scans * c->n * 128 + bytes,
                         sizeof *c + sizeof c->answer + 512, bytes};
}

static MeshApiStatus compiled_reference(const CompiledCase *c, bool dense, CompiledCap cap)
{
    const CompiledCap bound = compiled_bound(c, dense);
    if (cap.work < bound.work || cap.bytes < bound.bytes || cap.output < bound.output) return MESH_BUDGET;
    uint64_t answer[COMPILED_AXES + 2] = {0};
    if (c->job == DRAW) compiled_sample(c, dense, answer);
    else answer[0] = dense ? compiled_dense(c) : compiled_specialized(c);
    if (memcmp(answer, c->answer, bound.output)) exit(2);
    return MESH_OK;
}

static CompiledTrial compiled_trial(const CompiledCase *c, bool pinned, CompiledCap cap)
{
    const CompiledRoute *route = compiled_routes + c->job;
    MeshConfig cfg = mesh_config_default();
    cfg.budget.resident_bytes = sizeof *c;
    cfg.budget.work_units = cap.work;
    cfg.budget.live_bytes = cap.bytes;
    cfg.budget.output_bytes = cap.output;
    MeshContext *ctx = NULL;
    MeshValue *inputs[2] = {NULL}, *results[2] = {NULL};
    const size_t count = c->job == FAMILY_UNION ? 2 : 1;
    const MeshAttr bits = {"bits", MESH_ATTR_U64_LIST, {.u64_list = {c->bits, c->bit_count}}};
    const double start = c->job == DRAW ? now() : 0;
    double prepared = 0;
    CompiledTrial t = {.stage = "context", .status = mesh_context_create(&cfg, &ctx)};
    for (size_t i = 0; i < count && t.status == MESH_OK; ++i) {
        t.stage = "import";
        const void *descriptor = i ? &c->families[1] : c->descriptor;
        t.status = mesh_value_import(ctx, route->selector, descriptor, c->length, &inputs[i]);
        if (t.status != MESH_OK && inputs[i]) exit(2);
    }
    for (size_t step = 0; step <= (size_t)(route->follow != NULL) && t.status == MESH_OK; ++step) {
        const MeshValue *args[] = {step ? results[0] : inputs[0], inputs[1]};
        const size_t argc = step ? 1 : count;
        const char *pin = step ? route->follow_pin : route->pin;
        t.stage = step ? route->follow : route->operation;
        const MeshAttr *attr = step && c->job == DRAW ? &bits : NULL;
        const MeshRequest request = {t.stage, attr, attr != NULL};
        t.status = pinned ? mesh_call_specialist(ctx, pin, &request, args, argc, NULL, &results[step])
                          : mesh_call(ctx, &request, args, argc, NULL, &results[step]);
        if (t.status != MESH_OK && results[step]) exit(2);
        if (c->job == DRAW && !step && t.status == MESH_OK) {
            t.setup_work = mesh_context_usage(ctx).charged_work;
            prepared = now();
            t.setup_time = prepared - start;
        }
    }
    if (t.status == MESH_OK) {
        t.stage = "decode";
        MeshValue *result = results[route->follow != NULL];
        if (c->job == DRAW) {
            MeshBlob out = {0};
            t.status = mesh_value_export(ctx, result, "array/row-major-u64", NULL, 0, &out);
            if (t.status == MESH_OK) {
                if (out.size != c->words * sizeof(uint64_t) || memcmp(out.data, c->answer, out.size)) exit(2);
                mesh_blob_release(ctx, &out);
                t.draw_time = now() - prepared;
            } else if (out.data || out.size || out._owned) exit(2);
        } else {
            int64_t answer = INT64_MIN;
            t.status = mesh_value_get_i64(ctx, result, &answer);
            if (t.status == MESH_OK ? (uint64_t)answer != c->answer[0] : answer != INT64_MIN) exit(2);
        }
    }
    if (t.status != MESH_BUDGET) CHECK(t.status);
    if (t.status == MESH_OK) t.stage = "complete";
    if (ctx) {
        MeshAccounting used = mesh_context_usage(ctx);
        t.work = used.charged_work;
        t.peak = used.peak_bytes;
        if (t.work > cap.work || t.peak > cap.bytes ||
            used.emitted_bytes != (t.status == MESH_OK ? c->words * sizeof(uint64_t) : 0)) exit(2);
        for (size_t i = 0; i < 2; ++i) {
            mesh_value_release(results[i]);
            mesh_value_release(inputs[i]);
        }
        CHECK(mesh_context_destroy(ctx));
    }
    return t;
}

static size_t compiled_minimum(const CompiledCase *c, bool pinned, CompiledCap cap, bool memory)
{
    size_t *limit = memory ? &cap.bytes : &cap.work;
    size_t lo = 0, hi = *limit;
    CHECK(compiled_trial(c, pinned, cap).status);
    while (hi - lo > 1) {
        *limit = lo + (hi - lo) / 2;
        if (compiled_trial(c, pinned, cap).status == MESH_OK) hi = *limit;
        else lo = *limit;
    }
    return hi;
}

static void compiled_probe(const CompiledCase *c, const char *label, CompiledCap cap, const char *limit)
{
    if (!strcmp(limit, "bytes")) --cap.bytes;
    else if (!strcmp(limit, "work")) --cap.work;
    else --cap.output;
    const bool fixed = !strcmp(limit, "work") && bench_fixed_limits(&cap.work, &cap.bytes);
    const CompiledTrial direct = compiled_trial(c, true, cap), routed = compiled_trial(c, false, cap);
    const MeshApiStatus specialized = compiled_reference(c, false, cap);
    const MeshApiStatus dense = compiled_reference(c, true, cap);
    if (fixed) bench_finish_probe();
    if (!fixed && specialized == MESH_OK && dense == MESH_OK && direct.status == MESH_OK && routed.status == MESH_OK) exit(2);
    if (!strcmp(limit, "output") && (direct.status != MESH_BUDGET || routed.status != MESH_BUDGET)) exit(2);
    printf("work_caps_compiled_adjacent %s limit=%s work_cap=%zu byte_cap=%zu output_cap=%zu"
           " specialized=%s explicit=%s direct=%s routed=%s direct_stage=%s routed_stage=%s\n",
           label, limit, cap.work, cap.bytes, cap.output, recurrence_cap_status(specialized),
           recurrence_cap_status(dense), recurrence_cap_status(direct.status),
           recurrence_cap_status(routed.status), direct.stage, routed.stage);
}

static void compiled_case(CompiledJob job, size_t n, size_t seed)
{
    CompiledCase c;
    compiled_fixture(&c, job, n, seed);
    if (job == DRAW) compiled_sample(&c, true, c.answer);
    else c.answer[0] = compiled_dense(&c);
    const CompiledCap specialized = compiled_bound(&c, false), dense = compiled_bound(&c, true);
    CompiledCap cap = {UINT32_MAX, 32 * 1024 * 1024, dense.output};
    CHECK(compiled_reference(&c, false, cap));
    const size_t work = recurrence_cap_max(compiled_minimum(&c, true, cap, false),
                                            compiled_minimum(&c, false, cap, false));
    cap.work = recurrence_cap_max(work, recurrence_cap_max(specialized.work, dense.work));
    const size_t bytes = recurrence_cap_max(compiled_minimum(&c, true, cap, true),
                                             compiled_minimum(&c, false, cap, true));
    cap.bytes = recurrence_cap_max(bytes, recurrence_cap_max(specialized.bytes, dense.bytes));
    BenchTimes times = {0};
    CompiledTrial direct = {0}, routed = {0};
    MeshApiStatus structured = MESH_INTERNAL, explicit_status = MESH_INTERNAL;
    BenchSeries phases[2][2] = {0};
    MEASURE_SET(true,
        MEASURE_PHASES(&times.direct, phases[0], job == DRAW ? 2 : 0, direct, direct.status,
                       compiled_trial(&c, true, cap), direct.setup_time, direct.draw_time),
        MEASURE_PHASES(&times.routed, phases[1], job == DRAW ? 2 : 0, routed, routed.status,
                       compiled_trial(&c, false, cap), routed.setup_time, routed.draw_time),
        MEASURE(times.structured, structured, compiled_reference(&c, false, cap)),
        MEASURE(times.explicit_job, explicit_status, compiled_reference(&c, true, cap)));
    CHECK(direct.status);
    CHECK(routed.status);
    CHECK(structured);
    CHECK(explicit_status);
    char label[192];
    const size_t depth = job == DRAW ? 0 : job == PATH_COUNT ? n : n - seed;
    int written = snprintf(label, sizeof label,
                           "implementation=%s axes=%zu seed=%zu depth=%zu output=%s:%zu",
                           compiled_routes[job].pin, n, seed, depth, job == DRAW ? "u64" : "i64", cap.output);
    if (written < 0 || (size_t)written >= sizeof label) exit(2);
    print_times(&times, true);
    printf("work_caps_compiled %s model=mesh.work.v1 work_cap=%zu byte_cap=%zu output_cap=%zu"
           " specialized=ok explicit=ok direct=ok routed=ok specialized_upper_work=%zu explicit_upper_work=%zu"
           " specialized_upper_bytes=%zu explicit_upper_bytes=%zu direct_charged_work=%zu routed_charged_work=%zu"
           " direct_peak=%zu routed_peak=%zu", label, cap.work, cap.bytes, cap.output,
           specialized.work, dense.work, specialized.bytes, dense.bytes,
           direct.work, routed.work, direct.peak, routed.peak);
    if (job == DRAW) {
        printf(" query_count=1 setup_direct_work=%zu setup_routed_work=%zu"
               " queries_direct_work=%zu queries_routed_work=%zu", direct.setup_work, routed.setup_work,
               direct.work - direct.setup_work, routed.work - routed.setup_work);
        report_series("setup_direct", &phases[0][0]);
        report_series("setup_routed", &phases[1][0]);
        report_series("queries_direct", &phases[0][1]);
        report_series("queries_routed", &phases[1][1]);
        printf(" draws=1 actual_bits=%" PRIu64 " expected_bits_upper=%" PRIu64
               " expected_bits_numerator=%zu expected_bits_denominator=%zu",
               c.answer[0], c.answer[1], seed == 2 ? n : 8 * n, seed == 2 ? (size_t)1 : (size_t)3);
    }
    puts("");
    bench_timing_next_row();
    compiled_probe(&c, label, cap, "work");
    compiled_probe(&c, label, cap, "bytes");
    compiled_probe(&c, label, cap, "output");
}

static void compiled_sweep(CompiledJob job)
{
    for (size_t seed = 1; seed <= seed_count; ++seed)
        for (size_t n = 4; n <= (job == FAMILY_UNION ? COMPILED_AXES : 8); n += 2)
            compiled_case(job, n, seed);
}

static void run_s56(void) { compiled_sweep(WEIGHTED_OR); }
static void run_s57(void) { compiled_sweep(PATH_COUNT); }
static void run_s58(void) { compiled_sweep(FAMILY_UNION); }
static void run_s59(void) { compiled_sweep(DRAW); }
static void run_s60(void) { compiled_sweep(FIRST_SET); }
