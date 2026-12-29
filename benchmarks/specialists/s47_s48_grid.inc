typedef struct {
    const FieldFixture *fixture;
    const MeshGridKernelInput *kernel;
    const MeshCpInput *field;
    FieldOperation operation;
    int64_t expected;
    size_t resident;
} GridSampleWorkCase;

static RecurrenceWorkCap grid_sample_reference_cap(const GridSampleWorkCase *test, bool explicit)
{
    const FieldFixture *f = test->fixture;
    const bool stencil = test->operation == STENCIL_CP_POINT;
    size_t choices = f->axes * f->taps;
    if (!stencil) {
        choices = 1;
        for (size_t i = 0; i < f->axes; ++i) choices *= f->taps;
    }
    /* The dense path writes all grid entries before the stencil or
     * tap-product traversal. The local path visits only the factor samples.
     * Allow storage for checked indices, arithmetic and both output endpoints. */
    const size_t dense = explicit ? f->points * sizeof(int64_t) : 0;
    const size_t work = explicit ? dense + 96 * f->axes * (f->points * f->rank + choices)
                                 : 96 * f->rank * f->axes * (f->taps + f->axes);
    return (RecurrenceWorkCap){256 + work + sizeof(MeshInterval),
        test->resident + dense + sizeof(FieldScalar) + sizeof(MeshInterval)};
}

static MeshApiStatus grid_sample_reference_at_cap(const GridSampleWorkCase *test, bool explicit,
                                                   RecurrenceWorkCap cap)
{
    const RecurrenceWorkCap needed = grid_sample_reference_cap(test, explicit);
    if (cap.work < needed.work || cap.bytes < needed.bytes) return MESH_BUDGET;
    FieldScalar value;
    if (explicit) {
        int64_t *dense = malloc(test->fixture->points * sizeof *dense);
        if (!dense) exit(1);
        field_build_dense(test->fixture, test->operation, dense);
        value = field_dense_result(test->fixture, test->operation, dense);
        free(dense);
    } else {
        value = field_structured(test->fixture, test->operation);
    }
    const MeshInterval output = {(double)value.numerator, (double)value.numerator};
    if (value.numerator != test->expected || value.denominator != 1 ||
        output.lower != (double)test->expected || output.upper != (double)test->expected) exit(2);
    return MESH_OK;
}

