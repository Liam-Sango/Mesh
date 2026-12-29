enum { CONVOLUTION_CAP_SEARCH_BYTES = 128 * 1024 };

typedef struct { size_t work, bytes; } ConvolutionWorkLimit;

typedef struct {
    MeshApiStatus status;
    const char *stage;
    size_t work, peak, importing, convolving, exporting;
} ConvolutionWorkTrial;

static size_t convolution_cap_resident(const MeshModularSignalInput signals[2])
{
    const size_t inputs = signals[0].length + signals[1].length;
    /* Shared coefficient arrays, typed descriptors, request and comparison
     * buffer. Fixture generation and comparison work are outside each job. */
    return 2 * sizeof *signals + sizeof(MeshRequest) + (2 * inputs - 1) * sizeof(uint32_t);
}

static ConvolutionWorkLimit convolution_reference_cap(const MeshModularSignalInput signals[2], size_t padded, bool direct)
{
    const size_t n = signals[0].length, m = signals[1].length;
    const size_t output = (n + m - 1) * sizeof(uint32_t), resident = convolution_cap_resident(signals);
    /* §02 mesh.work.v1 source-level ceilings. Direct multiplication allows
     * 64 units per pair for three reads, a residue write, fixed-width
     * multiply/add/remainder, indexing and inner loop control; 32 per row
     * accounts for outer visits and terminal tests. Zeroing charges bytes.
     * The pair updates themselves materialize the requested output. */
    if (direct)
        return (ConvolutionWorkLimit){64 * n * m + 32 * (n + 1) + output + 128,
                                      resident + output + 8 * sizeof(size_t)};

    size_t stages = 0;
    for (size_t t = padded; t > 1; t >>= 1) ++stages;
    const size_t workspace = 2 * padded * sizeof(uint32_t);
    /* Each DIF transform has (padded/2)*stages butterflies and fewer than
     * padded block starts. A butterfly's two residue products, data moves,
     * fixed-width arithmetic and control fit 64 units, with 24 per block.
     * Each stage powers a root. The inverse has two more powers (inverse
     * root and scale). The 32-bit exponents take at most 32 iterations,
     * at 64 units each for two modular products, control and bit steps.
     * Bit reversal walks a reversed binary counter. Its total carry steps
     * are at most sum_j floor((padded-1)/2^j), less than padded; budget 64
     * per outer visit (including any swap) and 16 per carry. Two additional
     * linear passes cover convolution's pointwise products and inverse
     * scaling, 32 units per entry. Workspace zeroes, input copies and the
     * exact output copy all have byte charges. These are precharges, not
     * measured instructions. */
    const size_t butterflies = 3 * (padded / 2) * stages;
    const size_t powers = 3 * stages + 2;
    const size_t work = 64 * butterflies + 3 * padded * (24 + 64 + 16) + powers * 32 * 64 +
                        2 * padded * 32 + workspace + (n + m) * sizeof(uint32_t) + output + 128;
    return (ConvolutionWorkLimit){work, resident + workspace + output + 16 * sizeof(size_t)};
}

static MeshApiStatus convolution_reference_at_cap(const MeshModularSignalInput signals[2], size_t padded,
                                                  const uint32_t *expected, bool direct, ConvolutionWorkLimit bound,
                                                  ConvolutionWorkLimit cap)
{
    if (cap.work < bound.work || cap.bytes < bound.bytes) return MESH_BUDGET;
    const size_t bytes = (signals[0].length + signals[1].length - 1) * sizeof *expected;
    uint32_t *output = malloc(bytes);
    if (!output) exit(1);
    if (direct) dense_modular_convolution(signals, output);
    else structured_modular_convolution(signals, padded, output);
    if (memcmp(output, expected, bytes)) exit(2);
    free(output);
    return MESH_OK;
}

