typedef struct {
    MeshUnaryInput map;
    MeshAttr target;
    size_t resident;
    int64_t expected;
} UnaryFiberWorkCase;

static size_t unary_fiber_prefix_tests(const UnaryFiberWorkCase *test, size_t points)
{
    /* Every assignment still eligible at this layer tests its coordinate.
     * Independence makes exactly half survive a bijective coordinate.
     * A constant coordinate preserves either all or none of the prefix. */
    size_t tests = 0, remaining = points;
    for (size_t i = 0; i < test->map.n; ++i) {
        tests += remaining;
        const uint8_t table = test->map.tables[i];
        if (table == 1 || table == 2) remaining /= 2;
        else if ((table == 3) != test->target.as.u64_list.data[i]) remaining = 0;
    }
    if ((int64_t)remaining != test->expected) exit(2);
    return tests;
}

static MeshApiStatus unary_fiber_reference_at_cap(const UnaryFiberWorkCase *test, bool explicit,
                                                  RecurrenceWorkCap bound, RecurrenceWorkCap cap, int64_t *out)
{
    if (cap.work < bound.work || cap.bytes < bound.bytes) return MESH_BUDGET;
    const MeshUnaryInput *map = &test->map;
    const uint64_t *target = test->target.as.u64_list.data;
    if (!map->tables || !map->axis_ids || !target || test->target.as.u64_list.length != map->n) exit(2);
    for (size_t i = 0; i < map->n; ++i) {
        if (map->tables[i] > 3 || target[i] > 1) exit(2);
        for (size_t j = 0; j < i; ++j)
            if (map->axis_ids[j] == map->axis_ids[i]) exit(2);
    }
    const UnaryFixture fixture = {map->tables, target};
    *out = explicit ? unary_fiber_enumerate(&fixture, map->n, 0) : unary_fiber_product(&fixture, map->n, 0);
    return MESH_OK;
}

static MeshApiStatus unary_fiber_reference_trial(const UnaryFiberWorkCase *test, bool explicit,
                                                 RecurrenceWorkCap bound, RecurrenceWorkCap cap)
{
    int64_t value = -1;
    const MeshApiStatus status = unary_fiber_reference_at_cap(test, explicit, bound, cap, &value);
    if (value != (status == MESH_OK ? test->expected : -1)) exit(2);
    return status;
}

static CountWorkTrial unary_fiber_mesh_at_cap(const UnaryFiberWorkCase *test, bool pinned, RecurrenceWorkCap cap)
{
    const MeshRequest request = {"map.preimage_count", &test->target, 1};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = cap.work;
    config.budget.live_bytes = cap.bytes;
    config.budget.resident_bytes = test->resident;
    config.budget.output_bytes = sizeof(int64_t);
    MeshContext *ctx = NULL;
    MeshValue *map = NULL, *answer = NULL;
    CountWorkTrial trial = {.status = mesh_context_create(&config, &ctx), .stage = "context"};
    if (trial.status == MESH_OK) {
        trial.stage = "import";
        trial.status = mesh_value_import(ctx, "bool.unary_product@1", &test->map, sizeof test->map, &map);
        trial.import_work = mesh_context_usage(ctx).charged_work;
        if (trial.status != MESH_OK && map) exit(2);
    }
    if (trial.status == MESH_OK) {
        const MeshValue *operands[] = {map};
        MeshValue *result = map;
        trial.stage = "count";
        trial.status = pinned ? mesh_call_specialist(ctx, "S09.unary.preimage_count.v1", &request, operands, 1, NULL, &result)
                              : mesh_call(ctx, &request, operands, 1, NULL, &result);
        trial.count_work = mesh_context_usage(ctx).charged_work - trial.import_work;
        if (trial.status == MESH_OK) answer = result;
        else if (result != map) exit(2);
    }
    if (trial.status == MESH_OK) {
        MeshValueInfo info;
        CHECK(mesh_value_describe(answer, &info));
        if (info.domain != MESH_DOMAIN_Z || info.guarantee != MESH_PRECISION_EXACT ||
            strcmp(info.format_id, "count.dyadic_sparse@1")) exit(2);
        const size_t before = mesh_context_usage(ctx).charged_work;
        int64_t value = -1;
        trial.stage = "decode";
        trial.status = mesh_value_get_i64(ctx, answer, &value);
        trial.decode_work = mesh_context_usage(ctx).charged_work - before;
        if (value != (trial.status == MESH_OK ? test->expected : -1)) exit(2);
        if (trial.status == MESH_OK) trial.stage = "complete";
    }
    if (trial.status != MESH_BUDGET) CHECK(trial.status);
    if (ctx) {
        const MeshAccounting used = mesh_context_usage(ctx);
        trial.work = used.charged_work;
        trial.peak = used.peak_bytes;
        if (strcmp(used.work_model, "mesh.work.v1") || trial.work > cap.work || trial.peak > cap.bytes ||
            used.emitted_bytes != (trial.status == MESH_OK ? sizeof(int64_t) : 0)) exit(2);
        mesh_value_release(answer);
        mesh_value_release(map);
        CHECK(mesh_context_destroy(ctx));
    }
    return trial;
}

