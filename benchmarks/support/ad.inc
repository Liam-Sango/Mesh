#include <mesh/formats/expression.h>

enum { AD_INPUT_LIMIT = 128, AD_METHODS = 3 };
typedef enum { AD_VALUE, AD_FORWARD, AD_GRADIENT, AD_VJP, AD_QUANTITIES } AdQuantity;

typedef struct {
    int64_t weight;
    size_t first, second;
    unsigned power;
} AdSummand;

typedef struct {
    size_t n, depth;
    int64_t point[AD_INPUT_LIMIT], direction[AD_INPUT_LIMIT], cotangent;
    AdSummand terms[AD_INPUT_LIMIT], shared;
    uint32_t denominator;
} AdFixture;

static const MeshRequest ad_requests[] = {{.operation_id = "expression.evaluate"},
                                          {.operation_id = "calculus.directional_derivative"},
                                          {.operation_id = "calculus.gradient"},
                                          {.operation_id = "calculus.vjp"}};

static const char *const ad_pins[] = {"S45.expression.evaluate.v1", "S45.expression.forward.v1",
                                     "S46.expression.gradient.v1", "S46.expression.vjp.v1"};

static void ad_require(bool condition, const char *label, const char *detail)
{
    if (!condition) {
        fprintf(stderr, "%s: %s\n", label, detail);
        exit(2);
    }
}

static uint32_t ad_random(uint32_t *state)
{
    *state = *state * UINT32_C(1664525) + UINT32_C(1013904223);
    return *state;
}

static void ad_fixture(AdFixture *fixture, size_t n, size_t depth, unsigned power, unsigned width, uint32_t seed,
                       uint32_t denominator)
{
    fixture->n = n;
    fixture->depth = depth;
    const size_t wide = ad_random(&seed) % n;
    const size_t first = ad_random(&seed) % n, second = (first + n / 2) % n;
    fixture->shared = (AdSummand){denominator, first, second, power};
    fixture->denominator = denominator;
    fixture->cotangent = -1 - (int64_t)((ad_random(&seed) >> 28) % 3);
    for (size_t i = 0; i < n; ++i) {
        const uint32_t bits = ad_random(&seed);
        int64_t magnitude = width == 1 ? 1 : 1 + (int64_t)((bits >> 24) % 3);
        if (i == wide) magnitude = (INT64_C(1) << (width - 1)) + (denominator != 1);
        fixture->terms[i] = (AdSummand){(bits >> 31) ? -magnitude : magnitude, i, SIZE_MAX, 2};
        fixture->point[i] = (int64_t)((ad_random(&seed) >> 26) % 7) - 3;
        fixture->direction[i] = (int64_t)((ad_random(&seed) >> 27) % 5) - 2;
    }
}

static MeshNumberInput ad_number(MeshDomain domain, int64_t value, uint32_t limbs[2])
{
    if (domain == MESH_DOMAIN_INTERVAL)
        return (MeshNumberInput){.interval = {(double)value, (double)value}};
    const uint64_t magnitude = value < 0 ? (uint64_t)(-value) : (uint64_t)value;
    limbs[0] = (uint32_t)magnitude;
    limbs[1] = (uint32_t)(magnitude >> 32);
    return (MeshNumberInput){.numerator = {(value > 0) - (value < 0), limbs[1] ? 2u : magnitude ? 1u : 0u,
                                           magnitude ? limbs : NULL}};
}

/* F(x) = sum_i (w_i/denominator)*x_i^2 + 2^depth*(x_first+x_second)^power.
 * Each doubling gives two incoming uses of one child. The largest fixture
 * has one 52-bit weight, |x| <= 3, |dx| <= 2, power <= 5 and depth <= 18.
 * The common-denominator result numerators fit in signed 64 bits.
 * Interval runs use small integral coefficients with exact binary64 points. */
