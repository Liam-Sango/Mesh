enum { BOX_DOT_CAP_AXES = 8, BOX_DOT_SEARCH_BYTES = 2 * 1024 * 1024 };

typedef struct {
    MeshBoxInput input[2];
    MeshRequest request;
    unsigned shifts[2];
    size_t resident, lengths[2];
    char expected[2][CANONICAL_BYTES];
} BoxDotWorkCase;
typedef struct { int64_t lower[2], upper[2]; } BoxDotWorkAxis;
typedef struct { int64_t lower, upper; } BoxDotWorkRange;
typedef struct {
    MeshApiStatus status;
    const char *stage;
    size_t work, peak, importing, dot, endpoints, exporting, emitted;
} BoxDotWorkTrial;

static int64_t box_dot_cap_units(const MeshNumberInput *number, unsigned shift)
{
    const MeshIntegerInput *n = &number->numerator, *d = &number->denominator;
    if (n->sign == 0 && n->limb_count == 0) return 0;
    if ((n->sign != 1 && n->sign != -1) || n->limb_count != 1 || !n->limbs ||
        d->sign != 1 || d->limb_count != 1 || !d->limbs || d->limbs[0] != (UINT32_C(1) << shift)) exit(2);
    return (int64_t)n->sign * n->limbs[0];
}

static void box_dot_cap_unpack(const BoxDotWorkCase *test, BoxDotWorkAxis *coordinates)
{
    for (size_t i = 0; i < test->input[0].length; ++i)
        for (size_t side = 0; side < 2; ++side) {
            coordinates[i].lower[side] = box_dot_cap_units(&test->input[side].lower[i], test->shifts[side]);
            coordinates[i].upper[side] = box_dot_cap_units(&test->input[side].upper[i], test->shifts[side]);
        }
}

static BoxDotWorkRange box_dot_cap_structured(const BoxDotWorkAxis *coordinates, size_t axes)
{
    BoxDotWorkRange result = {0, 0};
    for (size_t i = 0; i < axes; ++i) {
        const BoxDotWorkAxis *axis = &coordinates[i];
        const int64_t products[] = {axis->lower[0] * axis->lower[1], axis->lower[0] * axis->upper[1],
                                    axis->upper[0] * axis->lower[1], axis->upper[0] * axis->upper[1]};
        int64_t lo = products[0], hi = products[0];
        for (size_t j = 1; j < 4; ++j) {
            if (products[j] < lo) lo = products[j];
            if (products[j] > hi) hi = products[j];
        }
        result.lower += lo;
        result.upper += hi;
    }
    return result;
}

static BoxDotWorkRange box_dot_cap_joint_corners(const BoxDotWorkAxis *coordinates, size_t axes)
{
    const uint64_t corners = UINT64_C(1) << (2 * axes);
    BoxDotWorkRange result = {INT64_MAX, INT64_MIN};
    for (uint64_t point = 0; point < corners; ++point) {
        int64_t dot = 0;
        for (size_t i = 0; i < axes; ++i) {
            const BoxDotWorkAxis *axis = &coordinates[i];
            const int64_t x = (point >> i) & 1u ? axis->upper[0] : axis->lower[0];
            const int64_t y = (point >> (axes + i)) & 1u ? axis->upper[1] : axis->lower[1];
            dot += x * y;
        }
        if (dot < result.lower) result.lower = dot;
        if (dot > result.upper) result.upper = dot;
    }
    return result;
}

static BoxDotWorkRange box_dot_cap_oracle(const BoxDotWorkCase *test)
{
    const size_t axes = test->input[0].length;
    BoxDotWorkAxis coordinates[BOX_DOT_CAP_AXES];
    box_dot_cap_unpack(test, coordinates);
    /* Fix a left vertex. The remaining problem is linear, so the sign of
     * each fixed coordinate selects the minimizing and maximizing right
     * endpoints. Taking extrema across the left vertices is exact. */
    BoxDotWorkRange result = {INT64_MAX, INT64_MIN};
    for (size_t point = 0; point < ((size_t)1 << axes); ++point) {
        int64_t lo = 0, hi = 0;
        for (size_t i = 0; i < axes; ++i) {
            const BoxDotWorkAxis *axis = &coordinates[i];
            const int64_t x = (point >> i) & 1u ? axis->upper[0] : axis->lower[0];
            lo += x * (x < 0 ? axis->upper[1] : axis->lower[1]);
            hi += x * (x < 0 ? axis->lower[1] : axis->upper[1]);
        }
        if (lo < result.lower) result.lower = lo;
        if (hi > result.upper) result.upper = hi;
    }
    return result;
}

