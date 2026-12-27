#ifndef MESH_COMPARATIVE_AFFINE3_INCLUDED
#define MESH_COMPARATIVE_AFFINE3_INCLUDED

enum { AFFINE_DIM = 3, AFFINE_HOMOGENEOUS = 4, AFFINE_UNITS = 4, AFFINE_BATCH_MAX = 16 };
static const size_t affine_work_cap = 2000000000u;

typedef struct { int64_t lower, upper; } AffineRange;
typedef struct { AffineRange row[AFFINE_DIM][AFFINE_HOMOGENEOUS]; } AffineRows;
typedef struct { AffineRange row[AFFINE_HOMOGENEOUS][AFFINE_HOMOGENEOUS]; } AffineMatrix;
typedef struct {
    AffineRows outer, inner;
    AffineRange point[AFFINE_DIM];
} AffineFixture;

static AffineRange affine_add(AffineRange left, AffineRange right)
{
    return (AffineRange){left.lower + right.lower, left.upper + right.upper};
}

static AffineRange affine_product(AffineRange left, AffineRange right)
{
    if (left.lower == left.upper && right.lower == right.upper) {
        const int64_t product = left.lower * right.lower;
        return (AffineRange){product, product};
    }
    const int64_t products[] = {left.lower * right.lower, left.lower * right.upper,
                                left.upper * right.lower, left.upper * right.upper};
    AffineRange result = {products[0], products[0]};
    for (size_t i = 1; i < sizeof products / sizeof *products; ++i) {
        if (products[i] < result.lower) result.lower = products[i];
        if (products[i] > result.upper) result.upper = products[i];
    }
    return result;
}

static AffineRange affine_number(uint32_t *seed, unsigned width, bool anchor, bool interval)
{
    const uint32_t word = matrix_word(seed);
    const uint32_t maximum = (UINT32_C(1) << width) - 1;
    const int64_t magnitude = anchor ? maximum : 1 + (word >> 8) % maximum;
    const int64_t signed_value = word & 1 ? -magnitude : magnitude;
    const bool spread = interval && (anchor || (word & 16));
    return (AffineRange){signed_value - (spread && signed_value > 0),
                         signed_value + (spread && signed_value < 0)};
}

static void affine_fixture(AffineFixture *fixture, size_t support, unsigned width, MeshDomain domain,
                           bool composition, uint32_t *seed)
{
    const bool interval = domain == MESH_DOMAIN_INTERVAL;
    *fixture = (AffineFixture){0};
    for (size_t row = 0; row < AFFINE_DIM; ++row) {
        for (size_t k = 0; k < support; ++k) {
            const size_t col = (row + k) % AFFINE_DIM;
            fixture->outer.row[row][col] = affine_number(seed, width, row == 0 && k == 0, interval);
            if (composition) fixture->inner.row[row][col] = affine_number(seed, width, row == 0 && k == 0, interval);
        }
        fixture->outer.row[row][AFFINE_DIM] = affine_number(seed, width, false, interval && !composition);
        if (composition) {
            /* Point output bias makes origin and basis evaluations identify the
             * interval coefficients individually even though maps are opaque. */
            if (!interval) fixture->inner.row[row][AFFINE_DIM] = affine_number(seed, width, false, false);
        } else {
            fixture->point[row] = affine_number(seed, width, row == 0, interval);
        }
    }
}

static void affine_conventional(const AffineFixture *fixture, size_t support, bool composition, AffineRows *out)
{
    const size_t columns = composition ? AFFINE_HOMOGENEOUS : 1;
    const AffineRange homogeneous_one = {AFFINE_UNITS, AFFINE_UNITS};
    for (size_t row = 0; row < AFFINE_DIM; ++row) {
        for (size_t col = 0; col < columns; ++col) {
            AffineRange result = {0};
            if (!composition || col == AFFINE_DIM)
                result = affine_product(fixture->outer.row[row][AFFINE_DIM], homogeneous_one);
            for (size_t k = 0; k < support; ++k) {
                const size_t p = (row + k) % AFFINE_DIM;
                const AffineRange input = composition ? fixture->inner.row[p][col] : fixture->point[p];
                result = affine_add(result, affine_product(fixture->outer.row[row][p], input));
            }
            out->row[row][col] = result;
        }
    }
}

