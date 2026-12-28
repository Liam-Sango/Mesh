/* On the unit cube integrate the product of seed + (2x_i - 1).
 * Multilinearity makes the tensor trapezoid rule exact. */
typedef struct {
    size_t n;
    uint32_t one, seed;
    uint64_t answer;
    MeshNumberInput headers[16], pairs[16];
    MeshNumericVectorInput factors, coefficients;
} QuadratureCase;

static ReductionLimit quadrature_bound(const void *raw, bool dense)
{
    const QuadratureCase *c = raw;
    const size_t visits = dense ? (size_t)1 << c->n : 1;
    return (ReductionLimit){12 * visits * c->n + 8, sizeof *c + 96, sizeof(int64_t)};
}

static MeshApiStatus quadrature_reference(const void *raw, bool dense, ReductionLimit cap)
{
    const QuadratureCase *c = raw;
    const ReductionLimit need = quadrature_bound(raw, dense);
    if (cap.work < need.work || cap.bytes < need.bytes || cap.output < need.output)
        return MESH_BUDGET;
    volatile uint64_t answer = 0;
    if (dense) {
        const size_t count = (size_t)1 << c->n;
        for (size_t mask = 0; mask < count; ++mask) {
            uint64_t product = 1;
            for (size_t i = 0; i < c->n; ++i) {
                const uint64_t a = *c->pairs[4 * i].numerator.limbs;
                const uint64_t b = *c->pairs[4 * i + 2].numerator.limbs;
                product *= ((mask >> i) & 1) ? a + b : a - b;
            }
            answer += product;
        }
        if (answer % count)
            exit(2);
        answer /= count;
    } else {
        answer = 1;
        for (size_t i = 0; i < c->n; ++i)
            answer *= *c->pairs[4 * i].numerator.limbs;
    }
    if (answer != c->answer)
        exit(2);
    return MESH_OK;
}

static ReductionTrial quadrature_trial(const void *raw, bool pinned, ReductionLimit cap)
{
    const QuadratureCase *c = raw;
    const MeshAttr dims = {"dimensions", MESH_ATTR_U64, {.u64 = c->n}};
    return vector_observation(&c->factors, &c->coefficients, sizeof *c, "S96.quadrature.integrate.v1",
                              "quadrature.integrate", &dims, 0, (int64_t)c->answer, pinned, cap);
}

static void run_s96(void)
{
    for (size_t seed = 1; seed <= seed_count; ++seed)
        for (size_t n = 2; n <= 4; ++n) {
            QuadratureCase c = {.n = n, .one = 1, .seed = (uint32_t)seed, .answer = 1};
            for (size_t i = 0; i < n; ++i) {
                c.headers[4 * i + 1] = c.pairs[4 * i + 2] = reduction_number(&c.one);
                c.pairs[4 * i] = reduction_number(&c.seed);
                c.answer *= seed;
            }
            c.factors = (MeshNumericVectorInput){MESH_DOMAIN_Q, 4 * n, NULL, c.headers};
            c.coefficients = (MeshNumericVectorInput){MESH_DOMAIN_Q, 4 * n, NULL, c.pairs};
            const ScalarObservation job = {&c, "S96.quadrature.integrate.v1", n, seed, c.answer,
                                           quadrature_bound, quadrature_reference, quadrature_trial};
            measure_observation(&job);
        }
}
