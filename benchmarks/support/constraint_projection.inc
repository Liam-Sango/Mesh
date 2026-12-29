#ifndef MESH_COMPARATIVE_CONSTRAINT_PROJECTION_INCLUDED
#define MESH_COMPARATIVE_CONSTRAINT_PROJECTION_INCLUDED

enum { PROJECTION_CAP = 2000000000u, PROJECTION_EXPLICIT_COLS = 16, PROJECTION_EXPLICIT_KEEP = 8 };

typedef struct {
    size_t equations, variables, keep, hidden_rank, retained_rank;
    bool inconsistent;
} ProjectionShape;

typedef struct {
    MeshConstraintsInput input;
    size_t keep, order[GF2_AXES];
    uint64_t ids[GF2_AXES], labels[GF2_AXES], retained[GF2_AXES];
    uint64_t matrix[GF2_AXES * GF2_WORDS], rhs[GF2_WORDS];
} ProjectionFixture;

typedef struct {
    uint64_t basis[GF2_AXES][GF2_WORDS + 1];
    bool has_pivot[GF2_AXES];
    size_t cols, rank;
    bool empty;
} ProjectionResidual;

typedef struct {
    uint64_t matrix[GF2_AXES * GF2_WORDS], rhs[GF2_WORDS], labels[GF2_AXES];
    size_t rows;
} ProjectionEncoding;

static size_t projection_words(size_t bits)
{
    return (bits + 63) / 64;
}

static void projection_fixture(ProjectionFixture *fixture, ProjectionShape shape, unsigned fill,
                               unsigned permutation, uint32_t seed)
{
    const size_t words = projection_words(shape.variables), keep = shape.keep;
    const size_t independent = shape.hidden_rank + shape.retained_rank;
    if (shape.equations < (size_t)shape.inconsistent || shape.variables > GF2_AXES || shape.equations > GF2_AXES)
        exit(2);
    const size_t consistent_rows = shape.equations - shape.inconsistent;
    if (keep > shape.variables || shape.hidden_rank > shape.variables - keep || shape.retained_rank > keep ||
        independent > consistent_rows || (shape.inconsistent && !independent)) exit(2);
    memset(fixture, 0, sizeof *fixture);
    fixture->input = (MeshConstraintsInput){shape.equations, shape.variables, fixture->ids, fixture->labels,
                                            fixture->matrix, fixture->rhs};
    fixture->keep = keep;
    for (size_t col = 0; col < shape.variables; ++col) {
        fixture->ids[col] = 23 + 7 * col;
        fixture->order[col] = col;
    }
    if (permutation) {
        uint32_t shuffle = seed ^ UINT32_C(0x712d3491);
        for (size_t i = shape.variables; i > 1; --i) {
            const size_t j = matrix_word(&shuffle) % i;
            const size_t previous = fixture->order[i - 1];
            fixture->order[i - 1] = fixture->order[j];
            fixture->order[j] = previous;
        }
    }
    uint32_t random = seed;
    uint64_t witness[GF2_WORDS] = {0};
    for (size_t col = 0; col < shape.variables; ++col)
        packed_put(witness, fixture->order[col], matrix_word(&random) >> 31);
    for (size_t row = 0; row < independent; ++row) {
        const bool hidden = row < shape.hidden_rank;
        const size_t pivot = hidden ? keep + row : row - shape.hidden_rank;
        uint64_t *target = fixture->matrix + row * words;
        packed_put(target, fixture->order[pivot], 1);
        if (hidden) {
            for (size_t k = 0; k < keep; ++k)
                packed_put(target, fixture->order[k], (matrix_word(&random) >> 24) < fill);
            for (size_t k = keep + shape.hidden_rank; k < shape.variables; ++k)
                packed_put(target, fixture->order[k], (matrix_word(&random) >> 24) < fill);
        } else {
            for (size_t k = shape.retained_rank; k < keep; ++k)
                packed_put(target, fixture->order[k], (matrix_word(&random) >> 24) < fill);
        }
    }
    /* Row additions make hidden pivots interact with the retained equations
     * while preserving the seeded hidden and retained ranks. */
    for (size_t step = 0; step < 3 * independent; ++step) {
        const size_t from = matrix_word(&random) % independent, to = matrix_word(&random) % independent;
        if (from != to)
            for (size_t w = 0; w < words; ++w)
                fixture->matrix[to * words + w] ^= fixture->matrix[from * words + w];
    }
    for (size_t row = independent; row < consistent_rows; ++row)
        for (size_t source = 0; source < independent; ++source)
            if ((matrix_word(&random) >> 24) < fill)
                for (size_t w = 0; w < words; ++w)
                    fixture->matrix[row * words + w] ^= fixture->matrix[source * words + w];
    if (shape.inconsistent)
        memcpy(fixture->matrix + consistent_rows * words, fixture->matrix, words * sizeof(uint64_t));
    for (size_t i = shape.equations; i > 1; --i) {
        const size_t j = matrix_word(&random) % i;
        for (size_t w = 0; w < words; ++w) {
            const uint64_t saved = fixture->matrix[(i - 1) * words + w];
            fixture->matrix[(i - 1) * words + w] = fixture->matrix[j * words + w];
            fixture->matrix[j * words + w] = saved;
        }
    }
    /* Find two copies of the contradictory equation after the row shuffle. */
    size_t flip = shape.equations;
    if (shape.inconsistent) {
        for (size_t i = 0; i < shape.equations && flip == shape.equations; ++i)
            for (size_t j = 0; j < i; ++j)
                if (!memcmp(fixture->matrix + i * words, fixture->matrix + j * words, words * sizeof(uint64_t))) {
                    flip = i;
                    break;
                }
        if (flip == shape.equations) exit(2);
    }
    for (size_t row = 0; row < shape.equations; ++row) {
        fixture->labels[row] = 800 + 11 * row;
        unsigned bit = row == flip;
        for (size_t w = 0; w < words; ++w)
            bit ^= parity_word(fixture->matrix[row * words + w] & witness[w]);
        packed_put(fixture->rhs, row, bit);
    }
    if (permutation == 2)
        for (size_t i = 0; i < keep / 2; ++i) {
            const size_t saved = fixture->order[i];
            fixture->order[i] = fixture->order[keep - 1 - i];
            fixture->order[keep - 1 - i] = saved;
        }
    for (size_t i = 0; i < keep; ++i)
        fixture->retained[i] = fixture->ids[fixture->order[i]];
}

