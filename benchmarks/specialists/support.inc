/* Points (i, i²) for 1 <= i <= n and positive direction (seed,1).
 * Compare the endpoint formula with an explicit scan of all points. */
typedef struct {
    size_t n;
    uint32_t seed, one, points[32];
    MeshNumberInput data[32], weights[2];
    MeshNumericVectorInput p, u;
} SupportCase;

static ReductionLimit support_bound(const void *raw, bool dense)
{
    const SupportCase *c = raw;
    return (ReductionLimit){dense ? 16 * c->n : 16, sizeof *c + 128, sizeof(int64_t)};
}

static MeshApiStatus support_reference(const void *raw, bool dense, ReductionLimit cap)
{
    const SupportCase *c = raw;
    const ReductionLimit need = support_bound(c, dense);
    if (cap.work < need.work || cap.bytes < need.bytes || cap.output < need.output)
        return MESH_BUDGET;
    uint64_t best = 0;
    for (size_t i = dense ? 0 : c->n - 1; i < c->n; ++i) {
        uint64_t dot = c->points[2*i] * c->seed + c->points[2*i+1];
        if (dot > best)
            best = dot;
    }
    if (best != c->n * (c->seed + c->n))
        exit(2);
    return MESH_OK;
}

static ReductionTrial support_trial(const void *raw, bool pinned, ReductionLimit cap)
{
    const SupportCase *c = raw;
    return convex_observation(&c->p, &c->u, sizeof *c, true, pinned, c->n * (c->seed + c->n), cap);
}

static void run_s99(void)
{
    for (size_t seed = 1; seed <= seed_count; ++seed)
        for (size_t n = 4; n <= 16; n *= 2) {
            SupportCase c = {.n = n, .seed = (uint32_t)seed, .one = 1};
            c.weights[0] = reduction_number(&c.seed);
            c.weights[1] = reduction_number(&c.one);
            for (size_t j = 0; j < n; ++j) {
                c.points[2*j] = (uint32_t)(j + 1);
                c.points[2*j+1] = (uint32_t)((j + 1) * (j + 1));
            }
            for (size_t i = 0; i < 2*n; ++i)
                c.data[i] = reduction_number(c.points + i);
            c.p = (MeshNumericVectorInput){MESH_DOMAIN_Q, 2*n, NULL, c.data};
            c.u = (MeshNumericVectorInput){MESH_DOMAIN_Q, 2, NULL, c.weights};
            const ScalarObservation job = {&c, "S99.support.vertices.v1", n, seed, n * (seed + n),
                                           support_bound, support_reference, support_trial};
            measure_observation(&job);
        }
}
