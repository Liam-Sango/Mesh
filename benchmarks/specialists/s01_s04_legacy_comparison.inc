typedef enum { LEGACY_COMPARE_AFFINE, LEGACY_COMPARE_MODULAR, LEGACY_COMPARE_XOR } LegacyCompareEncoding;

typedef struct { size_t count; int64_t fields[3]; } LegacyCompareResult;
typedef struct {
    LegacyCompareEncoding encoding;
    const void *input[2];
    size_t input_size, units[2], width, resident;
    LegacyCompareResult expected;
} LegacyCompareWorkCase;
typedef struct {
    MeshApiStatus status;
    const char *stage;
    size_t work, peak, importing, comparing, decoding, emitted;
} LegacyCompareWorkTrial;

static LegacyCompareResult legacy_compare_result(size_t matches, size_t points, int64_t witness)
{
    return (LegacyCompareResult){witness < 0 ? 2 : 3, {(int64_t)matches, (int64_t)(points - matches), witness}};
}

static uint64_t legacy_compare_affine_point(const MeshModularAffineInput *model, uint64_t point, uint64_t mask)
{
    for (size_t i = 0; i < model->stage_count; ++i) {
        const MeshIntegerAffine m = model->stages[i];
        point = ((uint64_t)m.scale * point + (uint64_t)m.offset) & mask;
    }
    return point;
}

static LegacyCompareResult legacy_compare_affine_reference(const LegacyCompareWorkCase *test, bool explicit)
{
    MeshModularAffineInput model[2];
    for (size_t i = 0; i < 2; ++i) {
        model[i] = test->encoding == LEGACY_COMPARE_MODULAR ? *(const MeshModularAffineInput *)test->input[i]
                                                            : (MeshModularAffineInput){test->width, test->input[i], 1};
        if (!model[i].stages || model[i].stage_count != test->units[i] || model[i].bits != test->width) exit(2);
    }
    const size_t points = (size_t)1 << test->width;
    const uint64_t mask = points - 1;
    if (explicit) {
        size_t matches = 0;
        int64_t witness = -1;
        for (size_t i = 0; i < points; ++i) {
            const uint64_t left = legacy_compare_affine_point(&model[0], i, mask);
            const uint64_t right = legacy_compare_affine_point(&model[1], i, mask);
            if (left == right) ++matches;
            else if (witness < 0) witness = (int64_t)i;
        }
        return legacy_compare_result(matches, points, witness);
    }
    uint64_t scale[2] = {1, 1}, offset[2] = {0, 0};
    for (size_t i = 0; i < 2; ++i)
        for (size_t j = 0; j < model[i].stage_count; ++j) {
            const MeshIntegerAffine m = model[i].stages[j];
            scale[i] = ((uint64_t)m.scale * scale[i]) & mask;
            offset[i] = ((uint64_t)m.scale * offset[i] + (uint64_t)m.offset) & mask;
        }
    const uint64_t delta_scale = (scale[0] - scale[1]) & mask, delta_offset = (offset[0] - offset[1]) & mask;
    const uint64_t kernel = delta_scale ? delta_scale & (UINT64_C(0) - delta_scale) : points;
    const size_t matches = delta_offset & (kernel - 1) ? 0 : (size_t)kernel;
    return legacy_compare_result(matches, points, matches == points ? -1 : (delta_offset ? 0 : 1));
}

static LegacyCompareResult legacy_compare_xor_reference(const LegacyCompareWorkCase *test, bool explicit)
{
    const MeshNonlinearMap *left = test->input[0], *right = test->input[1];
    for (unsigned i = 0; i < 16; ++i)
        if (left->mask[i] > 15 || right->mask[i] > 15) exit(2);
    const size_t points = (size_t)1 << test->width, visits = explicit ? points : 16;
    size_t matches = 0;
    int64_t witness = -1;
    for (size_t i = 0; i < visits; ++i) {
        size_t context = i;
        /* For at most sixteen input bits, XOR-folding combines all four
         * groups of four bits into their parity context. */
        if (explicit) {
            context ^= context >> 8;
            context ^= context >> 4;
            context &= 15;
        }
        const size_t a = i ^ left->mask[context], b = i ^ right->mask[context];
        if (a == b) ++matches;
        else if (witness < 0) witness = (int64_t)i;
    }
    if (!explicit) matches <<= test->width - 4;
    return legacy_compare_result(matches, points, witness);
}

