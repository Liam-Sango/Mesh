#ifndef MESH_COMPARATIVE_BOOLEAN_PRODUCT_INCLUDED
#define MESH_COMPARATIVE_BOOLEAN_PRODUCT_INCLUDED

enum { SP_AXES = 130, SP_WORDS = 3, SP_TERMS = 24, SP_POINTS = 16, SP_BYTE_CAP = 8 * 1024 * 1024 };

typedef struct {
    uint64_t support[SP_WORDS];
    int64_t coefficient;
} SpTerm;

typedef struct {
    size_t axes, terms, words;
    MeshDomain domain;
    SpTerm input[2][SP_TERMS];
    uint64_t points[SP_POINTS][SP_WORDS];
} SpFixture;

typedef struct {
    uint64_t ids[SP_AXES], masks[2][SP_TERMS * SP_WORDS];
    uint32_t magnitudes[2][SP_TERMS];
    MeshNumberInput numbers[2][SP_TERMS];
} SpEncoding;

static int sp_compare(const void *left, const void *right)
{
    const SpTerm *a = left, *b = right;
    for (size_t w = 0; w < SP_WORDS; ++w)
        if (a->support[w] != b->support[w])
            return a->support[w] < b->support[w] ? -1 : 1;
    return 0;
}

static SpFixture sp_fixture(size_t axes, size_t terms, size_t degree, unsigned width,
                            MeshDomain domain, uint32_t seed)
{
    SpFixture f = {.axes = axes, .terms = terms, .words = (axes + 63) / 64, .domain = domain};
    const uint32_t half_width = UINT32_C(1) << (width - 1);
    for (size_t side = 0; side < 2; ++side) {
        f.input[side][0].coefficient = 1;
        for (size_t i = 1; i < terms; ++i) {
            SpTerm candidate;
            bool duplicate;
            do {
                candidate = (SpTerm){0};
                size_t count = 1 + (matrix_word(&seed) >> 8) % degree;
                while (count) {
                    const size_t axis = (matrix_word(&seed) >> 8) % axes;
                    if (!(candidate.support[axis / 64] & (UINT64_C(1) << (axis % 64)))) {
                        candidate.support[axis / 64] |= UINT64_C(1) << (axis % 64);
                        --count;
                    }
                }
                duplicate = false;
                for (size_t j = 0; j < i; ++j)
                    if (!sp_compare(&candidate, &f.input[side][j]))
                        duplicate = true;
            } while (duplicate);
            const uint32_t word = matrix_word(&seed);
            const int64_t magnitude = half_width + (word >> 9) % half_width;
            candidate.coefficient = domain == MESH_DOMAIN_GF2 ? 1 : word & 128u ? -magnitude : magnitude;
            f.input[side][i] = candidate;
        }
        qsort(f.input[side], terms, sizeof f.input[side][0], sp_compare);
    }

    if (axes == 4) {
        for (size_t i = 0; i < SP_POINTS; ++i)
            f.points[i][0] = i;
    } else {
        for (size_t a = 0; a < axes; ++a) {
            f.points[1][a / 64] |= UINT64_C(1) << (a % 64);
            for (size_t p = 2; p < SP_POINTS; ++p)
                if ((matrix_word(&seed) >> 28) >= p / 3)
                    f.points[p][a / 64] |= UINT64_C(1) << (a % 64);
        }
    }
    return f;
}

static void sp_encode(const SpFixture *f, SpEncoding *encoding)
{
    for (size_t axis = 0; axis < f->axes; ++axis)
        encoding->ids[axis] = 100 + 3 * axis;
    for (size_t side = 0; side < 2; ++side) {
        for (size_t i = 0; i < f->terms; ++i) {
            const SpTerm *term = &f->input[side][i];
            memcpy(encoding->masks[side] + i * f->words, term->support, f->words * sizeof(uint64_t));
            encoding->magnitudes[side][i] = (uint32_t)(term->coefficient < 0 ? -term->coefficient : term->coefficient);
            encoding->numbers[side][i] = (MeshNumberInput){
                .numerator = {term->coefficient < 0 ? -1 : 1, 1, &encoding->magnitudes[side][i]},
            };
        }
    }
}

