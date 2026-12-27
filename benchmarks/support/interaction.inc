enum { INTERACTION_BYTES = 8 * 1024 * 1024 };

typedef struct {
    const MeshNilpotentFamilyInput *family;
    size_t fanout;
} InteractionFixture;

static int64_t interaction_int(const MeshNumberInput *number)
{
    return (int64_t)number->numerator.sign * number->numerator.limbs[0];
}

static void interaction_entry(MeshNumberInput *entry, uint32_t *storage, uint32_t magnitude, uint32_t *random)
{
    *storage = magnitude;
    *entry = (MeshNumberInput){.numerator = {matrix_word(random) & 128 ? -1 : 1, 1, storage}};
}

static void interaction_sparse(const void *input, void *result)
{
    const InteractionFixture *fixture = input;
    const MeshNilpotentFamilyInput *family = fixture->family;
    int64_t *expected = result;
    for (size_t i = family->dimension; i-- > 0;) {
        expected[i] = interaction_int(&family->forcing[i]);
        const size_t first = i * fixture->fanout, end = first + fixture->fanout;
        for (size_t e = first; e < end && e < family->edge_count; ++e) {
            const MeshNilpotentEdgeInput *edge = &family->edges[e];
            /* Later vertices depend only on variables from later layers. */
            expected[i] += (interaction_int(&edge->coefficient) / 2) * expected[edge->col];
        }
    }
}

static void interaction_dense(const void *input, void *result)
{
    const InteractionFixture *fixture = input;
    const MeshNilpotentFamilyInput *family = fixture->family;
    const size_t n = family->dimension;
    const uint64_t assignments = UINT64_C(1) << family->variable_count;
    int64_t *average = result, *sample = malloc(n * sizeof *sample);
    int64_t *matrix = malloc(n * n * sizeof *matrix);
    if (!sample || !matrix)
        exit(1);
    memset(average, 0, n * sizeof *average);
    for (uint64_t bits = 0; bits < assignments; ++bits) {
        memset(matrix, 0, n * n * sizeof *matrix);
        for (size_t e = 0; e < family->edge_count; ++e) {
            const MeshNilpotentEdgeInput *edge = &family->edges[e];
            if ((bits >> edge->variable) & 1)
                matrix[edge->row * n + edge->col] += interaction_int(&edge->coefficient);
        }
        for (size_t i = n; i-- > 0;) {
            sample[i] = interaction_int(&family->forcing[i]);
            for (size_t j = i + 1; j < n; ++j)
                sample[i] += matrix[i * n + j] * sample[j];
            average[i] += sample[i];
        }
    }
    for (size_t i = 0; i < n; ++i) {
        if (average[i] % (int64_t)assignments)
            exit(2);
        average[i] /= (int64_t)assignments;
    }
    free(matrix);
    free(sample);
}