static RecurrenceWorkTrial grid_sample_mesh_at_cap(const GridSampleWorkCase *test, bool pinned,
                                                   RecurrenceWorkCap cap, size_t emission)
{
    const FieldFixture *f = test->fixture;
    const bool stencil = test->operation == STENCIL_CP_POINT;
    const FieldBenchmarkRoute *route = &field_benchmark_routes[test->operation];
    MeshConfig config = mesh_config_default();
    config.budget.work_units = cap.work;
    config.budget.live_bytes = cap.bytes;
    config.budget.resident_bytes = test->resident;
    config.budget.output_bytes = emission;
    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_ENCLOSED;
    MeshPolicy observation_policy = policy;
    observation_policy.use_abs_tolerance = true;
    observation_policy.abs_tolerance = 1e-4;
    MeshContext *ctx = NULL;
    MeshValue *kernel = NULL, *field = NULL, *transformed = NULL, *sample = NULL;
    RecurrenceWorkTrial trial = {.status = mesh_context_create(&config, &ctx), .stage = "context"};
    if (trial.status == MESH_OK) {
        trial.stage = "kernel";
        trial.status = mesh_value_import(ctx, stencil ? "linear.grid_stencil@1" : "signal.separable_kernel@1",
                                         test->kernel, sizeof *test->kernel, &kernel);
        if (trial.status != MESH_OK && kernel) exit(2);
    }
    if (trial.status == MESH_OK) {
        trial.stage = "field";
        trial.status = mesh_value_import(ctx, "function.cp@1", test->field, sizeof *test->field, &field);
        if (trial.status != MESH_OK && field) exit(2);
    }
    if (ctx) trial.importing = mesh_context_usage(ctx).charged_work;
    if (trial.status == MESH_OK) {
        const MeshValue *args[] = {kernel, field};
        trial.stage = "apply";
        trial.status = pinned ? mesh_call_specialist(ctx, route->main_pin, &route->main, args, 2, &policy, &transformed)
                              : mesh_call(ctx, &route->main, args, 2, &policy, &transformed);
        if (trial.status != MESH_OK && transformed) exit(2);
    }
    mesh_value_release(field);
    mesh_value_release(kernel);
    if (trial.status == MESH_OK) {
        const MeshValue *args[] = {transformed};
        const MeshAttr point = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {f->at, f->axes}};
        const MeshRequest at = {route->observer.operation_id, &point, 1};
        trial.stage = "sample";
        trial.status = pinned ? mesh_call_specialist(ctx, route->observer_pin, &at, args, 1, &observation_policy, &sample)
                              : mesh_call(ctx, &at, args, 1, &observation_policy, &sample);
        if (trial.status != MESH_OK && sample) exit(2);
    }
    mesh_value_release(transformed);
    if (ctx) trial.evaluating = mesh_context_usage(ctx).charged_work - trial.importing;
    if (trial.status == MESH_OK) {
        const size_t before = mesh_context_usage(ctx).charged_work;
        MeshInterval output = {2, 3};
        trial.stage = "decode";
        trial.status = mesh_value_get_interval(ctx, sample, &output);
        trial.exporting = mesh_context_usage(ctx).charged_work - before;
        if (trial.status == MESH_OK) {
            const double expected = (double)test->expected;
            if (!isfinite(output.lower) || !isfinite(output.upper) || output.lower > expected || output.upper < expected ||
                output.upper - output.lower > observation_policy.abs_tolerance) exit(2);
            trial.stage = "complete";
        } else if (output.lower != 2 || output.upper != 3) {
            exit(2);
        }
    }
    if (trial.status != MESH_OK && trial.status != MESH_BUDGET && ctx)
        fprintf(stderr, "%s %s: %s\n", route->main_pin, trial.stage, mesh_context_diagnostic(ctx).message);
    if (trial.status != MESH_BUDGET) CHECK(trial.status);
    if (ctx) {
        const MeshAccounting usage = mesh_context_usage(ctx);
        trial.work = usage.charged_work;
        trial.peak = usage.peak_bytes;
        if (strcmp(usage.work_model, "mesh.work.v1") || usage.emitted_bytes != (trial.status == MESH_OK ? sizeof(MeshInterval) : 0) ||
            trial.work > cap.work || trial.peak > cap.bytes) exit(2);
        mesh_value_release(sample);
        CHECK(mesh_context_destroy(ctx));
    }
    return trial;
}

static size_t grid_sample_mesh_minimum(const GridSampleWorkCase *test, bool pinned, RecurrenceWorkCap cap, bool bytes)
{
    size_t *limit = bytes ? &cap.bytes : &cap.work, lo = 0, hi = *limit;
    const RecurrenceWorkTrial full = grid_sample_mesh_at_cap(test, pinned, cap, sizeof(MeshInterval));
    if (full.status != MESH_OK)
        fprintf(stderr, "%s points=%zu rank=%zu failed %s at %zu work/%zu bytes\n",
                field_benchmark_routes[test->operation].main_pin, test->fixture->points, test->fixture->rank,
                full.stage, cap.work, cap.bytes);
    CHECK(full.status);
    while (hi - lo > 1) {
        *limit = lo + (hi - lo) / 2;
        if (grid_sample_mesh_at_cap(test, pinned, cap, sizeof(MeshInterval)).status == MESH_OK) hi = *limit;
        else lo = *limit;
    }
    return hi;
}