static RecurrenceWorkCap box_dot_reference_cap(const BoxDotWorkCase *test, bool enumerate)
{
    const size_t axes = test->input[0].length, corners = (size_t)1 << (2 * axes);
    /* §02 mesh.work.v1 source-level ceilings. Each coordinate requires
     * four typed one-limb reads; 256 units cover validation, fixed-width
     * arithmetic and indexing. A local four-product extremum uses up to
     * 128 units per coordinate. Joint corner traversal allows 64 per axis
     * visit for selecting endpoints and summing signed products plus 64
     * per corner for construction of its index and extremum updates. The
     * fixed allowance covers both dyadic reductions and decimal writes. */
    const size_t computation = enumerate ? corners * (64 + 64 * axes) : 128 * axes;
    const size_t workspace = BOX_DOT_CAP_AXES * sizeof(BoxDotWorkAxis) + 2 * CANONICAL_BYTES + 192;
    return (RecurrenceWorkCap){8192 + 256 * axes + computation + test->lengths[0] + test->lengths[1],
                               test->resident + workspace};
}

static MeshApiStatus box_dot_reference_at_cap(const BoxDotWorkCase *test, bool enumerate,
                                               RecurrenceWorkCap required, RecurrenceWorkCap cap)
{
    if (cap.work < required.work || cap.bytes < required.bytes) return MESH_BUDGET;
    const size_t axes = test->input[0].length;
    BoxDotWorkAxis coordinates[BOX_DOT_CAP_AXES];
    box_dot_cap_unpack(test, coordinates);
    const BoxDotWorkRange result = enumerate ? box_dot_cap_joint_corners(coordinates, axes)
                                             : box_dot_cap_structured(coordinates, axes);
    const int64_t endpoints[] = {result.lower, result.upper};
    char text[2][CANONICAL_BYTES];
    for (size_t side = 0; side < 2; ++side) {
        const size_t length = recurrence_cap_write_fraction(text[side], endpoints[side], test->shifts[0] + test->shifts[1] - 1);
        if (length != test->lengths[side] || memcmp(text[side], test->expected[side], length)) exit(2);
    }
    return MESH_OK;
}

static MeshApiStatus box_dot_cap_call(MeshContext *ctx, bool pinned, const char *pin, const MeshRequest *request,
                                       const MeshValue *const *args, size_t count, MeshValue *prior, MeshValue **out)
{
    const MeshAccounting before = mesh_context_usage(ctx);
    MeshValue *answer = prior;
    const MeshApiStatus status = pinned ? mesh_call_specialist(ctx, pin, request, args, count, NULL, &answer)
                                        : mesh_call(ctx, request, args, count, NULL, &answer);
    if (status == MESH_OK) *out = answer;
    else {
        const MeshAccounting after = mesh_context_usage(ctx);
        if (answer != prior || after.live_bytes != before.live_bytes || after.emitted_bytes != before.emitted_bytes) exit(2);
    }
    return status;
}