static void affine_explicit_build(const AffineFixture *fixture, bool composition, AffineMatrix *left,
                                  AffineRange *right)
{
    *left = (AffineMatrix){0};
    memcpy(left->row, fixture->outer.row, sizeof fixture->outer.row);
    left->row[AFFINE_DIM][AFFINE_DIM] = (AffineRange){AFFINE_UNITS, AFFINE_UNITS};
    if (composition) {
        memcpy(right, fixture->inner.row, sizeof fixture->inner.row);
        for (size_t col = 0; col < AFFINE_DIM; ++col) right[AFFINE_DIM * AFFINE_HOMOGENEOUS + col] = (AffineRange){0};
        right[AFFINE_DIM * AFFINE_HOMOGENEOUS + AFFINE_DIM] = (AffineRange){AFFINE_UNITS, AFFINE_UNITS};
    } else {
        memcpy(right, fixture->point, sizeof fixture->point);
        right[AFFINE_DIM] = (AffineRange){AFFINE_UNITS, AFFINE_UNITS};
    }
}

static void affine_explicit_scan(const AffineMatrix *left, const AffineRange *right, bool composition,
                                 AffineRows *output)
{
    const size_t columns = composition ? AFFINE_HOMOGENEOUS : 1;
    for (size_t row = 0; row < AFFINE_HOMOGENEOUS; ++row) {
        for (size_t col = 0; col < columns; ++col) {
            AffineRange result = {0};
            for (size_t k = 0; k < AFFINE_HOMOGENEOUS; ++k)
                result = affine_add(result, affine_product(left->row[row][k], right[k * columns + col]));
            if (row < AFFINE_DIM) {
                output->row[row][col] = result;
            } else {
                const int64_t expected = (!composition || col == AFFINE_DIM) ? AFFINE_UNITS * AFFINE_UNITS : 0;
                if (result.lower != expected || result.upper != expected) exit(2);
            }
        }
    }
}

static MeshNumberInput affine_input_number(MeshDomain domain, AffineRange value, uint32_t limbs[2])
{
    static const uint32_t denominator = AFFINE_UNITS;
    MeshNumberInput number = pb_number(domain, value.lower, &denominator, limbs);
    if (domain == MESH_DOMAIN_INTERVAL) number.interval.upper = (double)value.upper / denominator;
    return number;
}

static MeshValue *affine_import_transform(MeshContext *ctx, MeshDomain domain, const AffineRows *matrix)
{
    MeshAffine3Input input = {.domain = domain};
    uint32_t limbs[AFFINE_DIM][AFFINE_HOMOGENEOUS][2];
    for (size_t row = 0; row < AFFINE_DIM; ++row) {
        for (size_t col = 0; col < AFFINE_DIM; ++col)
            input.matrix[row * AFFINE_DIM + col] = affine_input_number(domain, matrix->row[row][col], limbs[row][col]);
        input.bias[row] = affine_input_number(domain, matrix->row[row][AFFINE_DIM], limbs[row][AFFINE_DIM]);
    }
    MeshValue *value = NULL;
    CHECK(mesh_value_import(ctx, "geometry.affine3@1", &input, sizeof input, &value));
    return value;
}

static MeshValue *affine_import_point(MeshContext *ctx, MeshDomain domain, const AffineRange *coords)
{
    MeshNumberInput entries[AFFINE_DIM];
    uint32_t limbs[AFFINE_DIM][2];
    for (size_t i = 0; i < AFFINE_DIM; ++i)
        entries[i] = affine_input_number(domain, coords[i], limbs[i]);
    const MeshNumericVectorInput input = {domain, AFFINE_DIM, NULL, entries};
    MeshValue *value = NULL;
    CHECK(mesh_value_import(ctx, "vector.number@1", &input, sizeof input, &value));
    return value;
}

static AffineRange affine_observation(const AffineRows *result, size_t row, size_t point, bool composition)
{
    if (!composition) return result->row[row][0];
    return point ? affine_add(result->row[row][point - 1], result->row[row][AFFINE_DIM])
                 : result->row[row][AFFINE_DIM];
}

static size_t affine_reference(const AffineRows *results, size_t count, bool composition, MeshDomain domain,
                               PbEncoding *encoded)
{
    size_t bytes = 0;
    const size_t points = composition ? AFFINE_HOMOGENEOUS : 1;
    const unsigned divisor = AFFINE_UNITS * AFFINE_UNITS;
    for (size_t i = 0, at = 0; i < count; ++i) {
        for (size_t point = 0; point < points; ++point) {
            for (size_t row = 0; row < AFFINE_DIM; ++row, ++at) {
                const AffineRange answer = affine_observation(&results[i], row, point, composition);
                if (domain == MESH_DOMAIN_Q) {
                    if (answer.lower != answer.upper) exit(2);
                    fraction_text(encoded[at].text, answer.lower, divisor);
                    bytes += strlen(encoded[at].text);
                } else {
                    encoded[at].enclosure = (MeshInterval){(double)answer.lower / divisor, (double)answer.upper / divisor};
                    bytes += sizeof(MeshInterval);
                }
            }
        }
    }
    return bytes;
}