static size_t ad_encode(const AdFixture *f, MeshDomain domain, MeshExpressionNode *nodes, uint64_t *labels,
                        MeshNumberInput *coordinates, uint32_t (*limbs)[2])
{
    const size_t n = f->n;
    for (size_t i = 0; i < n; ++i) {
        labels[i] = 91 + 3 * (n - 1 - i);
        nodes[i] = (MeshExpressionNode){.op = MESH_EXPR_INPUT, .slot = i};
        nodes[n + i] = (MeshExpressionNode){.op = MESH_EXPR_CONSTANT,
                                            .constant = ad_number(domain, f->terms[i].weight, limbs[i])};
        if (f->denominator != 1)
            nodes[n + i].constant.denominator = (MeshIntegerInput){1, 1, &f->denominator};
        nodes[2 * n + i] = (MeshExpressionNode){.op = MESH_EXPR_POWER, .left = i, .exponent = 2};
        nodes[3 * n + i] = (MeshExpressionNode){.op = MESH_EXPR_MULTIPLY, .left = n + i, .right = 2 * n + i};
        coordinates[i] = ad_number(domain, f->point[i], limbs[n + i]);
        coordinates[n + i] = ad_number(domain, f->direction[i], limbs[2 * n + i]);
    }
    size_t used = 4 * n, sum = 3 * n;
    for (size_t i = 1; i < n; ++i) {
        nodes[used] = (MeshExpressionNode){.op = MESH_EXPR_ADD, .left = sum, .right = 3 * n + i};
        sum = used++;
    }
    nodes[used++] = (MeshExpressionNode){.op = MESH_EXPR_ADD, .left = f->shared.first, .right = f->shared.second};
    nodes[used] = (MeshExpressionNode){.op = MESH_EXPR_POWER, .left = used - 1, .exponent = f->shared.power};
    ++used;
    for (size_t i = 0; i < f->depth; ++i) {
        nodes[used] = (MeshExpressionNode){.op = MESH_EXPR_ADD, .left = used - 1, .right = used - 1};
        ++used;
    }
    nodes[used] = (MeshExpressionNode){.op = MESH_EXPR_ADD, .left = sum, .right = used - 1};
    return used + 1;
}

static int64_t ad_power(int64_t x, unsigned power)
{
    int64_t value = 1;
    for (unsigned i = 0; i < power; ++i) value *= x;
    return value;
}

static void ad_accumulate(const AdFixture *f, const AdSummand *term, AdQuantity operation, int64_t *out)
{
    const size_t a = term->first, b = term->second;
    const int64_t x = f->point[a] + (b == SIZE_MAX ? 0 : f->point[b]);
    if (operation <= AD_FORWARD)
        out[0] += term->weight * ad_power(x, term->power);
    if (operation == AD_VALUE) return;
    int64_t slope = term->weight * term->power * ad_power(x, term->power - 1);
    if (operation == AD_FORWARD) {
        out[1] += slope * (f->direction[a] + (b == SIZE_MAX ? 0 : f->direction[b]));
    } else {
        if (operation == AD_VJP) slope *= f->cotangent;
        out[a] += slope;
        if (b != SIZE_MAX) out[b] += slope;
    }
}

static void ad_closed_form(const AdFixture *fixture, AdQuantity operation, size_t count, int64_t *out)
{
    memset(out, 0, count * sizeof *out);
    for (size_t i = 0; i < fixture->n; ++i)
        ad_accumulate(fixture, &fixture->terms[i], operation, out);
    AdSummand shared = fixture->shared;
    shared.weight *= INT64_C(1) << fixture->depth;
    ad_accumulate(fixture, &shared, operation, out);
}

static size_t ad_output_count(AdQuantity operation, size_t n)
{
    if (operation == AD_VALUE) return 1;
    return operation == AD_FORWARD ? 2 : n;
}

static bool ad_validate_number(MeshContext *ctx, const MeshValue *value, MeshDomain domain, int64_t expected,
                                uint32_t denominator)
{
    if (domain == MESH_DOMAIN_Q && denominator == 1) {
        int64_t found = 0;
        CHECK(mesh_value_get_i64(ctx, value, &found));
        return found == expected;
    }
    if (domain == MESH_DOMAIN_Q) {
        char text[CANONICAL_BYTES];
        fraction_text(text, expected, denominator);
        MeshBlob found = {0};
        CHECK(mesh_value_export(ctx, value, "text/canonical", NULL, 0, &found));
        const bool correct = !strcmp(found.data, text);
        mesh_blob_release(ctx, &found);
        return correct;
    }
    MeshInterval found;
    CHECK(mesh_value_get_interval(ctx, value, &found));
    return isfinite(found.lower) && isfinite(found.upper) && found.lower <= (double)expected &&
           found.upper >= (double)expected;
}

