enum { NEWTON_NODES = 256 };

typedef struct {
    int64_t nodes[NEWTON_NODES], coefficients[NEWTON_NODES];
} NewtonFixture;

static int64_t nested_newton_value(const void *fixture, size_t count, size_t unused)
{
    const NewtonFixture *f = fixture;
    (void)unused;
    while (count > 1 && !f->coefficients[count - 1])
        --count;
    int64_t value = f->coefficients[count - 1], scale = 1;
    for (size_t i = count - 1; i > 0; --i) {
        scale *= 2;
        value = value * (3 - 2 * f->nodes[i - 1]) + scale * f->coefficients[i - 1];
    }
    return value;
}

static int64_t monomial_newton_value(const void *fixture, size_t count, size_t degree)
{
    const NewtonFixture *f = fixture;
    int64_t *coefficients = calloc(count, sizeof *coefficients);
    int64_t basis[8] = {1};
    if (!coefficients)
        exit(1);
    coefficients[0] = f->coefficients[0];
    for (size_t i = 1; i <= degree; ++i) {
        for (size_t j = i; j > 0; --j)
            basis[j] = basis[j - 1] - f->nodes[i - 1] * basis[j];
        basis[0] *= -f->nodes[i - 1];
        for (size_t j = 0; j <= i; ++j)
            coefficients[j] += f->coefficients[i] * basis[j];
    }
    int64_t value = 0;
    for (size_t i = 0; i < count; ++i)
        if (coefficients[i])
            value += coefficients[i] * (int64_t)uint_power(3, i) * (INT64_C(1) << (degree - i));
    free(coefficients);
    return value;
}

static void newton_case(size_t count, size_t degree, unsigned width, uint32_t seed)
{
    const double began = now();
    NewtonFixture fixture = {0};
    uint32_t node_magnitude[NEWTON_NODES], coefficient_magnitude[NEWTON_NODES] = {0};
    MeshNumberInput nodes[NEWTON_NODES] = {0}, coefficients[NEWTON_NODES] = {0};
    uint32_t random = seed;
    const uint32_t largest = (UINT32_C(1) << width) - 1;
    for (size_t i = 0; i < count; ++i) {
        const int node_sign = i % 2 ? -1 : 1;
        node_magnitude[i] = (uint32_t)(i + 2);
        fixture.nodes[i] = node_sign * (int64_t)node_magnitude[i];
        nodes[i].numerator = (MeshIntegerInput){node_sign, 1, &node_magnitude[i]};
        if (i <= degree) {
            const int sign = (matrix_word(&random) >> 7) & 1 ? -1 : 1;
            coefficient_magnitude[i] = i == degree ? (largest + 1) / 2 : 1 + matrix_word(&random) % largest;
            fixture.coefficients[i] = sign * (int64_t)coefficient_magnitude[i];
            coefficients[i].numerator = (MeshIntegerInput){sign, 1, &coefficient_magnitude[i]};
        }
    }
    const uint32_t two = 2, three = 3;
    const MeshNumberInput at = {.numerator = {1, 1, &three}, .denominator = {1, 1, &two}};
    const MeshNewtonPolynomialInput code = {MESH_DOMAIN_Q, count, nodes, coefficients};
    const double construction = now() - began;
    const size_t bytes = count * 2 * (sizeof(MeshNumberInput) + sizeof(uint32_t) + sizeof(int64_t)) +
                         sizeof at + sizeof two + sizeof three;
    const size_t dense_bytes = bytes + (count + 9) * sizeof(int64_t) + CANONICAL_BYTES;
    char label[180];
    snprintf(label, sizeof label, "newton nodes=%zu degree=%zu width=%u point=3/2 seed=%u monomial_required_bytes=%zu",
             count, degree, width, (unsigned)seed, dense_bytes);
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX / 2;
    config.budget.live_bytes = SYMBOLIC_BYTES - bytes;
    MeshContext *ctx = NULL;
    MeshValue *poly = NULL, *x = NULL;
    CHECK(mesh_context_create(&config, &ctx));
    const double import_start = now();
    CHECK(mesh_value_import(ctx, "polynomial.newton@1", &code, sizeof code, &poly));
    CHECK(mesh_value_import(ctx, "scalar.rational@1", &at, sizeof at, &x));
    const double import = now() - import_start;
    const MeshValue *args[] = {poly, x};
    const ScalarCase sample = {label, "S40", {.operation_id = "polynomial.evaluate"}, &fixture, count, degree, bytes,
                               SYMBOLIC_BYTES, sizeof(int64_t), construction, import, nested_newton_value,
                               dense_bytes <= SYMBOLIC_BYTES ? monomial_newton_value : NULL, "refused_by_byte_cap",
                               UINT64_C(1) << degree};
    compare_scalar_inputs(ctx, args, 2, &sample);
    mesh_value_release(x);
    mesh_value_release(poly);
    CHECK(mesh_context_destroy(ctx));
}