static void grid_sample_compare_caps(const GridSampleWorkCase *test, unsigned width, uint32_t seed)
{
    const RecurrenceWorkCap local = grid_sample_reference_cap(test, false), explicit = grid_sample_reference_cap(test, true);
    const RecurrenceWorkCap search = {UINT32_MAX, 4 * 1024 * 1024};
    const size_t reference_work = recurrence_cap_max(local.work, explicit.work);
    const size_t roomy_work = recurrence_cap_max(reference_work,
        recurrence_cap_max(grid_sample_mesh_minimum(test, true, search, false), grid_sample_mesh_minimum(test, false, search, false)));
    const RecurrenceWorkCap fixed = {roomy_work, search.bytes};
    const size_t bytes = recurrence_cap_max(recurrence_cap_max(local.bytes, explicit.bytes),
        recurrence_cap_max(grid_sample_mesh_minimum(test, true, fixed, true), grid_sample_mesh_minimum(test, false, fixed, true)));
    const RecurrenceWorkCap bounded = {roomy_work, bytes};
    const size_t work = recurrence_cap_max(reference_work,
        recurrence_cap_max(grid_sample_mesh_minimum(test, true, bounded, false),
                           grid_sample_mesh_minimum(test, false, bounded, false)));
    const FieldFixture *f = test->fixture;
    for (size_t edge = 0; edge < 4; ++edge) {
        RecurrenceWorkCap cap = {work - (edge == 1), bytes - (edge == 2)};
        const bool fixed_probe = edge == 1 && bench_fixed_limits(&cap.work, &cap.bytes);
        const size_t emission = sizeof(MeshInterval) - (edge == 3);
        BenchTimes samples = {0};
        RecurrenceWorkTrial direct = {.status = MESH_INTERNAL};
        RecurrenceWorkTrial routed = {.status = MESH_INTERNAL};
        MeshApiStatus a = MESH_INTERNAL;
        MeshApiStatus b = MESH_INTERNAL;
        MEASURE_SET(edge == 0,
            MEASURE_TRIAL(samples.direct, direct, grid_sample_mesh_at_cap(test, true, cap, emission)),
            MEASURE_TRIAL(samples.routed, routed, grid_sample_mesh_at_cap(test, false, cap, emission)),
            MEASURE(samples.structured, a, edge == 3 ? MESH_BUDGET : grid_sample_reference_at_cap(test, false, cap)),
            MEASURE(samples.explicit_job, b, edge == 3 ? MESH_BUDGET : grid_sample_reference_at_cap(test, true, cap)));
        const bool all = direct.status == MESH_OK && routed.status == MESH_OK && a == MESH_OK && b == MESH_OK;
        if (fixed_probe) bench_finish_probe();
        if ((!fixed_probe && all != (edge == 0)) || (edge == 3 && (direct.status != MESH_BUDGET || routed.status != MESH_BUDGET))) exit(2);
        print_times(&samples, edge == 0);
        printf("work_caps_grid_sample%s implementation=%s model=mesh.work.v1 shape=%zux%zux%zu cells=%zu rank=%zu taps=%zu"
               " boundary=%s width=%u seed=%" PRIu32 " output=interval:%zu expected=%" PRId64 " limit=%s work_cap=%zu byte_cap=%zu"
               " local=%s explicit=%s direct=%s routed=%s local_upper_work=%zu explicit_upper_work=%zu"
               " local_upper_bytes=%zu explicit_upper_bytes=%zu direct_stage=%s routed_stage=%s"
               " direct_import_work=%zu direct_job_work=%zu direct_decode_work=%zu routed_import_work=%zu routed_job_work=%zu"
               " routed_decode_work=%zu direct_peak=%zu routed_peak=%zu\n",
               edge ? "_adjacent" : "", field_benchmark_routes[test->operation].main_pin, f->length[0], f->length[1],
               f->axes == 3 ? f->length[2] : 1, f->points, f->rank, f->taps,
               f->boundary == MESH_BOUNDARY_PERIODIC ? "periodic" : "zero", width, seed, emission, test->expected,
               edge == 1 ? "work" : edge == 2 ? "bytes" : edge == 3 ? "output" : "common", cap.work, cap.bytes,
               recurrence_cap_status(a), recurrence_cap_status(b), recurrence_cap_status(direct.status),
               recurrence_cap_status(routed.status), local.work, explicit.work, local.bytes, explicit.bytes,
               direct.stage, routed.stage, direct.importing, direct.evaluating, direct.exporting, routed.importing,
               routed.evaluating, routed.exporting, direct.peak, routed.peak);
        if (!edge) bench_timing_next_row();
    }
}