static BoxDotWorkTrial box_dot_mesh_at_cap(const BoxDotWorkCase *test, bool pinned,
                                           RecurrenceWorkCap cap, size_t output_bytes)
{
    MeshConfig config = mesh_config_default();
    config.budget.work_units = cap.work;
    config.budget.live_bytes = cap.bytes;
    config.budget.resident_bytes = test->resident;
    config.budget.output_bytes = output_bytes;
    MeshContext *ctx = NULL;
    MeshValue *input[2] = {0}, *box = NULL, *scalar[2] = {0};
    MeshBlob blob[2] = {{0}, {0}};
    BoxDotWorkTrial trial = {.status = mesh_context_create(&config, &ctx), .stage = "context"};
    if (trial.status == MESH_OK) {
        trial.stage = "import";
        for (size_t i = 0; i < 2 && trial.status == MESH_OK; ++i) {
            trial.status = mesh_value_import(ctx, "bounds.box@1", &test->input[i], sizeof test->input[i], &input[i]);
            if (trial.status != MESH_OK && input[i]) exit(2);
        }
        trial.importing = mesh_context_usage(ctx).charged_work;
    }
    if (trial.status == MESH_OK) {
        const MeshValue *args[] = {input[0], input[1]};
        trial.stage = "dot";
        trial.status = box_dot_cap_call(ctx, pinned, "S43.box.dot.v1", &test->request, args, 2, input[0], &box);
        trial.dot = mesh_context_usage(ctx).charged_work - trial.importing;
        if (trial.status == MESH_OK) {
            MeshValueInfo info;
            CHECK(mesh_value_describe(box, &info));
            if (strcmp(info.format_id, "bounds.box@1") || info.domain != MESH_DOMAIN_Q || info.guarantee != MESH_PRECISION_EXACT) exit(2);
        }
    }
    for (size_t side = 0; side < 2 && trial.status == MESH_OK; ++side) {
        const MeshAttr attrs[] = {{.key = "axis", .kind = MESH_ATTR_U64, .as.u64 = 0},
                                  {.key = "upper", .kind = MESH_ATTR_BOOL, .as.boolean = side != 0}};
        const MeshRequest endpoint = {"bounds.endpoint", attrs, 2};
        const MeshValue *args[] = {box};
        const size_t before_call = mesh_context_usage(ctx).charged_work;
        trial.stage = side ? "upper_endpoint" : "lower_endpoint";
        trial.status = box_dot_cap_call(ctx, pinned, "S43.box.endpoint.v1", &endpoint, args, 1, box, &scalar[side]);
        const MeshAccounting before_export = mesh_context_usage(ctx);
        trial.endpoints += before_export.charged_work - before_call;
        if (trial.status != MESH_OK) break;
        trial.stage = side ? "upper_export" : "lower_export";
        trial.status = mesh_value_export(ctx, scalar[side], "text/canonical", NULL, 0, &blob[side]);
        const MeshAccounting after = mesh_context_usage(ctx);
        trial.exporting += after.charged_work - before_export.charged_work;
        if (trial.status == MESH_OK) {
            if (blob[side].size != test->lengths[side] || memcmp(blob[side].data, test->expected[side], blob[side].size)) exit(2);
            trial.emitted += blob[side].size;
        } else if (blob[side].data || blob[side].size || blob[side]._owned || after.live_bytes != before_export.live_bytes ||
                   after.emitted_bytes != before_export.emitted_bytes) {
            exit(2);
        }
    }
    if (trial.status == MESH_OK) trial.stage = "complete";
    if (trial.status != MESH_BUDGET) CHECK(trial.status);
    if (ctx) {
        const MeshAccounting used = mesh_context_usage(ctx);
        trial.work = used.charged_work;
        trial.peak = used.peak_bytes;
        if (strcmp(used.work_model, "mesh.work.v1") || trial.work > cap.work || trial.peak > cap.bytes ||
            used.emitted_bytes != trial.emitted || mesh_context_diagnostic(ctx).code != trial.status) exit(2);
        if (blob[0].data && memcmp(blob[0].data, test->expected[0], blob[0].size)) exit(2);
        for (size_t i = 0; i < 2; ++i) {
            mesh_blob_release(ctx, &blob[i]);
            mesh_value_release(scalar[i]);
            mesh_value_release(input[i]);
        }
        mesh_value_release(box);
        CHECK(mesh_context_destroy(ctx));
    }
    return trial;
}

static size_t box_dot_mesh_minimum(const BoxDotWorkCase *test, bool pinned, RecurrenceWorkCap cap, bool by_bytes)
{
    const size_t output = test->lengths[0] + test->lengths[1];
    size_t *limit = by_bytes ? &cap.bytes : &cap.work;
    size_t lo = 0, hi = *limit;
    CHECK(box_dot_mesh_at_cap(test, pinned, cap, output).status);
    while (hi - lo > 1) {
        *limit = lo + (hi - lo) / 2;
        if (box_dot_mesh_at_cap(test, pinned, cap, output).status == MESH_OK) hi = *limit;
        else lo = *limit;
    }
    *limit = hi;
    CHECK(box_dot_mesh_at_cap(test, pinned, cap, output).status);
    --*limit;
    if (box_dot_mesh_at_cap(test, pinned, cap, output).status != MESH_BUDGET) exit(2);
    return hi;
}