static int64_t sp_evaluate(const SpTerm *terms, size_t count, const uint64_t *point, size_t words)
{
    int64_t result = 0;
    for (size_t i = 0; i < count; ++i) {
        bool selected = true;
        for (size_t w = 0; w < words && selected; ++w)
            selected = (point[w] & terms[i].support[w]) == terms[i].support[w];
        if (selected)
            result += terms[i].coefficient;
    }
    return result;
}

static void sp_sort(SpTerm *terms, SpTerm *scratch, size_t count)
{
    for (size_t run = 1; run < count; run *= 2) {
        for (size_t first = 0; first < count; first += 2 * run) {
            const size_t middle = first + run < count ? first + run : count;
            const size_t end = first + 2 * run < count ? first + 2 * run : count;
            size_t left = first, right = middle;
            for (size_t out = first; out < end; ++out) {
                if (right == end || (left < middle && sp_compare(&terms[left], &terms[right]) <= 0))
                    scratch[out] = terms[left++];
                else
                    scratch[out] = terms[right++];
            }
        }
        memcpy(terms, scratch, count * sizeof *terms);
    }
}

/* Produce the conventional compact product by sorting the candidate array
 * once and coalescing runs. The oracle multiplies the evaluated inputs. */
static size_t sp_structured(const SpFixture *f, SpTerm *candidates, SpTerm *scratch)
{
    size_t count = 0;
    for (size_t i = 0; i < f->terms; ++i)
        for (size_t j = 0; j < f->terms; ++j) {
            const SpTerm *left = &f->input[0][i], *right = &f->input[1][j];
            SpTerm term = {.coefficient = left->coefficient * right->coefficient};
            for (size_t w = 0; w < f->words; ++w)
                term.support[w] = left->support[w] | right->support[w];
            candidates[count++] = term;
        }
    sp_sort(candidates, scratch, count);
    size_t used = 0, first = 0;
    while (first < count) {
        const SpTerm *support = &candidates[first];
        int64_t coefficient = 0;
        size_t last = first;
        do {
            coefficient += candidates[last++].coefficient;
        } while (last < count && !sp_compare(support, &candidates[last]));
        if (f->domain == MESH_DOMAIN_GF2)
            coefficient %= 2;
        if (coefficient) {
            candidates[used] = *support;
            candidates[used++].coefficient = coefficient;
        }
        first = last;
    }
    return used;
}

static int64_t sp_point_product(const SpFixture *f, const uint64_t *point)
{
    const int64_t result = sp_evaluate(f->input[0], f->terms, point, f->words) *
                           sp_evaluate(f->input[1], f->terms, point, f->words);
    return f->domain == MESH_DOMAIN_GF2 ? result % 2 : result;
}

static void sp_verify(const SpFixture *f, const int64_t values[SP_POINTS])
{
    for (size_t p = 0; p < SP_POINTS; ++p)
        if (values[p] != sp_point_product(f, f->points[p]))
            exit(2);
}

static void sp_decode(MeshContext *ctx, const SpFixture *f, const MeshValue *product, int64_t values[SP_POINTS])
{
    uint64_t coords[SP_AXES];
    const MeshAttr indices = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {coords, f->axes}};
    const MeshRequest evaluate = {"function.evaluate", &indices, 1};
    const MeshValue *args[] = {product};
    for (size_t p = 0; p < SP_POINTS; ++p) {
        for (size_t a = 0; a < f->axes; ++a)
            coords[a] = (f->points[p][a / 64] >> (a % 64)) & 1u;
        MeshValue *value = NULL;
        CHECK(mesh_call_specialist(ctx, "S23.boolean.evaluate.v1", &evaluate, args, 1, NULL, &value));
        CHECK(mesh_value_get_i64(ctx, value, &values[p]));
        mesh_value_release(value);
    }
}