static void projection_insert(ProjectionResidual *basis, uint64_t *row)
{
    const size_t words = projection_words(basis->cols);
    for (size_t col = 0; col < basis->cols; ++col) {
        if (!packed_bit(row, col)) continue;
        if (!basis->has_pivot[col]) {
            memcpy(basis->basis[col], row, (words + 1) * sizeof *row);
            basis->has_pivot[col] = true;
            ++basis->rank;
            return;
        }
        for (size_t w = 0; w <= words; ++w) row[w] ^= basis->basis[col][w];
    }
    basis->empty |= row[words] != 0;
}

static void projection_init(ProjectionResidual *residual, size_t cols)
{
    residual->cols = cols;
    residual->rank = 0;
    residual->empty = false;
    memset(residual->has_pivot, 0, cols * sizeof *residual->has_pivot);
}

/* Build column-indexed row bases incrementally. Rows without a hidden pivot
 * impose exactly the residual affine constraints in the requested order. */
static size_t projection_packed(const ProjectionFixture *fixture, ProjectionResidual *residual)
{
    uint64_t hidden[GF2_AXES][GF2_WORDS + 1];
    bool has_pivot[GF2_AXES];
    const MeshConstraintsInput *input = &fixture->input;
    const size_t words = projection_words(input->cols), kept_words = projection_words(fixture->keep);
    size_t hidden_rank = 0;
    memset(has_pivot, 0, input->cols * sizeof *has_pivot);
    projection_init(residual, fixture->keep);
    for (size_t r = 0; r < input->rows; ++r) {
        uint64_t row[GF2_WORDS + 1];
        memcpy(row, input->matrix + r * words, words * sizeof *row);
        row[words] = packed_bit(input->bias, r);
        bool pivot = false;
        for (size_t i = fixture->keep; i < input->cols; ++i) {
            const size_t col = fixture->order[i];
            if (!packed_bit(row, col)) continue;
            if (!has_pivot[col]) {
                memcpy(hidden[col], row, (words + 1) * sizeof *row);
                has_pivot[col] = true;
                ++hidden_rank;
                pivot = true;
                break;
            }
            for (size_t w = 0; w <= words; ++w) row[w] ^= hidden[col][w];
        }
        if (!pivot) {
            uint64_t remaining[GF2_WORDS + 1] = {0};
            for (size_t i = 0; i < fixture->keep; ++i)
                packed_put(remaining, i, packed_bit(row, fixture->order[i]));
            remaining[kept_words] = row[words];
            projection_insert(residual, remaining);
        }
    }
    return hidden_rank;
}

