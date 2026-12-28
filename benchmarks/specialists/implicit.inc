/* z^d = theta at z = theta = 1. Scale v so v/d is an integer. */
typedef struct {
    uint32_t one, degree, direction;
    MeshNumberInput rows[8], pair[2];
    MeshNumericVectorInput system, root, parameters;
} ImplicitCase;

static ReductionLimit implicit_bound(const void *raw, bool dense)
{
    const ImplicitCase *c = raw;
    return (ReductionLimit){dense ? 4 * c->degree + 2 : 2, sizeof *c + 64, sizeof(int64_t)};
}

static MeshApiStatus implicit_reference(const void *raw, bool dense, ReductionLimit cap)
{
    const ImplicitCase *c = raw;
    const ReductionLimit need = implicit_bound(raw, dense);
    if (cap.work < need.work || cap.bytes < need.bytes || cap.output < need.output)
        return MESH_BUDGET;
    volatile uint64_t derivative = 0, product = 1;
    if (dense) {
        for (size_t i = 0; i < c->degree; ++i) {
            derivative = derivative * c->one + product;
            product *= c->one;
        }
    } else
        derivative = c->degree;
    if (!derivative || c->direction / derivative != c->direction / c->degree)
        exit(2);
    return MESH_OK;
}

static ReductionTrial implicit_trial(const void *raw, bool pinned, ReductionLimit cap)
{
    const ImplicitCase *c = raw;
    const MeshAttr degree = {"degree", MESH_ATTR_U64, {.u64 = c->degree}};
    return vector_observation3(&c->system, &c->root, &c->parameters, sizeof *c,
                               "S87.implicit.directional.v1", "implicit.directional", &degree, 0,
                               c->direction / c->degree, pinned, cap);
}

static void run_s87(void)
{
    for (size_t seed = 1; seed <= seed_count; ++seed)
        for (size_t d = 2; d <= 8; d *= 2) {
            ImplicitCase c = {.one = 1, .degree = (uint32_t)d, .direction = (uint32_t)(d * seed)};
            c.rows[1] = c.rows[5] = c.rows[7] = c.pair[0] = reduction_number(&c.one);
            c.rows[2] = reduction_number(&c.degree);
            c.rows[5].numerator.sign = -1;
            c.pair[1] = reduction_number(&c.direction);
            c.system = (MeshNumericVectorInput){MESH_DOMAIN_Q, 8, NULL, c.rows};
            c.root = (MeshNumericVectorInput){MESH_DOMAIN_Q, 1, NULL, c.pair};
            c.parameters = (MeshNumericVectorInput){MESH_DOMAIN_Q, 2, NULL, c.pair};
            const ScalarObservation job = {&c, "S87.implicit.directional.v1", d, seed, seed,
                                           implicit_bound, implicit_reference, implicit_trial};
            measure_observation(&job);
        }
}