static RecurrenceWorkCap legacy_compare_reference_cap(const LegacyCompareWorkCase *test, bool explicit)
{
    const size_t points = (size_t)1 << test->width, stages = test->units[0] + test->units[1];
    const size_t output = test->expected.count * sizeof(int64_t);
    /* §02 mesh.work.v1 source ceilings. The affine references reserve
     * typed descriptors and width checks, multiply/add, mask, array reads
     * and loop control per stage, plus fixed-point difference and kernel
     * operations. The XOR jobs validate both tables and charge each context
     * visit for parity folding where used, loads, XORs, equality, witness
     * and count updates. Explicit jobs visit every point, retaining only
     * the requested counts and witness. Charge each emitted i64 byte. */
    size_t computation = 0;
    if (test->encoding == LEGACY_COMPARE_XOR)
        computation = 32 * 16 + 48 * (explicit ? points : 16);
    else
        computation = explicit ? points * (48 + 32 * stages) : 64 * stages + 64;
    return (RecurrenceWorkCap){256 + computation + output,
                              test->resident + sizeof(LegacyCompareResult) + 256 + output};
}

static MeshApiStatus legacy_compare_reference_at_cap(const LegacyCompareWorkCase *test, bool explicit,
                                                    RecurrenceWorkCap bound, RecurrenceWorkCap cap,
                                                    LegacyCompareResult *out)
{
    if (cap.work < bound.work || cap.bytes < bound.bytes) return MESH_BUDGET;
    if (test->width < 4 || test->width > 16 || !test->input[0] || !test->input[1]) exit(2);
    *out = test->encoding == LEGACY_COMPARE_XOR ? legacy_compare_xor_reference(test, explicit)
                                                : legacy_compare_affine_reference(test, explicit);
    return MESH_OK;
}

static MeshApiStatus legacy_compare_reference_trial(const LegacyCompareWorkCase *test, bool explicit,
                                                    RecurrenceWorkCap bound, RecurrenceWorkCap cap)
{
    LegacyCompareResult result = {0, {-1, -1, -1}};
    const MeshApiStatus status = legacy_compare_reference_at_cap(test, explicit, bound, cap, &result);
    const LegacyCompareResult expected = status == MESH_OK ? test->expected : (LegacyCompareResult){0, {-1, -1, -1}};
    if (result.count != expected.count || memcmp(result.fields, expected.fields, sizeof result.fields)) exit(2);
    return status;
}

