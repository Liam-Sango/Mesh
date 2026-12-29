typedef struct {
    const AdFixture *fixture;
    const MeshExpressionInput *program;
    const MeshNumericVectorInput *point, *direction;
    const int64_t *expected;
    AdQuantity operation;
    size_t expanded, result_count, resident;
} AdWorkCase;

static RecurrenceWorkCap ad_reference_work_cap(const AdWorkCase *test, bool explicit)
{
    const size_t visits = explicit ? test->expanded : test->fixture->n + 1;
    const size_t table = explicit ? test->expanded * sizeof(AdSummand) : 0;
    const size_t result = test->result_count * sizeof(int64_t);
    /* Price repeated monomial construction, index and control checks,
     * signed powers and product derivatives, and the identical i64 output. */
    return (RecurrenceWorkCap){256 + table + visits * (128 + 32 * test->fixture->shared.power) + result,
                              test->resident + table + result + sizeof(AdSummand)};
}

static MeshApiStatus ad_reference_at_cap(const AdWorkCase *test, bool explicit, RecurrenceWorkCap cap)
{
    const RecurrenceWorkCap needed = ad_reference_work_cap(test, explicit);
    if (cap.work < needed.work || cap.bytes < needed.bytes) return MESH_BUDGET;
    const AdFixture *fixture = test->fixture;
    const size_t output = test->result_count * sizeof(int64_t);
    int64_t *actual = calloc(test->result_count, sizeof *actual);
    if (!actual) exit(1);
    if (explicit) {
        AdSummand *terms = malloc(test->expanded * sizeof *terms);
        if (!terms) exit(1);
        memcpy(terms, fixture->terms, fixture->n * sizeof *terms);
        for (size_t i = fixture->n; i < test->expanded; ++i) terms[i] = fixture->shared;
        for (size_t i = 0; i < test->expanded; ++i) ad_accumulate(fixture, &terms[i], test->operation, actual);
        free(terms);
    } else {
        ad_closed_form(fixture, test->operation, test->result_count, actual);
    }
    if (memcmp(actual, test->expected, output)) exit(2);
    free(actual);
    return MESH_OK;
}

static RecurrenceWorkTrial ad_mesh_at_cap(const AdWorkCase *test, bool pinned, RecurrenceWorkCap cap, size_t emission)
{
    MeshConfig config = mesh_config_default();
    config.budget.work_units = cap.work;
    config.budget.live_bytes = cap.bytes;
    config.budget.resident_bytes = test->resident;
    config.budget.output_bytes = emission;
    MeshContext *ctx = NULL;
    MeshValue *program = NULL, *point = NULL, *direction = NULL, *result = NULL;
    const bool forward = test->operation == AD_FORWARD;
    RecurrenceWorkTrial trial = {.status = mesh_context_create(&config, &ctx), .stage = "context"};
    if (trial.status == MESH_OK) {
        trial.stage = "program";
        trial.status = mesh_value_import(ctx, "expression.dag@1", test->program, sizeof *test->program, &program);
        if (trial.status != MESH_OK && program) exit(2);
    }
    if (trial.status == MESH_OK) {
        trial.stage = "point";
        trial.status = mesh_value_import(ctx, "vector.number@1", test->point, sizeof *test->point, &point);
        if (trial.status != MESH_OK && point) exit(2);
    }
    if (trial.status == MESH_OK && forward) {
        trial.stage = "direction";
        trial.status = mesh_value_import(ctx, "vector.number@1", test->direction, sizeof *test->direction, &direction);
        if (trial.status != MESH_OK && direction) exit(2);
    }
    if (ctx) trial.importing = mesh_context_usage(ctx).charged_work;
    if (trial.status == MESH_OK) {
        const MeshValue *args[] = {program, point, direction};
        const MeshRequest *request = &ad_requests[test->operation];
        trial.stage = "derivative";
        trial.status = pinned ? mesh_call_specialist(ctx, ad_pins[test->operation], request, args, forward ? 3 : 2, NULL, &result)
                              : mesh_call(ctx, request, args, forward ? 3 : 2, NULL, &result);
        trial.evaluating = mesh_context_usage(ctx).charged_work - trial.importing;
        if (trial.status != MESH_OK && result) exit(2);
    }
    size_t emitted = 0;
    if (trial.status == MESH_OK) {
        const size_t before = mesh_context_usage(ctx).charged_work;
        const size_t bytes = test->result_count * sizeof(int64_t);
        trial.stage = "decode";
        if (forward) {
            for (size_t i = 0; i < test->result_count && trial.status == MESH_OK; ++i) {
                MeshValue *value = NULL;
                trial.stage = i ? "tangent" : "primal";
                trial.status = mesh_tuple_get(ctx, result, i, &value);
                int64_t actual = INT64_MIN;
                if (trial.status == MESH_OK) trial.status = mesh_value_get_i64(ctx, value, &actual);
                if (trial.status == MESH_OK) {
                    if (actual != test->expected[i]) exit(2);
                    emitted += sizeof actual;
                } else if (actual != INT64_MIN) {
                    exit(2);
                }
                mesh_value_release(value);
            }
        } else {
            MeshBlob blob = {0};
            trial.status = mesh_value_export(ctx, result, "array/row-major-i64", NULL, 0, &blob);
            if (trial.status == MESH_OK) {
                if (blob.size != bytes || memcmp(blob.data, test->expected, bytes)) exit(2);
                emitted = blob.size;
            } else if (blob.data || blob.size || blob._owned) {
                exit(2);
            }
            mesh_blob_release(ctx, &blob);
        }
        trial.exporting = mesh_context_usage(ctx).charged_work - before;
        if (trial.status == MESH_OK && emitted == bytes) trial.stage = "complete";
        else if (trial.status == MESH_OK) exit(2);
    }
    if (trial.status != MESH_BUDGET) CHECK(trial.status);
    if (ctx) {
        const MeshAccounting usage = mesh_context_usage(ctx);
        trial.work = usage.charged_work;
        trial.peak = usage.peak_bytes;
        if (strcmp(usage.work_model, "mesh.work.v1") || usage.emitted_bytes != emitted ||
            trial.work > cap.work || trial.peak > cap.bytes) exit(2);
        mesh_value_release(result);
        mesh_value_release(direction);
        mesh_value_release(point);
        mesh_value_release(program);
        CHECK(mesh_context_destroy(ctx));
    }
    return trial;
}

