enum {
    INSTANCE_DIM = 3,
    INSTANCE_MATRIX = INSTANCE_DIM * INSTANCE_DIM,
    INSTANCE_COEFF = INSTANCE_MATRIX + INSTANCE_DIM,
    INSTANCE_ENDS = 2 * INSTANCE_DIM,
    INSTANCE_SCALE = 4,
};

/* Native input is in quarter units. Transformed endpoints use sixteenth units. */
typedef struct {
    int64_t minimum[INSTANCE_COEFF], maximum[INSTANCE_COEFF];
    int64_t low[INSTANCE_DIM], high[INSTANCE_DIM];
} InstanceRecord;

typedef struct {
    InstanceRecord record;
    uint64_t repeats;
} InstanceFixture;

static void instance_merge(int64_t hull[INSTANCE_ENDS], const int64_t box[INSTANCE_ENDS])
{
    for (size_t i = 0; i < INSTANCE_DIM; ++i) {
        if (box[i] < hull[i])
            hull[i] = box[i];
        if (box[i + INSTANCE_DIM] > hull[i + INSTANCE_DIM])
            hull[i + INSTANCE_DIM] = box[i + INSTANCE_DIM];
    }
}

static void instance_group_hull(const InstanceFixture *groups, size_t count, int64_t hull[INSTANCE_ENDS])
{
    for (size_t g = 0; g < count; ++g) {
        const InstanceRecord *record = &groups[g].record;
        int64_t bounds[INSTANCE_ENDS];
        for (size_t row = 0; row < INSTANCE_DIM; ++row) {
            int64_t lo = INSTANCE_SCALE * record->minimum[INSTANCE_MATRIX + row];
            int64_t hi = INSTANCE_SCALE * record->maximum[INSTANCE_MATRIX + row];
            for (size_t col = 0; col < INSTANCE_DIM; ++col) {
                const size_t i = row * INSTANCE_DIM + col;
                const int64_t products[] = {record->minimum[i] * record->low[col],
                                            record->minimum[i] * record->high[col],
                                            record->maximum[i] * record->low[col],
                                            record->maximum[i] * record->high[col]};
                int64_t least = products[0], most = products[0];
                for (size_t p = 1; p < sizeof products / sizeof *products; ++p) {
                    if (products[p] < least)
                        least = products[p];
                    if (products[p] > most)
                        most = products[p];
                }
                lo += least;
                hi += most;
            }
            bounds[row] = lo;
            bounds[row + INSTANCE_DIM] = hi;
        }
        if (g)
            instance_merge(hull, bounds);
        else
            memcpy(hull, bounds, sizeof bounds);
    }
}

static void instance_corner_scan(const InstanceRecord *records, size_t count, int64_t hull[INSTANCE_ENDS])
{
    for (size_t i = 0; i < INSTANCE_DIM; ++i) {
        hull[i] = INT64_MAX;
        hull[i + INSTANCE_DIM] = INT64_MIN;
    }
    for (size_t i = 0; i < count; ++i) {
        const InstanceRecord *record = records + i;
        for (unsigned corner = 0; corner < (1u << INSTANCE_DIM); ++corner) {
            int64_t bounds[INSTANCE_ENDS];
            for (size_t row = 0; row < INSTANCE_DIM; ++row) {
                int64_t lo = INSTANCE_SCALE * record->minimum[INSTANCE_MATRIX + row];
                int64_t hi = INSTANCE_SCALE * record->maximum[INSTANCE_MATRIX + row];
                for (size_t col = 0; col < INSTANCE_DIM; ++col) {
                    const int64_t point = corner & (1u << col) ? record->high[col] : record->low[col];
                    const size_t k = row * INSTANCE_DIM + col;
                    lo += point * (point < 0 ? record->maximum[k] : record->minimum[k]);
                    hi += point * (point < 0 ? record->minimum[k] : record->maximum[k]);
                }
                bounds[row] = lo;
                bounds[row + INSTANCE_DIM] = hi;
            }
            instance_merge(hull, bounds);
        }
    }
}