static void interaction_case(size_t layer_size, size_t depth, size_t fanout, unsigned width, uint32_t seed)
{
    const double started = now();
    const size_t n = layer_size * (depth + 1), count = layer_size * depth * fanout;
    const size_t variables = depth * fanout, output_bytes = n * sizeof(int64_t);
    const size_t input_bytes = n * sizeof(uint64_t) + n * sizeof(MeshNumberInput) +
                               count * sizeof(MeshNilpotentEdgeInput) + (n + count) * sizeof(uint32_t) +
                               2 * variables * sizeof(uint64_t);
    const size_t structured_bytes = input_bytes + output_bytes;
    const size_t dense_bytes = structured_bytes + output_bytes + n * n * sizeof(int64_t);
    const uint64_t assignments = UINT64_C(1) << variables, dense_cells = assignments * n * n;
    uint64_t *layers = malloc(n * sizeof *layers), *probability = malloc(2 * variables * sizeof *probability);
    uint32_t *magnitude = malloc((n + count) * sizeof *magnitude);
    MeshNumberInput *forcing = malloc(n * sizeof *forcing);
    MeshNilpotentEdgeInput *edges = malloc(count * sizeof *edges);
    int64_t *expected = malloc(output_bytes);
    if (!layers || !probability || !magnitude || !forcing || !edges || !expected)
        exit(1);
    uint32_t random = seed;
    const uint32_t largest = (UINT32_C(1) << (width - 1)) - 1;
    for (size_t i = 0; i < n; ++i) {
        layers[i] = i / layer_size;
        const uint32_t value = 1 + (matrix_word(&random) >> 8) % (2 * largest + 1);
        interaction_entry(forcing + i, magnitude + i, value, &random);
    }
    for (size_t i = 0; i < n - layer_size; ++i) {
        const size_t shift = (matrix_word(&random) >> 8) % layer_size;
        for (size_t j = 0; j < fanout; ++j) {
            const size_t e = i * fanout + j;
            const size_t next = (layers[i] + 1) * layer_size;
            edges[e] = (MeshNilpotentEdgeInput){.row = i, .col = next + (i + shift + j) % layer_size,
                                               .variable = layers[i] * fanout + j};
            const uint32_t even = 2 * (1 + (matrix_word(&random) >> 8) % largest);
            interaction_entry(&edges[e].coefficient, magnitude + n + e, even, &random);
        }
    }
    for (size_t i = 0; i < variables; ++i) {
        probability[i] = 1;
        probability[variables + i] = 2;
    }
    const MeshNilpotentFamilyInput family = {MESH_DOMAIN_Z, n, variables, depth, layers, forcing, edges, count};
    const InteractionFixture fixture = {&family, fanout};
    const MeshAttr attributes[] = {
        {.key = "numerators", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {probability, variables}},
        {.key = "denominators", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {probability + variables, variables}},
    };
    const double construction = now() - started;
    interaction_sparse(&fixture, expected);
    uint64_t checksum = 0;
    for (size_t i = 0; i < n; ++i)
        checksum = checksum * 31 + (uint64_t)expected[i];

    MeshConfig config = mesh_config_default();
    config.budget.live_bytes = INTERACTION_BYTES - input_bytes;
    config.budget.work_units = SIZE_MAX / 2;
    config.budget.output_bytes = 3 * REPS * output_bytes + 8192;
    MeshContext *ctx = NULL;
    MeshValue *model = NULL, *response = NULL;
    CHECK(mesh_context_create(&config, &ctx));
    const double import_start = now();
    CHECK(mesh_value_import(ctx, "system.nilpotent_family@1", &family, sizeof family, &model));
    const MeshRequest solve = {.operation_id = "system.solve_family"};
    const MeshValue *solve_args[] = {model};
    CHECK(mesh_call_specialist(ctx, "S29.layered.solve.v1", &solve, solve_args, 1, NULL, &response));
    mesh_value_release(model);
    const double import = now() - import_start;
    const MeshValue *args[] = {response};
    char label[192], skip[80];
    snprintf(label, sizeof label, "interaction_mean vertices=%zu layers=%zu fanout=%zu variables=%zu edges=%zu"
                                  " width=%u seed=%u assignments=%" PRIu64,
             n, depth + 1, fanout, variables, count, width, (unsigned)seed, assignments);
    snprintf(skip, sizeof skip, "not_run_analytic_%" PRIu64 "_cells", dense_cells);
    const ArrayCase sample = {label, "S29.layered.expectation.v1", "array/row-major-i64", "i64", skip,
                              {"distribution.expectation", attributes, 2}, &fixture, expected, n, output_bytes,
                              input_bytes, INTERACTION_BYTES, structured_bytes, dense_bytes, checksum,
                              construction, import, interaction_sparse,
                              dense_bytes <= INTERACTION_BYTES && dense_cells <= UINT64_C(1000000) ?
                                  interaction_dense : NULL};
    compare_array_inputs(ctx, args, 1, &sample, NULL);
    mesh_value_release(response);
    CHECK(mesh_context_destroy(ctx));
    free(expected);
    free(edges);
    free(forcing);
    free(magnitude);
    free(probability);
    free(layers);
}

static void interaction_sweep(void)
{
    const size_t layer_sizes[] = {2, 4, 8, 16, 32, 64};
    const unsigned widths[] = {2, 3, 5, 9};
    for (uint32_t seed = 1; seed <= 3; ++seed) {
        for (size_t i = 0; i < sizeof layer_sizes / sizeof *layer_sizes; ++i)
            interaction_case(layer_sizes[i], 2, 2, 3, seed);
        for (size_t fanout = 1; fanout <= 3; ++fanout)
            for (size_t i = 0; i < sizeof widths / sizeof *widths; ++i)
                if (fanout != 2 || widths[i] != 3)
                    interaction_case(4, 2, fanout, widths[i], seed);
        for (size_t depth = 1; depth <= 5; ++depth)
            if (depth != 2)
                interaction_case(4, depth, 2, 3, seed);
    }
}