static size_t ad_mesh_minimum(const AdWorkCase *test, bool pinned, RecurrenceWorkCap cap, bool bytes)
{
    const size_t output = test->result_count * sizeof(int64_t);
    size_t *limit = bytes ? &cap.bytes : &cap.work, lo = 0, hi = *limit;
    const RecurrenceWorkTrial full = ad_mesh_at_cap(test, pinned, cap, output);
    if (full.status != MESH_OK)
        fprintf(stderr, "%s inputs=%zu depth=%zu %s sought work=%zu bytes=%zu refused at %s after %zu work\n",
                ad_pins[test->operation], test->fixture->n, test->fixture->depth, pinned ? "pin" : "router",
                cap.work, cap.bytes, full.stage, full.work);
    CHECK(full.status);
    while (hi - lo > 1) {
        *limit = lo + (hi - lo) / 2;
        if (ad_mesh_at_cap(test, pinned, cap, output).status == MESH_OK) hi = *limit;
        else lo = *limit;
    }
    return hi;
}

static void ad_compare_caps(const AdWorkCase *test, unsigned width, uint32_t seed)
{
    const RecurrenceWorkCap factored = ad_reference_work_cap(test, false), explicit = ad_reference_work_cap(test, true);
    const RecurrenceWorkCap search = {UINT32_MAX, 4 * 1024 * 1024};
    const size_t work = recurrence_cap_max(recurrence_cap_max(factored.work, explicit.work),
        recurrence_cap_max(ad_mesh_minimum(test, true, search, false), ad_mesh_minimum(test, false, search, false)));
    const RecurrenceWorkCap fixed = {work, search.bytes};
    const size_t bytes = recurrence_cap_max(recurrence_cap_max(factored.bytes, explicit.bytes),
        recurrence_cap_max(ad_mesh_minimum(test, true, fixed, true), ad_mesh_minimum(test, false, fixed, true)));
    const size_t count = test->result_count, output = count * sizeof(int64_t);
    uint64_t checksum = 0;
    for (size_t i = 0; i < count; ++i) checksum = 31 * checksum + (uint64_t)test->expected[i];
    for (size_t edge = 0; edge < 4; ++edge) {
        RecurrenceWorkCap cap = {work - (edge == 1), bytes - (edge == 2)};
        const bool fixed_probe = edge == 1 && bench_fixed_limits(&cap.work, &cap.bytes);
        const size_t emission = output - (edge == 3);
        BenchTimes samples = {0};
        RecurrenceWorkTrial direct = {.status = MESH_INTERNAL};
        RecurrenceWorkTrial routed = {.status = MESH_INTERNAL};
        MeshApiStatus a = MESH_INTERNAL;
        MeshApiStatus b = MESH_INTERNAL;
        MEASURE_SET(edge == 0,
            MEASURE_TRIAL(samples.direct, direct, ad_mesh_at_cap(test, true, cap, emission)),
            MEASURE_TRIAL(samples.routed, routed, ad_mesh_at_cap(test, false, cap, emission)),
            MEASURE(samples.structured, a, edge == 3 ? MESH_BUDGET : ad_reference_at_cap(test, false, cap)),
            MEASURE(samples.explicit_job, b, edge == 3 ? MESH_BUDGET : ad_reference_at_cap(test, true, cap)));
        const bool all = direct.status == MESH_OK && routed.status == MESH_OK && a == MESH_OK && b == MESH_OK;
        if (fixed_probe) bench_finish_probe();
        if ((!fixed_probe && all != (edge == 0)) || (edge == 3 && (direct.status != MESH_BUDGET || routed.status != MESH_BUDGET))) exit(2);
        print_times(&samples, edge == 0);
        printf("work_caps_expression%s implementation=%s model=mesh.work.v1 inputs=%zu nodes=%zu sharing_depth=%zu"
               " expanded_terms=%zu power=%u bits=%u seed=%" PRIu32 " output=%zu_i64:%zu output_cap=%zu checksum=%" PRIu64
               " limit=%s work_cap=%zu byte_cap=%zu factored=%s explicit=%s direct=%s routed=%s"
               " factored_upper_work=%zu explicit_upper_work=%zu factored_upper_bytes=%zu explicit_upper_bytes=%zu"
               " direct_stage=%s routed_stage=%s direct_import_work=%zu direct_eval_work=%zu direct_decode_work=%zu"
               " routed_import_work=%zu routed_eval_work=%zu routed_decode_work=%zu direct_peak=%zu routed_peak=%zu\n",
               edge ? "_adjacent" : "", ad_pins[test->operation], test->fixture->n, test->program->node_count,
               test->fixture->depth, test->expanded, test->fixture->shared.power, width, seed, count, output, emission,
               checksum, edge == 1 ? "work" : edge == 2 ? "bytes" : edge == 3 ? "output" : "common", cap.work, cap.bytes,
               recurrence_cap_status(a), recurrence_cap_status(b), recurrence_cap_status(direct.status),
               recurrence_cap_status(routed.status), factored.work, explicit.work, factored.bytes, explicit.bytes,
               direct.stage, routed.stage, direct.importing, direct.evaluating, direct.exporting, routed.importing,
               routed.evaluating, routed.exporting, direct.peak, routed.peak);
        if (!edge) bench_timing_next_row();
    }
}

