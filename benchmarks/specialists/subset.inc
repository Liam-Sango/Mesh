/* Observe the full mask of a constant table. */
typedef struct {
    size_t n;
    uint32_t seed;
    MeshNumberInput entries[16];
    MeshNumericVectorInput table;
} SubsetCase;

static ReductionLimit subset_bound(const void *raw, bool dense)
{
    const SubsetCase *c = raw;
    return (ReductionLimit){dense ? 4 * c->n : 4, sizeof *c + 64, sizeof(int64_t)};
}

static MeshApiStatus subset_reference(const void *raw, bool dense, ReductionLimit cap)
{
    const SubsetCase *c = raw;
    const ReductionLimit need = subset_bound(raw, dense);
    if (cap.work < need.work || cap.bytes < need.bytes || cap.output < need.output)
        return MESH_BUDGET;
    volatile uint64_t answer = 0;
    if (dense) {
        const size_t mask = c->n - 1;
        for (size_t i = mask; ; i = (i - 1) & mask) {
            answer += *c->entries[i].numerator.limbs;
            if (!i)
                break;
        }
    } else
        answer = c->n * c->seed;
    if (answer != c->n * c->seed)
        exit(2);
    return MESH_OK;
}

static ReductionTrial subset_trial(const void *raw, bool pinned, ReductionLimit cap)
{
    const SubsetCase *c = raw;
    return vector_observation(&c->table, NULL, sizeof *c, "S94.subset.zeta.v1", "subset.zeta",
                              NULL, c->n - 1, (int64_t)(c->n * c->seed), pinned, cap);
}

static void run_s94(void)
{
    for (size_t seed = 1; seed <= seed_count; ++seed)
        for (size_t n = 4; n <= 16; n *= 2) {
            SubsetCase c = {.n = n, .seed = (uint32_t)seed};
            for (size_t i = 0; i < n; ++i)
                c.entries[i] = reduction_number(&c.seed);
            c.table = (MeshNumericVectorInput){MESH_DOMAIN_Q, n, NULL, c.entries};
            const ScalarObservation job = {&c, "S94.subset.zeta.v1", n, seed, n * seed,
                                           subset_bound, subset_reference, subset_trial};
            measure_observation(&job);
        }
}