static LegacyCompareWorkTrial legacy_compare_mesh_at_cap(const LegacyCompareWorkCase *test, bool pinned,
                                                         RecurrenceWorkCap cap)
{
    const bool modular = test->encoding == LEGACY_COMPARE_MODULAR, control = test->encoding == LEGACY_COMPARE_XOR;
    const char *format = modular ? "map.modular_affine@1" : control ? "legacy.nonlinear_map@1" : "legacy.integer_affine@1";
    const char *pin = modular ? "S01.modular.compare.v1" : control ? "S04.xor.compare.v1" : "S01.affine.compare.v1";
    const MeshAttr bits = {.key = "bits", .kind = MESH_ATTR_U64, .as.u64 = test->width};
    const MeshRequest request = {"map.compare", modular ? NULL : &bits, modular ? 0 : 1};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = cap.work;
    config.budget.live_bytes = cap.bytes;
    config.budget.resident_bytes = test->resident;
    config.budget.output_bytes = test->expected.count * sizeof(int64_t);
    MeshContext *ctx = NULL;
    MeshValue *inputs[2] = {NULL, NULL}, *answer = NULL;
    LegacyCompareWorkTrial trial = {.status = mesh_context_create(&config, &ctx), .stage = "context"};
    if (trial.status == MESH_OK) {
        for (size_t i = 0; i < 2 && trial.status == MESH_OK; ++i) {
            trial.stage = i ? "import_right" : "import_left";
            trial.status = mesh_value_import(ctx, format, test->input[i], test->input_size, &inputs[i]);
            if (trial.status != MESH_OK && inputs[i]) exit(2);
        }
        trial.importing = mesh_context_usage(ctx).charged_work;
    }
    if (trial.status == MESH_OK) {
        const MeshValue *operands[] = {inputs[0], inputs[1]};
        MeshValue *result = inputs[0];
        trial.stage = "compare";
        trial.status = pinned ? mesh_call_specialist(ctx, pin, &request, operands, 2, NULL, &result)
                              : mesh_call(ctx, &request, operands, 2, NULL, &result);
        trial.comparing = mesh_context_usage(ctx).charged_work - trial.importing;
        if (trial.status == MESH_OK) answer = result;
        else if (result != inputs[0]) exit(2);
    }
    if (trial.status == MESH_OK) {
        MeshValueInfo info;
        size_t count = 0;
        CHECK(mesh_value_describe(answer, &info));
        CHECK(mesh_tuple_size(answer, &count));
        if (info.guarantee != MESH_PRECISION_EXACT || strcmp(info.format_id, "tuple@1") ||
            count != test->expected.count) exit(2);
        const size_t before = mesh_context_usage(ctx).charged_work;
        for (size_t i = 0; i < count && trial.status == MESH_OK; ++i) {
            MeshValue *child = answer;
            trial.stage = "child";
            trial.status = mesh_tuple_get(ctx, answer, i, &child);
            if (trial.status != MESH_OK) {
                if (child != answer) exit(2);
                break;
            }
            trial.stage = "decode";
            int64_t value = -1;
            trial.status = mesh_value_get_i64(ctx, child, &value);
            if (value != (trial.status == MESH_OK ? test->expected.fields[i] : -1)) exit(2);
            if (trial.status == MESH_OK) trial.emitted += sizeof(int64_t);
            mesh_value_release(child);
        }
        trial.decoding = mesh_context_usage(ctx).charged_work - before;
        if (trial.status == MESH_OK) trial.stage = "complete";
    }
    if (trial.status != MESH_BUDGET) CHECK(trial.status);
    if (ctx) {
        const MeshAccounting used = mesh_context_usage(ctx);
        trial.work = used.charged_work;
        trial.peak = used.peak_bytes;
        if (strcmp(used.work_model, "mesh.work.v1") || trial.work > cap.work || trial.peak > cap.bytes ||
            used.emitted_bytes != trial.emitted) exit(2);
        mesh_value_release(answer);
        mesh_value_release(inputs[1]);
        mesh_value_release(inputs[0]);
        CHECK(mesh_context_destroy(ctx));
    }
    return trial;
}

static size_t legacy_compare_mesh_minimum(const LegacyCompareWorkCase *test, bool pinned, RecurrenceWorkCap cap,
                                          bool bytes)
{
    size_t *limit = bytes ? &cap.bytes : &cap.work;
    size_t lo = 0, hi = *limit;
    CHECK(legacy_compare_mesh_at_cap(test, pinned, cap).status);
    while (hi - lo > 1) {
        *limit = lo + (hi - lo) / 2;
        if (legacy_compare_mesh_at_cap(test, pinned, cap).status == MESH_OK) hi = *limit;
        else lo = *limit;
    }
    return hi;
}

