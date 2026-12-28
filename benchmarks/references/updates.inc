enum { UPDATE_RANK = 4, LOW_RANK_SOLVE_BYTES = 8 * 1024 * 1024 };

typedef struct {
    const int64_t *base, *u, *v, *c, *f, *solved_u, *solved_f, *observer;
} WoodburyFixture;

static int64_t updated_observation(const void *fixture, size_t n, size_t rank)
{
    const WoodburyFixture *f = fixture;
    int64_t rhs[UPDATE_RANK] = {0}, inner[UPDATE_RANK] = {0};
    for (size_t i = 0; i < n; ++i) {
        const size_t group = i % rank, at = i * rank + group;
        rhs[group] += f->v[at] * f->solved_f[i];
        inner[group] += f->v[at] * f->solved_u[at];
    }
    for (size_t i = 0; i < rank; ++i) {
        const int64_t update = f->c[i * rank + i];
        const int64_t numerator = update * rhs[i], denominator = 1 + update * inner[i];
        if (denominator <= 0 || numerator % denominator)
            exit(2);
        rhs[i] = numerator / denominator;
    }
    int64_t total = 0;
    for (size_t i = 0; i < n; ++i) {
        const size_t group = i % rank, at = i * rank + group;
        total += f->observer[i] * (f->solved_f[i] - f->solved_u[at] * rhs[group]);
    }
    return total;
}

static int64_t dense_updated_observation(const void *fixture, size_t n, size_t rank)
{
    const WoodburyFixture *f = fixture;
    int64_t *matrix = malloc((n * n + n) * sizeof *matrix);
    if (!matrix)
        exit(1);
    int64_t *solution = matrix + n * n;
    memcpy(matrix, f->base, n * n * sizeof *matrix);
    for (size_t row = 0; row < n; ++row) {
        const size_t group = row % rank;
        for (size_t col = group; col < n; col += rank)
            matrix[row * n + col] += f->u[row * rank + group] * f->c[group * rank + group] * f->v[col * rank + group];
    }
    certified_dense_solve(matrix, f->f, n, solution);
    int64_t total = 0;
    for (size_t i = 0; i < n; ++i)
        total += f->observer[i] * solution[i];
    free(matrix);
    return total;
}

static void woodbury_case(size_t n, size_t rank, unsigned width, uint32_t seed)
{
    const double started = now();
    const size_t u = n * n, v = u + n * rank, c = v + n * rank, f = c + rank * rank;
    const size_t solved_u = f + n, solved_f = solved_u + n * rank, observation = solved_f + n;
    const size_t count = observation + n;
    MatrixInput input = matrix_input(count);
    uint32_t random = seed;
    const uint32_t largest = (UINT32_C(1) << width) - 1;
    int64_t inner[UPDATE_RANK] = {0};
    for (size_t j = 0; j < rank; ++j) {
        const int64_t update = j ? 1 + (matrix_word(&random) >> 16) % largest : (largest + 1) / 2;
        matrix_assign(input, c + j * rank + j, update);
    }
    for (size_t i = 0; i < n; ++i) {
        const uint32_t word = matrix_word(&random);
        const int sign = word & 128 ? -1 : 1;
        const int64_t diagonal = 1 + (word >> 24) % 4;
        const size_t group = i % rank, at = i * rank + group;
        const int64_t value = sign * (1 + (int64_t)((word >> 16) % 7));
        matrix_assign(input, i * n + i, diagonal);
        matrix_assign(input, u + at, diagonal * sign);
        matrix_assign(input, solved_u + at, sign);
        matrix_assign(input, v + at, sign);
        matrix_assign(input, solved_f + i, value);
        inner[group] += sign * value;
        matrix_assign(input, observation + i, (int64_t)((matrix_word(&random) >> 24) % 9) - 4);
    }
    for (size_t i = 0; i < n; ++i) {
        const size_t group = i % rank;
        const int64_t x0 = input.raw[solved_f + i] +
                           input.raw[solved_u + i * rank + group] * input.raw[c + group * rank + group] * inner[group];
        matrix_assign(input, solved_f + i, x0);
        matrix_assign(input, f + i, input.raw[i * n + i] * x0);
    }
    const MeshWoodburyInput model = {MESH_DOMAIN_Q, n, rank, input.entries, input.entries + u, input.entries + v,
                                     input.entries + c, input.entries + f, input.entries + solved_u,
                                     input.entries + solved_f};
    const MeshNumericVectorInput row = {MESH_DOMAIN_Q, n, NULL, input.entries + observation};
    const WoodburyFixture fixture = {input.raw, input.raw + u, input.raw + v, input.raw + c, input.raw + f,
                                      input.raw + solved_u, input.raw + solved_f, input.raw + observation};
    const double construction = now() - started;
    const size_t bytes = count * (sizeof *input.raw + sizeof *input.entries + sizeof *input.magnitudes);
    const size_t dense_bytes = bytes + (n * n + n) * sizeof(int64_t) + n * (n + 1) * sizeof(double);
    MeshConfig config = mesh_config_default();
    config.budget.live_bytes = LOW_RANK_SOLVE_BYTES - bytes;
    config.budget.work_units = SIZE_MAX / 2;
    MeshContext *ctx = NULL;
    MeshValue *base = NULL, *observer = NULL;
    CHECK(mesh_context_create(&config, &ctx));
    const double t0 = now();
    CHECK(mesh_value_import(ctx, "system.woodbury@1", &model, sizeof model, &base));
    CHECK(mesh_value_import(ctx, "vector.number@1", &row, sizeof row, &observer));
    const double import = now() - t0;
    const MeshValue *args[] = {base, observer};
    char label[176];
    snprintf(label, sizeof label,
             "woodbury_observation n=%zu rank=%zu width=%u seed=%u logical_cells=%zu explicit_required_bytes=%zu",
             n, rank, width, (unsigned)seed, n * n, dense_bytes);
    const ScalarCase sample = {label, "S28.observe.v1", {.operation_id = "system.observe"}, &fixture, n, rank,
                               bytes, LOW_RANK_SOLVE_BYTES, (2 * UPDATE_RANK + 1) * sizeof(int64_t), construction, import,
                               updated_observation, dense_bytes <= LOW_RANK_SOLVE_BYTES ? dense_updated_observation : NULL,
                               "refused_by_byte_cap", 0};
    compare_scalar_inputs(ctx, args, 2, &sample);
    mesh_value_release(observer);
    mesh_value_release(base);
    CHECK(mesh_context_destroy(ctx));
    release_matrix_input(input);
}

typedef struct {
    const uint8_t *tables;
    const uint64_t *target;
} UnaryFixture;

static int64_t unary_fiber_product(const void *fixture, size_t n, size_t unused)
{
    const UnaryFixture *f = fixture;
    (void)unused;
    int64_t result = 1;
    for (size_t i = 0; i < n && result; ++i)
        result *= ((f->tables[i] & 1u) == f->target[i]) + (((unsigned)f->tables[i] >> 1) == f->target[i]);
    return result;
}

static int64_t unary_fiber_enumerate(const void *fixture, size_t n, size_t unused)
{
    const UnaryFixture *f = fixture;
    (void)unused;
    const uint64_t points = UINT64_C(1) << n;
    int64_t result = 0;
    for (uint64_t x = 0; x < points; ++x) {
        bool contains = true;
        for (size_t i = 0; i < n && contains; ++i)
            contains = ((f->tables[i] >> ((x >> i) & 1)) & 1u) == f->target[i];
        result += contains;
    }
    return result;
}