static ConvolutionWorkTrial convolution_mesh_at_cap(const MeshModularSignalInput signals[2], const uint32_t *expected,
                                                    bool pinned, ConvolutionWorkLimit cap)
{
    const MeshRequest request = {.operation_id = "signal.convolve"};
    const size_t bytes = (signals[0].length + signals[1].length - 1) * sizeof *expected;
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = cap.work;
    cfg.budget.live_bytes = cap.bytes;
    cfg.budget.resident_bytes = convolution_cap_resident(signals);
    cfg.budget.output_bytes = bytes;
    MeshContext *ctx = NULL;
    MeshValue *values[2] = {0}, *answer = NULL;
    MeshBlob blob = {0};
    ConvolutionWorkTrial trial = {.status = mesh_context_create(&cfg, &ctx), .stage = "context"};
    if (trial.status == MESH_OK) {
        trial.stage = "import";
        for (size_t i = 0; i < 2 && trial.status == MESH_OK; ++i) {
            trial.status = mesh_value_import(ctx, "signal.modular@1", &signals[i], sizeof signals[i], &values[i]);
            if (trial.status != MESH_OK && values[i]) exit(2);
        }
        trial.importing = mesh_context_usage(ctx).charged_work;
    }
    if (trial.status == MESH_OK) {
        const MeshValue *inputs[] = {values[0], values[1]};
        trial.stage = "convolve";
        trial.status = pinned ? mesh_call_specialist(ctx, "S41.convolve.v1", &request, inputs, 2, NULL, &answer)
                              : mesh_call(ctx, &request, inputs, 2, NULL, &answer);
        trial.convolving = mesh_context_usage(ctx).charged_work - trial.importing;
        if (trial.status != MESH_OK && answer) exit(2);
    }
    if (trial.status == MESH_OK) {
        const size_t before = mesh_context_usage(ctx).charged_work;
        trial.stage = "export";
        trial.status = mesh_value_export(ctx, answer, "array/u32", NULL, 0, &blob);
        trial.exporting = mesh_context_usage(ctx).charged_work - before;
        if (trial.status == MESH_OK) {
            if (blob.size != bytes || memcmp(blob.data, expected, bytes)) exit(2);
            trial.stage = "complete";
        } else if (blob.data || blob.size || blob._owned) {
            exit(2);
        }
    }
    if (trial.status != MESH_BUDGET) CHECK(trial.status);
    if (ctx) {
        const MeshAccounting actual = mesh_context_usage(ctx);
        trial.work = actual.charged_work;
        trial.peak = actual.peak_bytes;
        if (strcmp(actual.work_model, "mesh.work.v1") || trial.work > cap.work || trial.peak > cap.bytes ||
            actual.emitted_bytes != (trial.status == MESH_OK ? bytes : 0)) exit(2);
        mesh_blob_release(ctx, &blob);
        mesh_value_release(answer);
        mesh_value_release(values[1]);
        mesh_value_release(values[0]);
        CHECK(mesh_context_destroy(ctx));
    }
    return trial;
}

static size_t convolution_mesh_minimum(const MeshModularSignalInput signals[2], const uint32_t *expected, bool pinned,
                                        ConvolutionWorkLimit cap, bool bytes)
{
    size_t *limit = bytes ? &cap.bytes : &cap.work;
    size_t lo = 0, hi = *limit;
    CHECK(convolution_mesh_at_cap(signals, expected, pinned, cap).status);
    while (hi - lo > 1) {
        *limit = lo + (hi - lo) / 2;
        if (convolution_mesh_at_cap(signals, expected, pinned, cap).status == MESH_OK) hi = *limit;
        else lo = *limit;
    }
    return hi;
}

static size_t convolution_cap_max(size_t a, size_t b)
{
    return a > b ? a : b;
}

static const char *convolution_cap_status(MeshApiStatus status)
{
    return status == MESH_OK ? "ok" : "budget";
}

static void convolution_cap_adjacent(const char *label, const MeshModularSignalInput signals[2], size_t padded,
                                     const uint32_t *expected, ConvolutionWorkLimit cap, ConvolutionWorkLimit ntt,
                                     ConvolutionWorkLimit explicit, bool bytes)
{
    if (bytes) --cap.bytes;
    else --cap.work;
    const bool fixed = !bytes && bench_fixed_limits(&cap.work, &cap.bytes);
    const ConvolutionWorkTrial direct = convolution_mesh_at_cap(signals, expected, true, cap);
    const ConvolutionWorkTrial routed = convolution_mesh_at_cap(signals, expected, false, cap);
    const MeshApiStatus a = convolution_reference_at_cap(signals, padded, expected, false, ntt, cap);
    const MeshApiStatus b = convolution_reference_at_cap(signals, padded, expected, true, explicit, cap);
    if (fixed) bench_finish_probe();
    if (!fixed && direct.status == MESH_OK && routed.status == MESH_OK && a == MESH_OK && b == MESH_OK) exit(2);
    printf("work_caps_convolution_adjacent %s limit=%s work_cap=%zu byte_cap=%zu"
           " ntt=%s explicit=%s direct=%s routed=%s direct_stage=%s routed_stage=%s\n",
           label, bytes ? "bytes" : "work", cap.work, cap.bytes, convolution_cap_status(a), convolution_cap_status(b),
           convolution_cap_status(direct.status), convolution_cap_status(routed.status), direct.stage, routed.stage);
}

