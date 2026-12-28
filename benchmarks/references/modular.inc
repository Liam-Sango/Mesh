enum { MODULAR_PRIME = 998244353, MODULAR_BYTES = 4 * 1024 * 1024, DIRECT_PRODUCTS = 1 << 18 };

static uint32_t modular_product(uint32_t a, uint32_t b)
{
    return (uint32_t)((uint64_t)a * b % MODULAR_PRIME);
}

static uint32_t modular_power(uint32_t a, uint32_t exponent)
{
    uint32_t value = 1;
    for (; exponent; exponent >>= 1) {
        if (exponent & 1)
            value = modular_product(value, a);
        a = modular_product(a, a);
    }
    return value;
}

static void conventional_ntt(uint32_t *data, size_t length, bool inverse)
{
    /* Decimation in frequency starts with the farthest pairs. */
    const uint32_t generator = inverse ? modular_power(3, MODULAR_PRIME - 2) : 3;
    for (size_t span = length; span > 1; span /= 2) {
        const size_t half = span / 2;
        const uint32_t step = modular_power(generator, (MODULAR_PRIME - 1) / (uint32_t)span);
        for (size_t start = 0; start < length; start += span) {
            uint32_t twiddle = 1;
            for (size_t j = start; j < start + half; ++j) {
                const uint32_t a = data[j], b = data[j + half];
                const uint32_t sum = a + b;
                data[j] = sum >= MODULAR_PRIME ? sum - MODULAR_PRIME : sum;
                const uint32_t difference = a >= b ? a - b : a + MODULAR_PRIME - b;
                data[j + half] = modular_product(difference, twiddle);
                twiddle = modular_product(twiddle, step);
            }
        }
    }
    size_t reversed = 0;
    for (size_t i = 1; i < length; ++i) {
        size_t bit = length / 2;
        for (; reversed & bit; bit /= 2)
            reversed ^= bit;
        reversed ^= bit;
        if (i < reversed) {
            const uint32_t value = data[i];
            data[i] = data[reversed];
            data[reversed] = value;
        }
    }
    if (inverse) {
        const uint32_t scale = modular_power((uint32_t)length, MODULAR_PRIME - 2);
        for (size_t i = 0; i < length; ++i)
            data[i] = modular_product(data[i], scale);
    }
}

static void dense_modular_convolution(const MeshModularSignalInput signals[2], uint32_t *output)
{
    const size_t n = signals[0].length, m = signals[1].length;
    memset(output, 0, (n + m - 1) * sizeof *output);
    for (size_t i = 0; i < n; ++i)
        for (size_t j = 0; j < m; ++j) {
            const uint64_t product = (uint64_t)signals[0].coefficients[i] * signals[1].coefficients[j];
            output[i + j] = (uint32_t)((product + output[i + j]) % MODULAR_PRIME);
        }
}

static void structured_modular_convolution(const MeshModularSignalInput signals[2], size_t padded, uint32_t *output)
{
    if ((uint64_t)signals[0].length * signals[1].length <= 4096) {
        dense_modular_convolution(signals, output);
        return;
    }
    uint32_t *left = calloc(2 * padded, sizeof *left);
    if (!left)
        exit(1);
    uint32_t *right = left + padded;
    memcpy(left, signals[0].coefficients, signals[0].length * sizeof *left);
    memcpy(right, signals[1].coefficients, signals[1].length * sizeof *right);
    conventional_ntt(left, padded, false);
    conventional_ntt(right, padded, false);
    for (size_t k = 0; k < padded; ++k)
        left[k] = modular_product(left[k], right[k]);
    conventional_ntt(left, padded, true);
    memcpy(output, left, (signals[0].length + signals[1].length - 1) * sizeof *left);
    free(left);
}

static uint32_t modular_polynomial_value(const uint32_t *coefficients, size_t n, uint32_t point)
{
    uint32_t value = 0;
    for (size_t k = n; k > 0; --k) {
        const uint32_t scaled = modular_product(value, point) + coefficients[k - 1];
        value = scaled >= MODULAR_PRIME ? scaled - MODULAR_PRIME : scaled;
    }
    return value;
}

