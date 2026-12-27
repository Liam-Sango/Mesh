#ifndef MESH_COMPARATIVE_RATIONAL_SUPPORT_PRODUCT_INCLUDED
#define MESH_COMPARATIVE_RATIONAL_SUPPORT_PRODUCT_INCLUDED

enum { QSP_POINTS = 4, QSP_TERMS = SP_TERMS };
static const size_t qsp_batches[] = {3, 2, 2};
static const size_t qsp_work = UINT32_C(3800000000);

typedef struct {
    SpEncoding encoded;
    uint32_t denominators[2][QSP_TERMS];
} QspEncoding;

typedef struct {
    uint32_t divisors[2][4];
    uint32_t common[2];
} QspProfile;

static const QspProfile qsp_profiles[] = {
    {{{3, 5, 9, 15}, {7, 11, 21, 33}}, {45, 231}},
    {{{5, 7, 11, 13}, {17, 19, 23, 29}}, {5005, 215441}},
};

static void qsp_encode(SpFixture *fixture, size_t profile, QspEncoding *data)
{
    const QspProfile *fractions = &qsp_profiles[profile];
    sp_encode(fixture, &data->encoded);
    for (size_t side = 0; side < 2; ++side)
        for (size_t i = 0; i < fixture->terms; ++i) {
            const uint32_t divisor = fractions->divisors[side][i % 4];
            data->denominators[side][i] = divisor;
            data->encoded.numbers[side][i].denominator = (MeshIntegerInput){1, 1, &data->denominators[side][i]};
            /* The reference works on exact integer lifts. The API input
             * keeps the original independent numerator/denominator pairs. */
            fixture->input[side][i].coefficient *= fractions->common[side] / divisor;
        }
}

static void qsp_import(MeshContext *ctx, const SpFixture *f, const QspEncoding *data, MeshValue *pair[2])
{
    const SpEncoding *encoded = &data->encoded;
    for (size_t side = 0; side < 2; ++side) {
        const MeshSymbolicInput model = {f->axes, f->terms, encoded->ids, encoded->masks[side],
                                         encoded->numbers[side], MESH_DOMAIN_Q};
        CHECK(mesh_value_import(ctx, "polynomial.boolean_sparse@1", &model, sizeof model, &pair[side]));
    }
}

static void qsp_decode(MeshContext *ctx, const SpFixture *f, const MeshValue *product, const size_t *points,
                       char output[QSP_POINTS][CANONICAL_BYTES])
{
    uint64_t coords[SP_AXES];
    const MeshAttr indices = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {coords, f->axes}};
    const MeshRequest evaluate = {"function.evaluate", &indices, 1};
    const MeshValue *args[] = {product};
    for (size_t p = 0; p < QSP_POINTS; ++p) {
        for (size_t a = 0; a < f->axes; ++a)
            coords[a] = (f->points[points[p]][a / 64] >> (a % 64)) & 1u;
        MeshValue *value = NULL;
        MeshBlob text = {0};
        CHECK(mesh_call_specialist(ctx, "S23.boolean.evaluate.v1", &evaluate, args, 1, NULL, &value));
        CHECK(mesh_value_export(ctx, value, "text/canonical", NULL, 0, &text));
        if (!text.size || text.size >= CANONICAL_BYTES)
            exit(2);
        memcpy(output[p], text.data, text.size);
        output[p][text.size] = '\0';
        mesh_blob_release(ctx, &text);
        mesh_value_release(value);
    }
}

static void qsp_require(char actual[QSP_POINTS][CANONICAL_BYTES],
                        char expected[QSP_POINTS][CANONICAL_BYTES])
{
    for (size_t i = 0; i < QSP_POINTS; ++i)
        if (strcmp(actual[i], expected[i])) {
            fprintf(stderr, "Rational support product observation %zu: got %s, expected %s\n",
                    i, actual[i], expected[i]);
            exit(2);
        }
}

