enum { FIELD_TILE_CAP_AXES = 4, FIELD_TILE_CAP_VALUES = 18, FIELD_TILE_CAP_BYTES = 512 * 1024 };

typedef struct {
    FieldExtraction field;
    MatrixInput source;
    size_t coefficients, entries;
    uint64_t starts[FIELD_TILE_CAP_AXES], sizes[FIELD_TILE_CAP_AXES];
    size_t field_stride[FIELD_TILE_CAP_AXES], tile_stride[FIELD_TILE_CAP_AXES];
    MeshAttr attrs[2];
    MeshRequest request;
    int64_t expected[FIELD_TILE_CAP_VALUES];
} FieldTileCapFixture;

typedef struct {
    CpWorkTrial trial;
    size_t stored, bits, materialized;
    double times[3];
} FieldTileCapTrial;

static const char field_tile_cap_pin[] = "S49.field.cp.tile.v1";

static void field_tile_cap_fixture(FieldTileCapFixture *f, size_t axes, const uint64_t *shape, const uint64_t *tile,
                                  size_t rank, unsigned width, uint32_t seed)
{
    *f = (FieldTileCapFixture){.field = {.axes = axes, .logical_cells = 1}, .entries = 1};
    if (axes < 2 || axes > FIELD_TILE_CAP_AXES || !rank || rank > 3 || !width || width > 4) exit(2);
    f->field.ranks[1] = rank;
    for (size_t axis = axes; axis-- > 0;) {
        if (!tile[axis] || tile[axis] > shape[axis]) exit(2);
        f->field.dimensions[axis] = shape[axis];
        f->field.ids[axis] = 91 - 7 * axis;
        f->starts[axis] = (seed + 3 * axis) % (shape[axis] - tile[axis] + 1);
        f->sizes[axis] = tile[axis];
        f->field_stride[axis] = (size_t)f->field.logical_cells;
        f->tile_stride[axis] = f->entries;
        f->field.logical_cells *= shape[axis];
        f->entries *= (size_t)tile[axis];
    }
    if (f->entries > FIELD_TILE_CAP_VALUES || f->field.logical_cells > SIZE_MAX) exit(2);
    for (size_t axis = 0; axis < axes; ++axis)
        f->field.offsets[axis + 1] = f->field.offsets[axis] + (size_t)shape[axis];
    f->field.cells_per_axis = f->field.offsets[axes];
    f->coefficients = f->field.cells_per_axis * rank;
    f->source = matrix_input(f->coefficients);
    f->field.coefficients = f->source.raw;
    uint32_t state = seed;
    for (size_t i = 0; i < f->coefficients; ++i)
        matrix_entry(f->source, i, width, matrix_word(&state), 1, i == 0);
    f->attrs[0] = (MeshAttr){"starts", MESH_ATTR_U64_LIST, {.u64_list = {f->starts, axes}}};
    f->attrs[1] = (MeshAttr){"sizes", MESH_ATTR_U64_LIST, {.u64_list = {f->sizes, axes}}};
    f->request = (MeshRequest){"field.materialize_tile", f->attrs, 2};
}

static void field_tile_cap_outer_product(FieldTileCapFixture *f)
{
    /* Grow each rank term as an ordered outer product of cropped slices.
     * This index-free construction is independent of the selected and
     * dense methods, which both evaluate one global point at a time. */
    const FieldExtraction *field = &f->field;
    for (size_t r = 0; r < field->ranks[1]; ++r) {
        int64_t partial[FIELD_TILE_CAP_VALUES] = {1};
        size_t count = 1;
        for (size_t axis = 0; axis < field->axes; ++axis) {
            const size_t extent = (size_t)f->sizes[axis];
            const int64_t *slice = field->coefficients + r * field->cells_per_axis +
                                   field->offsets[axis] + f->starts[axis];
            for (size_t i = count; i-- > 0;) {
                const int64_t factor = partial[i];
                for (size_t j = 0; j < extent; ++j) partial[i * extent + j] = factor * slice[j];
            }
            count *= extent;
        }
        if (count != f->entries) exit(2);
        for (size_t i = 0; i < count; ++i) f->expected[i] += partial[i];
    }
}

static void field_tile_cap_selected(const FieldTileCapFixture *f, int64_t *output)
{
    for (size_t i = 0; i < f->entries; ++i) {
        uint64_t point[FIELD_TILE_CAP_AXES];
        size_t index = i;
        for (size_t axis = f->field.axes; axis-- > 0;) {
            const size_t extent = (size_t)f->sizes[axis];
            point[axis] = f->starts[axis] + index % extent;
            index /= extent;
        }
        output[i] = extract_cp_point(&f->field, point);
    }
}