static void convolution_work_cap_case(size_t n, size_t m, unsigned width, uint32_t seed)
{
    /* Both fixtures exercise the existing conventional NTT, whose small
     * input fallback otherwise switches to the direct reference. All
     * coefficients and outputs are residues below the 30-bit prime. */
    if (n * m <= 4096 || !width || width > 29) exit(2);
    const size_t count = n + m - 1;
    uint32_t *coefficients = malloc((n + m) * sizeof *coefficients);
    uint32_t *expected = malloc(count * sizeof *expected);
    if (!coefficients || !expected) exit(1);
    uint32_t state = seed;
    const uint32_t maximum = (UINT32_C(1) << width) - 1;
    for (size_t i = 0; i < n + m; ++i) coefficients[i] = 1 + matrix_word(&state) % maximum;
    coefficients[0] = coefficients[n] = UINT32_C(1) << (width - 1);
    const MeshModularSignalInput signals[] = {{n, coefficients}, {m, coefficients + n}};
    dense_modular_convolution(signals, expected);
    size_t padded = 1;
    while (padded < count) padded *= 2;
    const ConvolutionWorkLimit ntt = convolution_reference_cap(signals, padded, false);
    const ConvolutionWorkLimit explicit = convolution_reference_cap(signals, padded, true);
    const ConvolutionWorkLimit search = {UINT32_MAX, CONVOLUTION_CAP_SEARCH_BYTES};
    const size_t direct_min_work = convolution_mesh_minimum(signals, expected, true, search, false);
    const size_t routed_min_work = convolution_mesh_minimum(signals, expected, false, search, false);
    const size_t work = convolution_cap_max(convolution_cap_max(direct_min_work, routed_min_work), convolution_cap_max(ntt.work, explicit.work));
    const ConvolutionWorkLimit fixed_work = {work, search.bytes};
    const size_t direct_min_bytes = convolution_mesh_minimum(signals, expected, true, fixed_work, true);
    const size_t routed_min_bytes = convolution_mesh_minimum(signals, expected, false, fixed_work, true);
    const ConvolutionWorkLimit cap = {work, convolution_cap_max(convolution_cap_max(direct_min_bytes, routed_min_bytes),
                                                               convolution_cap_max(ntt.bytes, explicit.bytes))};
    BenchTimes samples = {0};
    ConvolutionWorkTrial direct = {.status = MESH_INTERNAL};
    ConvolutionWorkTrial routed = {.status = MESH_INTERNAL};
    MeshApiStatus checked2 = MESH_INTERNAL;
    MeshApiStatus checked3 = MESH_INTERNAL;
    MEASURE_SET(true,
        MEASURE_TRIAL(samples.direct, direct, convolution_mesh_at_cap(signals, expected, true, cap)),
        MEASURE_TRIAL(samples.routed, routed, convolution_mesh_at_cap(signals, expected, false, cap)),
        MEASURE(samples.structured, checked2, convolution_reference_at_cap(signals, padded, expected, false, ntt, cap)),
        MEASURE(samples.explicit_job, checked3, convolution_reference_at_cap(signals, padded, expected, true, explicit, cap)));
    CHECK(direct.status);
    CHECK(routed.status);
    CHECK(checked2);
    CHECK(checked3);
    uint64_t checksum = 0;
    for (size_t i = 0; i < count; ++i) checksum = checksum * 31 + expected[i];
    char label[160];
    snprintf(label, sizeof label, "left=%zu right=%zu padded=%zu width=%u seed=%u direct_products=%zu",
             n, m, padded, width, (unsigned)seed, n * m);
    print_times(&samples, true);
    printf("work_caps_convolution %s model=mesh.work.v1 work_cap=%zu byte_cap=%zu output=%zu_u32:%zu checksum=%" PRIu64
           " ntt=ok explicit=ok direct=ok routed=ok ntt_upper_work=%zu explicit_upper_work=%zu"
           " ntt_peak_bytes=%zu explicit_peak_bytes=%zu direct_min_work=%zu routed_min_work=%zu work_search_byte_cap=%d"
           " direct_min_bytes=%zu routed_min_bytes=%zu direct_charged_work=%zu routed_charged_work=%zu"
           " direct_import_work=%zu direct_convolve_work=%zu direct_export_work=%zu"
           " routed_import_work=%zu routed_convolve_work=%zu routed_export_work=%zu direct_peak_bytes=%zu routed_peak_bytes=%zu\n",
           label, cap.work, cap.bytes, count, count * sizeof *expected, checksum, ntt.work, explicit.work, ntt.bytes, explicit.bytes,
           direct_min_work, routed_min_work, CONVOLUTION_CAP_SEARCH_BYTES, direct_min_bytes, routed_min_bytes, direct.work, routed.work,
           direct.importing, direct.convolving, direct.exporting, routed.importing, routed.convolving, routed.exporting,
           direct.peak, routed.peak);
    bench_timing_next_row();
    convolution_cap_adjacent(label, signals, padded, expected, cap, ntt, explicit, false);
    convolution_cap_adjacent(label, signals, padded, expected, cap, ntt, explicit, true);
    free(expected);
    free(coefficients);
}

static void run_convolution_work_cap_comparisons(void)
{
    for (uint32_t seed = 1; seed <= seed_count; ++seed) {
        convolution_work_cap_case(65, 67, 12, seed);
        convolution_work_cap_case(384, 317, 29, seed);
    }
}
