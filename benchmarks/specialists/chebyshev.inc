/* At t=1 every basis function equals one. Compare a coefficient sum
 * with the explicit forward recurrence for the same endpoint. */
typedef struct {
    size_t n;
    uint32_t one, seed;
    MeshNumberInput entries[36];
    MeshNumericVectorInput model, point;
} ChebyshevCase;

static ReductionLimit chebyshev_bound(const void *raw, bool dense)
{
    const ChebyshevCase *c = raw;
    return (ReductionLimit){(dense ? 12 : 4) * c->n + 8, sizeof *c + 96, sizeof(int64_t)};
}

static MeshApiStatus chebyshev_reference(const void *raw, bool dense, ReductionLimit cap)
{
    const ChebyshevCase *c = raw;
    const ReductionLimit need = chebyshev_bound(raw, dense);
    if (cap.work < need.work || cap.bytes < need.bytes || cap.output < need.output)
        return MESH_BUDGET;
    volatile uint64_t answer = 0;
    if (dense) {
        const uint64_t t = *c->point.entries[0].numerator.limbs;
        volatile uint64_t prev = 1, current = t;
        answer = *c->entries[4].numerator.limbs;
        for (size_t i = 1; i < c->n; ++i) {
            answer += current * *c->entries[4 + 2 * i].numerator.limbs;
            const uint64_t next = 2 * t * current - prev;
            prev = current;
            current = next;
        }
    } else {
        for (size_t i = 0; i < c->n; ++i)
            answer += *c->entries[4 + 2 * i].numerator.limbs;
    }
    if (answer != c->seed * c->n)
        exit(2);
    return MESH_OK;
}

static ReductionTrial chebyshev_trial(const void *raw, bool pinned, ReductionLimit cap)
{
    const ChebyshevCase *c = raw;
    return vector_observation(&c->model, &c->point, sizeof *c, "S84.chebyshev.evaluate.v1",
                              "chebyshev.evaluate", NULL, 0, (int64_t)(c->seed * c->n), pinned, cap);
}

static void run_s84(void)
{
    for (size_t seed = 1; seed <= seed_count; ++seed)
        for (size_t n = 4; n <= 16; n *= 2) {
            ChebyshevCase c = {.n = n, .one = 1, .seed = (uint32_t)seed};
            c.entries[1] = reduction_number(&c.one);
            for (size_t i = 0; i < n; ++i)
                c.entries[4 + 2 * i] = reduction_number(&c.seed);
            c.model = (MeshNumericVectorInput){MESH_DOMAIN_Q, 4 + 2 * n, NULL, c.entries};
            c.point = (MeshNumericVectorInput){MESH_DOMAIN_Q, 1, NULL, c.entries + 1};
            const ScalarObservation job = {&c, "S84.chebyshev.evaluate.v1", n, seed, n * seed,
                                           chebyshev_bound, chebyshev_reference, chebyshev_trial};
            measure_observation(&job);
        }
}
