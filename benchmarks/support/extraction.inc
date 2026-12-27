enum {
    EXTRACTION_BYTES = 8 * 1024 * 1024,
    EXTRACTION_AXES = 48,
    EXTRACTION_RANK = 4,
    EXTRACTION_POINTS = 6,
};

typedef struct {
    size_t axes, cells_per_axis;
    uint64_t dimensions[EXTRACTION_AXES], ids[EXTRACTION_AXES], ranks[EXTRACTION_AXES + 1];
    size_t offsets[EXTRACTION_AXES + 1];
    uint64_t points[EXTRACTION_AXES * EXTRACTION_POINTS];
    uint64_t logical_cells;
    const int64_t *coefficients;
    bool train, projection;
} FieldExtraction;

static int64_t extract_cp_point(const FieldExtraction *f, const uint64_t *point)
{
    int64_t total = 0;
    for (size_t r = 0; r < f->ranks[1]; ++r) {
        const int64_t *row = f->coefficients + r * f->cells_per_axis;
        int64_t product = 1;
        for (size_t a = 0; a < f->axes; ++a)
            product *= row[f->offsets[a] + point[a]];
        total += product;
    }
    return total;
}

static int64_t extract_tt_point(const FieldExtraction *f, const uint64_t *point, const int64_t *axis_sums)
{
    int64_t carry[EXTRACTION_RANK] = {1};
    for (size_t a = 0; a < f->axes; ++a) {
        const size_t left = f->ranks[a], right = f->ranks[a + 1], dim = f->dimensions[a];
        const int64_t *core = f->coefficients + f->offsets[a];
        int64_t next[EXTRACTION_RANK] = {0};
        for (size_t i = 0; i < left; ++i)
            for (size_t j = 0; j < right; ++j) {
                const int64_t coefficient = axis_sums && a && a + 1 < f->axes
                    ? axis_sums[(a * EXTRACTION_RANK + i) * EXTRACTION_RANK + j]
                    : core[(i * dim + point[a]) * right + j];
                next[j] += carry[i] * coefficient;
            }
        memcpy(carry, next, right * sizeof *carry);
    }
    return carry[0];
}

static void extract_conventional(const void *input, void *result)
{
    const FieldExtraction *f = input;
    int64_t *out = result;
    if (!f->projection) {
        for (size_t p = 0; p < EXTRACTION_POINTS; ++p) {
            const uint64_t *point = f->points + p * f->axes;
            out[p] = f->train ? extract_tt_point(f, point, NULL) : extract_cp_point(f, point);
        }
        return;
    }
    if (!f->train) {
        for (size_t p = 0; p < 4; ++p) out[p] = 0;
        for (size_t r = 0; r < f->ranks[1]; ++r) {
            const int64_t *row = f->coefficients + r * f->cells_per_axis;
            int64_t scale = 1;
            for (size_t a = 1; a + 1 < f->axes; ++a) {
                int64_t local = 0;
                for (size_t x = 0; x < f->dimensions[a]; ++x) local += row[f->offsets[a] + x];
                scale *= local;
            }
            const int64_t *tail = row + f->offsets[f->axes - 1];
            for (size_t p = 0; p < 4; ++p)
                out[p] += row[p / 2] * scale * tail[1 + p % 2];
        }
        return;
    }
    int64_t sums[EXTRACTION_AXES * EXTRACTION_RANK * EXTRACTION_RANK];
    uint64_t point[EXTRACTION_AXES] = {0};
    for (size_t a = 1; a + 1 < f->axes; ++a) {
        const size_t left = f->ranks[a], right = f->ranks[a + 1], dim = f->dimensions[a];
        const int64_t *core = f->coefficients + f->offsets[a];
        for (size_t i = 0; i < left; ++i)
            for (size_t j = 0; j < right; ++j) {
                int64_t local = 0;
                for (size_t x = 0; x < dim; ++x) local += core[(i * dim + x) * right + j];
                sums[(a * EXTRACTION_RANK + i) * EXTRACTION_RANK + j] = local;
            }
    }
    for (size_t p = 0; p < 4; ++p) {
        point[0] = p / 2;
        point[f->axes - 1] = 1 + p % 2;
        out[p] = extract_tt_point(f, point, sums);
    }
}