static void affine_decode_vector(MeshContext *ctx, const MeshValue *value, const MeshPolicy *policy,
                                 MeshDomain domain, const PbEncoding *expected, double tolerance,
                                 double *max_excess)
{
    const MeshValue *inputs[] = {value};
    for (uint64_t row = 0; row < AFFINE_DIM; ++row) {
        const MeshAttr index = {.key = "index", .kind = MESH_ATTR_U64, .as.u64 = row};
        const MeshRequest entry = {"vector.entry", &index, 1};
        MeshValue *scalar = NULL;
        CHECK(mesh_call(ctx, &entry, inputs, 1, policy, &scalar));
        if (domain == MESH_DOMAIN_Q) {
            MeshBlob text = {0};
            CHECK(mesh_value_export(ctx, scalar, "text/canonical", NULL, 0, &text));
            if (text.size != strlen(expected[row].text) || memcmp(text.data, expected[row].text, text.size)) exit(2);
            mesh_blob_release(ctx, &text);
        } else {
            MeshInterval actual;
            CHECK(mesh_value_get_interval(ctx, scalar, &actual));
            const double lower = expected[row].enclosure.lower - actual.lower;
            const double upper = actual.upper - expected[row].enclosure.upper;
            if (!isfinite(lower) || !isfinite(upper) || lower < 0 || upper < 0 || fmax(lower, upper) > tolerance)
                exit(2);
            *max_excess = fmax(*max_excess, fmax(lower, upper));
        }
        mesh_value_release(scalar);
    }
}

static void affine_decode(MeshContext *ctx, const MeshValue *output, MeshValue *const *basis, MeshDomain domain,
                          const MeshPolicy *policy, const PbEncoding *expected, double tolerance, double *excess)
{
    if (!basis) {
        affine_decode_vector(ctx, output, policy, domain, expected, tolerance, excess);
        return;
    }
    /* An affine map is determined by its value at zero and each basis vector.
     * All three coordinates of each of the four observations are compared. */
    const MeshRequest evaluate = {.operation_id = "map.evaluate"};
    for (size_t point = 0; point < AFFINE_HOMOGENEOUS; ++point) {
        const MeshValue *inputs[] = {output, basis[point]};
        MeshValue *coordinate = NULL;
        CHECK(mesh_call_specialist(ctx, "S44.affine3.evaluate.v1", &evaluate, inputs, 2, policy, &coordinate));
        affine_decode_vector(ctx, coordinate, policy, domain, expected + point * AFFINE_DIM, tolerance, excess);
        mesh_value_release(coordinate);
    }
}

typedef struct {
    PbTimings timing;
    double imported, compiled;
    size_t import_work, compile_work, decode_work[3], peak, stored;
    double max_excess;
} AffineMeasurements;