static void legacy_compare_work_case(const LegacyCompareWorkCase *test, size_t profile, unsigned width, uint32_t seed)
{
    const bool control = test->encoding == LEGACY_COMPARE_XOR, modular = test->encoding == LEGACY_COMPARE_MODULAR;
    const RecurrenceWorkCap structured = legacy_compare_reference_cap(test, false);
    const RecurrenceWorkCap explicit = legacy_compare_reference_cap(test, true);
    const RecurrenceWorkCap search = {UINT32_MAX, 256 * 1024};
    const size_t reference_work = recurrence_cap_max(structured.work, explicit.work);
    const size_t initial_work = recurrence_cap_max(reference_work,
        recurrence_cap_max(legacy_compare_mesh_minimum(test, true, search, false),
                           legacy_compare_mesh_minimum(test, false, search, false)));
    const RecurrenceWorkCap fixed_work = {initial_work, search.bytes};
    const size_t bytes = recurrence_cap_max(recurrence_cap_max(structured.bytes, explicit.bytes),
        recurrence_cap_max(legacy_compare_mesh_minimum(test, true, fixed_work, true),
                           legacy_compare_mesh_minimum(test, false, fixed_work, true)));
    const RecurrenceWorkCap fixed_bytes = {initial_work, bytes};
    const size_t work = recurrence_cap_max(reference_work,
        recurrence_cap_max(legacy_compare_mesh_minimum(test, true, fixed_bytes, false),
                           legacy_compare_mesh_minimum(test, false, fixed_bytes, false)));
    for (size_t edge = 0; edge < 3; ++edge) {
        RecurrenceWorkCap cap = {work - (edge == 1), bytes - (edge == 2)};
        const bool fixed = edge == 1 && bench_fixed_limits(&cap.work, &cap.bytes);
        BenchTimes samples = {0};
        LegacyCompareWorkTrial direct = {.status = MESH_INTERNAL};
        LegacyCompareWorkTrial routed = {.status = MESH_INTERNAL};
        MeshApiStatus a = MESH_INTERNAL;
        MeshApiStatus b = MESH_INTERNAL;
        MEASURE_SET(edge == 0,
            MEASURE_TRIAL(samples.direct, direct, legacy_compare_mesh_at_cap(test, true, cap)),
            MEASURE_TRIAL(samples.routed, routed, legacy_compare_mesh_at_cap(test, false, cap)),
            MEASURE(samples.structured, a, legacy_compare_reference_trial(test, false, structured, cap)),
            MEASURE(samples.explicit_job, b, legacy_compare_reference_trial(test, true, explicit, cap)));
        const bool all = direct.status == MESH_OK && routed.status == MESH_OK && a == MESH_OK && b == MESH_OK;
        if (fixed) bench_finish_probe();
        if (!fixed && all != (edge == 0)) exit(2);
        print_times(&samples, edge == 0);
        printf("work_caps_%s%s encoding=%s bits=%zu left_units=%zu right_units=%zu width=%u %s=%zu seed=%" PRIu32
               " model=mesh.work.v1 limit=%s work_cap=%zu byte_cap=%zu output=i64:%zu arity=%zu"
               " agree=%" PRId64 " differ=%" PRId64 " witness=%" PRId64
               " structured=%s explicit=%s direct=%s routed=%s direct_stage=%s routed_stage=%s"
               " structured_upper_work=%zu explicit_upper_work=%zu reference_upper_bytes=%zu"
               " direct_work=%zu routed_work=%zu direct_peak=%zu routed_peak=%zu"
               " direct_import_work=%zu direct_compare_work=%zu direct_decode_work=%zu direct_emitted=%zu"
               " routed_import_work=%zu routed_compare_work=%zu routed_decode_work=%zu routed_emitted=%zu\n",
               control ? "s04_xor_compare" : "s01_affine_compare", edge ? "_adjacent" : "",
               modular ? "staged_modular" : control ? "legacy_four_control" : "legacy_affine",
               test->width, test->units[0], test->units[1], width, control ? "changed_rows" : "scale_shift", profile, seed,
               edge == 1 ? "work" : edge == 2 ? "bytes" : "common", cap.work, cap.bytes,
               test->expected.count * sizeof(int64_t), test->expected.count, test->expected.fields[0],
               test->expected.fields[1], test->expected.fields[2], recurrence_cap_status(a), recurrence_cap_status(b),
               recurrence_cap_status(direct.status), recurrence_cap_status(routed.status), direct.stage, routed.stage,
               structured.work, explicit.work, structured.bytes, direct.work, routed.work, direct.peak, routed.peak,
               direct.importing, direct.comparing, direct.decoding, direct.emitted,
               routed.importing, routed.comparing, routed.decoding, routed.emitted);
        if (!edge) bench_timing_next_row();
    }
}