static size_t unary_fiber_mesh_minimum(const UnaryFiberWorkCase *test, bool pinned, RecurrenceWorkCap cap, bool bytes)
{
    size_t *limit = bytes ? &cap.bytes : &cap.work;
    size_t lo = 0, hi = *limit;
    CHECK(unary_fiber_mesh_at_cap(test, pinned, cap).status);
    while (hi - lo > 1) {
        *limit = lo + (hi - lo) / 2;
        if (unary_fiber_mesh_at_cap(test, pinned, cap).status == MESH_OK) hi = *limit;
        else lo = *limit;
    }
    return hi;
}

static void unary_fiber_work_cap_case(size_t n, size_t constants, uint32_t seed)
{
    enum { MAX_AXES = 16 };
    if (!constants || constants >= n || n > MAX_AXES) exit(2);
    uint64_t axes[MAX_AXES], target[MAX_AXES];
    uint8_t tables[MAX_AXES];
    uint32_t random = seed;
    const size_t rotation = (matrix_word(&random) >> 8) % n;
    const bool consistent = seed != 2;
    for (size_t i = 0; i < n; ++i) {
        const size_t axis = (i + rotation) % n;
        const unsigned bit = (matrix_word(&random) >> 16) & 1u;
        axes[axis] = 17 + 3 * axis;
        if (i < constants) {
            tables[axis] = bit ? 3 : 0;
            target[axis] = bit ^ (!consistent && i + 1 == constants);
        } else {
            tables[axis] = bit ? 2 : 1;
            target[axis] = (matrix_word(&random) >> 16) & 1u;
        }
    }
    /* Each nonconstant coordinate fixes one input bit uniquely. If a
     * constant table disagrees with the target there are no assignments. */
    const UnaryFiberWorkCase test = {
        .map = {n, axes, tables}, .target = {.key = "target", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {target, n}},
        .resident = sizeof test + sizeof(MeshRequest) + sizeof axes + sizeof target + sizeof tables,
        .expected = consistent ? INT64_C(1) << constants : 0};
    const size_t points = (size_t)1 << n, tests = unary_fiber_prefix_tests(&test, points);
    /* §02 mesh.work.v1 checked-source ceilings. Both jobs reserve
     * per-axis table and query checks and pairwise identifier checks.
     * Each product coordinate reads two table entries, compares both,
     * adds their indicators and multiplies. Explicit traversal reserves
     * fixed loop and accumulator work per assignment plus the shifts,
     * table and target loads, comparison and loop control per test.
     * Both jobs materialize the i64 output and use fixed local storage. */
    const size_t fixed = 256 + 48 * n + 32 * (n * (n - 1) / 2) + sizeof(int64_t);
    const size_t reference_bytes = test.resident + sizeof(UnaryFixture) + sizeof(int64_t) + 256;
    const RecurrenceWorkCap factored = {fixed + 48 * n, reference_bytes};
    const RecurrenceWorkCap assignments = {fixed + 32 * points + 48 * tests, reference_bytes};
    const RecurrenceWorkCap search = {UINT32_MAX, 256 * 1024};
    const size_t initial_work = recurrence_cap_max(recurrence_cap_max(factored.work, assignments.work),
        recurrence_cap_max(unary_fiber_mesh_minimum(&test, true, search, false),
                           unary_fiber_mesh_minimum(&test, false, search, false)));
    const RecurrenceWorkCap fixed_work = {initial_work, search.bytes};
    const size_t bytes = recurrence_cap_max(reference_bytes,
        recurrence_cap_max(unary_fiber_mesh_minimum(&test, true, fixed_work, true),
                           unary_fiber_mesh_minimum(&test, false, fixed_work, true)));
    /* The shared byte cap can change which router candidates are admitted
     * during search. Recompute the work threshold under that byte cap. */
    const RecurrenceWorkCap fixed_bytes = {initial_work, bytes};
    const size_t work = recurrence_cap_max(recurrence_cap_max(factored.work, assignments.work),
        recurrence_cap_max(unary_fiber_mesh_minimum(&test, true, fixed_bytes, false),
                           unary_fiber_mesh_minimum(&test, false, fixed_bytes, false)));
    for (size_t edge = 0; edge < 3; ++edge) {
        RecurrenceWorkCap cap = {work - (edge == 1), bytes - (edge == 2)};
        const bool fixed_probe = edge == 1 && bench_fixed_limits(&cap.work, &cap.bytes);
        BenchTimes samples = {0};
        CountWorkTrial direct = {.status = MESH_INTERNAL};
        CountWorkTrial routed = {.status = MESH_INTERNAL};
        MeshApiStatus a = MESH_INTERNAL;
        MeshApiStatus b = MESH_INTERNAL;
        MEASURE_SET(edge == 0,
            MEASURE_TRIAL(samples.direct, direct, unary_fiber_mesh_at_cap(&test, true, cap)),
            MEASURE_TRIAL(samples.routed, routed, unary_fiber_mesh_at_cap(&test, false, cap)),
            MEASURE(samples.structured, a, unary_fiber_reference_trial(&test, false, factored, cap)),
            MEASURE(samples.explicit_job, b, unary_fiber_reference_trial(&test, true, assignments, cap)));
        const bool all = direct.status == MESH_OK && routed.status == MESH_OK && a == MESH_OK && b == MESH_OK;
        if (fixed_probe) bench_finish_probe();
        if (!fixed_probe && all != (edge == 0)) exit(2);
        print_times(&samples, edge == 0);
        printf("work_caps_unary_fiber%s axes=%zu constants=%zu width=1 seed=%" PRIu32 " consistent=%s"
               " assignments=%zu coordinate_tests=%zu model=mesh.work.v1 limit=%s work_cap=%zu byte_cap=%zu"
               " output=i64:8 result=%" PRId64 " factored=%s explicit=%s direct=%s routed=%s"
               " direct_stage=%s routed_stage=%s factored_upper_work=%zu explicit_upper_work=%zu"
               " reference_upper_bytes=%zu direct_work=%zu routed_work=%zu direct_peak=%zu routed_peak=%zu"
               " direct_import_work=%zu direct_count_work=%zu direct_decode_work=%zu"
               " routed_import_work=%zu routed_count_work=%zu routed_decode_work=%zu\n",
               edge ? "_adjacent" : "", n, constants, seed, consistent ? "yes" : "no", points, tests,
               edge == 1 ? "work" : edge == 2 ? "bytes" : "common", cap.work, cap.bytes, test.expected,
               recurrence_cap_status(a), recurrence_cap_status(b), recurrence_cap_status(direct.status),
               recurrence_cap_status(routed.status), direct.stage, routed.stage, factored.work, assignments.work,
               reference_bytes, direct.work, routed.work, direct.peak, routed.peak, direct.import_work,
               direct.count_work, direct.decode_work, routed.import_work, routed.count_work, routed.decode_work);
        if (!edge) bench_timing_next_row();
    }
}

static void run_unary_fiber_work_cap_comparisons(void)
{
    for (uint32_t seed = 1; seed <= seed_count; ++seed) {
        unary_fiber_work_cap_case(6, 2, seed);
        unary_fiber_work_cap_case(11, 6, seed);
        unary_fiber_work_cap_case(16, 11, seed);
    }
}
