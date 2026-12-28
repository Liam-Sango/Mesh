enum { CONTINUOUS_AXES = 64, CONTINUOUS_RANK = 4 };

typedef struct {
    const uint64_t *degrees;
    const int64_t *coefficients;
} ContinuousFixture;

static int64_t separable_box_integral(const void *fixture, size_t axes, size_t rank)
{
    const ContinuousFixture *f = fixture;
    int64_t total = 0;
    for (size_t r = 0; r < rank; ++r) {
        int64_t product = 1;
        for (size_t axis = 0; axis < axes; ++axis) {
            const int64_t *coefficient = f->coefficients + 2 * (r * axes + axis);
            const int64_t divisor = (int64_t)f->degrees[axis] + 1;
            if (coefficient[1] % divisor)
                exit(2);
            product *= coefficient[0] + coefficient[1] / divisor;
        }
        total += product;
    }
    return total;
}

static int64_t dense_box_integral(const void *fixture, size_t axes, size_t rank)
{
    const ContinuousFixture *f = fixture;
    const size_t count = (size_t)1 << axes;
    int64_t *coefficients = calloc(count, sizeof *coefficients);
    if (!coefficients)
        exit(1);
    for (size_t r = 0; r < rank; ++r)
        for (size_t mask = 0; mask < count; ++mask) {
            int64_t coefficient = 1;
            for (size_t axis = 0; axis < axes; ++axis)
                coefficient *= f->coefficients[2 * (r * axes + axis) + ((mask >> axis) & 1)];
            coefficients[mask] += coefficient;
        }
    int64_t total = 0;
    for (size_t mask = 0; mask < count; ++mask) {
        int64_t divisor = 1;
        for (size_t axis = 0; axis < axes; ++axis)
            if ((mask >> axis) & 1)
                divisor *= (int64_t)f->degrees[axis] + 1;
        if (coefficients[mask] % divisor)
            exit(2);
        total += coefficients[mask] / divisor;
    }
    free(coefficients);
    return total;
}

static void continuous_case(size_t axes, size_t rank, uint64_t degree_cap, unsigned width, uint32_t seed)
{
    const size_t count = axes * rank;
    const double t0 = now();
    uint64_t ids[CONTINUOUS_AXES], degrees[CONTINUOUS_AXES];
    MeshNumberInput low[CONTINUOUS_AXES] = {0}, high[CONTINUOUS_AXES] = {0};
    uint32_t random = seed;
    const uint32_t one = 1;
    for (size_t axis = 0; axis < axes; ++axis) {
        ids[axis] = 3 * axis + 4;
        degrees[axis] = axis ? 1 + (matrix_word(&random) >> 16) % degree_cap : degree_cap;
        high[axis].numerator = (MeshIntegerInput){1, 1, &one};
    }
    int64_t raw[2 * CONTINUOUS_AXES * CONTINUOUS_RANK];
    uint32_t magnitudes[2 * CONTINUOUS_AXES * CONTINUOUS_RANK];
    MeshPolynomialTermInput typed[2 * CONTINUOUS_AXES * CONTINUOUS_RANK] = {0};
    MeshUnivariateInput factors[CONTINUOUS_AXES * CONTINUOUS_RANK];
    for (size_t i = 0; i < count; ++i) {
        const size_t axis = i % axes;
        const int64_t slope = (matrix_word(&random) & 128u) ? -2 : 2;
        const int64_t sign = (matrix_word(&random) & 128u) ? -1 : 1;
        const int64_t constant = axis ? sign - slope : sign * (INT64_C(1) << (width - 1));
        raw[2 * i] = constant;
        raw[2 * i + 1] = ((int64_t)degrees[axis] + 1) * slope;
        for (size_t j = 0; j < 2; ++j) {
            const size_t index = 2 * i + j;
            const int64_t value = raw[index];
            magnitudes[index] = (uint32_t)(value < 0 ? -value : value);
            typed[index] = (MeshPolynomialTermInput){j ? degrees[axis] : 0,
                                                     {.numerator = {value < 0 ? -1 : 1, 1, &magnitudes[index]}}};
        }
        factors[i] = (MeshUnivariateInput){MESH_DOMAIN_Q, 2, typed + 2 * i};
    }
    const MeshContinuousCpInput polynomial = {MESH_DOMAIN_Q, axes, rank, ids, factors, count, NULL, NULL};
    const MeshNumericVectorInput lower = {MESH_DOMAIN_Q, axes, ids, low}, upper = {MESH_DOMAIN_Q, axes, ids, high};
    const ContinuousFixture fixture = {degrees, raw};
    const double construction = now() - t0;
    const size_t input_bytes = axes * (sizeof *ids + sizeof *degrees + sizeof *low + sizeof *high) +
                               count * (sizeof *factors + 2 * (sizeof *raw + sizeof *magnitudes + sizeof *typed)) +
                               sizeof one;
    const size_t dense_limit = (SYMBOLIC_BYTES - input_bytes - sizeof(int64_t) - CANONICAL_BYTES) / sizeof(int64_t);
    const bool expand = axes < sizeof(size_t) * CHAR_BIT && ((size_t)1 << axes) <= dense_limit;
    char label[192];
    snprintf(label, sizeof label,
             "continuous_cp n=%zu rank=%zu degree_cap=%" PRIu64 " width=%u seed=%u logical=2^%zu"
             " explicit_coefficient_bytes=%zu*2^%zu",
             axes, rank, degree_cap, width, (unsigned)seed, axes, sizeof(int64_t), axes);
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX / 2;
    config.budget.live_bytes = SYMBOLIC_BYTES - input_bytes;
    MeshContext *ctx = NULL;
    MeshValue *value = NULL, *a = NULL, *b = NULL;
    CHECK(mesh_context_create(&config, &ctx));
    const double t1 = now();
    CHECK(mesh_value_import(ctx, "function.continuous_cp@1", &polynomial, sizeof polynomial, &value));
    CHECK(mesh_value_import(ctx, "vector.number@1", &lower, sizeof lower, &a));
    CHECK(mesh_value_import(ctx, "vector.number@1", &upper, sizeof upper, &b));
    const double import = now() - t1;
    const MeshValue *args[] = {value, a, b};
    const ScalarCase sample = {label, "S26", {.operation_id = "calculus.box_integral"}, &fixture, axes, rank,
                               input_bytes, SYMBOLIC_BYTES, sizeof(int64_t), construction, import, separable_box_integral,
                               expand ? dense_box_integral : NULL, "refused_by_byte_cap", 1};
    compare_scalar_inputs(ctx, args, 3, &sample);
    mesh_value_release(b);
    mesh_value_release(a);
    mesh_value_release(value);
    CHECK(mesh_context_destroy(ctx));
}