typedef struct {
    const MeshNilpotentFamilyInput *family;
    const uint64_t *numerators, *denominators;
    size_t fanout, shared;
} InteractionReuseFixture;

static int64_t interaction_assignment_mass(const InteractionReuseFixture *fixture, uint64_t assignment, size_t count)
{
    int64_t mass = 1;
    for (size_t i = 0; i < count; ++i) {
        const uint64_t numerator = fixture->numerators[i];
        const uint64_t weight = (assignment >> i) & 1u ? numerator : fixture->denominators[i] - numerator;
        mass *= (int64_t)weight;
    }
    return mass;
}

static void interaction_average_finish(const InteractionReuseFixture *fixture, int64_t *mean, size_t count)
{
    int64_t denominator = 1;
    for (size_t i = 0; i < count; ++i) denominator *= (int64_t)fixture->denominators[i];
    for (size_t i = 0; i < fixture->family->dimension; ++i) {
        if (mean[i] % denominator) exit(2);
        mean[i] /= denominator;
    }
}

static void interaction_reuse_conditioned(const void *input, void *output)
{
    const InteractionReuseFixture *fixture = input;
    const MeshNilpotentFamilyInput *family = fixture->family;
    const size_t n = family->dimension;
    int64_t *mean = output, *point = malloc(n * sizeof *point);
    if (!point) exit(1);
    memset(mean, 0, n * sizeof *mean);
    const uint64_t assignments = UINT64_C(1) << fixture->shared;
    for (uint64_t assignment = 0; assignment < assignments; ++assignment) {
        const int64_t mass = interaction_assignment_mass(fixture, assignment, fixture->shared);
        for (size_t row = n; row-- > 0;) {
            point[row] = interaction_int(&family->forcing[row]);
            const size_t start = row * fixture->fanout, end = start + fixture->fanout;
            for (size_t i = start; i < end && i < family->edge_count; ++i) {
                const MeshNilpotentEdgeInput *edge = &family->edges[i];
                const size_t variable = edge->variable;
                int64_t coefficient = interaction_int(&edge->coefficient);
                if (variable < fixture->shared) {
                    if (((assignment >> variable) & 1u) == 0) continue;
                } else {
                    /* This variable occurs in this layer only. All later
                     * entries are independent of it after conditioning. */
                    coefficient /= (int64_t)fixture->denominators[variable];
                    coefficient *= (int64_t)fixture->numerators[variable];
                }
                point[row] += coefficient * point[edge->col];
            }
            mean[row] += mass * point[row];
        }
    }
    interaction_average_finish(fixture, mean, fixture->shared);
    free(point);
}

static void interaction_reuse_explicit(const void *input, void *output)
{
    const InteractionReuseFixture *fixture = input;
    const MeshNilpotentFamilyInput *family = fixture->family;
    const size_t n = family->dimension;
    int64_t *mean = output, *point = malloc(n * sizeof *point);
    int64_t *matrix = malloc(n * n * sizeof *matrix);
    if (!point || !matrix) exit(1);
    memset(mean, 0, n * sizeof *mean);
    const uint64_t assignments = UINT64_C(1) << family->variable_count;
    for (uint64_t assignment = 0; assignment < assignments; ++assignment) {
        memset(matrix, 0, n * n * sizeof *matrix);
        for (size_t i = 0; i < family->edge_count; ++i) {
            const MeshNilpotentEdgeInput *edge = &family->edges[i];
            if ((assignment >> edge->variable) & 1u)
                matrix[edge->row * n + edge->col] += interaction_int(&edge->coefficient);
        }
        const int64_t mass = interaction_assignment_mass(fixture, assignment, family->variable_count);
        for (size_t row = n; row-- > 0;) {
            point[row] = interaction_int(&family->forcing[row]);
            for (size_t col = row + 1; col < n; ++col)
                point[row] += matrix[row * n + col] * point[col];
            mean[row] += mass * point[row];
        }
    }
    interaction_average_finish(fixture, mean, family->variable_count);
    free(matrix);
    free(point);
}