static void field_tile_cap_dense(const FieldTileCapFixture *f, int64_t *output)
{
    const size_t cells = (size_t)f->field.logical_cells;
    int64_t *dense = malloc(cells * sizeof *dense);
    if (!dense) exit(1);
    for (size_t i = 0; i < cells; ++i) {
        uint64_t point[FIELD_TILE_CAP_AXES];
        for (size_t axis = 0; axis < f->field.axes; ++axis)
            point[axis] = (i / f->field_stride[axis]) % f->field.dimensions[axis];
        dense[i] = extract_cp_point(&f->field, point);
    }
    for (size_t i = 0; i < f->entries; ++i) {
        size_t index = 0;
        for (size_t axis = 0; axis < f->field.axes; ++axis) {
            const size_t coordinate = (size_t)f->starts[axis] + (i / f->tile_stride[axis]) % (size_t)f->sizes[axis];
            index += coordinate * f->field_stride[axis];
        }
        output[i] = dense[index];
    }
    free(dense);
}

static size_t field_tile_cap_resident(const FieldTileCapFixture *f)
{
    return sizeof *f + sizeof(MeshCpInput) +
           f->coefficients * (sizeof *f->source.raw + sizeof *f->source.entries + sizeof *f->source.magnitudes);
}

static CpWorkLimit field_tile_cap_reference_limit(const FieldTileCapFixture *f, bool explicit)
{
    const size_t n = f->field.axes, rank = (size_t)f->field.ranks[1];
    const size_t points = explicit ? (size_t)f->field.logical_cells : f->entries;
    const size_t dense = explicit ? points * sizeof(int64_t) : 0;
    /* mesh.work.v1 ceiling includes mixed-radix coordinate calculations,
     * coefficient reads, integer products and additions, stores and loop
     * control. Allow 48 units per axis to index and 56 per rank/axis
     * visit in its product. Full dense storage and the final row-major
     * crop scan are charged separately. */
    const size_t sample = points * (48 * n + rank * (56 * n + 32) + 32);
    const size_t crop = explicit ? f->entries * (64 * n + 32) : 0;
    return (CpWorkLimit){sample + crop + dense + f->entries * sizeof(int64_t) + 256,
                         field_tile_cap_resident(f) + dense + FIELD_TILE_CAP_VALUES * sizeof(int64_t) + 256};
}

static MeshApiStatus field_tile_cap_reference_at_limit(const FieldTileCapFixture *f, bool explicit,
                                                        CpWorkLimit need, CpWorkLimit cap)
{
    if (cap.work < need.work || cap.bytes < need.bytes) return MESH_BUDGET;
    int64_t output[FIELD_TILE_CAP_VALUES];
    if (explicit) field_tile_cap_dense(f, output);
    else field_tile_cap_selected(f, output);
    if (memcmp(output, f->expected, f->entries * sizeof *output)) exit(2);
    sink = output[0];
    return MESH_OK;
}

static MeshPolicy field_tile_cap_policy(void)
{
    MeshPolicy policy = mesh_policy_default();
    policy.compact_only = false;
    policy.allow_dense = true;
    return policy;
}

static MeshApiStatus field_tile_cap_import(MeshContext *ctx, const FieldTileCapFixture *f, MeshValue **out)
{
    const FieldExtraction *field = &f->field;
    const MeshCpInput input = {MESH_DOMAIN_Q, field->ids, field->dimensions, field->axes, (size_t)field->ranks[1],
                               f->source.entries, f->coefficients};
    return mesh_value_import(ctx, "function.cp@1", &input, sizeof input, out);
}

static MeshApiStatus field_tile_cap_context(const FieldTileCapFixture *f, CpWorkLimit cap, MeshContext **ctx)
{
    MeshConfig config = mesh_config_default();
    config.budget.work_units = cap.work;
    config.budget.live_bytes = cap.bytes;
    config.budget.resident_bytes = field_tile_cap_resident(f);
    /* This comparison varies work and live bytes. The public API counts
     * materialization of the typed tile and eventual export separately. */
    config.budget.output_bytes = FIELD_TILE_CAP_BYTES;
    return mesh_context_create(&config, ctx);
}