static uint64_t instance_generate(InstanceFixture *groups, size_t count, size_t support, unsigned width,
                                  uint64_t repeats, MeshDomain domain, uint32_t seed)
{
    const bool enclosed = domain == MESH_DOMAIN_INTERVAL;
    const uint32_t scale = UINT32_C(1) << (width - 1);
    uint64_t total = 0;
    for (size_t g = 0; g < count; ++g) {
        InstanceRecord *record = &groups[g].record;
        for (size_t row = 0; row < INSTANCE_DIM; ++row) {
            for (size_t offset = 0; offset < support; ++offset) {
                const size_t col = (row + offset) % INSTANCE_DIM;
                const size_t i = row * INSTANCE_DIM + col;
                const uint32_t word = matrix_word(&seed);
                const int64_t magnitude = i == 0 ? scale : 1 + (word >> 8) % scale;
                const int64_t center = word & 128 ? magnitude : -magnitude;
                record->minimum[i] = center - (enclosed && scale > 1 ? word % 2 : 0);
                record->maximum[i] = center + (enclosed && scale > 1 ? (word >> 4) % 2 : 0);
            }
            const uint32_t word = matrix_word(&seed);
            const int64_t translation = ((int64_t)(word >> 10) % (2 * scale)) - scale;
            record->minimum[INSTANCE_MATRIX + row] = translation;
            record->maximum[INSTANCE_MATRIX + row] = translation + (enclosed && scale > 1 ? 1 : 0);
            record->low[row] = (int64_t)((word >> 8) % 15) - 10;
            record->high[row] = record->low[row] + 1 + (word >> 18) % 8;
        }
        groups[g].repeats = repeats == 1 ? 1 : repeats + g % 7;
        total += groups[g].repeats;
    }
    return total;
}

typedef struct {
    MeshAffine3Input transform;
    MeshNumberInput lo[INSTANCE_DIM], hi[INSTANCE_DIM];
    uint32_t limbs[INSTANCE_COEFF + INSTANCE_ENDS][2];
} InstanceEncoding;

static MeshValue *instance_import(MeshContext *ctx, const InstanceFixture *fixtures, size_t count,
                                  MeshDomain domain, size_t *retained_payload)
{
    const uint32_t divisor = INSTANCE_SCALE;
    MeshAffine3InstanceGroup *groups = calloc(count, sizeof *groups);
    if (!groups)
        exit(1);
    for (size_t g = 0; g < count; ++g) {
        const InstanceRecord *record = &fixtures[g].record;
        InstanceEncoding encoded;
        encoded.transform.domain = domain;
        for (size_t i = 0; i < INSTANCE_COEFF; ++i) {
            MeshNumberInput *coefficient = i < INSTANCE_MATRIX ? &encoded.transform.matrix[i]
                                                              : &encoded.transform.bias[i - INSTANCE_MATRIX];
            *coefficient = pb_number(domain, record->minimum[i], &divisor, encoded.limbs[i]);
            if (domain == MESH_DOMAIN_INTERVAL)
                coefficient->interval.upper = (double)record->maximum[i] / divisor;
        }
        for (size_t i = 0; i < INSTANCE_DIM; ++i) {
            encoded.lo[i] = pb_number(domain, record->low[i], &divisor, encoded.limbs[INSTANCE_COEFF + i]);
            encoded.hi[i] = pb_number(domain, record->high[i], &divisor, encoded.limbs[INSTANCE_COEFF + INSTANCE_DIM + i]);
        }
        const MeshBoxInput box = {domain, INSTANCE_DIM, encoded.lo, encoded.hi};
        MeshValue *a = NULL, *b = NULL;
        CHECK(mesh_value_import(ctx, "geometry.affine3@1", &encoded.transform, sizeof encoded.transform, &a));
        CHECK(mesh_value_import(ctx, "bounds.box@1", &box, sizeof box, &b));
        groups[g] = (MeshAffine3InstanceGroup){a, b, fixtures[g].repeats};
        MeshValueInfo info;
        CHECK(mesh_value_describe(a, &info));
        *retained_payload += info.stored_bytes;
        CHECK(mesh_value_describe(b, &info));
        *retained_payload += info.stored_bytes;
    }
    const MeshAffine3InstancesInput input = {count, groups};
    MeshValue *result = NULL;
    CHECK(mesh_value_import(ctx, "geometry.affine3_instances@1", &input, sizeof input, &result));
    for (size_t g = 0; g < count; ++g) {
        mesh_value_release((MeshValue *)groups[g].transform);
        mesh_value_release((MeshValue *)groups[g].box);
    }
    free(groups);
    return result;
}