typedef void (*ArrayOracle)(const void *, void *);
typedef struct {
    const char *description, *specialist, *target, *output_type, *enumeration_skip;
    MeshRequest request;
    const void *fixture, *expected;
    size_t output_count, output_bytes, input_bytes, byte_budget, structured_bytes, explicit_bytes;
    uint64_t checksum;
    double construction, import;
    ArrayOracle structured, enumerate;
} ArrayCase;

static void compare_array_inputs(MeshContext *ctx, const MeshValue *const *args, size_t count,
                                 const ArrayCase *sample, const MeshPolicy *policy)
{
    if (count > 2 || sample->structured_bytes > sample->byte_budget ||
        (sample->enumerate && sample->explicit_bytes > sample->byte_budget))
        exit(2);
    void *actual = malloc(sample->output_bytes);
    if (!actual)
        exit(1);
    const size_t import_work = mesh_context_usage(ctx).charged_work;
    MeshGraph *graph = NULL;
    MeshPlan *plan = NULL;
    MeshNodeId nodes[2], out;
    double t0 = now();
    CHECK(mesh_graph_create(ctx, &graph));
    for (size_t i = 0; i < count; ++i)
        CHECK(mesh_graph_input(graph, i, &nodes[i]));
    CHECK(mesh_graph_add(graph, &sample->request, nodes, count, &out));
    CHECK(mesh_graph_set_outputs(graph, &out, 1));
    CHECK(mesh_plan_compile(ctx, graph, args, count, policy, &plan));
    const double planning = now() - t0;
    const size_t planning_work = mesh_context_usage(ctx).charged_work - import_work;
    size_t stored_bytes = 0;
    for (size_t i = 0; i < count; ++i) {
        MeshValueInfo info;
        CHECK(mesh_value_describe(args[i], &info));
        stored_bytes += info.stored_bytes;
    }
    MeshBlob explanation = {0};
    CHECK(mesh_plan_explain(ctx, plan, &explanation));
    printf("route=%s\n", (const char *)explanation.data);
    mesh_blob_release(ctx, &explanation);

    double conventional[REPS], explicit_time[REPS], calls[3][REPS], exports[3][REPS];
    size_t work[3] = {0};
    for (size_t k = 0; k < REPS; ++k) {
        t0 = now();
        sample->structured(sample->fixture, actual);
        conventional[k] = now() - t0;
        if (memcmp(actual, sample->expected, sample->output_bytes))
            exit(2);
        if (sample->enumerate) {
            t0 = now();
            sample->enumerate(sample->fixture, actual);
            explicit_time[k] = now() - t0;
            if (memcmp(actual, sample->expected, sample->output_bytes))
                exit(2);
        }
        for (size_t method = 0; method < 3; ++method) {
            MeshValue *value = NULL;
            const size_t before = mesh_context_usage(ctx).charged_work;
            t0 = now();
            if (method == 0)
                CHECK(mesh_call_specialist(ctx, sample->specialist, &sample->request, args, count, policy, &value));
            else if (method == 1)
                CHECK(mesh_call(ctx, &sample->request, args, count, policy, &value));
            else
                CHECK(mesh_plan_run(ctx, plan, args, count, &value, 1));
            calls[method][k] = now() - t0;
            work[method] = mesh_context_usage(ctx).charged_work - before;
            MeshBlob blob = {0};
            t0 = now();
            CHECK(mesh_value_export(ctx, value, sample->target, NULL, 0, &blob));
            exports[method][k] = now() - t0;
            if (blob.size != sample->output_bytes || memcmp(blob.data, sample->expected, blob.size))
                exit(2);
            mesh_blob_release(ctx, &blob);
            mesh_value_release(value);
        }
    }
    const size_t peak = mesh_context_usage(ctx).peak_bytes;
    if (peak > sample->byte_budget - sample->input_bytes)
        exit(2);
    printf("%s input_bytes=%zu stored_bytes=%zu peak_bytes=%zu structured_peak_bytes=%zu explicit_required_bytes=%zu"
           " cap_bytes=%zu output=%zu_%s:%zu checksum=%" PRIu64 " construction_us=%.3f import_us=%.3f plan_us=%.3f"
           " import_work=%zu plan_work=%zu direct_work=%zu routed_work=%zu reuse_work=%zu",
           sample->description, sample->input_bytes, stored_bytes, peak, sample->structured_bytes,
           sample->explicit_bytes, sample->byte_budget, sample->output_count, sample->output_type, sample->output_bytes,
           sample->checksum, sample->construction * 1e6, sample->import * 1e6, planning * 1e6,
           import_work, planning_work, work[0], work[1], work[2]);
    report("structured", conventional);
    if (sample->enumerate)
        report("enumeration", explicit_time);
    else
        printf(" enumeration=%s", sample->enumeration_skip);
    const char *methods[] = {"direct", "routed", "reuse"};
    const char *decodes[] = {"direct_export", "routed_export", "reuse_export"};
    for (size_t method = 0; method < 3; ++method) {
        report(methods[method], calls[method]);
        report(decodes[method], exports[method]);
    }
    puts("");

    free(actual);
    mesh_plan_release(plan);
    mesh_graph_release(graph);
}