static void interaction_reuse_case(size_t layer_size, size_t depth, size_t fanout, size_t shared_per_layer,
                                   size_t reuse_period, unsigned width, uint32_t seed)
{
    if (!shared_per_layer || shared_per_layer >= fanout || !reuse_period || depth < 2 * reuse_period ||
        fanout > layer_size || width < 3 || width > 9) exit(2);
    const size_t shared = shared_per_layer * reuse_period, unique_per_layer = fanout - shared_per_layer;
    const size_t variables = shared + depth * unique_per_layer;
    if (variables > 15) exit(2);
    const double started = now();
    const size_t n = layer_size * (depth + 1), count = layer_size * depth * fanout;
    const size_t output_bytes = n * sizeof(int64_t);
    const size_t input_bytes = n * sizeof(uint64_t) + n * sizeof(MeshNumberInput) +
                               count * sizeof(MeshNilpotentEdgeInput) + (n + count) * sizeof(uint32_t) +
                               2 * variables * sizeof(uint64_t);
    const size_t structured_bytes = input_bytes + 2 * output_bytes;
    const size_t dense_bytes = structured_bytes + n * n * sizeof(int64_t);
    const uint64_t assignments = UINT64_C(1) << variables, dense_cells = assignments * n * n;
    uint64_t *layers = malloc(n * sizeof *layers), *probability = malloc(2 * variables * sizeof *probability);
    uint32_t *magnitude = malloc((n + count) * sizeof *magnitude);
    MeshNumberInput *forcing = malloc(n * sizeof *forcing);
    MeshNilpotentEdgeInput *edges = malloc(count * sizeof *edges);
    int64_t *expected = malloc(output_bytes);
    if (!layers || !probability || !magnitude || !forcing || !edges || !expected) exit(1);
    uint32_t random = seed;
    const uint32_t largest = (UINT32_C(1) << width) - 1;
    for (size_t i = 0; i < variables; ++i) {
        const uint32_t draw = (matrix_word(&random) >> 8) % 3;
        probability[i] = draw == 2 ? 3 : 1;
        probability[variables + i] = draw == 0 ? 2 : 4;
    }
    for (size_t i = 0; i < n; ++i) {
        layers[i] = i / layer_size;
        const uint32_t value = 1 + (matrix_word(&random) >> 8) % largest;
        interaction_entry(forcing + i, magnitude + i, i ? value : largest, &random);
    }
    for (size_t row = 0; row < n - layer_size; ++row) {
        const size_t layer = row / layer_size, shift = (matrix_word(&random) >> 8) % layer_size;
        for (size_t j = 0; j < fanout; ++j) {
            const size_t e = row * fanout + j, next = (layer + 1) * layer_size;
            const size_t variable = j < shared_per_layer ? layer % reuse_period * shared_per_layer + j
                                                        : shared + layer * unique_per_layer + j - shared_per_layer;
            edges[e] = (MeshNilpotentEdgeInput){.row = row, .col = next + (row + shift + j) % layer_size,
                                               .variable = variable};
            const uint32_t denominator = (uint32_t)probability[variables + variable];
            const uint32_t weight = denominator * (1 + (matrix_word(&random) >> 8) % (largest / denominator));
            interaction_entry(&edges[e].coefficient, magnitude + n + e, weight, &random);
        }
    }
    const MeshNilpotentFamilyInput family = {MESH_DOMAIN_Z, n, variables, depth, layers, forcing, edges, count};
    const InteractionReuseFixture fixture = {&family, probability, probability + variables, fanout, shared};
    const MeshAttr attributes[] = {
        {.key = "numerators", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {probability, variables}},
        {.key = "denominators", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {probability + variables, variables}},
    };
    const double construction = now() - started;
    /* Bound every signed partial sum and the weighted enumeration's
     * numerator before either reference runs. */
    const uint64_t step = (uint64_t)fanout * largest;
    uint64_t absolute = largest;
    for (size_t layer = 0; layer < depth; ++layer) {
        if (absolute > ((uint64_t)INT64_MAX - largest) / step) exit(2);
        absolute = absolute * step + largest;
    }
    for (size_t i = 0; i < variables; ++i) {
        if (absolute > (uint64_t)INT64_MAX / probability[variables + i]) exit(2);
        absolute *= probability[variables + i];
    }
    interaction_reuse_conditioned(&fixture, expected);
    uint64_t checksum = 0;
    for (size_t i = 0; i < n; ++i) checksum = checksum * 31 + (uint64_t)expected[i];

    MeshConfig config = mesh_config_default();
    config.budget.live_bytes = INTERACTION_BYTES - input_bytes;
    config.budget.work_units = SIZE_MAX / 2;
    config.budget.output_bytes = 3 * REPS * output_bytes + 8192;
    MeshContext *ctx = NULL;
    MeshValue *model = NULL, *response = NULL;
    CHECK(mesh_context_create(&config, &ctx));
    const double import_start = now();
    CHECK(mesh_value_import(ctx, "system.nilpotent_family@1", &family, sizeof family, &model));
    const MeshRequest solve = {.operation_id = "system.solve_family"};
    const MeshValue *solve_args[] = {model};
    CHECK(mesh_call_specialist(ctx, "S29.layered.solve.v1", &solve, solve_args, 1, NULL, &response));
    mesh_value_release(model);
    const double import = now() - import_start;
    const MeshValue *args[] = {response};
    char label[224], skip[80];
    snprintf(label, sizeof label, "interaction_reuse vertices=%zu layers=%zu fanout=%zu reused=%zu reuse_period=%zu"
                                  " variables=%zu edges=%zu width=%u seed=%u assignments=%" PRIu64 " conditioned=%" PRIu64,
             n, depth + 1, fanout, shared, reuse_period, variables, count, width, (unsigned)seed, assignments,
             UINT64_C(1) << shared);
    snprintf(skip, sizeof skip, "not_run_analytic_%" PRIu64 "_cells", dense_cells);
    const ArrayCase sample = {label, "S29.layered.expectation.v1", "array/row-major-i64", "i64", skip,
                              {"distribution.expectation", attributes, 2}, &fixture, expected, n, output_bytes,
                              input_bytes, INTERACTION_BYTES, structured_bytes, dense_bytes, checksum,
                              construction, import, interaction_reuse_conditioned,
                              dense_bytes <= INTERACTION_BYTES && dense_cells <= UINT64_C(1000000) ?
                                  interaction_reuse_explicit : NULL};
    compare_array_inputs(ctx, args, 1, &sample, NULL);
    mesh_value_release(response);
    CHECK(mesh_context_destroy(ctx));
    free(expected);
    free(edges);
    free(forcing);
    free(magnitude);
    free(probability);
    free(layers);
}