static void instance_scaling_case(MeshDomain domain, size_t count, size_t support, unsigned width,
                                  uint64_t repeats, uint32_t seed)
{
    InstanceFixture *fixtures = calloc(count, sizeof *fixtures);
    if (!fixtures)
        exit(1);
    const double started = now();
    const uint64_t records = instance_generate(fixtures, count, support, width, repeats, domain, seed);
    const double construction = now() - started;
    const size_t source_bytes = count * sizeof *fixtures;
    const size_t encoded_bytes = count * sizeof(MeshAffine3InstanceGroup) + sizeof(InstanceEncoding);
    const uint64_t explicit_bytes = records * sizeof(InstanceRecord) + source_bytes + sizeof(PbEncoding) * INSTANCE_ENDS;
    const bool feasible = explicit_bytes <= PB_CASE_BYTES;

    MeshConfig config = pb_config(source_bytes, encoded_bytes);
    MeshContext *ctx = NULL;
    CHECK(mesh_context_create(&config, &ctx));
    size_t retained_payload = 0;
    double t0 = now();
    MeshValue *instances = instance_import(ctx, fixtures, count, domain, &retained_payload);
    const double imported = now() - t0;
    const size_t import_work = mesh_context_usage(ctx).charged_work;
    const MeshValue *args[] = {instances};
    static const PbOperation operation = {
        .request = {.operation_id = "geometry.instance_bounds"},
        .pin = "S44.affine3.instance_bounds.v1", .inputs = 1, .leading_inputs = 1,
    };
    const MeshPolicy policy = pb_policy(domain);
    const PbPlan compiled = pb_compile(ctx, &operation, args, &policy);
    const uint64_t divisor = INSTANCE_SCALE * INSTANCE_SCALE;
    int64_t oracle[INSTANCE_ENDS], observed[INSTANCE_ENDS];
    PbEncoding reference[INSTANCE_ENDS], decoded[INSTANCE_ENDS];
    instance_group_hull(fixtures, count, oracle);
    double conventional[REPS], explicit_build[REPS], scan[REPS], baseline_decode[REPS], explicit_decode[REPS];
    const double tolerance = 256 * DBL_EPSILON * (double)(UINT32_C(1) << width);
    double max_excess = 0;
    PbTimings timing = {0};
    for (size_t rep = 0; rep < REPS; ++rep) {
        t0 = now();
        instance_group_hull(fixtures, count, observed);
        conventional[rep] = now() - t0;
        if (memcmp(oracle, observed, sizeof oracle))
            exit(2);
        t0 = now();
        pb_box_reference(domain, observed, INSTANCE_DIM, divisor, reference);
        baseline_decode[rep] = now() - t0;

        if (feasible) {
            t0 = now();
            InstanceRecord *explicit_input = malloc((size_t)records * sizeof *explicit_input);
            if (!explicit_input)
                exit(1);
            size_t at = 0;
            for (size_t g = 0; g < count; ++g)
                for (uint64_t instance = 0; instance < fixtures[g].repeats; ++instance)
                    explicit_input[at++] = fixtures[g].record;
            explicit_build[rep] = now() - t0;
            t0 = now();
            instance_corner_scan(explicit_input, at, observed);
            scan[rep] = now() - t0;
            free(explicit_input);
            if (at != records || memcmp(oracle, observed, sizeof oracle))
                exit(2);
            t0 = now();
            pb_box_reference(domain, observed, INSTANCE_DIM, divisor, decoded);
            explicit_decode[rep] = now() - t0;
            for (size_t i = 0; i < INSTANCE_ENDS; ++i)
                if (!pb_same_reference(domain, &reference[i], &decoded[i]))
                    exit(2);
        }
        for (size_t method = 0; method < 3; ++method) {
            const MeshAccounting before = mesh_context_usage(ctx);
            t0 = now();
            MeshValue *out = pb_run(ctx, &operation, args, &policy, &compiled, method);
            timing.calls[method][rep] = now() - t0;
            timing.work[method] = mesh_context_usage(ctx).charged_work - before.charged_work;
            timing.decode[method][rep] = pb_decode_box(ctx, &policy, domain, out, true, oracle, INSTANCE_DIM, divisor,
                                                       tolerance, &max_excess);
            timing.emitted[method] = mesh_context_usage(ctx).emitted_bytes - before.emitted_bytes;
            mesh_value_release(out);
        }
    }
    const MeshAccounting usage = mesh_context_usage(ctx);
    if (usage.peak_bytes > config.budget.live_bytes)
        exit(2);
    uint64_t checksum = 0;
    for (size_t i = 0; i < INSTANCE_ENDS; ++i)
        checksum = checksum * UINT64_C(1099511628211) + (uint64_t)oracle[i];
    printf("instance_hull domain=%s groups=%zu support=%zu width=%u base_repeats=%" PRIu64 " seed=%u"
           " logical_records=%" PRIu64 " explicit_required_bytes=%" PRIu64 " cap_bytes=%u input_bytes=%zu"
           " encoded_bytes=%zu stored_bytes=%zu retained_component_bytes=%zu peak_bytes=%zu"
           " output=6_%s output_bytes=%zu emitted_bytes=%zu checksum=%" PRIu64 " max_excess=%.9g"
           " construction_us=%.3f import_us=%.3f plan_us=%.3f"
           " import_work=%zu plan_work=%zu direct_work=%zu routed_work=%zu reuse_work=%zu",
           domain == MESH_DOMAIN_Q ? "Q" : "INTERVAL", count, support, width, repeats, (unsigned)seed,
           records, explicit_bytes, (unsigned)PB_CASE_BYTES, source_bytes, encoded_bytes, compiled.stored,
           retained_payload, usage.peak_bytes, domain == MESH_DOMAIN_Q ? "canonical_rational" : "interval",
           domain == MESH_DOMAIN_Q ? timing.emitted[2] : INSTANCE_ENDS * sizeof(MeshInterval),
           timing.emitted[2], checksum, max_excess, construction * 1e6, imported * 1e6, compiled.elapsed * 1e6,
           import_work, compiled.work, timing.work[0], timing.work[1], timing.work[2]);
    report("structured", conventional);
    report("structured_decode", baseline_decode);
    if (feasible) {
        report("explicit_construction", explicit_build);
        report("enumeration", scan);
        report("enumeration_decode", explicit_decode);
    } else {
        printf(" enumeration=refused_by_byte_cap");
    }
    pb_report_calls(&timing);
    mesh_plan_release(compiled.plan);
    mesh_graph_release(compiled.graph);
    mesh_value_release(instances);
    CHECK(mesh_context_destroy(ctx));
    free(fixtures);
}

static void instance_scaling_sweep(void)
{
    const MeshDomain domains[] = {MESH_DOMAIN_Q, MESH_DOMAIN_INTERVAL};
    const size_t dimensions[] = {1, 4, 8, 32, 128};
    const uint64_t repeats[] = {1, 64, 4096, UINT64_C(1) << 40};
    const unsigned widths[] = {3, 9, 17};
    for (size_t d = 0; d < sizeof domains / sizeof *domains; ++d)
        for (uint32_t seed = 1; seed <= 3; ++seed) {
            for (size_t i = 0; i < sizeof dimensions / sizeof *dimensions; ++i)
                instance_scaling_case(domains[d], dimensions[i], 2, 9, 16, seed);
            for (size_t i = 0; i < sizeof repeats / sizeof *repeats; ++i)
                instance_scaling_case(domains[d], 8, 2, 9, repeats[i], seed);
            for (size_t support = 1; support <= INSTANCE_DIM; ++support)
                for (size_t i = 0; i < sizeof widths / sizeof *widths; ++i)
                    if (support != 2 || widths[i] != 9)
                        instance_scaling_case(domains[d], 8, support, widths[i], 16, seed);
        }
}