static void gf2_witness_backsolve(const void *fixture, void *out)
{
    const MeshConstraintsInput *model = fixture;
    const size_t words = (model->cols + 63) / 64, stride = words + 1;
    uint64_t *augmented = malloc(model->rows * stride * sizeof *augmented);
    if (!augmented)
        exit(1);
    for (size_t row = 0; row < model->rows; ++row) {
        memcpy(augmented + row * stride, model->matrix + row * words, words * sizeof *augmented);
        augmented[row * stride + words] = packed_bit(model->bias, row);
    }
    size_t pivots[GF2_AXES], rank = 0;
    for (size_t col = 0; col < model->cols && rank < model->rows; ++col) {
        size_t pivot = rank;
        while (pivot < model->rows && !packed_bit(augmented + pivot * stride, col))
            ++pivot;
        if (pivot == model->rows)
            continue;
        uint64_t *basis = augmented + rank * stride, *candidate = augmented + pivot * stride;
        for (size_t w = 0; w < stride; ++w) {
            const uint64_t saved = basis[w];
            basis[w] = candidate[w];
            candidate[w] = saved;
        }
        for (size_t row = rank + 1; row < model->rows; ++row) {
            uint64_t *target = augmented + row * stride;
            if (packed_bit(target, col))
                for (size_t w = col / 64; w < stride; ++w)
                    target[w] ^= basis[w];
        }
        pivots[rank++] = col;
    }
    for (size_t row = rank; row < model->rows; ++row)
        if (augmented[row * stride + words])
            exit(2);
    uint64_t solution[GF2_WORDS] = {0};
    for (size_t r = rank; r-- > 0;) {
        const uint64_t *row = augmented + r * stride;
        unsigned value = (unsigned)row[words];
        for (size_t w = pivots[r] / 64; w < words; ++w)
            value ^= parity_word(row[w] & solution[w]);
        packed_put(solution, pivots[r], value);
    }
    uint64_t *result = out;
    for (size_t i = 0; i < model->cols; ++i)
        result[i] = packed_bit(solution, i);
    free(augmented);
}

static void gf2_witness_enumerate(const void *fixture, void *out)
{
    const MeshConstraintsInput *model = fixture;
    const uint64_t limit = UINT64_C(1) << model->cols;
    for (uint64_t point = 0; point < limit; ++point) {
        bool satisfies = true;
        for (size_t row = 0; row < model->rows && satisfies; ++row)
            satisfies = parity_word(point & model->matrix[row]) == packed_bit(model->bias, row);
        if (satisfies) {
            uint64_t *result = out;
            for (size_t col = 0; col < model->cols; ++col)
                result[col] = packed_bit(&point, col);
            return;
        }
    }
    exit(2);
}