static void affine_measure_mesh(const AffineFixture *fixtures, size_t batch, MeshDomain domain, bool composition,
                                const PbEncoding *expected, size_t rep, unsigned width, AffineMeasurements *result)
{
    const size_t source_bytes = batch * sizeof *fixtures;
    const size_t typed_bytes = sizeof(MeshAffine3Input) + AFFINE_DIM * AFFINE_HOMOGENEOUS * 2 * sizeof(uint32_t);
    MeshConfig config = pb_config(source_bytes, typed_bytes);
    config.budget.work_units = affine_work_cap;
    const MeshPolicy policy = pb_policy(domain);
    const PbOperation operation = {
        .request = {.operation_id = composition ? "map.compose" : "map.evaluate"},
        .pin = composition ? "S44.affine3.compose.v1" : "S44.affine3.evaluate.v1", .inputs = 2, .leading_inputs = 2,
    };
    MeshContext *ctx = NULL;
    CHECK(mesh_context_create(&config, &ctx));
    MeshValue *operands[AFFINE_BATCH_MAX][2], *basis[AFFINE_HOMOGENEOUS] = {0};
    double t0 = now();
    for (size_t i = 0; i < batch; ++i) {
        operands[i][0] = affine_import_transform(ctx, domain, &fixtures[i].outer);
        operands[i][1] = composition ? affine_import_transform(ctx, domain, &fixtures[i].inner)
                                     : affine_import_point(ctx, domain, fixtures[i].point);
    }
    if (composition) {
        for (size_t i = 0; i < AFFINE_HOMOGENEOUS; ++i) {
            AffineRange coordinates[AFFINE_DIM] = {{0}};
            if (i) coordinates[i - 1] = (AffineRange){AFFINE_UNITS, AFFINE_UNITS};
            basis[i] = affine_import_point(ctx, domain, coordinates);
        }
    }
    if (!rep) {
        result->imported = now() - t0;
        result->import_work = mesh_context_usage(ctx).charged_work;
        for (size_t i = 0; i < batch; ++i)
            for (size_t k = 0; k < 2; ++k) {
                MeshValueInfo info;
                CHECK(mesh_value_describe(operands[i][k], &info));
                result->stored += info.stored_bytes;
            }
    }
    const MeshValue *first[] = {operands[0][0], operands[0][1]};
    PbPlan plan = {0};
    if (!rep) {
        plan = pb_compile(ctx, &operation, first, &policy);
        result->compiled = plan.elapsed;
        result->compile_work = plan.work;
    } else {
        MeshNodeId inputs[2], output;
        CHECK(mesh_graph_create(ctx, &plan.graph));
        for (size_t i = 0; i < 2; ++i) CHECK(mesh_graph_input(plan.graph, i, &inputs[i]));
        CHECK(mesh_graph_add(plan.graph, &operation.request, inputs, 2, &output));
        CHECK(mesh_graph_set_outputs(plan.graph, &output, 1));
        CHECK(mesh_plan_compile(ctx, plan.graph, first, 2, &policy, &plan.plan));
    }
    const size_t rows = composition ? AFFINE_DIM * AFFINE_HOMOGENEOUS : AFFINE_DIM;
    const double tolerance = 512 * DBL_EPSILON * (double)(UINT64_C(1) << (2 * width));
    for (size_t method = 0; method < 3; ++method) {
        size_t work = 0, decode_work = 0;
        const size_t before_output = mesh_context_usage(ctx).emitted_bytes;
        for (size_t i = 0; i < batch; ++i) {
            const MeshValue *inputs[] = {operands[i][0], operands[i][1]};
            const size_t before = mesh_context_usage(ctx).charged_work;
            t0 = now();
            MeshValue *out = pb_run(ctx, &operation, inputs, &policy, &plan, method);
            result->timing.calls[method][rep] += now() - t0;
            const size_t after_run = mesh_context_usage(ctx).charged_work;
            work += after_run - before;
            t0 = now();
            affine_decode(ctx, out, composition ? basis : NULL, domain, &policy, expected + rows * i,
                          tolerance, &result->max_excess);
            result->timing.decode[method][rep] += now() - t0;
            decode_work += mesh_context_usage(ctx).charged_work - after_run;
            mesh_value_release(out);
        }
        result->timing.work[method] = work;
        result->timing.emitted[method] = mesh_context_usage(ctx).emitted_bytes - before_output;
        result->decode_work[method] = decode_work;
    }
    const size_t peak = mesh_context_usage(ctx).peak_bytes;
    if (peak > result->peak) result->peak = peak;
    mesh_plan_release(plan.plan);
    mesh_graph_release(plan.graph);
    for (size_t i = 0; i < AFFINE_HOMOGENEOUS; ++i) mesh_value_release(basis[i]);
    for (size_t i = 0; i < batch; ++i) {
        mesh_value_release(operands[i][1]);
        mesh_value_release(operands[i][0]);
    }
    CHECK(mesh_context_destroy(ctx));
}