static void ad_work_cap_case(size_t n, size_t depth, unsigned power, unsigned width, uint32_t seed)
{
    enum { CAP_AD_INPUTS = 16, CAP_AD_NODES = 5 * CAP_AD_INPUTS + 11 };
    if (n > CAP_AD_INPUTS || depth > 9) exit(2);
    AdFixture fixture;
    ad_fixture(&fixture, n, depth, power, width, seed, 1);
    MeshExpressionNode nodes[CAP_AD_NODES];
    uint64_t labels[CAP_AD_INPUTS];
    MeshNumberInput coordinates[2 * CAP_AD_INPUTS];
    uint32_t limbs[3 * CAP_AD_INPUTS][2];
    const size_t used = ad_encode(&fixture, MESH_DOMAIN_Q, nodes, labels, coordinates, limbs);
    const MeshExpressionInput program = {MESH_DOMAIN_Q, n, used, used - 1, labels, nodes};
    const MeshNumericVectorInput point = {MESH_DOMAIN_Q, n, labels, coordinates};
    const MeshNumericVectorInput direction = {MESH_DOMAIN_Q, n, labels, coordinates + n};
    /* Build the analytic gradient and check the full forward tuple with
     * the independent identity D_v F = sum_j(v_j * dF/dx_j). */
    int64_t gradient[CAP_AD_INPUTS], forward[2] = {0, 0};
    for (size_t i = 0; i < n; ++i) {
        gradient[i] = 2 * fixture.terms[i].weight * fixture.point[i];
        forward[0] += fixture.terms[i].weight * fixture.point[i] * fixture.point[i];
    }
    const size_t a = fixture.shared.first, b = fixture.shared.second;
    const int64_t x = fixture.point[a] + fixture.point[b], copies = INT64_C(1) << depth;
    int64_t base = copies;
    for (unsigned j = 1; j < power; ++j) base *= x;
    forward[0] += base * x;
    gradient[a] += base * power;
    gradient[b] += base * power;
    for (size_t i = 0; i < n; ++i) forward[1] += gradient[i] * fixture.direction[i];
    const size_t resident = sizeof fixture + sizeof nodes + sizeof labels + sizeof coordinates + sizeof limbs +
        sizeof program + sizeof point + sizeof direction + sizeof gradient + sizeof forward + sizeof(AdWorkCase);
    const size_t expanded = n + (size_t)copies;
    const AdWorkCase cases[] = {
        {&fixture, &program, &point, &direction, forward, AD_FORWARD, expanded, 2, resident},
        {&fixture, &program, &point, &direction, gradient, AD_GRADIENT, expanded, n, resident},
    };
    ad_compare_caps(&cases[variant], width, seed);
}

static void run_ad_work_cap_comparisons(void)
{
    for (uint32_t seed = 1; seed <= seed_count; ++seed) {
        ad_work_cap_case(3, 1, 2, 4, seed);
        ad_work_cap_case(4, 2, 2, 6, seed);
        ad_work_cap_case(6, 3, 3, 8, seed);
    }
}