static void gf2_witness_case(size_t rows, size_t cols, size_t rank, unsigned fill, uint32_t seed)
{
    const double started = now();
    const size_t words = (cols + 63) / 64, rhs_words = (rows + 63) / 64;
    uint64_t axes[GF2_AXES], labels[GF2_AXES], rhs[GF2_WORDS] = {0}, answer[GF2_AXES] = {0};
    uint64_t *coefficients = calloc(rows * words, sizeof *coefficients);
    if (!coefficients)
        exit(1);
    uint32_t random = seed;
    for (size_t i = 0; i < cols; ++i)
        axes[i] = 100 + 3 * i;
    for (size_t i = 0; i < rows; ++i)
        labels[i] = 1000 + 5 * i;
    /* Each pivot fixes one low-order bit when the higher free bits are
     * zero. Row mixing and permutation preserve that canonical solution. */
    for (size_t pivot = 0; pivot < rank; ++pivot) {
        uint64_t *row = coefficients + pivot * words;
        packed_put(row, pivot, 1);
        answer[pivot] = (matrix_word(&random) >> 31) != 0;
        for (size_t c = rank; c < cols; ++c)
            packed_put(row, c, (matrix_word(&random) >> 24) < fill);
    }
    for (size_t i = rank; i < rows; ++i)
        for (size_t source = 0; source < rank; ++source)
            if ((matrix_word(&random) >> 24) < fill)
                for (size_t w = 0; w < words; ++w)
                    coefficients[i * words + w] ^= coefficients[source * words + w];
    for (size_t i = rows; i > 1;) {
        --i;
        const size_t j = matrix_word(&random) % (i + 1);
        for (size_t w = 0; w < words; ++w) {
            const uint64_t saved = coefficients[i * words + w];
            coefficients[i * words + w] = coefficients[j * words + w];
            coefficients[j * words + w] = saved;
        }
    }
    uint64_t checksum = 0;
    for (size_t i = 0; i < cols; ++i)
        checksum = checksum * 33u + answer[i];
    for (size_t i = 0; i < rows; ++i) {
        unsigned bit = 0;
        for (size_t c = 0; c < rank; ++c)
            bit ^= packed_bit(coefficients + i * words, c) && answer[c] != 0;
        packed_put(rhs, i, bit);
    }
    const MeshConstraintsInput model = {rows, cols, axes, labels, coefficients, rhs};
    const double construction = now() - started;
    const size_t bytes = (rows + cols + rows * words + rhs_words) * sizeof(uint64_t);
    const size_t output_bytes = cols * sizeof *answer;
    const size_t structured_bytes = bytes + rows * (words + 1) * sizeof(uint64_t) +
                                    sizeof(size_t) * GF2_AXES + sizeof(uint64_t) * GF2_WORDS + output_bytes;
    const char *explicit_skip = "not_run_analytic_assignment_domain";
    char label[192];
    snprintf(label, sizeof label, "binary_witness rows=%zu cols=%zu rank=%zu fill=%u width=1 seed=%u"
             " logical=2^%zu", rows, cols, rank, fill, (unsigned)seed, cols);
    MeshConfig config = mesh_config_default();
    config.budget.work_units = 2000000000;
    config.budget.live_bytes = PROCESS_BYTES - bytes;
    MeshContext *ctx = NULL;
    MeshValue *system = NULL;
    CHECK(mesh_context_create(&config, &ctx));
    const double import_start = now();
    CHECK(mesh_value_import(ctx, "bool.constraints@1", &model, sizeof model, &system));
    const double import = now() - import_start;
    const MeshValue *args[] = {system};
    const ArrayCase sample = {label, "S11.constraints.witness.v1", "array/row-major-u64", "u64", explicit_skip,
                              {.operation_id = "constraints.witness"}, &model, answer, cols, output_bytes, bytes,
                              PROCESS_BYTES, structured_bytes, bytes + output_bytes, checksum, construction, import,
                              gf2_witness_backsolve, cols <= 16 ? gf2_witness_enumerate : NULL};
    compare_array_inputs(ctx, args, 1, &sample, NULL);
    mesh_value_release(system);
    CHECK(mesh_context_destroy(ctx));
    free(coefficients);
}

static void benchmark_binary_witnesses(void)
{
    const size_t shapes[][3] = {{4, 4, 2}, {9, 8, 4}, {12, 16, 8}, {32, 64, 24}, {97, 129, 48}, {192, 256, 128}};
    const size_t ranks[] = {8, 24, 40};
    const unsigned fills[] = {32, 80, 144};
    for (uint32_t seed = 1; seed <= 3; ++seed) {
        for (size_t i = 0; i < sizeof shapes / sizeof *shapes; ++i)
            gf2_witness_case(shapes[i][0], shapes[i][1], shapes[i][2], 80, seed);
        for (size_t i = 0; i < sizeof ranks / sizeof *ranks; ++i)
            for (size_t j = 0; j < sizeof fills / sizeof *fills; ++j)
                gf2_witness_case(48, 65, ranks[i], fills[j], seed);
    }
}