static void projection_encode(const ProjectionResidual *residual, ProjectionEncoding *output)
{
    const size_t words = projection_words(residual->cols);
    output->rows = 0;
    if (residual->empty) {
        output->rows = 1;
        output->rhs[0] = 1;
        output->labels[0] = 0;
        memset(output->matrix, 0, words * sizeof *output->matrix);
        return;
    }
    memset(output->rhs, 0, projection_words(residual->rank) * sizeof *output->rhs);
    for (size_t col = 0; col < residual->cols; ++col) {
        if (!residual->has_pivot[col]) continue;
        const uint64_t *row = residual->basis[col];
        const size_t out = output->rows++;
        output->labels[out] = out;
        memcpy(output->matrix + out * words, row, words * sizeof *row);
        packed_put(output->rhs, out, (unsigned)row[words]);
    }
}

static void projection_enumerate(const ProjectionFixture *fixture, bool *members)
{
    const MeshConstraintsInput *input = &fixture->input;
    for (uint64_t point = 0; point < (UINT64_C(1) << input->cols); ++point) {
        bool passes = true;
        for (size_t row = 0; row < input->rows && passes; ++row)
            passes = parity_word(input->matrix[row] & point) == packed_bit(input->bias, row);
        if (passes) {
            uint64_t keep = 0;
            for (size_t i = 0; i < fixture->keep; ++i)
                packed_put(&keep, i, packed_bit(&point, fixture->order[i]));
            members[keep] = true;
        }
    }
}

static bool projection_contains(const ProjectionEncoding *residual, size_t cols, uint64_t point)
{
    for (size_t row = 0; row < residual->rows; ++row)
        if (parity_word((cols ? residual->matrix[row] : 0) & point) != packed_bit(residual->rhs, row))
            return false;
    return true;
}

/* Reconstruct equations for the enumerated affine set by taking the
 * orthogonal complement of its translated span. */
static void projection_from_members(const bool *members, size_t keep, ProjectionEncoding *encoded)
{
    const uint64_t bound = UINT64_C(1) << keep;
    uint64_t anchor = 0;
    while (anchor < bound && !members[anchor]) ++anchor;
    ProjectionResidual result;
    projection_init(&result, keep);
    result.empty = anchor == bound;
    if (!result.empty) {
        uint64_t differences[PROJECTION_EXPLICIT_KEEP] = {0};
        for (uint64_t point = anchor + 1; point < bound; ++point) {
            if (!members[point]) continue;
            uint64_t direction = point ^ anchor;
            for (size_t i = 0; i < keep && direction; ++i) {
                if (!packed_bit(&direction, i)) continue;
                if (!differences[i]) {
                    differences[i] = direction;
                    break;
                }
                direction ^= differences[i];
            }
        }
        for (uint64_t mask = 1; mask < bound; ++mask) {
            bool orthogonal = true;
            for (size_t i = 0; i < keep && orthogonal; ++i)
                orthogonal = parity_word(mask & differences[i]) == 0;
            if (orthogonal) {
                uint64_t row[] = {mask, parity_word(anchor & mask)};
                projection_insert(&result, row);
            }
        }
    }
    projection_encode(&result, encoded);
}

