enum {
    AFFINE3_CAP_ENDPOINTS = 2 * AFFINE_DIM,
    AFFINE3_CAP_COEFFICIENTS = AFFINE_DIM * AFFINE_HOMOGENEOUS,
    AFFINE3_CAP_CORNERS = 1u << AFFINE_DIM,
    AFFINE3_SEARCH_BYTES = 2 * 1024 * 1024
};

typedef struct {
    MeshAffine3Input transform;
    MeshBoxInput box;
    MeshNumberInput bounds[AFFINE3_CAP_ENDPOINTS];
    uint32_t magnitudes[AFFINE3_CAP_COEFFICIENTS + AFFINE3_CAP_ENDPOINTS], divisors[2];
    size_t shift, lengths[AFFINE3_CAP_ENDPOINTS], output_bytes;
    char expected[AFFINE3_CAP_ENDPOINTS][CANONICAL_BYTES];
} Affine3HullCase;
typedef struct {
    int64_t matrix[AFFINE_HOMOGENEOUS][AFFINE_HOMOGENEOUS];
    AffineRange box[AFFINE_HOMOGENEOUS];
} Affine3HullModel;
typedef struct {
    MeshApiStatus status;
    const char *stage;
    size_t work, peak, importing, hull, endpoints, exporting, emitted;
} Affine3HullTrial;

static int64_t affine3_cap_units(const MeshNumberInput *number)
{
    const MeshIntegerInput *n = &number->numerator;
    if (!n->sign) return 0;
    if ((n->sign != -1 && n->sign != 1) || n->limb_count != 1 || !n->limbs) exit(2);
    return (int64_t)n->sign * n->limbs[0];
}

static Affine3HullModel affine3_cap_unpack(const Affine3HullCase *test)
{
    Affine3HullModel model = {0};
    for (size_t i = 0; i < AFFINE_DIM; ++i) {
        for (size_t j = 0; j < AFFINE_DIM; ++j)
            model.matrix[i][j] = affine3_cap_units(&test->transform.matrix[i * AFFINE_DIM + j]);
        model.matrix[i][AFFINE_DIM] = affine3_cap_units(&test->transform.bias[i]);
        model.box[i] = (AffineRange){affine3_cap_units(&test->box.lower[i]), affine3_cap_units(&test->box.upper[i])};
    }
    model.matrix[AFFINE_DIM][AFFINE_DIM] = test->divisors[0];
    model.box[AFFINE_DIM] = (AffineRange){test->divisors[1], test->divisors[1]};
    return model;
}

static void affine3_cap_homogeneous_bounds(const Affine3HullModel *model, AffineRange out[AFFINE_DIM])
{
    /* Twice the center and radius keep every intermediate integral. The
     * fourth coordinate is a fixed homogeneous one, so translation adds
     * to the center without widening the radius. */
    for (size_t i = 0; i < AFFINE_DIM; ++i) {
        int64_t center = 0, radius = 0;
        for (size_t j = 0; j < AFFINE_HOMOGENEOUS; ++j) {
            const int64_t a = model->matrix[i][j];
            center += a * (model->box[j].upper + model->box[j].lower);
            radius += (a < 0 ? -a : a) * (model->box[j].upper - model->box[j].lower);
        }
        if ((center - radius) % 2 || (center + radius) % 2) exit(2);
        out[i] = (AffineRange){(center - radius) / 2, (center + radius) / 2};
    }
}