typedef struct {
    const int64_t *u, *v, *y;
    size_t rows, cols, rank;
    int64_t penalty;
} RidgeFixture;

static void ridge_reduced(const void *fixture, void *result)
{
    const RidgeFixture *f = fixture;
    int64_t gu[UPDATE_RANK] = {0}, gv[UPDATE_RANK] = {0}, rhs[UPDATE_RANK] = {0};
    for (size_t i = 0; i < f->rows; ++i) {
        const size_t group = i % f->rank;
        const int64_t u = f->u[i * f->rank + group];
        gu[group] += u * u;
        rhs[group] += u * f->y[i];
    }
    for (size_t i = 0; i < f->cols; ++i) {
        const size_t group = i % f->rank;
        const int64_t v = f->v[i * f->rank + group];
        gv[group] += v * v;
    }
    for (size_t i = 0; i < f->rank; ++i) {
        const int64_t divisor = f->penalty + gu[i] * gv[i];
        if (rhs[i] % divisor)
            exit(2);
        rhs[i] /= divisor;
    }
    int64_t *weights = result;
    for (size_t i = 0; i < f->cols; ++i) {
        const size_t group = i % f->rank;
        weights[i] = f->v[i * f->rank + group] * rhs[group];
    }
}

static void ridge_dense(const void *fixture, void *result)
{
    const RidgeFixture *f = fixture;
    const size_t n = f->rows, m = f->cols, rank = f->rank;
    int64_t *full = malloc((n * m + m * m + m) * sizeof *full);
    if (!full)
        exit(1);
    int64_t *gram = full + n * m, *rhs = gram + m * m;
    for (size_t i = 0; i < n; ++i)
        for (size_t j = 0; j < m; ++j) {
            const size_t group = i % rank;
            full[i * m + j] = group == j % rank ? f->u[i * rank + group] * f->v[j * rank + group] : 0;
        }
    for (size_t i = 0; i < m; ++i) {
        rhs[i] = 0;
        for (size_t k = 0; k < n; ++k)
            rhs[i] += full[k * m + i] * f->y[k];
        for (size_t j = 0; j <= i; ++j) {
            int64_t sum = i == j ? f->penalty : 0;
            for (size_t k = 0; k < n; ++k)
                sum += full[k * m + i] * full[k * m + j];
            gram[i * m + j] = gram[j * m + i] = sum;
        }
    }
    certified_dense_solve(gram, rhs, m, result);
    free(full);
}