static void extract_dense(const void *input, void *result)
{
    const FieldExtraction *f = input;
    const size_t cells = (size_t)f->logical_cells;
    int64_t *dense = malloc(cells * sizeof *dense), *out = result;
    if (!dense) exit(1);
    for (size_t j = 0; j < cells; ++j) {
        uint64_t point[EXTRACTION_AXES];
        size_t index = j;
        for (size_t a = f->axes; a-- > 0;) {
            point[a] = index % f->dimensions[a];
            index /= f->dimensions[a];
        }
        dense[j] = f->train ? extract_tt_point(f, point, NULL) : extract_cp_point(f, point);
    }
    if (f->projection) {
        for (size_t p = 0; p < 4; ++p) {
            out[p] = 0;
            const size_t first = (p / 2) * (cells / 2) + 1 + p % 2;
            for (size_t j = first; j < (p / 2 + 1) * (cells / 2); j += 3) out[p] += dense[j];
        }
    } else {
        for (size_t p = 0; p < EXTRACTION_POINTS; ++p) {
            size_t index = 0;
            for (size_t a = 0; a < f->axes; ++a)
                index = index * f->dimensions[a] + f->points[p * f->axes + a];
            out[p] = dense[index];
        }
    }
    free(dense);
}

static void extraction_coefficients(const FieldExtraction *f, MatrixInput input, size_t begin, unsigned width,
                                    uint32_t *random)
{
    const uint32_t mask = (UINT32_C(1) << width) - 1;
    for (size_t a = 0; a < f->axes; ++a) {
        const size_t dim = f->dimensions[a], right = f->ranks[a + 1], rank = f->ranks[1];
        const bool removed = a && a + 1 < f->axes;
        /* Each inner TT slice uses the same bond permutation on an axis.
         * Signed pairs sum to +/-1 without restricting selected point values. */
        const size_t rotation = (matrix_word(random) >> 16) % rank;
        for (size_t r = 0; r < rank; ++r) {
            const uint32_t word = matrix_word(random);
            const int64_t sign = word & 1 ? -1 : 1;
            const size_t turn = (word >> 7) & 1;
            for (size_t x = 0; x < dim; ++x) {
                const uint32_t magnitude = (matrix_word(random) >> 16) & mask;
                int64_t coefficient = !a ? (x == 0 && r == 0 ? ((mask + 1) / 2) : magnitude)
                                         : 1 + magnitude % 3;
                coefficient *= sign;
                if (removed)
                    coefficient = x == turn ? 2 * sign : -sign;
                size_t cell = r * f->cells_per_axis + f->offsets[a] + x;
                if (f->train) {
                    if (!a)
                        cell = f->offsets[a] + x * right + r;
                    else
                        cell = f->offsets[a] + (r * dim + x) * right + (removed ? (r + rotation) % rank : 0);
                }
                matrix_assign(input, begin + cell, coefficient);
            }
        }
    }
}