static void box_dot_cap_comparisons(const char *label, const BoxDotWorkCase *test, double construction)
{
    const RecurrenceWorkCap structured = box_dot_reference_cap(test, false), explicit = box_dot_reference_cap(test, true);
    const size_t output = test->lengths[0] + test->lengths[1];
    const RecurrenceWorkCap search = {UINT32_MAX, BOX_DOT_SEARCH_BYTES};
    const size_t direct_min_work = box_dot_mesh_minimum(test, true, search, false);
    const size_t routed_min_work = box_dot_mesh_minimum(test, false, search, false);
    const size_t work = recurrence_cap_max(recurrence_cap_max(direct_min_work, routed_min_work),
                                           recurrence_cap_max(structured.work, explicit.work));
    const RecurrenceWorkCap work_only = {work, search.bytes};
    const size_t direct_min_bytes = box_dot_mesh_minimum(test, true, work_only, true);
    const size_t routed_min_bytes = box_dot_mesh_minimum(test, false, work_only, true);
    const RecurrenceWorkCap common = {work, recurrence_cap_max(recurrence_cap_max(direct_min_bytes, routed_min_bytes),
                                                              recurrence_cap_max(structured.bytes, explicit.bytes))};
    BenchSeries structured_times = {0}, explicit_times = {0}, direct_times = {0}, routed_times = {0};
    BoxDotWorkTrial direct = {0}, routed = {0};
    MeshApiStatus status;
    MEASURE_SET(true,
        MEASURE_CHECKED(structured_times, status, box_dot_reference_at_cap(test, false, structured, common), status),
        MEASURE_CHECKED(explicit_times, status, box_dot_reference_at_cap(test, true, explicit, common), status),
        MEASURE_CHECKED(direct_times, direct, box_dot_mesh_at_cap(test, true, common, output), direct.status),
        MEASURE_CHECKED(routed_times, routed, box_dot_mesh_at_cap(test, false, common, output), routed.status));
    printf("work_caps_box_dot %s model=mesh.work.v1 implementation=S43.box.dot.v1"
           " work_cap=%zu byte_cap=%zu output=canonical_q_pair:%zu lower=%s upper=%s structured=ok explicit=ok direct=ok routed=ok"
           " fixture_bytes=%zu construction_us=%.3f structured_upper_work=%zu explicit_upper_work=%zu"
           " structured_upper_bytes=%zu explicit_upper_bytes=%zu direct_min_work=%zu routed_min_work=%zu work_search_byte_cap=%d"
           " direct_min_bytes=%zu routed_min_bytes=%zu direct_work=%zu routed_work=%zu direct_peak=%zu routed_peak=%zu"
           " direct_import_work=%zu direct_dot_work=%zu direct_endpoint_work=%zu direct_export_work=%zu"
           " routed_import_work=%zu routed_dot_work=%zu routed_endpoint_work=%zu routed_export_work=%zu",
           label, common.work, common.bytes, output, test->expected[0], test->expected[1], test->resident, construction * 1e6,
           structured.work, explicit.work, structured.bytes, explicit.bytes, direct_min_work, routed_min_work, BOX_DOT_SEARCH_BYTES,
           direct_min_bytes, routed_min_bytes, direct.work, routed.work, direct.peak, routed.peak,
           direct.importing, direct.dot, direct.endpoints, direct.exporting,
           routed.importing, routed.dot, routed.endpoints, routed.exporting);
    report_series("structured", &structured_times);
    report_series("explicit", &explicit_times);
    report_series("direct_job", &direct_times);
    report_series("routed_job", &routed_times);
    putchar('\n');
    bench_timing_next_row();
    for (size_t edge = 0; edge < 2; ++edge) {
        RecurrenceWorkCap cap = {common.work - (edge == 0), common.bytes - (edge == 1)};
        const bool fixed = edge == 0 && bench_fixed_limits(&cap.work, &cap.bytes);
        direct = box_dot_mesh_at_cap(test, true, cap, output);
        routed = box_dot_mesh_at_cap(test, false, cap, output);
        const MeshApiStatus a = box_dot_reference_at_cap(test, false, structured, cap);
        const MeshApiStatus b = box_dot_reference_at_cap(test, true, explicit, cap);
        if (fixed) bench_finish_probe();
        if (!fixed && direct.status == MESH_OK && routed.status == MESH_OK && a == MESH_OK && b == MESH_OK) exit(2);
        printf("work_caps_box_dot_adjacent %s limit=%s work_cap=%zu byte_cap=%zu structured=%s explicit=%s"
               " direct=%s routed=%s direct_stage=%s routed_stage=%s\n", label, edge ? "bytes" : "work",
               cap.work, cap.bytes, recurrence_cap_status(a), recurrence_cap_status(b), recurrence_cap_status(direct.status),
               recurrence_cap_status(routed.status), direct.stage, routed.stage);
    }
    direct = box_dot_mesh_at_cap(test, true, common, output - 1);
    routed = box_dot_mesh_at_cap(test, false, common, output - 1);
    if (direct.status != MESH_BUDGET || routed.status != MESH_BUDGET ||
        strcmp(direct.stage, "upper_export") || strcmp(routed.stage, "upper_export") ||
        direct.emitted != test->lengths[0] || routed.emitted != test->lengths[0]) exit(2);
    printf("work_caps_box_dot_output %s output_pass_bytes=%zu output_refusal_bytes=%zu lower_emitted_bytes=%zu"
           " direct=budget routed=budget\n", label, output, output - 1, test->lengths[0]);
}

