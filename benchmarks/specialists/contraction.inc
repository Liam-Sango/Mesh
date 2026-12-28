/* The affine system x_i = seed has identity Jacobian. Both references
 * certify inclusion and read the first lower endpoint of the image. */
typedef struct {
    size_t n;
    uint32_t one, seed, upper, index[4];
    MeshNumberInput terms[48], cells[24];
    MeshNumericVectorInput system, box;
} ContractionCase;

static ReductionLimit contraction_bound(const void *raw, bool dense)
{
    const ContractionCase *c = raw;
    return (ReductionLimit){dense ? 16 * c->n * c->n * c->n + 8 * c->n : 4,
                            sizeof *c + 128, sizeof(int64_t)};
}

static MeshApiStatus contraction_reference(const void *raw, bool dense, ReductionLimit cap)
{
    const ContractionCase *c = raw;
    const ReductionLimit need = contraction_bound(raw, dense);
    if (cap.work < need.work || cap.bytes < need.bytes || cap.output < need.output)
        return MESH_BUDGET;
    volatile int64_t answer = 0;
    if (dense) {
        const size_t n = c->n;
        for (size_t i = 0; i < n; ++i) {
            int64_t image = 0;
            for (size_t j = 0; j < n; ++j) {
                int64_t derivative = i == j;
                for (size_t k = 0; k < n; ++k) {
                    const int64_t m = c->cells[2*n+i*n+k].numerator.sign;
                    derivative -= m * c->terms[2*k*(n+2)+2+j].numerator.sign;
                    if (!j)
                        image += m * *c->terms[(2*k+1)*(n+2)+1].numerator.limbs;
                }
                if (derivative)
                    exit(2);
            }
            if (image < 0 || image > c->upper)
                exit(2);
            if (!i)
                answer = image;
        }
    } else {
        if (c->seed > c->upper)
            exit(2);
        answer = c->seed;
    }
    if (answer != c->seed)
        exit(2);
    return MESH_OK;
}

static ReductionTrial contraction_trial(const void *raw, bool pinned, ReductionLimit cap)
{
    const ContractionCase *c = raw;
    const MeshAttr degree = {"degree", MESH_ATTR_U64, {.u64 = 1}};
    return vector_observation(&c->system, &c->box, sizeof *c, "S97.contraction.enclose.v1",
                              "contraction.enclose", &degree, 0, c->seed, pinned, cap);
}

static void run_s97(void)
{
    for (size_t seed = 1; seed <= seed_count; ++seed)
        for (size_t n = 1; n <= 4; n *= 2) {
            ContractionCase c = {.n = n, .one = 1, .seed = (uint32_t)seed, .upper = (uint32_t)(2 * seed)};
            for (size_t i = 0; i < n; ++i) {
                MeshNumberInput *row = c.terms + 2 * i * (n + 2);
                if (i) {
                    c.index[i] = (uint32_t)i;
                    row[0] = row[n+2] = reduction_number(c.index + i);
                }
                row[1] = row[2+i] = reduction_number(&c.one);
                row[n+3] = reduction_number(&c.seed);
                row[n+3].numerator.sign = -1;
                c.cells[2*i+1] = reduction_number(&c.upper);
                c.cells[2*n+i*n+i] = reduction_number(&c.one);
            }
            c.system = (MeshNumericVectorInput){MESH_DOMAIN_Q, 2*n*(n+2), NULL, c.terms};
            c.box = (MeshNumericVectorInput){MESH_DOMAIN_Q, n*(n+2), NULL, c.cells};
            const ScalarObservation job = {&c, "S97.contraction.enclose.v1", n, seed, seed,
                                           contraction_bound, contraction_reference, contraction_trial};
            measure_observation(&job);
        }
}