static void projection_count(MeshContext *ctx, const MeshValue *value, const char *expected)
{
    const MeshRequest operation = {.operation_id = "constraints.count"};
    const MeshValue *args[] = {value};
    MeshValue *count = NULL;
    MeshBlob text = {0};
    CHECK(mesh_call_specialist(ctx, "S11.constraints.count.v1", &operation, args, 1, NULL, &count));
    CHECK(mesh_value_export(ctx, count, "text/canonical", NULL, 0, &text));
    if (text.size != strlen(expected) || memcmp(text.data, expected, text.size)) {
        fprintf(stderr, "projection certificate count %s, expected %s\n", (const char *)text.data, expected);
        exit(2);
    }
    mesh_blob_release(ctx, &text);
    mesh_value_release(count);
}

static void projection_certificate(MeshContext *ctx, const MeshValue *projected, const MeshValue *reference,
                                   const ProjectionFixture *fixture, const char *expected)
{
    MeshValueInfo info;
    CHECK(mesh_value_describe(projected, &info));
    if (strcmp(info.format_id, "bool.constraints@1") || info.domain != MESH_DOMAIN_GF2 ||
        info.logical_axis_count != fixture->keep) exit(2);
    for (size_t i = 0; i < fixture->keep; ++i) {
        MeshAxisGroup axis;
        CHECK(mesh_value_axis_group(projected, "domain", i, &axis));
        if (axis.id_base != fixture->retained[i] || axis.count != 1 || axis.arity != 2) exit(2);
    }
    /* A projected set and reference have equal membership precisely when
     * both cardinalities equal the cardinality of their intersection. The
     * reference count is also supplied by independent packed elimination. */
    projection_count(ctx, projected, expected);
    const MeshRequest operation = {.operation_id = "constraints.intersect"};
    const MeshValue *args[] = {projected, reference};
    MeshValue *intersection = NULL;
    CHECK(mesh_call_specialist(ctx, "S11.constraints.intersect.v1", &operation, args, 2, NULL, &intersection));
    projection_count(ctx, intersection, expected);
    mesh_value_release(intersection);
}