static void ridge_case(size_t n, size_t m, size_t rank, unsigned width, uint32_t seed)
{
    const double started = now();
    const size_t v = n * rank, y = v + m * rank, lambda = y + n, count = lambda + 1;
    MatrixInput input = matrix_input(count);
    uint32_t random = seed;
    const uint32_t largest = (UINT32_C(1) << width) - 1;
    int64_t gv[UPDATE_RANK] = {0}, coefficients[UPDATE_RANK] = {0};
    for (size_t i = 0; i < rank; ++i)
        coefficients[i] = (int64_t)((matrix_word(&random) >> 16) % 5) - 2;
    if (!coefficients[0])
        coefficients[0] = 1;
    for (size_t i = 0; i < m; ++i) {
        const uint32_t word = matrix_word(&random);
        const int64_t magnitude = i ? 1 + (word >> 16) % largest : (largest + 1) / 2;
        const size_t group = i % rank;
        matrix_assign(input, v + i * rank + group, word & 128 ? -magnitude : magnitude);
        gv[group] += magnitude * magnitude;
    }
    if (n % rank)
        exit(2);
    matrix_assign(input, lambda, (int64_t)(n / rank));
    for (size_t i = 0; i < n; ++i) {
        const int sign = matrix_word(&random) & 128 ? -1 : 1;
        const size_t group = i % rank;
        matrix_assign(input, i * rank + group, sign);
        matrix_assign(input, y + i, sign * (gv[group] + 1) * coefficients[group]);
    }
    const MeshRidgeDesignInput model = {MESH_DOMAIN_Q, n, m, rank, input.entries, input.entries + v,
                                        input.entries + y, input.entries[lambda]};
    const RidgeFixture fixture = {input.raw, input.raw + v, input.raw + y, n, m, rank, input.raw[lambda]};
    const double construction = now() - started;
    const size_t bytes = count * (sizeof *input.raw + sizeof *input.entries + sizeof *input.magnitudes);
    const size_t output_bytes = m * sizeof(int64_t);
    const size_t structured = bytes + output_bytes + 3 * UPDATE_RANK * sizeof(int64_t);
    const size_t explicit_bytes = bytes + output_bytes + (n * m + m * m + m) * sizeof(int64_t) +
                                  m * (m + 1) * sizeof(double);
    int64_t *expected = malloc(output_bytes);
    if (!expected)
        exit(1);
    int64_t checksum = 0;
    for (size_t i = 0; i < m; ++i) {
        const size_t group = i % rank;
        expected[i] = input.raw[v + i * rank + group] * coefficients[group];
        checksum += expected[i];
    }
    MeshConfig config = mesh_config_default();
    config.budget.live_bytes = LOW_RANK_SOLVE_BYTES - bytes;
    config.budget.output_bytes = 3 * REPS * output_bytes + 8192;
    config.budget.work_units = SIZE_MAX / 2;
    MeshContext *ctx = NULL;
    MeshValue *value = NULL;
    CHECK(mesh_context_create(&config, &ctx));
    const double t0 = now();
    CHECK(mesh_value_import(ctx, "linear.design_low_rank@1", &model, sizeof model, &value));
    const double import = now() - t0;
    const MeshValue *args[] = {value};
    char label[176];
    snprintf(label, sizeof label, "ridge_solve rows=%zu cols=%zu rank=%zu width=%u seed=%u logical_cells=%zu",
             n, m, rank, width, (unsigned)seed, n * m);
    const ArrayCase sample = {label, "S50.ridge.v1", "array/row-major-i64", "i64", "refused_by_byte_cap",
                              {.operation_id = "optimization.ridge_solve"}, &fixture, expected, m, output_bytes,
                              bytes, LOW_RANK_SOLVE_BYTES, structured, explicit_bytes, (uint64_t)checksum, construction,
                              import, ridge_reduced, explicit_bytes <= LOW_RANK_SOLVE_BYTES ? ridge_dense : NULL};
    compare_array_inputs(ctx, args, 1, &sample, NULL);
    mesh_value_release(value);
    CHECK(mesh_context_destroy(ctx));
    free(expected);
    release_matrix_input(input);
}

typedef struct {
    const MeshModularSignalInput *signals;
    size_t padded;
} ConvolutionFixture;

static void convolution_structured(const void *fixture, void *result)
{
    const ConvolutionFixture *f = fixture;
    structured_modular_convolution(f->signals, f->padded, result);
}

static void convolution_dense(const void *fixture, void *result)
{
    const ConvolutionFixture *f = fixture;
    dense_modular_convolution(f->signals, result);
}

