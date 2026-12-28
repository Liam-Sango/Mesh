/* A balanced replay tape checks the mean, without testing source randomness. */
typedef struct {
    size_t n;
    uint32_t one, two, low, high;
    MeshNumberInput entries[4], bits[32];
    MeshNumericVectorInput model, tape;
} MonteCase;

static ReductionLimit monte_bound(const void *raw, bool dense)
{
    const MonteCase *c = raw;
    return (ReductionLimit){dense ? 8 * c->n : 4, sizeof *c + 64, sizeof(int64_t)};
}

static MeshApiStatus monte_reference(const void *raw, bool dense, ReductionLimit cap)
{
    const MonteCase *c = raw;
    const ReductionLimit need = monte_bound(raw, dense);
    if (cap.work < need.work || cap.bytes < need.bytes || cap.output < need.output)
        return MESH_BUDGET;
    volatile uint64_t mean = 0;
    if (dense) {
        for (size_t i = 0; i < c->n; ++i)
            mean += c->bits[i].numerator.sign ? c->high : c->low;
        mean /= c->n;
    } else
        mean = (c->low + c->high) / 2;
    if (mean != c->low + 1)
        exit(2);
    return MESH_OK;
}

static ReductionTrial monte_trial(const void *raw, bool pinned, ReductionLimit cap)
{
    const MonteCase *c = raw;
    const MeshAttr iid = {"iid", MESH_ATTR_U64, {.u64 = 1}};
    return vector_observation(&c->model, &c->tape, sizeof *c, "S100.monte.estimate.v1", "monte.estimate",
                              &iid, 0, c->low + 1, pinned, cap);
}

static void run_s100(void)
{
    for (size_t seed = 1; seed <= seed_count; ++seed)
        for (size_t n = 8; n <= 32; n *= 2) {
            MonteCase c = {.n = n, .one = 1, .two = 2, .low = (uint32_t)seed, .high = (uint32_t)seed + 2};
            c.entries[0] = c.entries[1] = reduction_number(&c.one);
            c.entries[1].denominator = (MeshIntegerInput){1, 1, &c.two};
            c.entries[2] = reduction_number(&c.low);
            c.entries[3] = reduction_number(&c.high);
            for (size_t i = 1; i < n; i += 2)
                c.bits[i] = reduction_number(&c.one);
            c.model = (MeshNumericVectorInput){MESH_DOMAIN_Q, 4, NULL, c.entries};
            c.tape = (MeshNumericVectorInput){MESH_DOMAIN_Q, n, NULL, c.bits};
            const ScalarObservation job = {&c, "S100.monte.estimate.v1", n, seed, seed + 1,
                                           monte_bound, monte_reference, monte_trial};
            measure_observation(&job);
        }
}