static void affine3_cap_explicit_hull(const Affine3HullModel *model, AffineRange out[AFFINE_DIM])
{
    int64_t vertices[AFFINE3_CAP_CORNERS][AFFINE_HOMOGENEOUS];
    for (size_t corner = 0; corner < AFFINE3_CAP_CORNERS; ++corner) {
        int64_t source[AFFINE_HOMOGENEOUS];
        for (size_t i = 0; i < AFFINE_DIM; ++i)
            source[i] = (corner >> i) & 1u ? model->box[i].upper : model->box[i].lower;
        source[AFFINE_DIM] = model->box[AFFINE_DIM].lower;
        for (size_t i = 0; i < AFFINE_HOMOGENEOUS; ++i) {
            vertices[corner][i] = 0;
            for (size_t j = 0; j < AFFINE_HOMOGENEOUS; ++j)
                vertices[corner][i] += model->matrix[i][j] * source[j];
        }
    }
    const int64_t unit = model->box[AFFINE_DIM].lower * model->matrix[AFFINE_DIM][AFFINE_DIM];
    for (size_t i = 0; i < AFFINE_DIM; ++i) out[i] = (AffineRange){INT64_MAX, INT64_MIN};
    for (size_t corner = 0; corner < AFFINE3_CAP_CORNERS; ++corner) {
        if (vertices[corner][AFFINE_DIM] != unit) exit(2);
        for (size_t i = 0; i < AFFINE_DIM; ++i) {
            const int64_t x = vertices[corner][i];
            if (x < out[i].lower) out[i].lower = x;
            if (x > out[i].upper) out[i].upper = x;
        }
    }
}

static void affine3_cap_witness_oracle(const Affine3HullCase *test, AffineRange out[AFFINE_DIM])
{
    /* For each ordinary affine row, construct its two extremizing witness
     * vertices by the coefficient signs. Evaluate those coordinates in the
     * original matrix-and-bias schema, independently of homogeneous math. */
    for (size_t i = 0; i < AFFINE_DIM; ++i) {
        const int64_t bias = affine3_cap_units(&test->transform.bias[i]) * test->divisors[1];
        out[i] = (AffineRange){bias, bias};
        for (size_t j = 0; j < AFFINE_DIM; ++j) {
            const int64_t a = affine3_cap_units(&test->transform.matrix[i * AFFINE_DIM + j]);
            const MeshNumberInput *minimizer = a < 0 ? test->box.upper : test->box.lower;
            const MeshNumberInput *maximizer = a < 0 ? test->box.lower : test->box.upper;
            out[i].lower += a * affine3_cap_units(&minimizer[j]);
            out[i].upper += a * affine3_cap_units(&maximizer[j]);
        }
    }
}

static RecurrenceWorkCap affine3_hull_reference_cap(const Affine3HullCase *test, bool explicit)
{
    /* §02 mesh.work.v1 source-level ceilings. Copy the homogeneous setup
     * by byte and allow 64 units per decoded input for word checks, loads
     * and indexing. Structured center/radius costs at most 96 per 3x4 term.
     * Explicit traversal initializes a point, multiplies each 4x4 term,
     * stores all four coordinates and scans the materialized vertices.
     * The fixed allowance covers six dyadic reductions and decimal writes. */
    const size_t setup = sizeof(Affine3HullModel) + 64 * (AFFINE3_CAP_COEFFICIENTS + AFFINE3_CAP_ENDPOINTS);
    const size_t structured = 96 * AFFINE_DIM * AFFINE_HOMOGENEOUS + 64 * AFFINE_DIM;
    const size_t per_corner_work = 64 * AFFINE_HOMOGENEOUS * AFFINE_HOMOGENEOUS + 256;
    const size_t vertices = AFFINE3_CAP_CORNERS * AFFINE_HOMOGENEOUS * sizeof(int64_t);
    const size_t expanded = AFFINE3_CAP_CORNERS * per_corner_work + vertices;
    const size_t scratch = sizeof(Affine3HullModel) + AFFINE_DIM * sizeof(AffineRange) +
                           AFFINE3_CAP_ENDPOINTS * CANONICAL_BYTES + 192 + (explicit ? vertices : 0);
    return (RecurrenceWorkCap){setup + (explicit ? expanded : structured) + AFFINE3_CAP_ENDPOINTS * 4096 + test->output_bytes,
                               sizeof *test + scratch};
}

static MeshApiStatus affine3_hull_reference_at_cap(const Affine3HullCase *test, bool explicit,
                                                   RecurrenceWorkCap required, RecurrenceWorkCap cap)
{
    if (cap.work < required.work || cap.bytes < required.bytes) return MESH_BUDGET;
    const Affine3HullModel model = affine3_cap_unpack(test);
    AffineRange hull[AFFINE_DIM];
    if (explicit) affine3_cap_explicit_hull(&model, hull);
    else affine3_cap_homogeneous_bounds(&model, hull);
    char text[AFFINE3_CAP_ENDPOINTS][CANONICAL_BYTES];
    for (size_t i = 0; i < AFFINE3_CAP_ENDPOINTS; ++i) {
        const int64_t value = (i % 2) ? hull[i / 2].upper : hull[i / 2].lower;
        const size_t length = recurrence_cap_write_fraction(text[i], value, test->shift - 1);
        if (length != test->lengths[i] || memcmp(text[i], test->expected[i], length)) exit(2);
    }
    return MESH_OK;
}