static void convolution_case(size_t n, size_t m, unsigned width, uint32_t seed)
{
    const double started = now();
    const size_t output_count = n + m - 1, bytes = (n + m) * sizeof(uint32_t);
    const size_t output_bytes = output_count * sizeof(uint32_t);
    const uint64_t products = (uint64_t)n * m;
    size_t padded = 1;
    while (padded < output_count)
        padded *= 2;
    const size_t structured_bytes = bytes + output_bytes + (products <= 4096 ? 0 : 2 * padded * sizeof(uint32_t));
    const size_t explicit_bytes = bytes + output_bytes;
    if (structured_bytes > MODULAR_BYTES || explicit_bytes > MODULAR_BYTES)
        exit(2);
    uint32_t *coefficients = malloc(bytes);
    if (!coefficients)
        exit(1);
    uint32_t random = seed;
    const uint32_t largest = (UINT32_C(1) << width) - 1;
    for (size_t k = 0; k < n + m; ++k)
        coefficients[k] = 1 + matrix_word(&random) % largest;
    coefficients[0] = coefficients[n] = (largest + 1) / 2;
    const MeshModularSignalInput signals[] = {{n, coefficients}, {m, coefficients + n}};
    const double construction = now() - started;
    uint32_t *expected = malloc(output_bytes);
    if (!expected)
        exit(1);
    structured_modular_convolution(signals, padded, expected);
    const uint32_t probes[] = {0, 1, MODULAR_PRIME - 1, 1 + random % (MODULAR_PRIME - 1)};
    for (size_t k = 0; k < sizeof probes / sizeof *probes; ++k) {
        const uint32_t a = modular_polynomial_value(signals[0].coefficients, n, probes[k]);
        const uint32_t b = modular_polynomial_value(signals[1].coefficients, m, probes[k]);
        if (modular_polynomial_value(expected, output_count, probes[k]) != modular_product(a, b))
            exit(2);
    }
    uint64_t checksum = 0;
    for (size_t i = 0; i < output_count; ++i)
        checksum += expected[i];
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX / 2;
    config.budget.live_bytes = MODULAR_BYTES - bytes;
    config.budget.output_bytes = 3 * REPS * output_bytes + 8192;
    MeshContext *ctx = NULL;
    MeshValue *inputs[2] = {NULL, NULL};
    CHECK(mesh_context_create(&config, &ctx));
    double t0 = now();
    for (size_t i = 0; i < 2; ++i)
        CHECK(mesh_value_import(ctx, "signal.modular@1", &signals[i], sizeof signals[i], &inputs[i]));
    const double import = now() - t0;
    const MeshValue *args[] = {inputs[0], inputs[1]};
    char label[192], skip[80];
    snprintf(label, sizeof label, "modular_convolution left=%zu right=%zu width=%u seed=%u padded=%zu dense_products=%" PRIu64,
             n, m, width, (unsigned)seed, padded, products);
    snprintf(skip, sizeof skip, "not_run_analytic_%" PRIu64 "_products", products);
    const ConvolutionFixture fixture = {signals, padded};
    const ArrayCase sample = {label, "S41.convolve.v1", "array/u32", "u32", skip, {.operation_id = "signal.convolve"},
                              &fixture, expected, output_count, output_bytes, bytes, MODULAR_BYTES, structured_bytes,
                              explicit_bytes, checksum, construction, import, convolution_structured,
                              products <= DIRECT_PRODUCTS ? convolution_dense : NULL};
    compare_array_inputs(ctx, args, 2, &sample, NULL);
    mesh_value_release(inputs[1]);
    mesh_value_release(inputs[0]);
    CHECK(mesh_context_destroy(ctx));
    free(expected);
    free(coefficients);
}

typedef struct {
    const MeshGraphCsrInput *graph;
    size_t source, words;
} ReachabilityFixture;

static bool reach_mark(uint64_t *bits, size_t vertex)
{
    const uint64_t bit = UINT64_C(1) << (vertex % 64);
    const bool visited = (bits[vertex / 64] & bit) != 0;
    bits[vertex / 64] |= bit;
    return !visited;
}

static void reach_sparse(const void *fixture, void *result)
{
    const ReachabilityFixture *f = fixture;
    const MeshGraphCsrInput *graph = f->graph;
    uint64_t *bits = result;
    size_t *queue = malloc(graph->vertex_count * sizeof *queue);
    if (!queue)
        exit(1);
    memset(bits, 0, f->words * sizeof *bits);
    reach_mark(bits, f->source);
    queue[0] = f->source;
    size_t tail = 1;
    for (size_t i = 0; i < tail; ++i) {
        const size_t from = queue[i];
        for (size_t j = graph->offsets[from]; j < graph->offsets[from + 1]; ++j) {
            const size_t v = graph->destinations[j];
            if (reach_mark(bits, v))
                queue[tail++] = v;
        }
    }
    free(queue);
}