static void extraction_fusion(MeshContext *ctx, const MeshValue *field, const MeshAttr *attributes,
                              MeshPolicy policy, const char *description, const int64_t expected[4], uint64_t checksum)
{
    const MeshRequest project = {"field.project", attributes, 2};
    const MeshRequest tile = {"field.materialize_tile", attributes + 2, 2};
    const MeshValue *args[] = {field};
    MeshGraph *graph = NULL;
    MeshNodeId slot, projected, root;
    CHECK(mesh_graph_create(ctx, &graph));
    CHECK(mesh_graph_input(graph, 0, &slot));
    CHECK(mesh_graph_add(graph, &project, &slot, 1, &projected));
    CHECK(mesh_graph_add(graph, &tile, &projected, 1, &root));
    CHECK(mesh_graph_set_outputs(graph, &root, 1));

    const size_t peak_before = mesh_context_usage(ctx).peak_bytes;
    const char *const names[] = {"enabled", "disabled"};
    bool selected = false;
    double planning[2], run[2][REPS], decode[2][REPS];
    size_t work[2], plan_work[2];
    for (size_t mode = 0; mode < 2; ++mode) {
        MeshPlan *plan = NULL;
        policy.disable_fusion = mode != 0;
        size_t before = mesh_context_usage(ctx).charged_work;
        double t0 = now();
        CHECK(mesh_plan_compile(ctx, graph, args, 1, &policy, &plan));
        planning[mode] = now() - t0;
        plan_work[mode] = mesh_context_usage(ctx).charged_work - before;
        MeshBlob explanation = {0};
        CHECK(mesh_plan_explain(ctx, plan, &explanation));
        const bool f06 = strstr(explanation.data, "fusion=F06") != NULL;
        if (!mode) selected = f06;
        else if (f06) exit(2);
        printf("route_fusion_%s=%s\n", names[mode], (const char *)explanation.data);
        mesh_blob_release(ctx, &explanation);
        for (size_t rep = 0; rep < REPS; ++rep) {
            MeshValue *out = NULL;
            before = mesh_context_usage(ctx).charged_work;
            t0 = now();
            CHECK(mesh_plan_run(ctx, plan, args, 1, &out, 1));
            run[mode][rep] = now() - t0;
            work[mode] = mesh_context_usage(ctx).charged_work - before;
            MeshBlob vector = {0};
            t0 = now();
            CHECK(mesh_value_export(ctx, out, "array/row-major-i64", NULL, 0, &vector));
            decode[mode][rep] = now() - t0;
            if (vector.size != 4 * sizeof *expected || memcmp(vector.data, expected, vector.size))
                exit(2);
            mesh_blob_release(ctx, &vector);
            mesh_value_release(out);
        }
        mesh_plan_release(plan);
    }
    printf("field_f06 %s selected=%s peak_before_bytes=%zu peak_bytes=%zu cap_bytes=%u output=4_i64:%zu checksum=%" PRIu64
           " enabled_plan_us=%.3f disabled_plan_us=%.3f enabled_plan_work=%zu disabled_plan_work=%zu"
           " enabled_work=%zu disabled_work=%zu",
           description, selected ? "F06" : "unfused", peak_before, mesh_context_usage(ctx).peak_bytes,
           (unsigned)EXTRACTION_BYTES, 4 * sizeof *expected, checksum, planning[0] * 1e6, planning[1] * 1e6, plan_work[0],
           plan_work[1], work[0], work[1]);
    report("enabled", run[0]);
    report("disabled", run[1]);
    report("enabled_export", decode[0]);
    report("disabled_export", decode[1]);
    puts("");
    mesh_graph_release(graph);
}

