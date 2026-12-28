enum { STATS_MAX_DIMENSION = 24, STATS_MAX_PAIRS = 4 };

/* Center the rows before summing products. The fixture's symmetric pairs
 * and scaled deviations make both the mean and covariance integral. */
static void centered_moments(const int64_t *rows, const uint64_t *repeats, size_t groups,
                             size_t dimension, int64_t *output)
{
    int64_t total_weight = 0;
    for (size_t g = 0; g < groups; ++g)
        total_weight += repeats ? (int64_t)repeats[g] : 1;
    for (size_t i = 0; i < dimension; ++i) {
        int64_t sum = 0;
        for (size_t g = 0; g < groups; ++g)
            sum += (repeats ? (int64_t)repeats[g] : 1) * rows[g * dimension + i];
        if (sum % total_weight)
            exit(2);
        output[i] = sum / total_weight;
    }
    for (size_t i = 0; i < dimension; ++i)
        for (size_t j = 0; j < dimension; ++j) {
            int64_t sum = 0;
            for (size_t g = 0; g < groups; ++g) {
                const int64_t *row = rows + g * dimension;
                sum += (repeats ? (int64_t)repeats[g] : 1) * (row[i] - output[i]) * (row[j] - output[j]);
            }
            if (sum % total_weight)
                exit(2);
            output[dimension + i * dimension + j] = sum / total_weight;
        }
}

static void check_moments_i64(MeshContext *ctx, const MeshValue *value, const int64_t *expected, size_t dimension)
{
    const size_t lengths[] = {dimension, dimension * dimension};
    for (size_t i = 0; i < 2; ++i) {
        MeshValue *vector = NULL;
        MeshBlob blob = {0};
        CHECK(mesh_tuple_get(ctx, value, i, &vector));
        CHECK(mesh_value_export(ctx, vector, "array/row-major-i64", NULL, 0, &blob));
        if (blob.size != lengths[i] * sizeof *expected ||
            memcmp(blob.data, expected + (i ? dimension : 0), blob.size))
            exit(2);
        mesh_blob_release(ctx, &blob);
        mesh_value_release(vector);
    }
}

