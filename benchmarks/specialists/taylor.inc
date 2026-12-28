/* The constant field has an exact endpoint and zero fourth derivative. */
typedef struct {
    size_t n;
    uint32_t one, speed, radius;
    MeshNumberInput state[4], field[3];
    MeshNumericVectorInput initial, terms;
} TaylorCase;

static ReductionLimit taylor_bound(const void *raw, bool dense)
{
    const TaylorCase *c = raw;
    return (ReductionLimit){dense ? 4 * c->n : 4, sizeof *c + 64, sizeof(int64_t)};
}

static MeshApiStatus taylor_reference(const void *raw, bool dense, ReductionLimit cap)
{
    const TaylorCase *c = raw;
    const ReductionLimit need = taylor_bound(raw, dense);
    if (cap.work < need.work || cap.bytes < need.bytes || cap.output < need.output)
        return MESH_BUDGET;
    volatile uint64_t endpoint = 0;
    if (dense) {
        for (size_t i = 0; i < c->n; ++i)
            endpoint += *c->field[1].numerator.limbs;
    } else
        endpoint = c->n * c->speed;
    if (endpoint != c->radius)
        exit(2);
    return MESH_OK;
}

static ReductionTrial taylor_trial(const void *raw, bool pinned, ReductionLimit cap)
{
    const TaylorCase *c = raw;
    const MeshAttr steps = {"steps", MESH_ATTR_U64, {.u64 = c->n}};
    return vector_observation(&c->initial, &c->terms, sizeof *c, "S98.taylor.advance.v1", "taylor.advance",
                              &steps, 0, c->radius, pinned, cap);
}

static void run_s98(void)
{
    for (size_t seed = 1; seed <= seed_count; ++seed)
        for (size_t n = 1; n <= 4; n *= 2) {
            TaylorCase c = {.n = n, .one = 1, .speed = (uint32_t)seed, .radius = (uint32_t)(n * seed)};
            c.state[0] = c.field[0] = reduction_number(&c.one);
            c.state[3] = reduction_number(&c.radius);
            c.field[1] = reduction_number(&c.speed);
            c.initial = (MeshNumericVectorInput){MESH_DOMAIN_Q, 4, NULL, c.state};
            c.terms = (MeshNumericVectorInput){MESH_DOMAIN_Q, 3, NULL, c.field};
            const ScalarObservation job = {&c, "S98.taylor.advance.v1", n, seed, n * seed,
                                           taylor_bound, taylor_reference, taylor_trial};
            measure_observation(&job);
        }
}