static MeshApiStatus affine3_hull_call(MeshContext *ctx, bool pinned, const char *pin, const MeshRequest *request,
                                      const MeshValue *const *args, size_t count, MeshValue *prior, MeshValue **out)
{
    MeshValue *answer = prior;
    const MeshAccounting before = mesh_context_usage(ctx);
    const MeshApiStatus status = pinned ? mesh_call_specialist(ctx, pin, request, args, count, NULL, &answer)
                                        : mesh_call(ctx, request, args, count, NULL, &answer);
    if (status == MESH_OK) *out = answer;
    else {
        const MeshAccounting after = mesh_context_usage(ctx);
        if (answer != prior || after.live_bytes != before.live_bytes || after.emitted_bytes != before.emitted_bytes) exit(2);
    }
    return status;
}

static Affine3HullTrial affine3_hull_mesh_at_cap(const Affine3HullCase *test, bool pinned,
                                               RecurrenceWorkCap cap, size_t output_bytes)
{
    MeshConfig config = mesh_config_default();
    config.budget.work_units = cap.work;
    config.budget.live_bytes = cap.bytes;
    config.budget.resident_bytes = sizeof *test;
    config.budget.output_bytes = output_bytes;
    MeshContext *ctx = NULL;
    MeshValue *transform = NULL, *box = NULL, *hull = NULL;
    MeshBlob text[AFFINE3_CAP_ENDPOINTS] = {0};
    Affine3HullTrial trial = {.status = mesh_context_create(&config, &ctx), .stage = "context"};
    if (trial.status == MESH_OK) {
        trial.stage = "import";
        trial.status = mesh_value_import(ctx, "geometry.affine3@1", &test->transform, sizeof test->transform, &transform);
        if (trial.status != MESH_OK && transform) exit(2);
        if (trial.status == MESH_OK) {
            trial.status = mesh_value_import(ctx, "bounds.box@1", &test->box, sizeof test->box, &box);
            if (trial.status != MESH_OK && box) exit(2);
        }
        trial.importing = mesh_context_usage(ctx).charged_work;
    }
    if (trial.status == MESH_OK) {
        const MeshRequest request = {.operation_id = "geometry.aabb_transform"};
        const MeshValue *args[] = {transform, box};
        trial.stage = "hull";
        trial.status = affine3_hull_call(ctx, pinned, "S44.affine3.aabb.v1", &request, args, 2, transform, &hull);
        trial.hull = mesh_context_usage(ctx).charged_work - trial.importing;
        if (trial.status == MESH_OK) {
            MeshValueInfo info;
            CHECK(mesh_value_describe(hull, &info));
            if (strcmp(info.format_id, "bounds.box@1") || info.domain != MESH_DOMAIN_Q || info.guarantee != MESH_PRECISION_EXACT) exit(2);
        }
    }
    for (size_t i = 0; i < AFFINE3_CAP_ENDPOINTS && trial.status == MESH_OK; ++i) {
        const MeshAttr attrs[] = {{.key = "axis", .kind = MESH_ATTR_U64, .as.u64 = i / 2},
                                  {.key = "upper", .kind = MESH_ATTR_BOOL, .as.boolean = (i % 2) != 0}};
        const MeshRequest endpoint = {"bounds.endpoint", attrs, 2};
        const MeshValue *args[] = {hull};
        MeshValue *scalar = NULL;
        const size_t start = mesh_context_usage(ctx).charged_work;
        trial.stage = "endpoint";
        trial.status = affine3_hull_call(ctx, pinned, "S43.box.endpoint.v1", &endpoint, args, 1, hull, &scalar);
        const MeshAccounting before = mesh_context_usage(ctx);
        trial.endpoints += before.charged_work - start;
        if (trial.status != MESH_OK) break;
        trial.stage = "export";
        trial.status = mesh_value_export(ctx, scalar, "text/canonical", NULL, 0, &text[i]);
        const MeshAccounting after = mesh_context_usage(ctx);
        trial.exporting += after.charged_work - before.charged_work;
        if (trial.status == MESH_OK) {
            if (text[i].size != test->lengths[i] || memcmp(text[i].data, test->expected[i], text[i].size)) exit(2);
            trial.emitted += text[i].size;
        } else if (text[i].data || text[i].size || text[i]._owned || after.live_bytes != before.live_bytes ||
                   after.emitted_bytes != before.emitted_bytes) {
            exit(2);
        }
        mesh_value_release(scalar);
    }
    if (trial.status == MESH_OK) trial.stage = "complete";
    if (trial.status != MESH_BUDGET) CHECK(trial.status);
    if (ctx) {
        const MeshAccounting used = mesh_context_usage(ctx);
        trial.work = used.charged_work;
        trial.peak = used.peak_bytes;
        if (strcmp(used.work_model, "mesh.work.v1") || trial.work > cap.work || trial.peak > cap.bytes ||
            used.emitted_bytes != trial.emitted || mesh_context_diagnostic(ctx).code != trial.status) exit(2);
        for (size_t i = 0; i < AFFINE3_CAP_ENDPOINTS; ++i) {
            if (text[i].data && memcmp(text[i].data, test->expected[i], text[i].size)) exit(2);
            mesh_blob_release(ctx, &text[i]);
        }
        mesh_value_release(hull);
        mesh_value_release(box);
        mesh_value_release(transform);
        CHECK(mesh_context_destroy(ctx));
    }
    return trial;
}