static void extraction_case(bool train, bool projection, bool rational, size_t axes, size_t rank, unsigned width,
                            size_t components, uint32_t seed)
{
    const double started = now();
    FieldExtraction fixture = {.axes = axes, .train = train, .projection = projection,
                               .logical_cells = UINT64_C(3) << (axes - 1), .cells_per_axis = 2 * axes + 1};
    for (size_t a = 0; a <= axes; ++a) fixture.ranks[a] = a == 0 || a == axes ? 1 : rank;
    for (size_t a = 0; a < axes; ++a) {
        fixture.dimensions[a] = a + 1 == axes ? 3 : 2;
        fixture.ids[a] = 200 - 3 * a;
        fixture.offsets[a + 1] = fixture.offsets[a] + (size_t)fixture.dimensions[a] *
            (train ? fixture.ranks[a] * fixture.ranks[a + 1] : 1);
    }
    const size_t component_size = fixture.offsets[axes] * (train ? 1 : rank);
    const size_t coefficient_count = components * component_size;
    const size_t output_count = projection ? 4 : EXTRACTION_POINTS, output_bytes = output_count * sizeof(int64_t);
    MatrixInput input = matrix_input(coefficient_count);
    uint32_t random = seed;
    for (size_t c = 0; c < components; ++c)
        extraction_coefficients(&fixture, input, c * component_size, width, &random);
    fixture.coefficients = input.raw + (components - 1) * component_size;
    for (size_t a = 0; a < axes; ++a) {
        for (size_t p = 0; p < EXTRACTION_POINTS - 1; ++p)
            fixture.points[p * axes + a] = (matrix_word(&random) >> 16) % fixture.dimensions[a];
        fixture.points[(EXTRACTION_POINTS - 1) * axes + a] = fixture.points[a];
    }
    const uint64_t labels[] = {40, 77, 97, UINT64_MAX};
    const uint64_t starts[] = {0, 1}, sizes[] = {2, 2};
    const MeshAttr projection_attrs[] = {
        {.key = "component", .kind = MESH_ATTR_U64, .as.u64 = labels[components - 1]},
        {.key = "axes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {fixture.ids + 1, axes - 2}},
        {.key = "starts", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {starts, 2}},
        {.key = "sizes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {sizes, 2}},
    };
    const MeshAttr sample_attrs[] = {
        projection_attrs[0],
        {.key = "points", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {fixture.points, EXTRACTION_POINTS * axes}},
        {.key = "count", .kind = MESH_ATTR_U64, .as.u64 = EXTRACTION_POINTS},
    };
    const MeshRequest request = projection ? (MeshRequest){"field.materialize_projected_tile", projection_attrs, 4}
                                           : (MeshRequest){"field.sample_points", sample_attrs, 3};
    const double construction = now() - started;
    const size_t input_bytes = coefficient_count * (sizeof(int64_t) + sizeof(MeshNumberInput) + sizeof(uint32_t)) +
                               sizeof fixture + sizeof labels + sizeof starts + sizeof sizes +
                               sizeof sample_attrs + sizeof projection_attrs;
    const size_t structured_bytes = input_bytes + output_bytes +
        sizeof(int64_t) * (train ? EXTRACTION_AXES * EXTRACTION_RANK * EXTRACTION_RANK + EXTRACTION_RANK * 2 : 0) +
        (train ? EXTRACTION_AXES * sizeof(uint64_t) : 0);
    const uint64_t explicit_extra = fixture.logical_cells * sizeof(int64_t) + EXTRACTION_AXES * sizeof(uint64_t) +
                                    (train ? 2 * EXTRACTION_RANK * sizeof(int64_t) : 0);
    const size_t explicit_bytes = explicit_extra > SIZE_MAX - input_bytes - output_bytes ? SIZE_MAX :
                                 input_bytes + output_bytes + (size_t)explicit_extra;
    int64_t expected[EXTRACTION_POINTS];
    extract_conventional(&fixture, expected);
    uint64_t checksum = 0;
    for (size_t i = 0; i < output_count; ++i) checksum = checksum * 31 + (uint64_t)expected[i];

    MeshConfig config = mesh_config_default();
    config.budget.live_bytes = EXTRACTION_BYTES - input_bytes;
    config.budget.work_units = SIZE_MAX / 2;
    config.budget.output_bytes = 512 * 1024;
    MeshContext *ctx = NULL;
    MeshValue *components_by_label[4] = {0}, *field = NULL;
    const MeshValue *component_handles[4] = {0};
    CHECK(mesh_context_create(&config, &ctx));
    const double t0 = now();
    size_t component_bytes = 0;
    for (size_t c = 0; c < components; ++c) {
        const size_t first = c * component_size;
        const MeshCpI64Input cp_z = {fixture.ids, fixture.dimensions, axes, rank, input.raw + first, component_size};
        const MeshCpInput cp_q = {MESH_DOMAIN_Q, fixture.ids, fixture.dimensions, axes, rank,
                                 input.entries + first, component_size};
        const MeshTtI64Input tt_z = {fixture.ids, fixture.dimensions, fixture.ranks, axes,
                                    input.raw + first, component_size};
        const MeshTtInput tt_q = {MESH_DOMAIN_Q, fixture.ids, fixture.dimensions, fixture.ranks, axes,
                                 input.entries + first, component_size};
        const void *native = train ? (rational ? (const void *)&tt_q : &tt_z)
                                   : (rational ? (const void *)&cp_q : &cp_z);
        const size_t size = train ? (rational ? sizeof tt_q : sizeof tt_z)
                                  : (rational ? sizeof cp_q : sizeof cp_z);
        CHECK(mesh_value_import(ctx, train ? "function.tt@1" : "function.cp@1", native, size, &components_by_label[c]));
        component_handles[c] = components_by_label[c];
        MeshValueInfo info;
        CHECK(mesh_value_describe(component_handles[c], &info));
        component_bytes += info.stored_bytes;
    }
    const MeshStructuredVectorFieldInput wrapper = {components, labels, component_handles};
    CHECK(mesh_value_import(ctx, "field.cp_or_tt@1/vector-input", &wrapper, sizeof wrapper, &field));
    for (size_t c = 0; c < components; ++c) mesh_value_release(components_by_label[c]);
    const double import = now() - t0;
    MeshPolicy policy = mesh_policy_default();
    policy.allow_dense = true;
    policy.compact_only = false;
    const MeshValue *args[] = {field};
    char description[256];
    snprintf(description, sizeof description, "field_extract format=%s domain=%s operation=%s axes=%zu rank=%zu"
             " width=%u components=%zu seed=%u logical_cells=%" PRIu64 " component_payload_bytes=%zu",
             train ? "TT" : "CP", rational ? "Q" : "Z", projection ? "projected_tile" : "sample_points",
             axes, rank, width, components, (unsigned)seed, fixture.logical_cells, component_bytes);
    const char *skip = explicit_bytes > EXTRACTION_BYTES ? "refused_by_byte_cap" : "not_run_analytic_cost";
    const ArrayCase sample = {
        description, projection ? "S49.field.component.projected_tile.v1" : "S49.field.component.sample.v1",
        "array/row-major-i64", "i64", skip, request, &fixture, expected, output_count, output_bytes,
        input_bytes, EXTRACTION_BYTES, structured_bytes, explicit_bytes, checksum, construction, import,
        extract_conventional, explicit_bytes <= EXTRACTION_BYTES && fixture.logical_cells <= 12288 ? extract_dense : NULL,
    };
    compare_array_inputs(ctx, args, 1, &sample, &policy);
    if (projection && !rational && axes <= 20 && rank == 2 && width == 3 && components == 2)
        extraction_fusion(ctx, field, projection_attrs, policy, description + strlen("field_extract "), expected, checksum);
    mesh_value_release(field);
    CHECK(mesh_context_destroy(ctx));
    release_matrix_input(input);
}

static void benchmark_extraction(void)
{
    const size_t axes[] = {4, 8, 12, 20, 32, 48};
    const unsigned width[] = {2, 3, 5, 9};
    for (uint32_t seed = 1; seed <= 3; ++seed)
        for (size_t train = 0; train < 2; ++train)
            for (size_t projected = 0; projected < 2; ++projected) {
                for (size_t i = 0; i < sizeof axes / sizeof *axes; ++i)
                    extraction_case(train != 0, projected != 0, false, axes[i], 2, 3, 2, seed);
                for (size_t rank = 1; rank <= EXTRACTION_RANK; rank *= 2)
                    for (size_t i = 0; i < sizeof width / sizeof *width; ++i)
                        if (rank != 2 || width[i] != 3)
                            extraction_case(train != 0, projected != 0, false, 8, rank, width[i], 2, seed);
                for (size_t i = 0; i < sizeof width / sizeof *width; ++i)
                    extraction_case(train != 0, projected != 0, true, 4, 2, width[i], 2, seed);
                extraction_case(train != 0, projected != 0, false, 8, 2, 3, 4, seed);
            }
}
