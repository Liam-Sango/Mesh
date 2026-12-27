#ifndef MESH_COMPARATIVE_AFFINE_GF2_INCLUDED
#define MESH_COMPARATIVE_AFFINE_GF2_INCLUDED

enum { AFFINE_GF2_EXPLICIT_INPUTS = 16, AFFINE_GF2_WORK_CAP = 2000000000u };

typedef struct { size_t input, middle, output; } AffineGf2Shape;

typedef struct {
    uint64_t matrix[GF2_AXES * GF2_WORDS], bias[GF2_WORDS];
} AffineGf2Entries;

typedef struct {
    AffineGf2Entries outer, inner;
    uint64_t input[GF2_AXES], middle[GF2_AXES], output[GF2_AXES];
    MeshAffineGF2Input operand[2];
} AffineGf2Fixture;

static size_t affine_gf2_words(size_t bits)
{
    return (bits + 63) / 64;
}

static size_t affine_gf2_min(size_t left, size_t right)
{
    return left < right ? left : right;
}

static void affine_gf2_labels(uint64_t *labels, size_t count, uint64_t start, uint32_t *random)
{
    for (size_t i = 0; i < count; ++i) labels[i] = start + 7 * i;
    for (size_t i = count; i > 1; --i) {
        const size_t j = matrix_word(random) % i;
        const uint64_t saved = labels[i - 1];
        labels[i - 1] = labels[j];
        labels[j] = saved;
    }
}

static void affine_gf2_entries(AffineGf2Entries *entries, size_t rows, size_t cols, size_t rank,
                               unsigned fill, uint32_t *random)
{
    if (rank > affine_gf2_min(rows, cols)) exit(2);
    const size_t words = affine_gf2_words(cols);
    const size_t offset = cols ? matrix_word(random) % cols : 0;
    memset(entries->matrix, 0, rows * words * sizeof *entries->matrix);
    memset(entries->bias, 0, affine_gf2_words(rows) * sizeof *entries->bias);
    for (size_t row = 0; row < rank; ++row) {
        uint64_t *target = entries->matrix + row * words;
        packed_put(target, (row + offset) % cols, 1);
        for (size_t col = rank; col < cols; ++col)
            packed_put(target, (col + offset) % cols, (matrix_word(random) >> 24) < fill);
    }
    for (size_t row = rank; row < rows; ++row)
        for (size_t basis = 0; basis < rank; ++basis)
            if ((matrix_word(random) >> 24) < fill)
                for (size_t w = 0; w < words; ++w)
                    entries->matrix[row * words + w] ^= entries->matrix[basis * words + w];
    for (size_t row = 0; row < rows; ++row) packed_put(entries->bias, row, matrix_word(random) >> 31);
}

static void affine_gf2_fixture(AffineGf2Fixture *fixture, AffineGf2Shape shape, size_t inner_rank, size_t outer_rank,
                               unsigned inner_fill, unsigned outer_fill, uint32_t seed)
{
    if (shape.input > GF2_AXES || shape.middle > GF2_AXES || shape.output > GF2_AXES) exit(2);
    uint32_t labels = seed ^ UINT32_C(0xa1238631);
    affine_gf2_labels(fixture->input, shape.input, 17, &labels);
    affine_gf2_labels(fixture->middle, shape.middle, 4096, &labels);
    affine_gf2_labels(fixture->output, shape.output, 8192, &labels);
    uint32_t random = seed;
    affine_gf2_entries(&fixture->inner, shape.middle, shape.input, inner_rank, inner_fill, &random);
    affine_gf2_entries(&fixture->outer, shape.output, shape.middle, outer_rank, outer_fill, &random);
    fixture->operand[0] = (MeshAffineGF2Input){shape.output, shape.middle, fixture->middle, fixture->output,
                                               fixture->outer.matrix, fixture->outer.bias};
    fixture->operand[1] = (MeshAffineGF2Input){shape.middle, shape.input, fixture->input, fixture->middle,
                                               fixture->inner.matrix, fixture->inner.bias};
}