static void box_dot_cap_make_axis(size_t shape, uint32_t width, uint32_t *random, int64_t *lower, int64_t *upper)
{
    const uint32_t top = UINT32_C(1) << (width - 1);
    const int64_t near = 1 + (matrix_word(random) >> 8) % (top - 1);
    const int64_t far = top + (matrix_word(random) >> 8) % top;
    const int64_t lows[] = {-far, near, -far, 0, -far};
    const int64_t highs[] = {-near, far, near, far, -far};
    *lower = lows[shape];
    *upper = highs[shape];
}

static void box_dot_work_cap_case(size_t axes, unsigned width, unsigned left_shift, unsigned right_shift, uint32_t seed)
{
    /* Eight axes with signed 18-bit magnitudes keep corner products and
     * all partial sums in int64_t even before cancellation. */
    if (!axes || axes > BOX_DOT_CAP_AXES || width < 2 || width > 18 || !left_shift || left_shift > 9 ||
        !right_shift || right_shift > 9) exit(2);
    const double start = now();
    const size_t count = 4 * axes;
    MeshNumberInput *numbers = calloc(count, sizeof *numbers);
    uint32_t *magnitudes = malloc(count * sizeof *magnitudes);
    if (!numbers || !magnitudes) exit(1);
    const uint32_t divisor[] = {UINT32_C(1) << left_shift, UINT32_C(1) << right_shift};
    const size_t right_shapes[] = {1, 0, 2, 1, 2};
    uint32_t random = seed;
    for (size_t side = 0; side < 2; ++side)
        for (size_t i = 0; i < axes; ++i) {
            const size_t shape = (i + seed) % 5;
            int64_t endpoints[2];
            box_dot_cap_make_axis(side ? right_shapes[shape] : shape, width, &random, &endpoints[0], &endpoints[1]);
            for (size_t which = 0; which < 2; ++which) {
                const size_t slot = (2 * side + which) * axes + i;
                const int64_t units = endpoints[which];
                magnitudes[slot] = (uint32_t)(units < 0 ? -units : units);
                if (units) numbers[slot] = (MeshNumberInput){.numerator = {units < 0 ? -1 : 1, 1, &magnitudes[slot]},
                                                            .denominator = {1, 1, &divisor[side]}};
            }
        }
    BoxDotWorkCase test = {.input = {{MESH_DOMAIN_Q, axes, numbers, numbers + axes},
                                     {MESH_DOMAIN_Q, axes, numbers + 2 * axes, numbers + 3 * axes}},
                          .request = {.operation_id = "bounds.dot"}, .shifts = {left_shift, right_shift},
                          .resident = sizeof test + count * (sizeof *numbers + sizeof *magnitudes) + sizeof divisor};
    const double construction = now() - start;
    const BoxDotWorkRange range = box_dot_cap_oracle(&test);
    const uint64_t denominator = UINT64_C(1) << (left_shift + right_shift);
    fraction_text(test.expected[0], range.lower, denominator);
    fraction_text(test.expected[1], range.upper, denominator);
    test.lengths[0] = strlen(test.expected[0]);
    test.lengths[1] = strlen(test.expected[1]);
    char label[232];
    snprintf(label, sizeof label, "axes=%zu joint_corners=%zu width=%u left_shift=%u right_shift=%u seed=%" PRIu32,
             axes, (size_t)1 << (2 * axes), width, left_shift, right_shift, seed);
    box_dot_cap_comparisons(label, &test, construction);
    free(magnitudes);
    free(numbers);
}

static void run_box_dot_work_cap_comparisons(void)
{
    for (uint32_t seed = 1; seed <= seed_count; ++seed) {
        box_dot_work_cap_case(2, 5, 2, 3, seed);
        box_dot_work_cap_case(5, 11, 5, 7, seed);
        box_dot_work_cap_case(8, 18, 7, 9, seed);
    }
}