static void interaction_reuse_sweep(void)
{
    const size_t layer_sizes[] = {2, 4, 8, 16, 32, 64}, depths[] = {3, 4, 5, 6, 8, 9};
    const unsigned widths[] = {4, 5, 9};
    const bool full_sweep = SIZE_MAX > UINT32_MAX;
    /* The comparison repeats all three callers in one tracked context. */
    const size_t layer_count = full_sweep ? sizeof layer_sizes / sizeof *layer_sizes : 3;
    const size_t width_layer_size = full_sweep ? 4 : 2;
    for (uint32_t seed = 1; seed <= 3; ++seed) {
        for (size_t i = 0; i < layer_count; ++i)
            interaction_reuse_case(layer_sizes[i], 2, 2, 1, 1, 3, seed);
        for (size_t i = 0; i < sizeof widths / sizeof *widths; ++i)
            interaction_reuse_case(width_layer_size, 2, 2, 1, 1, widths[i], seed);
        if (!full_sweep) continue;
        for (size_t i = 0; i < sizeof depths / sizeof *depths; ++i)
            interaction_reuse_case(4, depths[i], 2, 1, 1, 3, seed);
        interaction_reuse_case(4, 4, 2, 1, 2, 3, seed);
        interaction_reuse_case(4, 4, 3, 2, 2, 3, seed);
        interaction_reuse_case(4, 3, 3, 2, 1, 3, seed);
    }
}