static void projection_benchmark_case(ProjectionShape shape, unsigned fill, unsigned permutation, uint32_t seed)
{
    ProjectionFixture fixture;
    double started = now();
    projection_fixture(&fixture, shape, fill, permutation, seed);
    const double construction = now() - started;
    const size_t cols = shape.variables, rows = shape.equations, keep = shape.keep;
    const size_t input_bytes = (cols + rows + rows * projection_words(cols) + projection_words(rows) + keep) * sizeof(uint64_t);
    const size_t host_bytes = sizeof fixture + 2 * sizeof(ProjectionResidual) + 2 * sizeof(ProjectionEncoding);
    const bool enumerate = cols <= PROJECTION_EXPLICIT_COLS && keep <= PROJECTION_EXPLICIT_KEEP;
    const size_t members_count = enumerate ? (size_t)1 << keep : 0;
    const size_t explicit_bytes = host_bytes + members_count * sizeof(bool);
    if (explicit_bytes > PROCESS_BYTES) exit(2);
    ProjectionResidual conventional;
    ProjectionEncoding encoded;
    double packed[REPS], pack_output[REPS], explicit_scan[REPS], explicit_result[REPS], explicit_verify[REPS];
    for (size_t rep = 0; rep < REPS; ++rep) {
        started = now();
        const size_t hidden_rank = projection_packed(&fixture, &conventional);
        packed[rep] = now() - started;
        if (conventional.empty != shape.inconsistent || conventional.rank != shape.retained_rank ||
            hidden_rank != shape.hidden_rank) exit(2);
        started = now();
        projection_encode(&conventional, &encoded);
        pack_output[rep] = now() - started;
        if (enumerate) {
            started = now();
            bool *members = calloc(members_count, sizeof *members);
            if (!members) exit(1);
            projection_enumerate(&fixture, members);
            explicit_scan[rep] = now() - started;
            ProjectionEncoding result;
            started = now();
            projection_from_members(members, keep, &result);
            explicit_result[rep] = now() - started;
            started = now();
            for (uint64_t point = 0; point < members_count; ++point)
                if (projection_contains(&encoded, keep, point) != members[point] ||
                    projection_contains(&result, keep, point) != members[point]) exit(2);
            explicit_verify[rep] = now() - started;
            free(members);
        }
    }
    char count[CANONICAL_BYTES];
    if (conventional.empty) memcpy(count, "0", 2);
    else snprintf(count, sizeof count, "1*2^%zu", keep - conventional.rank);

    MeshConfig config = mesh_config_default();
    config.budget.work_units = PROJECTION_CAP;
    config.budget.live_bytes = PROCESS_BYTES - host_bytes;
    MeshContext *ctx = NULL;
    CHECK(mesh_context_create(&config, &ctx));
    MeshValue *source = NULL, *reference = NULL;
    started = now();
    CHECK(mesh_value_import(ctx, "bool.constraints@1", &fixture.input, sizeof fixture.input, &source));
    const double imported = now() - started;
    const size_t import_work = mesh_context_usage(ctx).charged_work;
    const MeshConstraintsInput expected = {encoded.rows, keep, fixture.retained, encoded.labels, encoded.matrix, encoded.rhs};
    const MeshAccounting before_reference = mesh_context_usage(ctx);
    started = now();
    CHECK(mesh_value_import(ctx, "bool.constraints@1", &expected, sizeof expected, &reference));
    projection_count(ctx, reference, count);
    const double prepare_certificate = now() - started;
    const size_t prepare_work = mesh_context_usage(ctx).charged_work - before_reference.charged_work;
    const MeshAttr retain = {.key = "retain", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {fixture.retained, keep}};
    const PbOperation operation = {.request = {"constraints.project", &retain, 1},
                                   .pin = "S11.constraints.project.v1", .inputs = 1, .leading_inputs = 1};
    const MeshPolicy policy = mesh_policy_default();
    const MeshValue *args[] = {source};
    const PbPlan plan = pb_compile(ctx, &operation, args, &policy);
    PbTimings timing = {0};
    size_t decode_work[3] = {0}, result_bytes = 0;
    for (size_t rep = 0; rep < REPS; ++rep) {
        for (size_t method = 0; method < 3; ++method) {
            const MeshAccounting before = mesh_context_usage(ctx);
            started = now();
            MeshValue *projected = pb_run(ctx, &operation, args, &policy, &plan, method);
            timing.calls[method][rep] = now() - started;
            MeshValueInfo info;
            CHECK(mesh_value_describe(projected, &info));
            result_bytes = info.stored_bytes;
            const size_t ran = mesh_context_usage(ctx).charged_work;
            timing.work[method] = ran - before.charged_work;
            started = now();
            projection_certificate(ctx, projected, reference, &fixture, count);
            timing.decode[method][rep] = now() - started;
            const MeshAccounting verified = mesh_context_usage(ctx);
            timing.emitted[method] = verified.emitted_bytes - before.emitted_bytes;
            decode_work[method] = verified.charged_work - ran;
            mesh_value_release(projected);
        }
    }
    const MeshAccounting usage = mesh_context_usage(ctx);
    const size_t reference_bytes = (keep + encoded.rows * (1 + projection_words(keep)) +
                                    projection_words(encoded.rows)) * sizeof(uint64_t);
    printf("constraint_projection rows=%zu cols=%zu kept=%zu hidden=%zu hidden_rank=%zu residual_rank=%zu"
           " fill=%u width=1 permutation=%u seed=%u inconsistent=%u logical=2^%zu projected=%s"
           " input_bytes=%zu stored_bytes=%zu peak_bytes=%zu cap_bytes=%u work_cap=%u"
           " output=ordered_gf2_residual output_bytes=%zu residual_basis_rows=%zu residual_basis_bytes=%zu certificate_bytes=%zu"
           " opaque_verification=axis_order_count_intersection construction_us=%.3f import_us=%.3f plan_us=%.3f"
           " certificate_prepare_us=%.3f import_work=%zu plan_work=%zu certificate_prepare_work=%zu"
           " direct_work=%zu routed_work=%zu reuse_work=%zu direct_decode_work=%zu routed_decode_work=%zu"
           " reuse_decode_work=%zu correctness=verified",
           rows, cols, keep, cols - keep, shape.hidden_rank, shape.retained_rank, fill, permutation, (unsigned)seed,
           (unsigned)shape.inconsistent, cols, count, input_bytes, plan.stored, usage.peak_bytes, (unsigned)PROCESS_BYTES,
           (unsigned)PROJECTION_CAP, result_bytes, encoded.rows, reference_bytes, timing.emitted[2],
           construction * 1e6, imported * 1e6,
           plan.elapsed * 1e6, prepare_certificate * 1e6, import_work, plan.work, prepare_work,
           timing.work[0], timing.work[1], timing.work[2], decode_work[0], decode_work[1], decode_work[2]);
    report("structured_packed", packed);
    report("structured_encode", pack_output);
    if (enumerate) {
        printf(" explicit_assignments=%zu explicit_membership_bytes=%zu explicit_required_bytes=%zu",
               (size_t)1 << cols, members_count * sizeof(bool), explicit_bytes);
        report("enumeration", explicit_scan);
        report("enumeration_encode", explicit_result);
        report("enumeration_verify", explicit_verify);
    } else {
        printf(" enumeration=not_run_bounded_exhaustive_oracle analytic_assignments=2^%zu analytic_membership_cells=2^%zu",
               cols, keep);
    }
    pb_report_calls(&timing);
    mesh_plan_release(plan.plan);
    mesh_graph_release(plan.graph);
    mesh_value_release(reference);
    mesh_value_release(source);
    CHECK(mesh_context_destroy(ctx));
}