static void sp_product_case(size_t axes, size_t terms, size_t degree, unsigned width,
                            MeshDomain domain, uint32_t seed)
{
    const PbOperation operation = {
        .request = {"function.multiply", NULL, 0},
        .pin = "S23.boolean.multiply.v1", .inputs = 2, .leading_inputs = 2,
    };
    const double start = now();
    const SpFixture f = sp_fixture(axes, terms, degree, width, domain, seed);
    const double construction = now() - start;
    const size_t source_bytes = sizeof f, candidate_bytes = terms * terms * sizeof(SpTerm);
    const size_t result_bytes = SP_POINTS * sizeof(int64_t);
    const size_t explicit_cells = axes <= 16 ? (size_t)1 << axes : 0;
    const size_t explicit_bytes = source_bytes + result_bytes + explicit_cells * sizeof(int64_t);
    const size_t structured_peak = source_bytes + result_bytes + 2 * candidate_bytes;
    if (structured_peak > SP_BYTE_CAP || (explicit_cells && explicit_bytes > SP_BYTE_CAP))
        exit(2);
    double structured[REPS], structured_decode[REPS], explicit[REPS], explicit_decode[REPS];
    size_t stored_terms = 0;
    int64_t values[SP_POINTS];
    uint64_t checksum = 0;
    for (size_t p = 0; p < SP_POINTS; ++p)
        checksum = checksum * UINT64_C(1099511628211) + (uint64_t)sp_point_product(&f, f.points[p]);
    for (size_t trial = 0; trial < REPS; ++trial) {
        double mark = now();
        SpTerm *candidates = malloc(candidate_bytes), *scratch = malloc(candidate_bytes);
        if (!candidates || !scratch)
            exit(2);
        stored_terms = sp_structured(&f, candidates, scratch);
        free(scratch);
        structured[trial] = now() - mark;
        mark = now();
        for (size_t p = 0; p < SP_POINTS; ++p) {
            const int64_t sum = sp_evaluate(candidates, stored_terms, f.points[p], f.words);
            values[p] = domain == MESH_DOMAIN_GF2 ? sum % 2 : sum;
        }
        structured_decode[trial] = now() - mark;
        sp_verify(&f, values);
        free(candidates);
        if (explicit_cells) {
            mark = now();
            int64_t *dense = malloc(explicit_cells * sizeof *dense);
            if (!dense)
                exit(2);
            for (size_t p = 0; p < explicit_cells; ++p) {
                const uint64_t point[] = {p};
                dense[p] = sp_point_product(&f, point);
            }
            explicit[trial] = now() - mark;
            mark = now();
            for (size_t p = 0; p < SP_POINTS; ++p)
                values[p] = dense[f.points[p][0]];
            explicit_decode[trial] = now() - mark;
            sp_verify(&f, values);
            free(dense);
        }
    }

    MeshConfig config = pb_config(source_bytes + result_bytes + axes * sizeof(uint64_t), sizeof(SpEncoding));
    config.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    CHECK(mesh_context_create(&config, &ctx));
    SpEncoding encoding;
    const double encode_start = now();
    sp_encode(&f, &encoding);
    const double encoding_time = now() - encode_start;
    MeshValue *values_in[2] = {NULL, NULL};
    const double import_start = now();
    for (size_t side = 0; side < 2; ++side) {
        const MeshSymbolicInput typed = {f.axes, f.terms, encoding.ids, encoding.masks[side],
                                         encoding.numbers[side], f.domain};
        CHECK(mesh_value_import(ctx, "polynomial.boolean_sparse@1", &typed, sizeof typed, &values_in[side]));
    }
    const double import = now() - import_start;
    const size_t import_work = mesh_context_usage(ctx).charged_work;
    const MeshValue *pair[] = {values_in[0], values_in[1]};
    MeshPolicy policy = mesh_policy_default();
    policy.result_format = "polynomial.boolean_sparse@1";
    const PbPlan plan = pb_compile(ctx, &operation, pair, &policy);
    double sample[3][REPS], decode[3][REPS];
    size_t call_work[3] = {0}, decode_work[3] = {0}, product_bytes = 0;
    for (size_t trial = 0; trial < REPS; ++trial) {
        for (size_t method = 0; method < 3; ++method) {
            size_t before = mesh_context_usage(ctx).charged_work;
            double mark = now();
            MeshValue *result = pb_run(ctx, &operation, pair, &policy, &plan, method);
            sample[method][trial] = now() - mark;
            const size_t work = mesh_context_usage(ctx).charged_work - before;
            if (trial && call_work[method] != work)
                exit(2);
            call_work[method] = work;
            MeshValueInfo info;
            CHECK(mesh_value_describe(result, &info));
            if (info.terms_upper != stored_terms || info.domain != domain || strcmp(info.format_id, policy.result_format))
                exit(2);
            product_bytes = info.stored_bytes;
            before = mesh_context_usage(ctx).charged_work;
            mark = now();
            sp_decode(ctx, &f, result, values);
            decode[method][trial] = now() - mark;
            const size_t reads = mesh_context_usage(ctx).charged_work - before;
            if (trial && decode_work[method] != reads)
                exit(2);
            decode_work[method] = reads;
            sp_verify(&f, values);
            mesh_value_release(result);
        }
    }
    const size_t mesh_peak = mesh_context_usage(ctx).peak_bytes;

    printf("boolean_support_product axes=%zu terms=%zu degree_cap=%zu width=%u seed=%u domain=%s"
           " logical=2^%zu candidates=%zu result_terms=%zu output=%d_i64:%zu checksum=%" PRIu64
           " input_bytes=%zu encoding_bytes=%zu stored_bytes=%zu product_bytes=%zu"
           " peak_bytes=%zu structured_peak_bytes=%zu cap_bytes=%d"
           " import_work=%zu plan_work=%zu direct_work=%zu routed_work=%zu reuse_work=%zu"
           " direct_decode_work=%zu routed_decode_work=%zu reuse_decode_work=%zu"
           " construction_us=%.3f encoding_us=%.3f import_us=%.3f plan_us=%.3f",
           axes, terms, degree, width, (unsigned)seed, domain == MESH_DOMAIN_GF2 ? "GF2" : "Z",
           axes, terms * terms, stored_terms, SP_POINTS, result_bytes, checksum,
           source_bytes, sizeof encoding, plan.stored, product_bytes,
           mesh_peak, structured_peak, SP_BYTE_CAP,
           import_work, plan.work, call_work[0], call_work[1], call_work[2],
           decode_work[0], decode_work[1], decode_work[2],
           construction * 1e6, encoding_time * 1e6, import * 1e6, plan.elapsed * 1e6);
    report("structured", structured);
    report("structured_decode", structured_decode);
    if (explicit_cells) {
        printf(" explicit_peak_bytes=%zu", explicit_bytes);
        report("enumeration", explicit);
        report("enumeration_decode", explicit_decode);
    } else {
        printf(" explicit_required_bytes=%zu+8*2^%zu enumeration=not_run_analytic_byte_cap",
               source_bytes + result_bytes, axes);
    }
    report("direct", sample[0]);
    report("direct_decode", decode[0]);
    report("routed", sample[1]);
    report("routed_decode", decode[1]);
    report("reuse", sample[2]);
    report("reuse_decode", decode[2]);
    putchar('\n');
    mesh_plan_release(plan.plan);
    mesh_graph_release(plan.graph);
    mesh_value_release(values_in[1]);
    mesh_value_release(values_in[0]);
    CHECK(mesh_context_destroy(ctx));
}

static void benchmark_boolean_support_products(void)
{
    for (uint32_t seed = 1; seed <= 3; ++seed) {
        const size_t axes[] = {4, 8, 16, 32, 64, 128, 130};
        const size_t terms[] = {4, 16, 24}, degrees[] = {1, 12, 43};
        for (size_t i = 0; i < sizeof axes / sizeof *axes; ++i)
            sp_product_case(axes[i], 8, 3, 12, MESH_DOMAIN_Z, seed);
        for (size_t i = 0; i < sizeof terms / sizeof *terms; ++i)
            sp_product_case(130, terms[i], 3, 12, MESH_DOMAIN_Z, seed);
        for (size_t i = 0; i < sizeof degrees / sizeof *degrees; ++i)
            sp_product_case(130, 8, degrees[i], 12, MESH_DOMAIN_Z, seed);
        sp_product_case(130, 8, 3, 4, MESH_DOMAIN_Z, seed);
        sp_product_case(130, 8, 3, 20, MESH_DOMAIN_Z, seed);
        sp_product_case(8, 8, 3, 1, MESH_DOMAIN_GF2, seed);
        sp_product_case(130, 16, 12, 1, MESH_DOMAIN_GF2, seed);
    }
}

#endif