static FieldTileCapTrial field_tile_cap_mesh_at_limit(const FieldTileCapFixture *f, bool pinned, CpWorkLimit cap)
{
    MeshContext *ctx = NULL;
    MeshValue *field = NULL, *tile = NULL;
    FieldTileCapTrial run = {0};
    CpWorkTrial *trial = &run.trial;
    size_t exported = 0;
    trial->status = field_tile_cap_context(f, cap, &ctx);
    trial->stage = "context";
    if (trial->status == MESH_OK) {
        trial->stage = "import";
        const double start = now();
        trial->status = field_tile_cap_import(ctx, f, &field);
        run.times[0] = now() - start;
        trial->importing = mesh_context_usage(ctx).charged_work;
        if (trial->status != MESH_OK && field) exit(2);
    }
    if (trial->status == MESH_OK) {
        MeshValueInfo info;
        CHECK(mesh_value_describe(field, &info));
        if (info.domain != MESH_DOMAIN_Q || info.rank_upper != f->field.ranks[1]) exit(2);
        run.stored = info.stored_bytes;
        run.bits = info.coefficient_bits_upper;
        const MeshPolicy policy = field_tile_cap_policy();
        const MeshValue *operands[] = {field};
        MeshValue *value = field;
        const MeshAccounting before = mesh_context_usage(ctx);
        trial->stage = "tile";
        const double start = now();
        trial->status = pinned ? mesh_call_specialist(ctx, field_tile_cap_pin, &f->request, operands, 1, &policy, &value)
                               : mesh_call(ctx, &f->request, operands, 1, &policy, &value);
        run.times[1] = now() - start;
        const MeshAccounting after = mesh_context_usage(ctx);
        trial->summing = after.charged_work - before.charged_work;
        if (trial->status == MESH_OK) {
            tile = value;
            run.materialized = after.emitted_bytes - before.emitted_bytes;
            if (!run.materialized) exit(2);
        } else if (value != field || after.live_bytes != before.live_bytes || after.emitted_bytes != before.emitted_bytes) {
            exit(2);
        }
    }
    if (trial->status == MESH_OK) {
        MeshValueInfo info;
        CHECK(mesh_value_describe(tile, &info));
        if (info.domain != MESH_DOMAIN_Q || info.guarantee != MESH_PRECISION_EXACT ||
            !info.logical_axis_count_known || info.logical_axis_count != f->entries) exit(2);
        for (size_t i = 0; i < f->entries; ++i) {
            MeshAxisGroup axis;
            CHECK(mesh_value_axis_group(tile, "domain", i, &axis));
            if (axis.id_base != i || axis.count != 1 || axis.arity != 1) exit(2);
        }
        MeshBlob output = {0};
        const size_t before = mesh_context_usage(ctx).charged_work;
        trial->stage = "export";
        const double start = now();
        trial->status = mesh_value_export(ctx, tile, "array/row-major-i64", NULL, 0, &output);
        run.times[2] = now() - start;
        trial->decoding = mesh_context_usage(ctx).charged_work - before;
        if (trial->status == MESH_OK) {
            if (output.size != f->entries * sizeof *f->expected || memcmp(output.data, f->expected, output.size)) exit(2);
            exported = output.size;
            trial->stage = "complete";
            mesh_blob_release(ctx, &output);
        } else if (output.data || output.size || output._owned) {
            exit(2);
        }
    }
    if (trial->status != MESH_BUDGET) CHECK(trial->status);
    if (ctx) {
        const MeshAccounting used = mesh_context_usage(ctx);
        trial->work = used.charged_work;
        trial->peak = used.peak_bytes;
        if (strcmp(used.work_model, "mesh.work.v1") || used.charged_work > cap.work || used.peak_bytes > cap.bytes ||
            used.emitted_bytes != run.materialized + exported) exit(2);
        mesh_value_release(tile);
        mesh_value_release(field);
        CHECK(mesh_context_destroy(ctx));
    }
    return run;
}

static size_t field_tile_cap_minimum(const FieldTileCapFixture *f, bool pinned, CpWorkLimit cap, bool bytes)
{
    size_t *limit = bytes ? &cap.bytes : &cap.work, lo = 0, hi = *limit;
    const FieldTileCapTrial trial = field_tile_cap_mesh_at_limit(f, pinned, cap);
    if (trial.trial.status != MESH_OK)
        fprintf(stderr, "S49 tile cap rejected axes=%zu entries=%zu at %s (%zu units)\n",
                f->field.axes, f->entries, trial.trial.stage, trial.trial.work);
    CHECK(trial.trial.status);
    while (hi - lo > 1) {
        *limit = lo + (hi - lo) / 2;
        if (field_tile_cap_mesh_at_limit(f, pinned, cap).trial.status == MESH_OK) hi = *limit;
        else lo = *limit;
    }
    return hi;
}