static double ad_decode(MeshContext *ctx, const MeshValue *value, MeshDomain domain, AdQuantity operation,
                        const int64_t *expected, size_t count, uint32_t denominator,
                        const MeshPolicy *policy, const char *label)
{
    const double start = now();
    bool correct = true;
    if (operation == AD_VALUE) {
        correct = ad_validate_number(ctx, value, domain, expected[0], denominator);
    } else if (operation == AD_FORWARD) {
        for (size_t i = 0; i < 2; ++i) {
            MeshValue *number = NULL;
            CHECK(mesh_tuple_get(ctx, value, i, &number));
            correct &= ad_validate_number(ctx, number, domain, expected[i], denominator);
            mesh_value_release(number);
        }
    } else if (domain == MESH_DOMAIN_Q && denominator == 1) {
        MeshBlob data = {0};
        CHECK(mesh_value_export(ctx, value, "array/row-major-i64", NULL, 0, &data));
        correct = data.size == count * sizeof *expected && !memcmp(data.data, expected, data.size);
        mesh_blob_release(ctx, &data);
    } else {
        const MeshValue *in[] = {value};
        for (size_t i = 0; i < count; ++i) {
            const MeshAttr at = {.key = "index", .kind = MESH_ATTR_U64, .as.u64 = i};
            const MeshRequest entry = {"vector.entry", &at, 1};
            MeshValue *number = NULL;
            CHECK(mesh_call_specialist(ctx, "mesh.vector.entry.v1", &entry, in, 1, policy, &number));
            correct &= ad_validate_number(ctx, number, domain, expected[i], denominator);
            mesh_value_release(number);
        }
    }
    const double elapsed = now() - start;
    ad_require(correct, label, "result disagrees with independent derivative");
    return elapsed;
}

static double ad_baseline_decode(void *out, const int64_t *values, size_t count, MeshDomain domain,
                                 uint32_t denominator)
{
    const double start = now();
    if (domain == MESH_DOMAIN_INTERVAL) {
        MeshInterval *intervals = out;
        for (size_t i = 0; i < count; ++i) intervals[i] = (MeshInterval){(double)values[i], (double)values[i]};
    } else {
        char (*text)[CANONICAL_BYTES] = out;
        for (size_t i = 0; i < count; ++i) fraction_text(text[i], values[i], denominator);
    }
    const double elapsed = now() - start;
    if (domain == MESH_DOMAIN_INTERVAL) {
        const MeshInterval *intervals = out;
        for (size_t i = 0; i < count; ++i)
            ad_require(intervals[i].lower == (double)values[i] && intervals[i].upper == (double)values[i],
                       "explicit interval encoding", "point enclosure disagrees with integer reference");
    } else {
        const char (*text)[CANONICAL_BYTES] = out;
        uint64_t checksum = 0;
        for (size_t i = 0; i < count; ++i)
            for (size_t j = 0; text[i][j]; ++j) checksum = 33 * checksum + (unsigned char)text[i][j];
        sink = (int64_t)(checksum & INT64_MAX);
    }
    return elapsed;
}