static void affine_benchmark_case(MeshDomain domain, bool composition, size_t batch, size_t support,
                                  unsigned width, uint32_t seed)
{
    AffineFixture *fixtures = calloc(batch, sizeof *fixtures);
    if (!fixtures) exit(1);
    uint32_t random = seed;
    const double entered = now();
    for (size_t i = 0; i < batch; ++i) affine_fixture(&fixtures[i], support, width, domain, composition, &random);
    const double construction = now() - entered;
    const size_t outputs = batch * (composition ? AFFINE_DIM * AFFINE_HOMOGENEOUS : AFFINE_DIM);
    const size_t rhs_cells = AFFINE_HOMOGENEOUS * (composition ? AFFINE_HOMOGENEOUS : 1);
    const size_t explicit_bytes = batch * (sizeof *fixtures + sizeof(AffineMatrix) + sizeof(AffineRows) +
                                           rhs_cells * sizeof(AffineRange)) +
                                  outputs * sizeof(PbEncoding);
    if (explicit_bytes > PB_CASE_BYTES) exit(2);
    AffineRows *result = calloc(batch, sizeof *result);
    PbEncoding *reference = calloc(outputs, sizeof *reference), *encoded = calloc(outputs, sizeof *encoded);
    if (!result || !reference || !encoded) exit(1);
    double conventional[REPS], conventional_decode[REPS], build[REPS], scan[REPS], explicit_decode[REPS];
    AffineMeasurements mesh = {0};
    size_t bytes = 0;
    for (size_t rep = 0; rep < REPS; ++rep) {
        double started = now();
        for (size_t i = 0; i < batch; ++i) affine_conventional(&fixtures[i], support, composition, &result[i]);
        conventional[rep] = now() - started;
        started = now();
        bytes = affine_reference(result, batch, composition, domain, reference);
        conventional_decode[rep] = now() - started;
        started = now();
        AffineMatrix *left = malloc(batch * sizeof *left);
        AffineRange *right = malloc(batch * rhs_cells * sizeof *right);
        if (!left || !right) exit(1);
        for (size_t i = 0; i < batch; ++i) affine_explicit_build(&fixtures[i], composition, left + i, right + i * rhs_cells);
        build[rep] = now() - started;
        started = now();
        for (size_t i = 0; i < batch; ++i) affine_explicit_scan(left + i, right + i * rhs_cells, composition, &result[i]);
        scan[rep] = now() - started;
        free(right);
        free(left);
        started = now();
        if (affine_reference(result, batch, composition, domain, encoded) != bytes) exit(2);
        explicit_decode[rep] = now() - started;
        for (size_t i = 0; i < outputs; ++i)
            if (!pb_same_reference(domain, &reference[i], &encoded[i])) exit(2);
        affine_measure_mesh(fixtures, batch, domain, composition, reference, rep, width, &mesh);
    }
    if (mesh.timing.emitted[2] != bytes) exit(2);
    printf("affine3_%s domain=%s dimension=3 batch=%zu nonzeros_per_matrix_row=%zu width=%u seed=%u"
           " input_bytes=%zu stored_bytes=%zu peak_bytes=%zu explicit_required_bytes=%zu cap_bytes=%u work_cap=%zu"
           " output=%s checked_scalars=%zu output_bytes=%zu max_excess=%.9g"
           " construction_us=%.3f import_us=%.3f plan_us=%.3f"
           " import_work=%zu plan_work=%zu direct_work=%zu routed_work=%zu reuse_work=%zu"
           " direct_decode_work=%zu routed_decode_work=%zu reuse_decode_work=%zu correctness=verified",
           composition ? "compose" : "evaluate", domain == MESH_DOMAIN_Q ? "Q" : "INTERVAL", batch, support,
           width, (unsigned)seed, batch * sizeof *fixtures, mesh.stored, mesh.peak, explicit_bytes, (unsigned)PB_CASE_BYTES,
           affine_work_cap, composition ? "affine_map_checked_at_origin_and_basis" : "point_all_coordinates",
           outputs, bytes, mesh.max_excess,
           construction * 1e6, mesh.imported * 1e6, mesh.compiled * 1e6, mesh.import_work, mesh.compile_work,
           mesh.timing.work[0], mesh.timing.work[1], mesh.timing.work[2],
           mesh.decode_work[0], mesh.decode_work[1], mesh.decode_work[2]);
    report("structured", conventional);
    report("structured_decode", conventional_decode);
    report("explicit_construction", build);
    report("explicit_homogeneous", scan);
    report("explicit_decode", explicit_decode);
    pb_report_calls(&mesh.timing);
    free(encoded);
    free(reference);
    free(result);
    free(fixtures);
}

static void benchmark_affine3(void)
{
    const MeshDomain domains[] = {MESH_DOMAIN_Q, MESH_DOMAIN_INTERVAL};
    const size_t batches[] = {1, 4, AFFINE_BATCH_MAX};
    const unsigned widths[] = {4, 8, 16};
    for (size_t d = 0; d < sizeof domains / sizeof *domains; ++d)
        for (size_t compose = 0; compose < 2; ++compose)
            for (uint32_t seed = 1; seed <= 3; ++seed) {
                for (size_t i = 0; i < sizeof batches / sizeof *batches; ++i)
                    affine_benchmark_case(domains[d], compose != 0, batches[i], 2, 8, seed);
                for (size_t support = 1; support <= AFFINE_DIM; ++support)
                    for (size_t i = 0; i < sizeof widths / sizeof *widths; ++i)
                        if (support != 2 || widths[i] != 8)
                            affine_benchmark_case(domains[d], compose != 0, 4, support, widths[i], seed);
            }
}

#endif