static void field_tile_cap_explain(const FieldTileCapFixture *f, CpWorkLimit cap)
{
    MeshContext *ctx = NULL;
    MeshValue *source = NULL;
    MeshGraph *graph = NULL;
    MeshPlan *plan = NULL;
    MeshNodeId slot, output;
    CHECK(field_tile_cap_context(f, cap, &ctx));
    CHECK(field_tile_cap_import(ctx, f, &source));
    const MeshValue *operands[] = {source};
    const MeshPolicy policy = field_tile_cap_policy();
    CHECK(mesh_graph_create(ctx, &graph));
    CHECK(mesh_graph_input(graph, 0, &slot));
    CHECK(mesh_graph_add(graph, &f->request, &slot, 1, &output));
    CHECK(mesh_graph_set_outputs(graph, &output, 1));
    CHECK(mesh_plan_compile(ctx, graph, operands, 1, &policy, &plan));
    MeshBlob explanation = {0};
    CHECK(mesh_plan_explain(ctx, plan, &explanation));
    if (strstr(explanation.data, "implementation=S49.field.cp.tile.v1")) {
        printf("route=%s\n", field_tile_cap_pin);
    } else {
        if (!strstr(explanation.data, "implementation=S49.field.tt.tile.v1") ||
            !strstr(explanation.data, "conversion=B05.cp_to_tt.v1")) exit(2);
        printf("route=S49.field.tt.tile.v1 conversion=B05.cp_to_tt.v1\n");
    }
    mesh_blob_release(ctx, &explanation);
    mesh_plan_release(plan);
    mesh_graph_release(graph);
    mesh_value_release(source);
    CHECK(mesh_context_destroy(ctx));
}

static void field_tile_cap_adjacent(const char *label, const FieldTileCapFixture *f, CpWorkLimit cap,
                                     CpWorkLimit selected, CpWorkLimit dense, bool bytes)
{
    if (bytes) --cap.bytes;
    else --cap.work;
    const bool fixed = !bytes && bench_fixed_limits(&cap.work, &cap.bytes);
    const FieldTileCapTrial direct = field_tile_cap_mesh_at_limit(f, true, cap),
                            routed = field_tile_cap_mesh_at_limit(f, false, cap);
    const MeshApiStatus a = field_tile_cap_reference_at_limit(f, false, selected, cap),
                        b = field_tile_cap_reference_at_limit(f, true, dense, cap);
    if (fixed) bench_finish_probe();
    if (!fixed && direct.trial.status == MESH_OK && routed.trial.status == MESH_OK && a == MESH_OK && b == MESH_OK) exit(2);
    printf("work_caps_field_tile_adjacent %s limit=%s work_cap=%zu byte_cap=%zu"
           " selected=%s explicit=%s direct=%s routed=%s direct_stage=%s routed_stage=%s"
           " direct_materialized=%zu routed_materialized=%zu\n",
           label, bytes ? "bytes" : "work", cap.work, cap.bytes, cp_cap_status(a), cp_cap_status(b),
           cp_cap_status(direct.trial.status), cp_cap_status(routed.trial.status), direct.trial.stage,
           routed.trial.stage, direct.materialized, routed.materialized);
}