static unsigned affine_gf2_parity(uint64_t word)
{
    word ^= word >> 32;
    word ^= word >> 16;
    word ^= word >> 8;
    word ^= word >> 4;
    word ^= word >> 2;
    word ^= word >> 1;
    return (unsigned)(word & 1);
}

static unsigned affine_gf2_dot(const uint64_t *left, const uint64_t *right, size_t words)
{
    uint64_t folded = 0;
    for (size_t w = 0; w < words; ++w) folded ^= left[w] & right[w];
    return affine_gf2_parity(folded);
}

/* Transpose the inner matrix and form packed row-column dot products. */
static void affine_gf2_packed(const AffineGf2Fixture *fixture, AffineGf2Shape shape, AffineGf2Entries *out)
{
    const size_t iw = affine_gf2_words(shape.input), mw = affine_gf2_words(shape.middle);
    uint64_t inner_columns[GF2_AXES * GF2_WORDS];
    memset(inner_columns, 0, shape.input * mw * sizeof *inner_columns);
    for (size_t r = 0; r < shape.middle; ++r)
        for (size_t c = 0; c < shape.input; ++c)
            packed_put(inner_columns + c * mw, r, packed_bit(fixture->inner.matrix + r * iw, c));
    memset(out->matrix, 0, shape.output * iw * sizeof *out->matrix);
    memset(out->bias, 0, affine_gf2_words(shape.output) * sizeof *out->bias);
    for (size_t row = 0; row < shape.output; ++row) {
        const uint64_t *outer = fixture->outer.matrix + row * mw;
        for (size_t col = 0; col < shape.input; ++col)
            packed_put(out->matrix + row * iw, col, affine_gf2_dot(outer, inner_columns + col * mw, mw));
        packed_put(out->bias, row, packed_bit(fixture->outer.bias, row) ^ affine_gf2_dot(outer, fixture->inner.bias, mw));
    }
}

/* The bounded explicit implementation applies each original map directly to
 * every Boolean point. A truth-table row is packed across output coordinates. */
static void affine_gf2_enumerate(const AffineGf2Fixture *fixture, AffineGf2Shape shape, uint64_t *table, size_t points)
{
    const size_t iw = affine_gf2_words(shape.input), mw = affine_gf2_words(shape.middle);
    for (uint64_t x = 0; x < points; ++x) {
        uint64_t middle[GF2_WORDS];
        memset(middle, 0, mw * sizeof *middle);
        for (size_t row = 0; row < shape.middle; ++row) {
            const unsigned output = iw ? parity_word(x & fixture->inner.matrix[row]) : 0;
            packed_put(middle, row, output ^ packed_bit(fixture->inner.bias, row));
        }
        uint64_t image = 0;
        for (size_t row = 0; row < shape.output; ++row) {
            unsigned bit = packed_bit(fixture->outer.bias, row);
            for (size_t w = 0; w < mw; ++w)
                bit ^= parity_word(middle[w] & fixture->outer.matrix[row * mw + w]);
            packed_put(&image, row, bit);
        }
        table[x] = image;
    }
}

static void affine_gf2_reconstruct(const uint64_t *table, AffineGf2Shape shape, AffineGf2Entries *entries)
{
    const size_t iw = affine_gf2_words(shape.input);
    entries->bias[0] = table[0];
    memset(entries->matrix, 0, shape.output * iw * sizeof *entries->matrix);
    for (size_t i = 0; i < shape.input; ++i) {
        const uint64_t column = table[(size_t)1 << i] ^ table[0];
        for (size_t row = 0; row < shape.output; ++row)
            packed_put(entries->matrix + row * iw, i, packed_bit(&column, row));
    }
}

static uint64_t affine_gf2_explicit_value(const AffineGf2Entries *entries, AffineGf2Shape shape, uint64_t point)
{
    uint64_t image = shape.output ? entries->bias[0] : 0;
    if (shape.input)
        for (size_t row = 0; row < shape.output; ++row)
            image ^= (uint64_t)parity_word(entries->matrix[row] & point) << row;
    return image;
}

