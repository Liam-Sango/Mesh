/* Maximize x+y in a square cut by parallel half-planes. All vertices
 * have integer coordinates, making lattice enumeration an exact oracle. */
typedef struct {
    size_t n;
    uint32_t seed, one, upper, bounds[4];
    MeshNumberInput data[16], weights[2];
    MeshNumericVectorInput p, u;
} LpCase;

static ReductionLimit lp_bound(const void *raw, bool dense)
{
    const LpCase *c = raw;
    size_t side = c->upper + 1;
    return (ReductionLimit){dense ? 32 * side * side * (c->n + 1) : 16 * c->n,
                            sizeof *c + 128, sizeof(int64_t)};
}

static MeshApiStatus lp_reference(const void *raw, bool dense, ReductionLimit cap)
{
    const LpCase *c = raw;
    const ReductionLimit need = lp_bound(c, dense);
    if (cap.work < need.work || cap.bytes < need.bytes || cap.output < need.output)
        return MESH_BUDGET;
    uint32_t best = 0;
    if (dense) {
        for (uint32_t x = 0; x <= c->upper; ++x)
            for (uint32_t y = 0; y <= c->upper; ++y) {
                bool inside = true;
                for (size_t i = 0; i < c->n; ++i)
                    if (x + y > c->bounds[i])
                        inside = false;
                if (inside && x + y > best)
                    best = x + y;
            }
    } else {
        best = 2 * c->upper;
        for (size_t i = 0; i < c->n; ++i)
            if (best > c->bounds[i])
                best = c->bounds[i];
    }
    if (best != c->seed)
        exit(2);
    return MESH_OK;
}

static ReductionTrial lp_trial(const void *raw, bool pinned, ReductionLimit cap)
{
    const LpCase *c = raw;
    return convex_observation(&c->p, &c->u, sizeof *c, false, pinned, c->seed, cap);
}

static void run_s89(void)
{
    for (size_t seed = 1; seed <= seed_count; ++seed)
        for (size_t n = 1; n <= 4; n *= 2) {
            LpCase c = {.n = n, .seed = (uint32_t)seed, .one = 1, .upper = (uint32_t)seed + 1};
            c.data[2] = c.data[3] = reduction_number(&c.upper);
            c.weights[0] = c.weights[1] = reduction_number(&c.one);
            for (size_t j = 0; j < n; ++j) {
                c.bounds[j] = (uint32_t)(seed + n - j - 1);
                c.data[4 + 3*j] = c.data[5 + 3*j] = reduction_number(&c.one);
                c.data[6 + 3*j] = reduction_number(c.bounds + j);
            }
            c.p = (MeshNumericVectorInput){MESH_DOMAIN_Q, 4 + 3*n, NULL, c.data};
            c.u = (MeshNumericVectorInput){MESH_DOMAIN_Q, 2, NULL, c.weights};
            const ScalarObservation job = {&c, "S89.lp.value.v1", n, seed, seed,
                                           lp_bound, lp_reference, lp_trial};
            measure_observation(&job);
        }
}