static void legacy_compare_affine_work_case(size_t bits, size_t shift, size_t left, size_t right,
                                           unsigned width, uint32_t seed)
{
    enum { MAX_STAGES = 9 };
    if (left > MAX_STAGES || right > MAX_STAGES || !left || !right) exit(2);
    uint32_t random = seed;
    const uint32_t largest = (UINT32_C(1) << width) - 1;
    const size_t points = (size_t)1 << bits, kernel = (size_t)1 << shift;
    const uint32_t a = matrix_word(&random), b = matrix_word(&random);
    const MeshIntegerAffine base = {-(int64_t)(1 + (a >> 8) % largest), (int64_t)(1 + (b >> 8) % largest)};
    const int64_t delta = (a & 128u ? -3 : 3) * (int64_t)kernel;
    MeshIntegerAffine values[2] = {base, base};
    size_t matches = kernel;
    int64_t witness = 1;
    if (seed == 3) {
        /* Different integer coefficients give the same modular map. */
        values[1].scale += (int64_t)points;
        values[1].offset -= (int64_t)points;
        matches = points;
        witness = -1;
    } else {
        /* Removing an odd multiple of the kernel gives that exact gcd.
         * Equal offsets admit the zero residue. A unit offset admits none. */
        values[1].scale -= delta;
        if (seed == 2) {
            ++values[1].offset;
            matches = 0;
            witness = 0;
        }
    }
    const LegacyCompareWorkCase legacy = {
        .encoding = LEGACY_COMPARE_AFFINE, .input = {&values[0], &values[1]}, .input_size = sizeof values[0],
        .units = {1, 1}, .width = bits, .resident = sizeof legacy + sizeof values + sizeof(MeshRequest) + sizeof(MeshAttr),
        .expected = legacy_compare_result(matches, points, witness)};
    legacy_compare_work_case(&legacy, shift, width, seed);

    MeshIntegerAffine stages[2][MAX_STAGES];
    const MeshModularAffineInput model[2] = {{bits, stages[0], left}, {bits, stages[1], right}};
    /* Each prefix has unit signed scale. The final stage cancels its
     * offset and composes to the same selected map as the legacy fixture. */
    for (size_t i = 0; i < 2; ++i) {
        int64_t scale = 1, offset = 0;
        for (size_t j = 0; j + 1 < model[i].stage_count; ++j) {
            const uint32_t draw = matrix_word(&random);
            const MeshIntegerAffine stage = {draw & 128u ? -1 : 1, (int64_t)((draw >> 8) & largest)};
            stages[i][j] = stage;
            scale *= stage.scale;
            offset = stage.scale * offset + stage.offset;
        }
        const int64_t factor = values[i].scale * scale;
        stages[i][model[i].stage_count - 1] = (MeshIntegerAffine){factor, values[i].offset - factor * offset};
    }
    const LegacyCompareWorkCase staged = {
        .encoding = LEGACY_COMPARE_MODULAR, .input = {&model[0], &model[1]}, .input_size = sizeof model[0],
        .units = {left, right}, .width = bits, .resident = sizeof staged + sizeof model + sizeof stages + sizeof(MeshRequest),
        .expected = legacy.expected};
    legacy_compare_work_case(&staged, shift, width, seed);
}

static void legacy_compare_xor_work_case(size_t bits, size_t changed, uint32_t seed)
{
    MeshNonlinearMap maps[2];
    uint32_t random = seed;
    for (size_t i = 0; i < 16; ++i) maps[0].mask[i] = (uint8_t)((matrix_word(&random) >> 16) & 15u);
    maps[1] = maps[0];
    int64_t witness = -1;
    for (size_t i = 0; i < changed; ++i) {
        const size_t context = (7 * i + seed) & 15u;
        maps[1].mask[context] ^= (uint8_t)(1 + (matrix_word(&random) >> 16) % 15);
        if (witness < 0 || context < (size_t)witness) witness = (int64_t)context;
    }
    /* Every context has exactly 2^(n-4) preimages because the low four
     * bits complete any chosen upper assignment uniquely. */
    const LegacyCompareWorkCase test = {
        .encoding = LEGACY_COMPARE_XOR, .input = {&maps[0], &maps[1]}, .input_size = sizeof maps[0],
        .units = {16, 16}, .width = bits, .resident = sizeof test + sizeof maps + sizeof(MeshRequest) + sizeof(MeshAttr),
        .expected = legacy_compare_result((16 - changed) << (bits - 4), (size_t)1 << bits, witness)};
    legacy_compare_work_case(&test, changed, 4, seed);
}

static void run_legacy_comparison_work_cap_comparisons(void)
{
    for (uint32_t seed = 1; seed <= seed_count; ++seed) {
        if (variant == 0) {
            legacy_compare_affine_work_case(6, 2, 3, 2, 5, seed);
            legacy_compare_affine_work_case(11, 4, 5, 4, 9, seed);
            legacy_compare_affine_work_case(16, 8, 9, 6, 13, seed);
        } else {
            legacy_compare_xor_work_case(4, 0, seed);
            legacy_compare_xor_work_case(10, 5, seed);
            legacy_compare_xor_work_case(16, 12, seed);
        }
    }
}