static void benchmark_constraint_projection(void)
{
    const ProjectionShape shapes[] = {
        {4, 6, 3, 2, 1, false}, {9, 10, 4, 4, 2, false}, {16, 16, 7, 6, 4, false},
        {36, 33, 16, 8, 6, false}, {48, 65, 33, 16, 14, false}, {97, 129, 67, 30, 27, false},
        {192, 256, 129, 64, 56, false},
    };
    const ProjectionShape ranks[] = {
        {48, 65, 33, 8, 14, false}, {48, 65, 33, 28, 14, false},
        {48, 65, 33, 16, 4, false}, {48, 65, 33, 16, 20, false},
    };
    const ProjectionShape retained[] = {
        {48, 65, 0, 16, 0, false}, {48, 65, 1, 16, 1, false}, {48, 65, 16, 16, 14, false},
        {48, 65, 64, 1, 14, false}, {48, 65, 65, 0, 14, false},
    };
    const ProjectionShape boundaries[] = {
        {0, 8, 5, 0, 0, false}, {9, 10, 4, 4, 2, true}, {7, 8, 8, 0, 4, false}, {7, 8, 0, 4, 0, false},
    };
    const size_t permutation_shapes[] = {1, 4};
    for (uint32_t seed = 1; seed <= 3; ++seed) {
        for (size_t i = 0; i < sizeof shapes / sizeof *shapes; ++i) projection_benchmark_case(shapes[i], 96, 1, seed);
        for (size_t i = 0; i < sizeof permutation_shapes / sizeof *permutation_shapes; ++i) {
            projection_benchmark_case(shapes[permutation_shapes[i]], 96, 0, seed);
            projection_benchmark_case(shapes[permutation_shapes[i]], 96, 2, seed);
        }
        for (size_t i = 0; i < sizeof ranks / sizeof *ranks; ++i) projection_benchmark_case(ranks[i], 96, 1, seed);
        projection_benchmark_case(shapes[4], 32, 1, seed);
        projection_benchmark_case(shapes[4], 144, 1, seed);
        for (size_t i = 0; i < sizeof retained / sizeof *retained; ++i) projection_benchmark_case(retained[i], 96, 1, seed);
        for (size_t i = 0; i < sizeof boundaries / sizeof *boundaries; ++i) projection_benchmark_case(boundaries[i], 96, 1, seed);
    }
}

#endif