static void stats_case(size_t dimension, size_t pairs, unsigned width, uint64_t copies, uint32_t seed)
{
    int64_t rows[2 * STATS_MAX_PAIRS * STATS_MAX_DIMENSION];
    uint64_t weights[2 * STATS_MAX_PAIRS], repeats[2 * STATS_MAX_PAIRS];
    const size_t groups = 2 * pairs, length = dimension * (1 + dimension);
    const size_t input_bytes = groups * (dimension * sizeof *rows + sizeof *weights + sizeof *repeats);
    const size_t output_bytes = length * sizeof(int64_t);
    const uint64_t records = copies * groups;
    const uint64_t explicit_bytes = records * dimension * sizeof *rows + input_bytes + output_bytes;
    const bool expand = explicit_bytes <= PROCESS_BYTES;
    double t0 = now();
    uint32_t random = seed;
    const int64_t scale = pairs == 1 ? 1 : 2;
    const uint32_t half = UINT32_C(1) << (width - 1);
    for (size_t i = 0; i < dimension; ++i) {
        const int64_t center = i ? (int64_t)((matrix_word(&random) >> 16) % half) - half / 2 : 0;
        for (size_t p = 0; p < pairs; ++p) {
            int64_t delta = (int64_t)((matrix_word(&random) >> 16) % half) * scale / 2;
            delta -= delta % scale;
            if (matrix_word(&random) & 128u)
                delta = -delta;
            if (!i && !p)
                delta = half;
            rows[(2 * p) * dimension + i] = center + delta;
            rows[(2 * p + 1) * dimension + i] = center - delta;
        }
    }
    for (size_t g = 0; g < groups; ++g) {
        weights[g] = 1;
        repeats[g] = copies;
    }
    const double construction = now() - t0;
    const MeshStatsInput model = {dimension, groups, rows, weights, repeats};
    const MeshRequest request = {.operation_id = "distribution.moments12"};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX / 2;
    config.budget.live_bytes = PROCESS_BYTES - input_bytes;
    MeshContext *ctx = NULL;
    MeshValue *summary = NULL;
    CHECK(mesh_context_create(&config, &ctx));
    t0 = now();
    CHECK(mesh_value_import(ctx, "stats.weighted_summary@1", &model, sizeof model, &summary));
    const double import = now() - t0;
    const size_t import_work = mesh_context_usage(ctx).charged_work;
    const MeshValue *args[] = {summary};
    MeshGraph *graph = NULL;
    MeshPlan *plan = NULL;
    MeshNodeId in, out;
    t0 = now();
    CHECK(mesh_graph_create(ctx, &graph));
    CHECK(mesh_graph_input(graph, 0, &in));
    CHECK(mesh_graph_add(graph, &request, &in, 1, &out));
    CHECK(mesh_graph_set_outputs(graph, &out, 1));
    CHECK(mesh_plan_compile(ctx, graph, args, 1, NULL, &plan));
    const double planning = now() - t0;
    const size_t planning_work = mesh_context_usage(ctx).charged_work - import_work;
    MeshBlob explanation = {0};
    CHECK(mesh_plan_explain(ctx, plan, &explanation));
    printf("route=%s\n", (const char *)explanation.data);
    mesh_blob_release(ctx, &explanation);
    int64_t expected[STATS_MAX_DIMENSION * (1 + STATS_MAX_DIMENSION)];
    int64_t actual[STATS_MAX_DIMENSION * (1 + STATS_MAX_DIMENSION)];
    centered_moments(rows, repeats, groups, dimension, expected);
    double structured[REPS], emit_rows[REPS], scan[REPS], calls[3][REPS], exports[3][REPS];
    size_t work[3] = {0};
    for (size_t i = 0; i < REPS; ++i) {
        t0 = now();
        centered_moments(rows, repeats, groups, dimension, actual);
        structured[i] = now() - t0;
        if (memcmp(actual, expected, output_bytes))
            exit(2);
        if (expand) {
            t0 = now();
            int64_t *expanded = malloc((size_t)records * dimension * sizeof *expanded);
            if (!expanded)
                exit(1);
            for (size_t g = 0; g < groups; ++g)
                for (size_t r = 0; r < (size_t)copies; ++r)
                    memcpy(expanded + (g * (size_t)copies + r) * dimension,
                           rows + g * dimension, dimension * sizeof *rows);
            emit_rows[i] = now() - t0;
            t0 = now();
            centered_moments(expanded, NULL, (size_t)records, dimension, actual);
            scan[i] = now() - t0;
            if (memcmp(actual, expected, output_bytes))
                exit(2);
            free(expanded);
        }
        for (size_t method = 0; method < 3; ++method) {
            MeshValue *result = NULL;
            const size_t before = mesh_context_usage(ctx).charged_work;
            t0 = now();
            if (method == 0) CHECK(mesh_call_specialist(ctx, "S39", &request, args, 1, NULL, &result));
            else if (method == 1) CHECK(mesh_call(ctx, &request, args, 1, NULL, &result));
            else CHECK(mesh_plan_run(ctx, plan, args, 1, &result, 1));
            calls[method][i] = now() - t0;
            work[method] = mesh_context_usage(ctx).charged_work - before;
            t0 = now();
            check_moments_i64(ctx, result, expected, dimension);
            exports[method][i] = now() - t0;
            mesh_value_release(result);
        }
    }
    MeshValueInfo info;
    CHECK(mesh_value_describe(summary, &info));
    const MeshAccounting usage = mesh_context_usage(ctx);
    if (usage.peak_bytes > PROCESS_BYTES - input_bytes || input_bytes + output_bytes > PROCESS_BYTES)
        exit(2);
    int64_t checksum = 0;
    for (size_t i = 0; i < length; ++i)
        checksum += expected[i];
    printf("stats dimension=%zu groups=%zu width=%u copies=%" PRIu64 " seed=%u logical_records=%" PRIu64
           " input_bytes=%zu stored_bytes=%zu peak_bytes=%zu structured_peak_bytes=%zu"
           " explicit_required_bytes=%" PRIu64 " cap_bytes=%d output=%zu_i64:%zu checksum=%" PRId64
           " construction_us=%.3f import_us=%.3f plan_us=%.3f"
           " import_work=%zu plan_work=%zu direct_work=%zu routed_work=%zu reuse_work=%zu",
           dimension, groups, width, copies, (unsigned)seed, records, input_bytes, info.stored_bytes,
           usage.peak_bytes, input_bytes + output_bytes, explicit_bytes, PROCESS_BYTES, length, output_bytes,
           checksum, construction * 1e6, import * 1e6, planning * 1e6, import_work, planning_work,
           work[0], work[1], work[2]);
    report("structured", structured);
    if (expand) {
        report("explicit_construction", emit_rows);
        report("explicit_scan", scan);
    } else {
        printf(" explicit=refused_by_byte_cap");
    }
    const char *methods[] = {"direct", "routed", "reuse"};
    const char *decode[] = {"direct_export", "routed_export", "reuse_export"};
    for (size_t method = 0; method < 3; ++method) {
        report(methods[method], calls[method]);
        report(decode[method], exports[method]);
    }
    puts("");
    mesh_plan_release(plan);
    mesh_graph_release(graph);
    mesh_value_release(summary);
    CHECK(mesh_context_destroy(ctx));
}
