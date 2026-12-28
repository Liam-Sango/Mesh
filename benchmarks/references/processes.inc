enum { PROCESS_BYTES = 4 * 1024 * 1024, RECURRENCE_MAX_ORDER = 32, RECURRENCE_MODULUS = 65521 };

static void run_process_case(ScalarCase *sample, const char *format, const void *model, size_t model_size)
{
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX / 2;
    config.budget.live_bytes = sample->byte_budget - sample->input_bytes;
    MeshContext *ctx = NULL;
    MeshValue *value = NULL;
    CHECK(mesh_context_create(&config, &ctx));
    const double t0 = now();
    CHECK(mesh_value_import(ctx, format, model, model_size, &value));
    sample->import = now() - t0;
    compare_scalar(ctx, value, sample);
    mesh_value_release(value);
    CHECK(mesh_context_destroy(ctx));
}

typedef struct {
    const int64_t *weights, *direction, *forcing;
    int64_t offset;
} ResponseFixture;

enum { RESPONSE_BYTES = 16 * 1024 * 1024 };

static int64_t response_observation(const ResponseFixture *f, size_t n, int64_t update)
{
    int64_t dot = 0, squared_norm = 0;
    for (size_t i = 0; i < n; ++i) {
        dot += f->direction[i] * f->forcing[i];
        squared_norm += f->direction[i] * f->direction[i];
    }
    const int64_t denominator = 1 + update * squared_norm;
    if (denominator <= 0 || dot % denominator)
        exit(2);
    return dot / denominator;
}

static int64_t response_closed_minimum(const void *fixture, size_t n, size_t parameters)
{
    const ResponseFixture *f = fixture;
    int64_t maximum = f->offset;
    for (size_t i = 0; i < parameters; ++i) {
        const int64_t w = f->weights[i];
        maximum += w < 0 ? -w : w;
    }
    return response_observation(f, n, maximum);
}

static int64_t response_enumerated_minimum(const void *fixture, size_t n, size_t parameters)
{
    const ResponseFixture *f = fixture;
    int64_t maximum = INT64_MIN;
    for (uint64_t signs = 0; signs < (UINT64_C(1) << parameters); ++signs) {
        int64_t update = f->offset;
        for (size_t i = 0; i < parameters; ++i)
            update += (signs >> i) & 1 ? f->weights[i] : -f->weights[i];
        /* For a positive projected numerator, the largest denominator
         * gives the least observation. Compare these without rounding. */
        if (update > maximum)
            maximum = update;
    }
    return response_observation(f, n, maximum);
}