static size_t affine_gf2_nonzeros(const MeshAffineGF2Input *input)
{
    const size_t words = affine_gf2_words(input->cols);
    size_t count = 0;
    for (size_t i = 0; i < input->rows * words; ++i)
        for (uint64_t bits = input->matrix[i]; bits; bits &= bits - 1) ++count;
    return count;
}

static void affine_gf2_axes(const MeshValue *map, const char *space, const uint64_t *labels, size_t count)
{
    for (size_t i = 0; i < count; ++i) {
        MeshAxisGroup axis;
        CHECK(mesh_value_axis_group(map, space, i, &axis));
        if (axis.id_base != labels[i] || axis.count != 1 || axis.arity != 2) exit(2);
    }
    MeshAxisGroup extra;
    if (mesh_value_axis_group(map, space, count, &extra) != MESH_RANGE) exit(2);
}

static void affine_gf2_certificate(MeshContext *ctx, const MeshValue *map, const AffineGf2Fixture *fixture,
                                  AffineGf2Shape shape, const AffineGf2Entries *answer)
{
    MeshValueInfo info;
    CHECK(mesh_value_describe(map, &info));
    if (info.domain != MESH_DOMAIN_GF2 || info.guarantee != MESH_PRECISION_EXACT ||
        strcmp(info.format_id, "bool.affine@1")) exit(2);
    affine_gf2_axes(map, "input", fixture->input, shape.input);
    affine_gf2_axes(map, "output", fixture->output, shape.output);
    const size_t iw = affine_gf2_words(shape.input);
    uint64_t point[GF2_AXES] = {0};
    const MeshAttr attr = {.key = "input", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {point, shape.input}};
    const MeshRequest evaluate = {"map.evaluate", &attr, 1};
    const MeshValue *args[] = {map};
    /* An affine map's value at zero gives its bias. XORing each basis value
     * with that same bias gives the corresponding matrix column. */
    for (size_t j = 0; j <= shape.input; ++j) {
        if (j) point[j - 1] = 1;
        MeshValue *output = NULL;
        MeshBlob values = {0};
        CHECK(mesh_call_specialist(ctx, "S10.affine.evaluate.v1", &evaluate, args, 1, NULL, &output));
        CHECK(mesh_value_export(ctx, output, "array/row-major-u64", NULL, 0, &values));
        if (values.size != shape.output * sizeof(uint64_t)) exit(2);
        const uint64_t *actual = values.data;
        for (size_t row = 0; row < shape.output; ++row) {
            const unsigned col = j ? packed_bit(answer->matrix + row * iw, j - 1) : 0;
            if (actual[row] != (packed_bit(answer->bias, row) ^ col)) {
                fprintf(stderr, "affine GF(2) composition disagrees at basis sample %zu, row %zu\n", j, row);
                exit(2);
            }
        }
        mesh_blob_release(ctx, &values);
        mesh_value_release(output);
        if (j) point[j - 1] = 0;
    }
}