static size_t affine3_hull_mesh_minimum(const Affine3HullCase *test, bool pinned, RecurrenceWorkCap cap, bool by_bytes)
{
    size_t *limit = by_bytes ? &cap.bytes : &cap.work;
    size_t lo = 0, hi = *limit;
    CHECK(affine3_hull_mesh_at_cap(test, pinned, cap, test->output_bytes).status);
    while (hi - lo > 1) {
        *limit = lo + (hi - lo) / 2;
        if (affine3_hull_mesh_at_cap(test, pinned, cap, test->output_bytes).status == MESH_OK) hi = *limit;
        else lo = *limit;
    }
    *limit = hi;
    CHECK(affine3_hull_mesh_at_cap(test, pinned, cap, test->output_bytes).status);
    --*limit;
    if (affine3_hull_mesh_at_cap(test, pinned, cap, test->output_bytes).status != MESH_BUDGET) exit(2);
    return hi;
}

static void affine3_hull_cap_comparisons(const char *label, const Affine3HullCase *test, double construction)
{
    const RecurrenceWorkCap structured = affine3_hull_reference_cap(test, false), explicit = affine3_hull_reference_cap(test, true);
    const RecurrenceWorkCap search = {UINT32_MAX, AFFINE3_SEARCH_BYTES};
    const size_t direct_min_work = affine3_hull_mesh_minimum(test, true, search, false);
    const size_t routed_min_work = affine3_hull_mesh_minimum(test, false, search, false);
    const size_t work = recurrence_cap_max(recurrence_cap_max(direct_min_work, routed_min_work),
                                           recurrence_cap_max(structured.work, explicit.work));
    const RecurrenceWorkCap work_only = {work, search.bytes};
    const size_t direct_min_bytes = affine3_hull_mesh_minimum(test, true, work_only, true);
    const size_t routed_min_bytes = affine3_hull_mesh_minimum(test, false, work_only, true);
    const RecurrenceWorkCap common = {work, recurrence_cap_max(recurrence_cap_max(direct_min_bytes, routed_min_bytes),
                                                              recurrence_cap_max(structured.bytes, explicit.bytes))};
    BenchSeries structured_times = {0}, explicit_times = {0}, direct_times = {0}, routed_times = {0};
    Affine3HullTrial direct = {0}, routed = {0};
    MeshApiStatus status;
    MEASURE_SET(true,
        MEASURE_CHECKED(structured_times, status, affine3_hull_reference_at_cap(test, false, structured, common), status),
        MEASURE_CHECKED(explicit_times, status, affine3_hull_reference_at_cap(test, true, explicit, common), status),
        MEASURE_CHECKED(direct_times, direct, affine3_hull_mesh_at_cap(test, true, common, test->output_bytes), direct.status),
        MEASURE_CHECKED(routed_times, routed, affine3_hull_mesh_at_cap(test, false, common, test->output_bytes), routed.status));
    printf("work_caps_affine3_aabb %s model=mesh.work.v1 implementation=S44.affine3.aabb.v1"
           " work_cap=%zu byte_cap=%zu output=6_canonical_q:%zu hull=%s,%s,%s,%s,%s,%s structured=ok explicit=ok direct=ok routed=ok"
           " fixture_bytes=%zu construction_us=%.3f structured_upper_work=%zu explicit_upper_work=%zu"
           " structured_upper_bytes=%zu explicit_upper_bytes=%zu direct_min_work=%zu routed_min_work=%zu work_search_byte_cap=%d"
           " direct_min_bytes=%zu routed_min_bytes=%zu direct_work=%zu routed_work=%zu direct_peak=%zu routed_peak=%zu"
           " direct_import_work=%zu direct_hull_work=%zu direct_endpoint_work=%zu direct_export_work=%zu"
           " routed_import_work=%zu routed_hull_work=%zu routed_endpoint_work=%zu routed_export_work=%zu",
           label, common.work, common.bytes, test->output_bytes, test->expected[0], test->expected[1], test->expected[2],
           test->expected[3], test->expected[4], test->expected[5], sizeof *test, construction * 1e6,
           structured.work, explicit.work, structured.bytes, explicit.bytes, direct_min_work, routed_min_work, AFFINE3_SEARCH_BYTES,
           direct_min_bytes, routed_min_bytes, direct.work, routed.work, direct.peak, routed.peak,
           direct.importing, direct.hull, direct.endpoints, direct.exporting,
           routed.importing, routed.hull, routed.endpoints, routed.exporting);
    report_series("structured", &structured_times);
    report_series("explicit", &explicit_times);
    report_series("direct_job", &direct_times);
    report_series("routed_job", &routed_times);
    putchar('\n');
    bench_timing_next_row();
    for (size_t edge = 0; edge < 2; ++edge) {
        RecurrenceWorkCap cap = {common.work - (edge == 0), common.bytes - (edge == 1)};
        const bool fixed = edge == 0 && bench_fixed_limits(&cap.work, &cap.bytes);
        direct = affine3_hull_mesh_at_cap(test, true, cap, test->output_bytes);
        routed = affine3_hull_mesh_at_cap(test, false, cap, test->output_bytes);
        const MeshApiStatus a = affine3_hull_reference_at_cap(test, false, structured, cap);
        const MeshApiStatus b = affine3_hull_reference_at_cap(test, true, explicit, cap);
        if (fixed) bench_finish_probe();
        if (!fixed && direct.status == MESH_OK && routed.status == MESH_OK && a == MESH_OK && b == MESH_OK) exit(2);
        printf("work_caps_affine3_aabb_adjacent %s limit=%s work_cap=%zu byte_cap=%zu structured=%s explicit=%s"
               " direct=%s routed=%s direct_stage=%s routed_stage=%s\n", label, edge ? "bytes" : "work",
               cap.work, cap.bytes, recurrence_cap_status(a), recurrence_cap_status(b), recurrence_cap_status(direct.status),
               recurrence_cap_status(routed.status), direct.stage, routed.stage);
    }
    direct = affine3_hull_mesh_at_cap(test, true, common, test->output_bytes - 1);
    routed = affine3_hull_mesh_at_cap(test, false, common, test->output_bytes - 1);
    const size_t prefix = test->output_bytes - test->lengths[AFFINE3_CAP_ENDPOINTS - 1];
    if (direct.status != MESH_BUDGET || routed.status != MESH_BUDGET ||
        strcmp(direct.stage, "export") || strcmp(routed.stage, "export") || direct.emitted != prefix || routed.emitted != prefix) exit(2);
    printf("work_caps_affine3_aabb_output %s output_pass_bytes=%zu output_refusal_bytes=%zu prior_emitted_bytes=%zu"
           " direct=budget routed=budget\n", label, test->output_bytes, test->output_bytes - 1, prefix);
}