static void reach_dense(const void *fixture, void *result)
{
    const ReachabilityFixture *f = fixture;
    const MeshGraphCsrInput *graph = f->graph;
    const size_t n = graph->vertex_count;
    uint8_t *adjacency = calloc(n * n, sizeof *adjacency);
    size_t *queue = malloc(n * sizeof *queue);
    if (!adjacency || !queue)
        exit(1);
    for (size_t v = 0; v < n; ++v)
        for (size_t j = graph->offsets[v]; j < graph->offsets[v + 1]; ++j)
            adjacency[v * n + graph->destinations[j]] = 1;
    uint64_t *bits = result;
    memset(bits, 0, f->words * sizeof *bits);
    reach_mark(bits, f->source);
    queue[0] = f->source;
    size_t tail = 1;
    for (size_t i = 0; i < tail; ++i) {
        const uint8_t *row = adjacency + queue[i] * n;
        for (size_t v = 0; v < n; ++v)
            if (row[v] && reach_mark(bits, v))
                queue[tail++] = v;
    }
    free(queue);
    free(adjacency);
}

static void reachability_case(size_t n, size_t groups, size_t fanout, uint32_t seed)
{
    const double started = now();
    const size_t edge_count = n * fanout, block = n / groups;
    const size_t words = (n + 63) / 64, output_bytes = words * sizeof(uint64_t);
    const size_t bytes = (n + 1 + edge_count) * sizeof(size_t);
    size_t *offsets = malloc(bytes), *permutation = malloc(n * sizeof *permutation);
    if (!offsets || !permutation)
        exit(1);
    size_t *destinations = offsets + n + 1;
    for (size_t i = 0; i < n; ++i) {
        offsets[i] = i * fanout;
        permutation[i] = i;
    }
    offsets[n] = edge_count;
    uint32_t random = seed;
    for (size_t i = n; i > 1; --i) {
        const size_t j = matrix_word(&random) % i, v = permutation[i - 1];
        permutation[i - 1] = permutation[j];
        permutation[j] = v;
    }
    for (size_t g = 0; g < groups; ++g) {
        const size_t *members = permutation + g * block;
        for (size_t i = 0; i < block; ++i) {
            size_t *row = destinations + members[i] * fanout;
            row[0] = members[(i + 1) % block];
            const size_t rotation = matrix_word(&random) % block;
            for (size_t j = 1; j < fanout; ++j) {
                const size_t step = 2 + (rotation + j - 1) % (block - 2);
                row[j] = members[(i + step) % block];
            }
        }
    }
    const size_t group_start = (seed % groups) * block;
    const size_t source = permutation[group_start + matrix_word(&random) % block];
    const MeshGraphCsrInput model = {n, edge_count, offsets, destinations};
    const double construction = now() - started;
    uint64_t *expected = calloc(words, sizeof *expected);
    if (!expected)
        exit(1);
    for (size_t i = 0; i < block; ++i)
        reach_mark(expected, permutation[group_start + i]);
    free(permutation);

    const size_t structured = bytes + output_bytes + n * sizeof(size_t);
    const size_t explicit_bytes = structured + n * n;
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX / 2;
    config.budget.live_bytes = PROCESS_BYTES - bytes;
    config.budget.output_bytes = 3 * REPS * output_bytes + 8192;
    MeshContext *ctx = NULL;
    MeshValue *value = NULL;
    CHECK(mesh_context_create(&config, &ctx));
    const double import_start = now();
    CHECK(mesh_value_import(ctx, "graph.csr@1", &model, sizeof model, &value));
    const double import = now() - import_start;
    const MeshAttr attr = {.key = "source", .kind = MESH_ATTR_U64, .as.u64 = source};
    const ReachabilityFixture fixture = {&model, source, words};
    const MeshValue *args[] = {value};
    char label[192];
    snprintf(label, sizeof label,
             "graph_reach vertices=%zu edges=%zu groups=%zu fanout=%zu width=1 seed=%u source=%zu dense_cells=%zu",
             n, edge_count, groups, fanout, (unsigned)seed, source, n * n);
    const ArrayCase sample = {label, "S36.csr.reachability.v1", "array/row-major-u64", "u64", "refused_by_byte_cap",
                              {"graph.reachability", &attr, 1}, &fixture, expected, words, output_bytes, bytes,
                              PROCESS_BYTES, structured, explicit_bytes, block, construction, import, reach_sparse,
                              explicit_bytes <= PROCESS_BYTES ? reach_dense : NULL};
    compare_array_inputs(ctx, args, 1, &sample, NULL);
    mesh_value_release(value);
    CHECK(mesh_context_destroy(ctx));
    free(expected);
    free(offsets);
}