static void qsp_case(size_t axes, size_t terms, size_t degree, unsigned width, size_t profile, uint32_t seed)
{
    const PbOperation operation = {.request = {"function.multiply", NULL, 0}, .pin = "S23.boolean.multiply.v1",
                                   .inputs = 2, .leading_inputs = 2};
    const double start = now();
    SpFixture f = sp_fixture(axes, terms, degree, width, MESH_DOMAIN_Q, seed);
    const double construction = now() - start;
    const size_t points[] = {0, axes == 4 ? 15u : 1u, 5, 11};
    const double encode_start = now();
    QspEncoding data;
    qsp_encode(&f, profile, &data);
    const double encoding = now() - encode_start;
    const QspProfile *fractions = &qsp_profiles[profile];
    const uint64_t common = (uint64_t)fractions->common[0] * fractions->common[1];
    char expected[QSP_POINTS][CANONICAL_BYTES], observed[QSP_POINTS][CANONICAL_BYTES];
    size_t output_bytes = 0;
    uint64_t checksum = 0;
    for (size_t p = 0; p < QSP_POINTS; ++p) {
        fraction_text(expected[p], sp_point_product(&f, f.points[points[p]]), common);
        const size_t bytes = strlen(expected[p]) + 1;
        output_bytes += bytes;
        for (size_t i = 0; i < bytes; ++i)
            checksum = checksum * UINT64_C(1099511628211) + (unsigned char)expected[p][i];
    }

    const size_t candidate_bytes = terms * terms * sizeof(SpTerm);
    const size_t cells = axes <= 16 ? (size_t)1 << axes : 0;
    const size_t reference_fixed = sizeof f + sizeof observed;
    const size_t dense_peak = reference_fixed + cells * sizeof(int64_t);
    const size_t structured_peak = reference_fixed + 2 * candidate_bytes;
    if (dense_peak > SP_BYTE_CAP || structured_peak > SP_BYTE_CAP)
        exit(2);
    double structured[REPS], structured_decode[REPS], explicit[REPS], explicit_decode[REPS];
    size_t used = 0;
    for (size_t repeat = 0; repeat < REPS; ++repeat) {
        double mark = now();
        SpTerm *candidate = malloc(candidate_bytes), *scratch = malloc(candidate_bytes);
        if (!candidate || !scratch)
            exit(2);
        used = sp_structured(&f, candidate, scratch);
        free(scratch);
        structured[repeat] = now() - mark;
        mark = now();
        for (size_t p = 0; p < QSP_POINTS; ++p)
            fraction_text(observed[p], sp_evaluate(candidate, used, f.points[points[p]], f.words), common);
        structured_decode[repeat] = now() - mark;
        free(candidate);
        qsp_require(observed, expected);
        if (cells) {
            mark = now();
            int64_t *table = malloc(cells * sizeof *table);
            if (!table)
                exit(2);
            for (size_t i = 0; i < cells; ++i) {
                const uint64_t point[] = {i};
                table[i] = sp_point_product(&f, point);
            }
            explicit[repeat] = now() - mark;
            mark = now();
            for (size_t p = 0; p < QSP_POINTS; ++p)
                fraction_text(observed[p], table[f.points[points[p]][0]], common);
            explicit_decode[repeat] = now() - mark;
            free(table);
            qsp_require(observed, expected);
        }
    }

    MeshConfig config = pb_config(reference_fixed + axes * sizeof(uint64_t), sizeof data);
    config.budget.work_units = qsp_work;
    MeshPolicy policy = mesh_policy_default();
    policy.result_format = "polynomial.boolean_sparse@1";
    double samples[3][REPS], decoding[3][REPS], imported = 0, planned = 0;
    size_t call_work[3] = {0}, read_work[3] = {0}, stored = 0, output_stored = 0, peak = 0,
           import_work = 0, plan_work = 0, result_bits = 0;
    for (size_t method = 0; method < 3; ++method) {
        size_t repeat = 0;
        for (size_t batch = 0; batch < sizeof qsp_batches / sizeof *qsp_batches; ++batch) {
            MeshContext *ctx = NULL;
            CHECK(mesh_context_create(&config, &ctx));
            MeshValue *operands[2] = {NULL, NULL};
            const double import_start = now();
            qsp_import(ctx, &f, &data, operands);
            if (!method && !batch) {
                imported = now() - import_start;
                import_work = mesh_context_usage(ctx).charged_work;
            }
            const MeshValue *pair[] = {operands[0], operands[1]};
            PbPlan plan = {0};
            if (method == 2) {
                plan = pb_compile(ctx, &operation, pair, &policy);
                if (!batch) {
                    planned = plan.elapsed;
                    plan_work = plan.work;
                    stored = plan.stored;
                }
            }
            for (size_t j = 0; j < qsp_batches[batch]; ++j, ++repeat) {
                size_t before = mesh_context_usage(ctx).charged_work;
                double mark = now();
                MeshValue *out = pb_run(ctx, &operation, pair, &policy, &plan, method);
                samples[method][repeat] = now() - mark;
                const size_t charged = mesh_context_usage(ctx).charged_work - before;
                MeshValueInfo info;
                CHECK(mesh_value_describe(out, &info));
                if (info.domain != MESH_DOMAIN_Q || strcmp(info.format_id, policy.result_format) ||
                    info.terms_upper != used || (repeat && charged != call_work[method]))
                    exit(2);
                call_work[method] = charged;
                output_stored = info.stored_bytes;
                result_bits = info.coefficient_bits_upper;
                before = mesh_context_usage(ctx).charged_work;
                mark = now();
                qsp_decode(ctx, &f, out, points, observed);
                decoding[method][repeat] = now() - mark;
                const size_t read = mesh_context_usage(ctx).charged_work - before;
                if (repeat && read != read_work[method])
                    exit(2);
                read_work[method] = read;
                qsp_require(observed, expected);
                mesh_value_release(out);
            }
            const size_t high = mesh_context_usage(ctx).peak_bytes;
            if (high > peak)
                peak = high;
            mesh_plan_release(plan.plan);
            mesh_graph_release(plan.graph);
            mesh_value_release(operands[1]);
            mesh_value_release(operands[0]);
            CHECK(mesh_context_destroy(ctx));
        }
        if (repeat != REPS)
            exit(2);
    }

    printf("rational_support_product axes=%zu terms=%zu degree_cap=%zu width=%u profile=%zu seed=%" PRIu32
           " logical=2^%zu candidates=%zu result_terms=%zu result_bits=%zu common_denominator=%" PRIu64
           " output=4_canonical:%zu checksum=%" PRIu64 " input_bytes=%zu encoding_bytes=%zu stored_bytes=%zu"
           " product_bytes=%zu peak_bytes=%zu structured_peak_bytes=%zu cap_bytes=%d"
           " work_cap_per_batch=%zu batch_repetitions=3/2/2"
           " import_work=%zu plan_work=%zu direct_work=%zu routed_work=%zu reuse_work=%zu"
           " direct_decode_work=%zu routed_decode_work=%zu reuse_decode_work=%zu"
           " construction_us=%.3f encoding_us=%.3f import_us=%.3f plan_us=%.3f",
           axes, terms, degree, width, profile, seed, axes, terms * terms, used, result_bits, common,
           output_bytes, checksum, sizeof f, sizeof data, stored, output_stored, peak,
           structured_peak, SP_BYTE_CAP, qsp_work, import_work, plan_work, call_work[0], call_work[1],
           call_work[2], read_work[0], read_work[1], read_work[2], construction * 1e6, encoding * 1e6,
           imported * 1e6, planned * 1e6);
    report("structured", structured);
    report("structured_decode", structured_decode);
    if (cells) {
        printf(" explicit_peak_bytes=%zu", dense_peak);
        report("enumeration", explicit);
        report("enumeration_decode", explicit_decode);
    } else {
        printf(" explicit_required_bytes=%zu+8*2^%zu enumeration=not_run_analytic_byte_cap", reference_fixed, axes);
    }
    report("direct", samples[0]);
    report("direct_decode", decoding[0]);
    report("routed", samples[1]);
    report("routed_decode", decoding[1]);
    report("reuse", samples[2]);
    report("reuse_decode", decoding[2]);
    putchar('\n');
}

static void benchmark_rational_support_products(void)
{
    const size_t axes[] = {4, 8, 16, 32, 64, 128, 130};
    const size_t counts[] = {4, 16, 24}, degrees[] = {1, 9, 23};
    for (uint32_t seed = 1; seed <= 3; ++seed) {
        for (size_t i = 0; i < sizeof axes / sizeof *axes; ++i)
            qsp_case(axes[i], 8, 3, 6, 0, seed);
        for (size_t i = 0; i < sizeof counts / sizeof *counts; ++i)
            qsp_case(130, counts[i], 3, 6, 0, seed);
        for (size_t i = 0; i < sizeof degrees / sizeof *degrees; ++i)
            qsp_case(130, 8, degrees[i], 6, 0, seed);
        qsp_case(130, 8, 3, 2, 0, seed);
        qsp_case(130, 8, 3, 13, 0, seed);
        qsp_case(130, 8, 3, 6, 1, seed);
        qsp_case(16, 8, 4, 6, 1, seed);
        qsp_case(130, 16, 9, 10, 1, seed);
    }
}

#endif