static void ad_case(size_t n, size_t depth, unsigned power, unsigned width, uint32_t seed, MeshDomain domain,
                    AdQuantity operation, uint32_t denominator)
{
    const size_t count = ad_output_count(operation, n), node_count = 5 * n + depth + 2;
    const size_t expanded_terms = n + ((size_t)1 << depth);
    const bool convert_output = domain == MESH_DOMAIN_INTERVAL || denominator != 1;
    const size_t materialized_bytes = count * (domain == MESH_DOMAIN_INTERVAL ? sizeof(MeshInterval) :
                                               denominator == 1 ? sizeof(int64_t) : CANONICAL_BYTES);
    const size_t baseline_compact = sizeof(AdFixture) + count * sizeof(int64_t) +
                                    (convert_output ? materialized_bytes : 0);
    const size_t baseline_explicit = baseline_compact + expanded_terms * sizeof(AdSummand);
    char label[256];
    snprintf(label, sizeof label, "expression_ad operation=%s domain=%s inputs=%zu nodes=%zu shared_depth=%zu power=%u"
             " width=%u denominator=%" PRIu32 " seed=%" PRIu32 " expanded_terms=%zu", ad_requests[operation].operation_id,
             domain == MESH_DOMAIN_Q ? "Q" : "interval-singletons", n, node_count, depth, power, width, denominator,
             seed, expanded_terms);

    AdFixture fixture;
    double start = now();
    ad_fixture(&fixture, n, depth, power, width, seed, denominator);
    const double input_construction = now() - start;
    AdSummand *explicit_terms = NULL;
    double explicit_construction = 0;
    if (baseline_explicit <= PROCESS_BYTES) {
        start = now();
        explicit_terms = malloc(expanded_terms * sizeof *explicit_terms);
        ad_require(explicit_terms != NULL, label, "explicit allocation");
        memcpy(explicit_terms, fixture.terms, n * sizeof *explicit_terms);
        for (size_t i = n; i < expanded_terms; ++i) explicit_terms[i] = fixture.shared;
        explicit_construction = now() - start;
    }

    start = now();
    MeshExpressionNode *nodes = malloc(node_count * sizeof *nodes);
    uint64_t *labels = malloc(n * sizeof *labels);
    MeshNumberInput *coordinates = malloc(2 * n * sizeof *coordinates);
    uint32_t (*limbs)[2] = malloc(3 * n * sizeof *limbs);
    ad_require(nodes && labels && coordinates && limbs, label, "Mesh input allocation");
    ad_require(ad_encode(&fixture, domain, nodes, labels, coordinates, limbs) == node_count, label, "fixture shape");
    uint32_t seed_limbs[2];
    const MeshNumberInput cotangent = ad_number(domain, fixture.cotangent, seed_limbs);
    const MeshExpressionInput program = {domain, n, node_count, node_count - 1, labels, nodes};
    const MeshNumericVectorInput point = {domain, n, labels, coordinates}, direction = {domain, n, labels, coordinates + n};
    const size_t encode_bytes = node_count * sizeof *nodes + n * sizeof *labels + 2 * n * sizeof *coordinates +
                                3 * n * sizeof *limbs;
    const double encoding = now() - start;
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = SIZE_MAX;
    cfg.budget.live_bytes = PROCESS_BYTES;
    cfg.budget.resident_bytes = sizeof fixture + encode_bytes + materialized_bytes;
    MeshPolicy policy = mesh_policy_default();
    if (domain == MESH_DOMAIN_INTERVAL) policy.precision = MESH_PRECISION_ENCLOSED;
    MeshContext *ctx = NULL;
    CHECK(mesh_context_create(&cfg, &ctx));

    MeshValue *model = NULL, *input = NULL, *seed_input = NULL;
    const size_t before_import = mesh_context_usage(ctx).charged_work;
    start = now();
    CHECK(mesh_value_import(ctx, "expression.dag@1", &program, sizeof program, &model));
    CHECK(mesh_value_import(ctx, "vector.number@1", &point, sizeof point, &input));
    if (operation == AD_FORWARD)
        CHECK(mesh_value_import(ctx, "vector.number@1", &direction, sizeof direction, &seed_input));
    else if (operation == AD_VJP) {
        if (domain == MESH_DOMAIN_Q)
            CHECK(mesh_value_import(ctx, "scalar.rational@1", &cotangent, sizeof cotangent, &seed_input));
        else
            CHECK(mesh_value_import(ctx, "scalar.interval@1", &cotangent.interval, sizeof cotangent.interval, &seed_input));
    }
    const double import = now() - start;
    const size_t after_import = mesh_context_usage(ctx).charged_work;
    const size_t operands = seed_input ? 3 : 2;
    const MeshValue *in[] = {model, input, seed_input};
    MeshGraph *graph = NULL;
    MeshPlan *plan = NULL;
    MeshNodeId roots[3], result;
    start = now();
    CHECK(mesh_graph_create(ctx, &graph));
    for (size_t i = 0; i < operands; ++i) CHECK(mesh_graph_input(graph, i, &roots[i]));
    CHECK(mesh_graph_add(graph, &ad_requests[operation], roots, operands, &result));
    CHECK(mesh_graph_set_outputs(graph, &result, 1));
    const MeshApiStatus plan_status = mesh_plan_compile(ctx, graph, in, operands, &policy, &plan);
    if (plan_status != MESH_OK) fprintf(stderr, "%s\n", label);
    CHECK(plan_status);
    const double plan_time = now() - start;
    const size_t after_plan = mesh_context_usage(ctx).charged_work;
    mesh_graph_release(graph);
    MeshBlob explain = {0};
    CHECK(mesh_plan_explain(ctx, plan, &explain));
    printf("route=%s\n", (const char *)explain.data);
    mesh_blob_release(ctx, &explain);
    size_t stored = 0, coefficient_bits = 0;
    for (size_t i = 0; i < operands; ++i) {
        MeshValueInfo info;
        CHECK(mesh_value_describe(in[i], &info));
        stored += info.stored_bytes;
        if (!i) coefficient_bits = info.coefficient_bits_upper;
    }

    int64_t expected[AD_INPUT_LIMIT], actual[AD_INPUT_LIMIT];
    void *materialized = convert_output ? malloc(materialized_bytes) : NULL;
    ad_require(!convert_output || materialized, label, "baseline output allocation");
    ad_closed_form(&fixture, operation, count, expected);
    double conventional[REPS], explicit_time[REPS], mesh_times[AD_METHODS][REPS], decode[AD_METHODS][REPS];
    double conventional_decode[REPS], explicit_decode[REPS];
    size_t work[AD_METHODS] = {0}, decode_work[AD_METHODS] = {0};
    for (size_t rep = 0; rep < REPS; ++rep) {
        start = now();
        ad_closed_form(&fixture, operation, count, actual);
        conventional[rep] = now() - start;
        ad_require(!memcmp(expected, actual, count * sizeof *actual), label, "conventional mismatch");
        if (convert_output)
            conventional_decode[rep] = ad_baseline_decode(materialized, actual, count, domain, denominator);
        if (explicit_terms) {
            start = now();
            memset(actual, 0, count * sizeof *actual);
            for (size_t i = 0; i < expanded_terms; ++i)
                ad_accumulate(&fixture, &explicit_terms[i], operation, actual);
            explicit_time[rep] = now() - start;
            ad_require(!memcmp(expected, actual, count * sizeof *actual), label, "expanded mismatch");
            if (convert_output)
                explicit_decode[rep] = ad_baseline_decode(materialized, actual, count, domain, denominator);
        }
        for (size_t method = 0; method < AD_METHODS; ++method) {
            MeshValue *value = NULL;
            const size_t before = mesh_context_usage(ctx).charged_work;
            start = now();
            if (method == 0) {
                const char *pin = operation == AD_VJP && domain == MESH_DOMAIN_INTERVAL ?
                                  "S46.expression.vjp.interval.v1" : ad_pins[operation];
                CHECK(mesh_call_specialist(ctx, pin, &ad_requests[operation], in, operands, &policy, &value));
            } else if (method == 1) {
                CHECK(mesh_call(ctx, &ad_requests[operation], in, operands, &policy, &value));
            } else {
                CHECK(mesh_plan_run(ctx, plan, in, operands, &value, 1));
            }
            mesh_times[method][rep] = now() - start;
            const size_t after = mesh_context_usage(ctx).charged_work;
            work[method] = after - before;
            decode[method][rep] = ad_decode(ctx, value, domain, operation, expected, count, denominator, &policy, label);
            decode_work[method] = mesh_context_usage(ctx).charged_work - after;
            mesh_value_release(value);
        }
    }
    const MeshAccounting usage = mesh_context_usage(ctx);
    const char *format = operation == AD_VALUE ? "scalar" : operation == AD_FORWARD ? "dual" : "labelled_vector";
    const char *decoded_format = domain == MESH_DOMAIN_INTERVAL ? "interval_endpoints" : denominator == 1 ? "i64" : "canonical_text";
    printf("%s result=verified encoded_input_bytes=%zu declared_resident_bytes=%zu stored_bytes=%zu"
           " model_coefficient_bits=%zu peak_bytes=%zu"
           " cap_bytes=%zu structured_required_bytes=%zu explicit_required_bytes=%zu output=%s:%zu:%zu decoded_format=%s"
           " input_construction_us=%.3f encode_us=%.3f import_us=%.3f plan_us=%.3f import_work=%zu plan_work=%zu"
           " direct_work=%zu routed_work=%zu reuse_work=%zu direct_decode_work=%zu routed_decode_work=%zu reuse_decode_work=%zu",
           label, encode_bytes, cfg.budget.resident_bytes, stored, coefficient_bits, usage.peak_bytes, (size_t)PROCESS_BYTES,
           baseline_compact, baseline_explicit, format, count, materialized_bytes, decoded_format, input_construction * 1e6,
           encoding * 1e6, import * 1e6, plan_time * 1e6, after_import - before_import, after_plan - after_import,
           work[0], work[1], work[2], decode_work[0], decode_work[1], decode_work[2]);
    report("structured", conventional);
    if (convert_output) report("structured_decode", conventional_decode);
    if (explicit_terms) {
        printf(" explicit_construction_us=%.3f", explicit_construction * 1e6);
        report("enumeration", explicit_time);
        if (convert_output) report("enumeration_decode", explicit_decode);
    } else {
        printf(" enumeration=refused_by_byte_cap");
    }
    const char *methods[] = {"direct", "routed", "reuse"};
    const char *decoding[] = {"direct_decode", "routed_decode", "reuse_decode"};
    for (size_t method = 0; method < AD_METHODS; ++method) {
        report(methods[method], mesh_times[method]);
        report(decoding[method], decode[method]);
    }
    puts("");
    mesh_plan_release(plan);
    mesh_value_release(seed_input);
    mesh_value_release(input);
    mesh_value_release(model);
    CHECK(mesh_context_destroy(ctx));
    free(materialized);
    free(limbs);
    free(coordinates);
    free(labels);
    free(nodes);
    free(explicit_terms);
}