static void response_case(size_t n, size_t parameters, unsigned width, uint32_t seed)
{
    const double start = now();
    const size_t lower = n * (n + 1) / 2, count = lower + 2 * n + parameters + 1;
    MatrixInput input = matrix_input(count);
    for (size_t i = 1, at = 0; i <= n; ++i) {
        at += i;
        matrix_assign(input, at - 1, 1);
    }
    const size_t direction = lower, forcing = direction + n, weight = forcing + n, offset = weight + parameters;
    uint32_t random = seed;
    const uint32_t largest = (UINT32_C(1) << width) - 1;
    int64_t radius = 0;
    for (size_t i = 0; i < parameters; ++i) {
        const uint32_t word = matrix_word(&random);
        const int64_t magnitude = i == 0 ? (largest + 1) / 2 : 1 + (word >> 16) % largest;
        matrix_assign(input, weight + i, word & 128 ? -magnitude : magnitude);
        radius += magnitude;
    }
    matrix_assign(input, offset, radius + 1);
    const int64_t scale = 1 + (int64_t)n * (2 * radius + 1);
    const int64_t amplitude = 1 + (matrix_word(&random) >> 16) % 3;
    for (size_t i = 0; i < n; ++i) {
        const int sign = matrix_word(&random) & 128 ? -1 : 1;
        matrix_assign(input, direction + i, sign);
        matrix_assign(input, forcing + i, sign * amplitude * scale);
    }
    const MeshRankOneFamilyInput model = {MESH_DOMAIN_Q, n, parameters, input.entries,
                                         input.entries + direction, input.entries + forcing, input.entries + weight,
                                         input.entries[offset]};
    const MeshNumericVectorInput row = {MESH_DOMAIN_Q, n, NULL, input.entries + direction};
    const ResponseFixture fixture = {input.raw + weight, input.raw + direction, input.raw + forcing, input.raw[offset]};
    const double construction = now() - start;
    const size_t bytes = count * (sizeof *input.raw + sizeof *input.entries + sizeof *input.magnitudes);
    MeshConfig config = mesh_config_default();
    config.budget.live_bytes = RESPONSE_BYTES - bytes;
    config.budget.work_units = SIZE_MAX / 2;
    MeshContext *ctx = NULL;
    MeshValue *family = NULL, *response = NULL, *observer = NULL, *observable = NULL;
    CHECK(mesh_context_create(&config, &ctx));
    const double prepare = now();
    CHECK(mesh_value_import(ctx, "system.rank1_family@1", &model, sizeof model, &family));
    CHECK(mesh_value_import(ctx, "vector.number@1", &row, sizeof row, &observer));
    const MeshRequest solve = {.operation_id = "system.solve_family"};
    const MeshRequest observe = {.operation_id = "system.observe"};
    const MeshValue *solve_args[] = {family};
    CHECK(mesh_call_specialist(ctx, "S27.solve.v1", &solve, solve_args, 1, NULL, &response));
    const MeshValue *observe_args[] = {response, observer};
    CHECK(mesh_call_specialist(ctx, "S27.observe.v1", &observe, observe_args, 2, NULL, &observable));
    const double import = now() - prepare;
    mesh_value_release(observer);
    mesh_value_release(response);
    mesh_value_release(family);
    const MeshAttr mode = {.key = "mode", .kind = MESH_ATTR_STRING, .as.string = "min"};
    char label[160], skipped[72];
    snprintf(label, sizeof label, "response_minimum n=%zu parameters=%zu width=%u seed=%u logical=2^%zu",
             n, parameters, width, (unsigned)seed, parameters);
    snprintf(skipped, sizeof skipped, "not_run_analytic_2^%zu", parameters);
    const ScalarCase sample = {label, "S27.extrema.v1", {"function.extrema", &mode, 1}, &fixture, n, parameters,
                               bytes, RESPONSE_BYTES, sizeof(int64_t), construction, import, response_closed_minimum,
                               parameters <= 16 ? response_enumerated_minimum : NULL, skipped, 0};
    compare_scalar(ctx, observable, &sample);
    mesh_value_release(observable);
    CHECK(mesh_context_destroy(ctx));
    release_matrix_input(input);
}

/* The dense fixtures have unique solutions with small integer coordinates.
 * The floating solve proposes coordinates, and an exact residual certifies
 * every coordinate before it is returned. */
static void certified_dense_solve(const int64_t *matrix, const int64_t *rhs, size_t n, int64_t *solution)
{
    const size_t stride = n + 1;
    double *augmented = malloc(n * stride * sizeof *augmented);
    if (!augmented)
        exit(1);
    for (size_t i = 0; i < n; ++i) {
        double *row = augmented + i * stride;
        for (size_t j = 0; j < n; ++j)
            row[j] = (double)matrix[i * n + j];
        row[n] = (double)rhs[i];
    }
    for (size_t k = 0; k < n; ++k) {
        double *base = augmented + k * stride;
        double *pivot = base;
        for (size_t i = k + 1; i < n; ++i) {
            double *row = augmented + i * stride;
            if (fabs(row[k]) > fabs(pivot[k]))
                pivot = row;
        }
        if (pivot[k] == 0)
            exit(2);
        if (pivot != base)
            for (size_t j = k; j < stride; ++j) {
                double value = base[j];
                base[j] = pivot[j];
                pivot[j] = value;
            }
        for (size_t i = k + 1; i < n; ++i) {
            double *row = augmented + i * stride;
            const double factor = row[k] / base[k];
            if (factor != 0)
                for (size_t j = k + 1; j < stride; ++j)
                    row[j] -= factor * base[j];
        }
    }
    for (size_t i = n; i > 0;) {
        --i;
        double *row = augmented + i * stride;
        double value = row[n];
        for (size_t j = i + 1; j < n; ++j)
            value -= row[j] * augmented[j * stride + n];
        row[n] = value / row[i];
        const double integer = round(row[n]);
        if (!isfinite(integer) || fabs(integer) > UINT32_MAX)
            exit(2);
        solution[i] = (int64_t)integer;
    }
    free(augmented);
    for (size_t i = 0; i < n; ++i) {
        int64_t sum = 0;
        for (size_t j = 0; j < n; ++j) {
            const int64_t a = matrix[i * n + j], x = solution[j];
            /* The seeded fixture coefficients and proposed coordinates
             * fit these bounds, including their accumulated products. */
            if (a < -INT32_MAX || a > INT32_MAX || x < -65536 || x > 65536)
                exit(2);
            sum += a * x;
        }
        if (sum != rhs[i])
            exit(2);
    }
}