static void field_tile_cap_case(size_t axes, const uint64_t *shape, const uint64_t *tile, size_t rank,
                                unsigned width, uint32_t seed)
{
    const double start = now();
    FieldTileCapFixture f;
    field_tile_cap_fixture(&f, axes, shape, tile, rank, width, seed);
    const double construction = now() - start;
    field_tile_cap_outer_product(&f);
    uint64_t checksum = 0;
    for (size_t i = 0; i < f.entries; ++i) checksum = 31 * checksum + (uint64_t)f.expected[i];
    const CpWorkLimit selected = field_tile_cap_reference_limit(&f, false), dense = field_tile_cap_reference_limit(&f, true);
    const CpWorkLimit search = {UINT32_MAX, FIELD_TILE_CAP_BYTES};
    const size_t pin_work = field_tile_cap_minimum(&f, true, search, false),
                 auto_work = field_tile_cap_minimum(&f, false, search, false);
    const size_t work = cp_cap_max(cp_cap_max(pin_work, auto_work), cp_cap_max(selected.work, dense.work));
    const CpWorkLimit search_bytes = {work, search.bytes};
    const size_t pin_bytes = field_tile_cap_minimum(&f, true, search_bytes, true),
                 auto_bytes = field_tile_cap_minimum(&f, false, search_bytes, true);
    const CpWorkLimit cap = {work, cp_cap_max(cp_cap_max(pin_bytes, auto_bytes), cp_cap_max(selected.bytes, dense.bytes))};
    field_tile_cap_explain(&f, search);
    FieldTileCapTrial paths[2];
    BenchSeries baseline[2] = {0}, times[2][3] = {0};
    MeshApiStatus status[2];
    MEASURE_SET(true,
        MEASURE(baseline[0], status[0], field_tile_cap_reference_at_limit(&f, false, selected, cap)),
        MEASURE(baseline[1], status[1], field_tile_cap_reference_at_limit(&f, true, dense, cap)),
        MEASURE_PHASES(NULL, times[0], 3, paths[0], paths[0].trial.status, field_tile_cap_mesh_at_limit(&f, true, cap),
                       paths[0].times[0], paths[0].times[1], paths[0].times[2]),
        MEASURE_PHASES(NULL, times[1], 3, paths[1], paths[1].trial.status, field_tile_cap_mesh_at_limit(&f, false, cap),
                       paths[1].times[0], paths[1].times[1], paths[1].times[2]));
    CHECK(status[0]);
    CHECK(status[1]);
    CHECK(paths[0].trial.status);
    CHECK(paths[1].trial.status);
    char label[176];
    snprintf(label, sizeof label, "axes=%zu rank=%zu bits=%zu seed=%" PRIu32 " logical=%" PRIu64 " tile=%zu",
             axes, rank, paths[0].bits, seed, f.field.logical_cells, f.entries);
    printf("work_caps_field_tile %s model=mesh.work.v1 work_cap=%zu byte_cap=%zu output=%zu_i64:%zu checksum=%" PRIu64
           " selected=ok explicit=ok direct=ok routed=ok input_bytes=%zu stored_bytes=%zu construction_us=%.3f"
           " selected_upper_work=%zu explicit_upper_work=%zu selected_upper_bytes=%zu explicit_upper_bytes=%zu"
           " direct_min_work=%zu routed_min_work=%zu direct_min_bytes=%zu routed_min_bytes=%zu",
           label, cap.work, cap.bytes, f.entries, f.entries * sizeof *f.expected, checksum, field_tile_cap_resident(&f),
           paths[0].stored, construction * 1e6, selected.work, dense.work, selected.bytes, dense.bytes,
           pin_work, auto_work, pin_bytes, auto_bytes);
    report_series("selected", &baseline[0]);
    report_series("explicit", &baseline[1]);
    const char *names[] = {"direct", "routed"}, *stages[] = {"import", "tile", "export"};
    for (size_t path = 0; path < 2; ++path) {
        const CpWorkTrial *trial = &paths[path].trial;
        printf(" %s_work=%zu %s_peak_bytes=%zu %s_import_work=%zu %s_tile_work=%zu %s_export_work=%zu %s_materialized=%zu",
               names[path], trial->work, names[path], trial->peak, names[path], trial->importing,
               names[path], trial->summing, names[path], trial->decoding, names[path], paths[path].materialized);
        for (size_t stage = 0; stage < 3; ++stage) {
            char metric[32];
            snprintf(metric, sizeof metric, "%s_%s", names[path], stages[stage]);
            report_series(metric, &times[path][stage]);
        }
    }
    putchar('\n');
    bench_timing_next_row();
    field_tile_cap_adjacent(label, &f, cap, selected, dense, false);
    field_tile_cap_adjacent(label, &f, cap, selected, dense, true);
    release_matrix_input(f.source);
}

static void run_field_tile_work_cap_comparisons(void)
{
    const uint64_t dims[][FIELD_TILE_CAP_AXES] = {{3, 4}, {4, 5, 6}, {3, 4, 4, 5}};
    const uint64_t tiles[][FIELD_TILE_CAP_AXES] = {{2, 2}, {2, 3, 2}, {2, 2, 2, 2}};
    for (uint32_t seed = 1; seed <= seed_count; ++seed)
        for (size_t i = 0; i < sizeof dims / sizeof *dims; ++i)
            field_tile_cap_case(i + 2, dims[i], tiles[i], i + 1, (unsigned)i + 2, seed);
}