static void affine_gf2_case(AffineGf2Shape shape, size_t inner_rank, size_t outer_rank, unsigned inner_fill,
                            unsigned outer_fill, uint32_t seed)
{
    AffineGf2Fixture fixture;
    AffineGf2Entries expected, explicit_result;
    double started = now();
    affine_gf2_fixture(&fixture, shape, inner_rank, outer_rank, inner_fill, outer_fill, seed);
    const double construction = now() - started;
    const size_t iw = affine_gf2_words(shape.input), mw = affine_gf2_words(shape.middle);
    const size_t ow = affine_gf2_words(shape.output);
    const size_t input_bytes = (shape.input + 2 * shape.middle + shape.output + shape.middle * iw +
                                shape.output * mw + mw + ow) * sizeof(uint64_t);
    const size_t answer_bytes = (shape.output * iw + ow) * sizeof(uint64_t);
    const size_t host_bytes = sizeof fixture + 2 * sizeof(AffineGf2Entries) +
                              GF2_AXES * GF2_WORDS * sizeof(uint64_t);
    const bool enumerate = shape.input <= AFFINE_GF2_EXPLICIT_INPUTS && shape.output <= 64;
    const size_t points = enumerate ? (size_t)1 << shape.input : 0;
    const size_t explicit_bytes = host_bytes + points * sizeof(uint64_t);
    if (explicit_bytes > PROCESS_BYTES) exit(2);
    double packed[REPS], enumeration[REPS], reconstruction[REPS], explicit_verify[REPS];
    for (size_t rep = 0; rep < REPS; ++rep) {
        started = now();
        affine_gf2_packed(&fixture, shape, &expected);
        packed[rep] = now() - started;
        if (enumerate) {
            started = now();
            uint64_t *table = malloc(points * sizeof *table);
            if (!table) exit(1);
            affine_gf2_enumerate(&fixture, shape, table, points);
            enumeration[rep] = now() - started;
            started = now();
            affine_gf2_reconstruct(table, shape, &explicit_result);
            reconstruction[rep] = now() - started;
            started = now();
            if (memcmp(expected.matrix, explicit_result.matrix, shape.output * iw * sizeof *expected.matrix) ||
                memcmp(expected.bias, explicit_result.bias, ow * sizeof *expected.bias)) exit(2);
            for (uint64_t point = 0; point < points; ++point)
                if (affine_gf2_explicit_value(&explicit_result, shape, point) != table[point]) exit(2);
            explicit_verify[rep] = now() - started;
            free(table);
        }
    }

    MeshConfig config = mesh_config_default();
    config.budget.work_units = AFFINE_GF2_WORK_CAP;
    config.budget.live_bytes = PROCESS_BYTES - host_bytes;
    MeshContext *ctx = NULL;
    MeshValue *operands[2] = {0};
    CHECK(mesh_context_create(&config, &ctx));
    started = now();
    for (size_t i = 0; i < 2; ++i)
        CHECK(mesh_value_import(ctx, "bool.affine@1", &fixture.operand[i], sizeof fixture.operand[i], &operands[i]));
    const double imported = now() - started;
    const size_t import_work = mesh_context_usage(ctx).charged_work;
    const MeshValue *args[] = {operands[0], operands[1]};
    const PbOperation operation = {.request = {.operation_id = "map.compose"},
                                   .pin = "S10.affine.compose.v1", .inputs = 2, .leading_inputs = 2};
    const MeshPolicy policy = mesh_policy_default();
    const PbPlan plan = pb_compile(ctx, &operation, args, &policy);
    PbTimings timing = {0};
    size_t decode_work[3] = {0}, out_bytes = 0;
    for (size_t rep = 0; rep < REPS; ++rep) {
        for (size_t method = 0; method < 3; ++method) {
            const MeshAccounting before = mesh_context_usage(ctx);
            started = now();
            MeshValue *map = pb_run(ctx, &operation, args, &policy, &plan, method);
            timing.calls[method][rep] = now() - started;
            const size_t ran = mesh_context_usage(ctx).charged_work;
            timing.work[method] = ran - before.charged_work;
            MeshValueInfo info;
            CHECK(mesh_value_describe(map, &info));
            out_bytes = info.stored_bytes;
            started = now();
            affine_gf2_certificate(ctx, map, &fixture, shape, &expected);
            timing.decode[method][rep] = now() - started;
            const MeshAccounting verified = mesh_context_usage(ctx);
            timing.emitted[method] = verified.emitted_bytes - before.emitted_bytes;
            decode_work[method] = verified.charged_work - ran;
            mesh_value_release(map);
        }
    }
    if (timing.emitted[2] != (shape.input + 1) * shape.output * sizeof(uint64_t)) exit(2);
    printf("affine_gf2_compose input=%zu middle=%zu output=%zu inner_rank=%zu outer_rank=%zu inner_fill=%u outer_fill=%u"
           " inner_nonzeros=%zu outer_nonzeros=%zu width=1 seed=%u logical=2^%zu input_bytes=%zu stored_bytes=%zu"
           " peak_bytes=%zu cap_bytes=%u work_cap=%u compact_output_bytes=%zu packed_coeff_bytes=%zu"
           " certificate=origin_and_every_basis_vector certificate_bits=%zu certificate_emitted_bytes=%zu"
           " construction_us=%.3f import_us=%.3f plan_us=%.3f import_work=%zu plan_work=%zu"
           " direct_work=%zu routed_work=%zu reuse_work=%zu direct_decode_work=%zu routed_decode_work=%zu"
           " reuse_decode_work=%zu correctness=verified",
           shape.input, shape.middle, shape.output, inner_rank, outer_rank, inner_fill, outer_fill,
           affine_gf2_nonzeros(&fixture.operand[1]), affine_gf2_nonzeros(&fixture.operand[0]), (unsigned)seed,
           shape.input, input_bytes, plan.stored, mesh_context_usage(ctx).peak_bytes, (unsigned)PROCESS_BYTES,
           (unsigned)AFFINE_GF2_WORK_CAP, out_bytes, answer_bytes, (shape.input + 1) * shape.output, timing.emitted[2],
           construction * 1e6, imported * 1e6, plan.elapsed * 1e6, import_work, plan.work,
           timing.work[0], timing.work[1], timing.work[2], decode_work[0], decode_work[1], decode_work[2]);
    report("structured_packed", packed);
    if (enumerate) {
        printf(" explicit_assignments=%zu explicit_required_bytes=%zu", points, explicit_bytes);
        report("enumeration", enumeration);
        report("enumeration_reconstruct", reconstruction);
        report("enumeration_verify", explicit_verify);
    } else {
        printf(" enumeration=not_run_bounded_exhaustive_oracle analytic_assignments=2^%zu", shape.input);
    }
    pb_report_calls(&timing);
    mesh_plan_release(plan.plan);
    mesh_graph_release(plan.graph);
    mesh_value_release(operands[1]);
    mesh_value_release(operands[0]);
    CHECK(mesh_context_destroy(ctx));
}