static void benchmark_ad(void)
{
    const size_t dimensions[] = {4, 8, 16, 32, 64, AD_INPUT_LIMIT};
    const size_t depths[] = {0, 4, 6, 12, 18};
    const unsigned widths[] = {1, 12, 32, 52};
    for (uint32_t seed = 1; seed <= 3; ++seed) {
        for (AdQuantity op = AD_VALUE; op < AD_QUANTITIES; ++op) {
            for (size_t i = 0; i < sizeof dimensions / sizeof *dimensions; ++i) {
                ad_case(dimensions[i], 2, 2, 4, seed, MESH_DOMAIN_INTERVAL, op, 1);
                if (SIZE_MAX > UINT32_MAX && i < 4)
                    ad_case(dimensions[i], 2, 2, 4, seed, MESH_DOMAIN_Q, op, 1);
            }
            for (size_t i = 0; i < sizeof depths / sizeof *depths; ++i) {
                ad_case(16, depths[i], 3, 4, seed, MESH_DOMAIN_INTERVAL, op, 1);
                if (SIZE_MAX > UINT32_MAX && i < 3) ad_case(8, depths[i], 2, 4, seed, MESH_DOMAIN_Q, op, 1);
            }
            ad_case(16, 2, 5, 4, seed, MESH_DOMAIN_INTERVAL, op, 1);
            ad_case(16, 2, 5, 20, seed, MESH_DOMAIN_INTERVAL, op, 1);
            if (SIZE_MAX > UINT32_MAX) {
                for (size_t i = 0; i < sizeof widths / sizeof *widths; ++i)
                    ad_case(8, 2, 2, widths[i], seed, MESH_DOMAIN_Q, op, 1);
                ad_case(8, 2, 5, 4, seed, MESH_DOMAIN_Q, op, 1);
                ad_case(8, 2, 2, 32, seed, MESH_DOMAIN_Q, op, 4);
                ad_case(8, 2, 2, 32, seed, MESH_DOMAIN_Q, op, 65536);
            } else {
                ad_case(4, 0, 2, 2, seed, MESH_DOMAIN_Q, op, 1);
            }
        }
    }
}