static int64_t grid_sample_oracle(const FieldFixture *f, bool stencil)
{
    /* Build the requested dense operator row by asking which source
     * coordinates can reach the output. This reverses the indexed baseline's
     * offset calculation and merges duplicate or wrapped taps by addition. */
    int64_t result = 0;
    for (size_t input = 0; input < f->points; ++input) {
        int64_t weight = stencil ? 0 : 1, value = 0;
        size_t coordinates[FIELD_AXES], differences = 0;
        for (size_t axis = 0; axis < f->axes; ++axis) {
            coordinates[axis] = input / f->stride[axis] % f->length[axis];
            differences += coordinates[axis] != f->at[axis];
        }
        for (size_t axis = 0; axis < f->axes; ++axis) {
            int64_t along = 0;
            int64_t difference = (int64_t)coordinates[axis] - (int64_t)f->at[axis];
            if (!stencil) difference = -difference;
            for (size_t tap = 0; tap < f->taps; ++tap) {
                const int64_t gap = difference - f->offset[axis][tap];
                if (gap == 0 || (f->boundary == MESH_BOUNDARY_PERIODIC && gap % (int64_t)f->length[axis] == 0))
                    along += f->weight[axis][tap];
            }
            if (stencil) {
                if (differences == (size_t)(coordinates[axis] != f->at[axis])) weight += along;
            } else {
                weight *= along;
            }
        }
        for (size_t term = 0; term < f->rank; ++term) {
            int64_t product = 1;
            for (size_t axis = 0; axis < f->axes; ++axis)
                product *= f->factors[term * f->local + f->start[axis] + coordinates[axis]];
            value += product;
        }
        result += weight * value;
    }
    return result;
}

static void grid_sample_work_cap_case(size_t side, size_t axes, size_t rank, size_t taps,
                                      unsigned width, MeshGridBoundary boundary, uint32_t seed)
{
    FieldFixture fixture;
    field_fixture(&fixture, side, axes, rank, taps, width, seed, boundary);
    const size_t count = rank * fixture.local;
    MeshNumberInput *coefficients = malloc(count * sizeof *coefficients);
    uint32_t *limbs = malloc(count * sizeof *limbs);
    if (!coefficients || !limbs) exit(1);
    for (size_t i = 0; i < count; ++i)
        coefficients[i] = field_encode_number(MESH_DOMAIN_INTERVAL, fixture.factors[i], &limbs[i]);
    MeshGridKernelAxis descriptors[FIELD_AXES];
    MeshNumberInput weights[FIELD_AXES][FIELD_TAPS];
    uint32_t magnitudes[FIELD_AXES][FIELD_TAPS], one[FIELD_AXES];
    for (size_t a = 0; a < axes; ++a) {
        for (size_t i = 0; i < taps; ++i)
            weights[a][i] = field_encode_number(MESH_DOMAIN_INTERVAL, fixture.weight[a][i], &magnitudes[a][i]);
        descriptors[a] = (MeshGridKernelAxis){fixture.ids[a], fixture.dims[a], taps, fixture.offset[a], weights[a],
            field_encode_number(MESH_DOMAIN_INTERVAL, 1, &one[a])};
    }
    const MeshGridKernelInput kernel = {MESH_DOMAIN_INTERVAL, boundary, axes, descriptors};
    const MeshCpInput field = {MESH_DOMAIN_INTERVAL, fixture.ids, fixture.dims, axes, rank, coefficients, count};
    const size_t resident = sizeof fixture + sizeof kernel + sizeof field + sizeof descriptors + sizeof weights +
        sizeof magnitudes + sizeof one + count * (sizeof *coefficients + sizeof *limbs + sizeof *fixture.factors);
    const GridSampleWorkCase cases[] = {
        {&fixture, &kernel, &field, STENCIL_CP_POINT, grid_sample_oracle(&fixture, true), resident},
        {&fixture, &kernel, &field, FILTER_CP_POINT, grid_sample_oracle(&fixture, false), resident},
    };
    grid_sample_compare_caps(&cases[variant], width, seed);
    free(limbs);
    free(coefficients);
    free(fixture.factors);
}

static void run_grid_sample_work_cap_comparisons(void)
{
    for (uint32_t seed = 1; seed <= seed_count; ++seed) {
        grid_sample_work_cap_case(3, 2, 1, 2, 3, MESH_BOUNDARY_ZERO, seed);
        grid_sample_work_cap_case(7, 2, 2, 3, 6, MESH_BOUNDARY_PERIODIC, seed);
        grid_sample_work_cap_case(13, 3, 3, 5, 8, MESH_BOUNDARY_PERIODIC, seed);
    }
}