static void benchmark_affine_gf2_composition(void)
{
    const AffineGf2Shape growth[] = {{4, 5, 3}, {8, 9, 6}, {13, 15, 11}, {16, 17, 16},
                                    {31, 33, 24}, {63, 65, 48}, {129, 97, 67}, {256, 256, 192}};
    const AffineGf2Shape anchor = {63, 65, 48};
    const AffineGf2Shape boundaries[] = {{0, 9, 6}, {6, 0, 5}, {6, 7, 0}};
    for (uint32_t seed = 1; seed <= 3; ++seed) {
        for (size_t i = 0; i < sizeof growth / sizeof *growth; ++i) {
            const AffineGf2Shape shape = growth[i];
            affine_gf2_case(shape, (affine_gf2_min(shape.input, shape.middle) + 1) / 2,
                           (affine_gf2_min(shape.middle, shape.output) + 1) / 2, 96, 96, seed);
        }
        affine_gf2_case(anchor, 32, 24, 32, 96, seed);
        affine_gf2_case(anchor, 32, 24, 144, 96, seed);
        affine_gf2_case(anchor, 32, 24, 96, 32, seed);
        affine_gf2_case(anchor, 32, 24, 96, 144, seed);
        affine_gf2_case(anchor, 0, 24, 96, 96, seed);
        affine_gf2_case(anchor, 63, 24, 96, 96, seed);
        affine_gf2_case(anchor, 32, 0, 96, 96, seed);
        affine_gf2_case(anchor, 32, 48, 96, 96, seed);
        for (size_t i = 0; i < sizeof boundaries / sizeof *boundaries; ++i) {
            const AffineGf2Shape shape = boundaries[i];
            affine_gf2_case(shape, affine_gf2_min(shape.input, shape.middle), affine_gf2_min(shape.middle, shape.output),
                           96, 96, seed);
        }
    }
}

#endif