static MeshNumberInput affine3_hull_number(int64_t value, const uint32_t *scale, uint32_t *magnitude)
{
    *magnitude = (uint32_t)(value < 0 ? -value : value);
    return (MeshNumberInput){.numerator = {value < 0 ? -1 : 1, 1, magnitude}, .denominator = {1, 1, scale}};
}

static void affine3_hull_work_cap_case(size_t support, unsigned width, unsigned affine_shift, unsigned box_shift, uint32_t seed)
{
    /* Signed 16-bit coefficient and endpoint numerators and a 9-bit box
     * scale keep all four homogeneous products, sums and doubled radii
     * comfortably inside int64_t. */
    if (!support || support > AFFINE_DIM || width < 2 || width > 16 || !affine_shift || affine_shift > 9 ||
        !box_shift || box_shift > 9) exit(2);
    const double start = now();
    Affine3HullCase test = {.transform = {.domain = MESH_DOMAIN_Q},
                            .divisors = {UINT32_C(1) << affine_shift, UINT32_C(1) << box_shift},
                            .shift = affine_shift + box_shift};
    test.box = (MeshBoxInput){MESH_DOMAIN_Q, AFFINE_DIM, test.bounds, test.bounds + AFFINE_DIM};
    const uint32_t top = UINT32_C(1) << (width - 1);
    uint32_t random = seed;
    for (size_t i = 0; i < AFFINE_DIM; ++i) {
        for (size_t j = 0; j < support; ++j) {
            const size_t slot = i * AFFINE_DIM + (i + j + seed) % AFFINE_DIM;
            const int64_t magnitude = top + (matrix_word(&random) >> 8) % top;
            const int64_t value = (i + j + seed) % 2 ? -magnitude : magnitude;
            test.transform.matrix[slot] = affine3_hull_number(value, &test.divisors[0], &test.magnitudes[slot]);
        }
        const int64_t offset = 1 + (matrix_word(&random) >> 8) % top;
        const int64_t bias = (i + seed) % 2 ? offset : -offset;
        test.transform.bias[i] = affine3_hull_number(bias, &test.divisors[0], &test.magnitudes[AFFINE_DIM * AFFINE_DIM + i]);
        const int64_t near = 1 + (matrix_word(&random) >> 8) % (top - 1);
        const int64_t far = top + (matrix_word(&random) >> 8) % top;
        const size_t shape = (i + seed) % AFFINE_DIM;
        const int64_t lower = shape == 1 ? near : -far, upper = shape == 0 ? -near : far;
        test.bounds[i] = affine3_hull_number(lower, &test.divisors[1], &test.magnitudes[AFFINE3_CAP_COEFFICIENTS + i]);
        test.bounds[AFFINE_DIM + i] = affine3_hull_number(upper, &test.divisors[1],
                                                        &test.magnitudes[AFFINE3_CAP_COEFFICIENTS + AFFINE_DIM + i]);
    }
    const double construction = now() - start;
    AffineRange expected[AFFINE_DIM];
    affine3_cap_witness_oracle(&test, expected);
    for (size_t i = 0; i < AFFINE3_CAP_ENDPOINTS; ++i) {
        const int64_t value = (i % 2) ? expected[i / 2].upper : expected[i / 2].lower;
        fraction_text(test.expected[i], value, UINT64_C(1) << test.shift);
        test.lengths[i] = strlen(test.expected[i]);
        test.output_bytes += test.lengths[i];
    }
    char label[160];
    snprintf(label, sizeof label, "axes=%d corners=%d active_per_row=%zu width=%u affine_shift=%u box_shift=%u seed=%" PRIu32,
             AFFINE_DIM, AFFINE3_CAP_CORNERS, support, width, affine_shift, box_shift, seed);
    affine3_hull_cap_comparisons(label, &test, construction);
}

static void run_affine3_aabb_work_cap_comparisons(void)
{
    for (uint32_t seed = 1; seed <= seed_count; ++seed) {
        affine3_hull_work_cap_case(1, 4, 2, 3, seed);
        affine3_hull_work_cap_case(2, 9, 4, 5, seed);
        affine3_hull_work_cap_case(3, 16, 7, 9, seed);
    }
}
