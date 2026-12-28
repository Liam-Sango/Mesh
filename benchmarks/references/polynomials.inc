enum { UNIVARIATE_TERMS = 16 };

typedef struct {
    uint64_t exponents[UNIVARIATE_TERMS];
    int64_t coefficients[UNIVARIATE_TERMS];
    uint64_t degree;
    bool unit;
} UnivariateFixture;

static int64_t sparse_polynomial_value(const void *fixture, size_t terms, size_t unused)
{
    const UnivariateFixture *f = fixture;
    (void)unused;
    int64_t value = 0;
    for (size_t i = 0; i < terms; ++i) {
        const uint64_t exponent = f->exponents[i];
        if (f->unit)
            value += exponent & 1 ? -f->coefficients[i] : f->coefficients[i];
        else
            value += f->coefficients[i] * (int64_t)uint_power(3, exponent) *
                     (INT64_C(1) << (f->degree - exponent));
    }
    return value;
}

static int64_t dense_polynomial_value(const void *fixture, size_t terms, size_t unused)
{
    const UnivariateFixture *f = fixture;
    (void)unused;
    const size_t degree = (size_t)f->degree;
    int64_t *coefficients = calloc(degree + 1, sizeof *coefficients);
    if (!coefficients)
        exit(1);
    for (size_t i = 0; i < terms; ++i)
        coefficients[f->exponents[i]] = f->coefficients[i];
    int64_t value = coefficients[degree];
    if (f->unit) {
        for (size_t i = degree; i > 0; --i)
            value = coefficients[i - 1] - value;
    } else {
        int64_t scale = 1;
        for (size_t i = degree; i > 0; --i) {
            scale *= 2;
            value = 3 * value + coefficients[i - 1] * scale;
        }
    }
    free(coefficients);
    return value;
}

static void univariate_case(uint64_t degree, size_t terms, unsigned width, bool unit, uint32_t seed)
{
    const double t0 = now();
    UnivariateFixture f = {.degree = degree, .unit = unit};
    uint32_t magnitudes[UNIVARIATE_TERMS];
    MeshPolynomialTermInput typed[UNIVARIATE_TERMS] = {0};
    const uint32_t max = (UINT32_C(1) << width) - 1;
    uint32_t random = seed;
    for (size_t i = 0; i < terms; ++i) {
        const uint64_t lower = degree * i / (terms - 1);
        if (i && i + 1 < terms) {
            const uint64_t upper = degree * (i + 1) / (terms - 1);
            f.exponents[i] = lower + (matrix_word(&random) >> 8) % (upper - lower);
        } else {
            f.exponents[i] = lower;
        }
        const uint32_t draw = matrix_word(&random);
        const int sign = draw & 128u ? -1 : 1;
        magnitudes[i] = i + 1 == terms ? (max + 1) / 2 : 1 + (draw >> 16) % max;
        f.coefficients[i] = sign * (int64_t)magnitudes[i];
        typed[i] = (MeshPolynomialTermInput){f.exponents[i], {.numerator = {sign, 1, &magnitudes[i]}}};
    }
    const MeshUnivariateInput polynomial = {MESH_DOMAIN_Z, terms, typed};
    const uint32_t point_magnitude = unit ? 1 : 3, two = 2;
    const MeshNumberInput point = {.numerator = {unit ? -1 : 1, 1, &point_magnitude},
                                  .denominator = unit ? (MeshIntegerInput){0} : (MeshIntegerInput){1, 1, &two}};
    const double construction = now() - t0;
    const size_t input_bytes = terms * (sizeof *f.exponents + sizeof *f.coefficients +
                                        sizeof *magnitudes + sizeof *typed) +
                               sizeof point + sizeof point_magnitude + (unit ? 0 : sizeof two);
    const uint64_t explicit_bytes = (degree + 1) * sizeof(int64_t) + input_bytes + sizeof(int64_t) + CANONICAL_BYTES;
    const bool expand = explicit_bytes <= SYMBOLIC_BYTES;
    char label[192];
    snprintf(label, sizeof label,
             "univariate degree=%" PRIu64 " terms=%zu width=%u point=%s seed=%u dense_coefficients=%" PRIu64
             " explicit_required_bytes=%" PRIu64,
             degree, terms, width, unit ? "-1" : "3/2", (unsigned)seed, degree + 1, explicit_bytes);
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX / 2;
    config.budget.live_bytes = SYMBOLIC_BYTES - input_bytes;
    MeshContext *ctx = NULL;
    MeshValue *value = NULL, *x = NULL;
    CHECK(mesh_context_create(&config, &ctx));
    const double t1 = now();
    CHECK(mesh_value_import(ctx, "polynomial.univariate@1", &polynomial, sizeof polynomial, &value));
    CHECK(mesh_value_import(ctx, "scalar.rational@1", &point, sizeof point, &x));
    const double import = now() - t1;
    const MeshValue *args[] = {value, x};
    const ScalarCase sample = {label, "S25", {.operation_id = "polynomial.evaluate"}, &f, terms, 0, input_bytes,
                               SYMBOLIC_BYTES, sizeof(int64_t), construction, import, sparse_polynomial_value,
                               expand ? dense_polynomial_value : NULL, "refused_by_byte_cap",
                               unit ? 1 : UINT64_C(1) << degree};
    compare_scalar_inputs(ctx, args, 2, &sample);
    mesh_value_release(x);
    mesh_value_release(value);
    CHECK(mesh_context_destroy(ctx));
}
