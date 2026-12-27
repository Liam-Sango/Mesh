enum { WEIGHTED_DIMENSION = 16, WEIGHTED_ALPHABET = 2, WEIGHTED_CHOICES = 3 };

typedef struct {
    size_t length;
    uint32_t start_weight;
    uint8_t accept[WEIGHTED_DIMENSION], degree[WEIGHTED_DIMENSION];
    size_t destination[WEIGHTED_DIMENSION][WEIGHTED_CHOICES];
} WeightedTotalFixture;

static uint64_t weighted_run_count(const WeightedTotalFixture *model, size_t state, size_t rest)
{
    if (!rest) return model->accept[state];
    uint64_t result = 0;
    for (size_t i = 0; i < model->degree[state]; ++i)
        result += weighted_run_count(model, model->destination[state][i], rest - 1);
    return result;
}

static int64_t weighted_total_enumerate(const void *fixture, size_t states, size_t branches)
{
    const WeightedTotalFixture *model = fixture;
    (void)states;
    (void)branches;
    return (int64_t)(model->start_weight * weighted_run_count(model, 0, model->length));
}

static void weighted_total_square(const uint64_t *matrix, uint64_t *square, size_t states)
{
    for (size_t i = 0; i < states; ++i)
        for (size_t j = 0; j < states; ++j) {
            uint64_t entry = 0;
            for (size_t k = 0; k < states; ++k)
                entry += matrix[i * states + k] * matrix[k * states + j];
            square[i * states + j] = entry;
        }
}

static int64_t weighted_total_power(const void *fixture, size_t states, size_t branches)
{
    const WeightedTotalFixture *model = fixture;
    (void)branches;
    uint64_t matrix[WEIGHTED_DIMENSION * WEIGHTED_DIMENSION] = {0};
    uint64_t square[WEIGHTED_DIMENSION * WEIGHTED_DIMENSION];
    uint64_t vector[WEIGHTED_DIMENSION] = {model->start_weight};
    for (size_t i = 0; i < states; ++i)
        for (size_t k = 0; k < model->degree[i]; ++k)
            ++matrix[i * states + model->destination[i][k]];
    for (size_t n = model->length; n; n >>= 1) {
        if (n & 1u) {
            uint64_t next[WEIGHTED_DIMENSION] = {0};
            for (size_t i = 0; i < states; ++i)
                for (size_t j = 0; j < states; ++j)
                    next[j] += vector[i] * matrix[i * states + j];
            memcpy(vector, next, states * sizeof *vector);
        }
        if (n > 1) {
            weighted_total_square(matrix, square, states);
            memcpy(matrix, square, states * states * sizeof *matrix);
        }
    }
    uint64_t result = 0;
    for (size_t i = 0; i < states; ++i) result += vector[i] * model->accept[i];
    return (int64_t)result;
}

static void weighted_total_case(size_t states, size_t length, size_t branches, unsigned width, uint32_t seed)
{
    const size_t cells = states * states, entries = 2 * states + WEIGHTED_ALPHABET * cells;
    const double start = now();
    uint32_t state = seed;
    const uint32_t one = 1, leading = UINT32_C(1) << (width - 1);
    WeightedTotalFixture reference = {.length = length, .start_weight = leading + matrix_word(&state) % leading};
    MeshNumberInput *values = calloc(entries, sizeof *values);
    if (!values) exit(1);
    const MeshNumberInput unit = {.numerator = {1, 1, &one}};
    values[0].numerator = (MeshIntegerInput){1, 1, &reference.start_weight};
    uint64_t path_bound = 1;
    for (size_t i = 0; i < length; ++i) path_bound *= branches ? WEIGHTED_CHOICES : WEIGHTED_ALPHABET;
    for (size_t i = 0; i < states; ++i) {
        const size_t next = (i + 1) % states, jump = matrix_word(&state) % states;
        reference.destination[i][0] = next;
        reference.destination[i][1] = jump;
        reference.degree[i] = 2;
        values[2 * states + i * states + next] = unit;
        values[2 * states + cells + i * states + jump] = unit;
        if ((i + seed) % states < branches) {
            const size_t offset = 1 + matrix_word(&state) % (states - 1);
            const size_t alternate = (next + offset) % states;
            reference.destination[i][2] = alternate;
            reference.degree[i] = 3;
            values[2 * states + i * states + alternate] = unit;
        }
        reference.accept[i] = (i == length % states || (matrix_word(&state) >> 31) != 0);
        if (reference.accept[i]) values[states + i] = unit;
    }
    const MeshWeightedAutomatonInput model = {MESH_DOMAIN_NAT, states, WEIGHTED_ALPHABET, values, values + states,
                                             values + 2 * states};
    const double construction = now() - start;
    const MeshAttr at = {.key = "length", .kind = MESH_ATTR_U64, .as.u64 = length};
    const size_t input_bytes = entries * sizeof *values + 2 * sizeof(uint32_t);
    char description[180], skipped[80];
    snprintf(description, sizeof description,
             "weighted_total states=%zu alphabet=2 length=%zu extra_edges=%zu width=%u seed=%u logical_words=2^%zu max_runs=%" PRIu64,
             states, length, branches, width, (unsigned)seed, length, path_bound);
    snprintf(skipped, sizeof skipped, "not_run_analytic_up_to_%" PRIu64 "_runs", path_bound);
    ScalarCase sample = {description, "S31.dfa.total_length.v1", {"automata.total_length", &at, 1}, &reference,
                         states, branches, input_bytes, PROCESS_BYTES,
                         (2 * WEIGHTED_DIMENSION * WEIGHTED_DIMENSION + 2 * WEIGHTED_DIMENSION) * sizeof(uint64_t),
                         construction, 0, weighted_total_power,
                         path_bound <= (UINT64_C(1) << 16) ? weighted_total_enumerate : NULL, skipped, 0};
    run_process_case(&sample, "automata.weighted@1/numeric-input", &model, sizeof model);
    free(values);
}

static const int64_t weighted_blocked = INT64_MAX;

typedef struct {
    size_t period, repetitions;
    const uint64_t *word;
    const int64_t *start, *end, *transitions;
    bool minplus;
} WeightedPowerFixture;

static int64_t weighted_power_add(bool minplus, int64_t left, int64_t right)
{
    return minplus ? (left < right ? left : right) : left + right;
}

static int64_t weighted_power_multiply(bool minplus, int64_t left, int64_t right)
{
    if (!minplus) return left * right;
    return left == weighted_blocked || right == weighted_blocked ? weighted_blocked : left + right;
}

static int64_t weighted_power_path(const WeightedPowerFixture *model, size_t states, size_t position, size_t state,
                                   int64_t prefix)
{
    if (position == model->period * model->repetitions)
        return weighted_power_multiply(model->minplus, prefix, model->end[state]);
    const int64_t missing = model->minplus ? weighted_blocked : 0;
    const size_t symbol = (size_t)model->word[position % model->period];
    const int64_t *row = model->transitions + (symbol * states + state) * states;
    int64_t result = missing;
    for (size_t next = 0; next < states; ++next) {
        if (row[next] == missing) continue;
        const int64_t path = weighted_power_multiply(model->minplus, prefix, row[next]);
        result = weighted_power_add(model->minplus, result, weighted_power_path(model, states, position + 1, next, path));
    }
    return result;
}

static int64_t weighted_power_enumerate(const void *fixture, size_t states, size_t branching)
{
    const WeightedPowerFixture *model = fixture;
    const int64_t missing = model->minplus ? weighted_blocked : 0;
    (void)branching;
    int64_t result = missing;
    for (size_t i = 0; i < states; ++i) {
        if (model->start[i] == missing) continue;
        result = weighted_power_add(model->minplus, result, weighted_power_path(model, states, 0, i, model->start[i]));
    }
    return result;
}

static void weighted_power_matrix(const int64_t *left, size_t rows, const int64_t *right, size_t states,
                                  bool minplus, int64_t *out)
{
    for (size_t i = 0; i < rows; ++i)
        for (size_t j = 0; j < states; ++j) {
            int64_t entry = minplus ? weighted_blocked : 0;
            for (size_t k = 0; k < states; ++k) {
                const int64_t term = weighted_power_multiply(minplus, left[i * states + k], right[k * states + j]);
                entry = weighted_power_add(minplus, entry, term);
            }
            out[i * states + j] = entry;
        }
}

/* For Q, every path at this fixed length has one common denominator, so
 * matrices contain exact integer numerators. For min-plus, all finite
 * costs have the same dyadic scale and addition keeps that scale. */
static int64_t weighted_power_conventional(const void *fixture, size_t states, size_t branching)
{
    const WeightedPowerFixture *model = fixture;
    (void)branching;
    int64_t matrix[WEIGHTED_DIMENSION * WEIGHTED_DIMENSION];
    int64_t scratch[WEIGHTED_DIMENSION * WEIGHTED_DIMENSION];
    int64_t vector[WEIGHTED_DIMENSION];
    const size_t cells = states * states;
    memcpy(vector, model->start, states * sizeof *vector);
    memcpy(matrix, model->transitions + (size_t)model->word[0] * cells, cells * sizeof *matrix);
    for (size_t i = 1; i < model->period; ++i) {
        const int64_t *symbol = model->transitions + (size_t)model->word[i] * cells;
        weighted_power_matrix(matrix, states, symbol, states, model->minplus, scratch);
        memcpy(matrix, scratch, cells * sizeof *matrix);
    }
    for (size_t n = model->repetitions; n; n >>= 1) {
        if (n & 1u) {
            weighted_power_matrix(vector, 1, matrix, states, model->minplus, scratch);
            memcpy(vector, scratch, states * sizeof *vector);
        }
        if (n > 1) {
            weighted_power_matrix(matrix, states, matrix, states, model->minplus, scratch);
            memcpy(matrix, scratch, cells * sizeof *matrix);
        }
    }
    int64_t result = model->minplus ? weighted_blocked : 0;
    for (size_t i = 0; i < states; ++i) {
        const int64_t term = weighted_power_multiply(model->minplus, vector[i], model->end[i]);
        result = weighted_power_add(model->minplus, result, term);
    }
    return result;
}

static void weighted_power_cap(const ScalarCase *sample, const MeshWeightedAutomatonInput *model, size_t planned_bits)
{
    MeshConfig config = mesh_config_default();
    config.budget.live_bytes = sample->byte_budget - sample->input_bytes;
    config.budget.work_units = SIZE_MAX / 2;
    config.budget.max_coefficient_bits = 64;
    if (planned_bits <= config.budget.max_coefficient_bits) exit(2);
    MeshContext *ctx = NULL;
    MeshValue *input = NULL;
    CHECK(mesh_context_create(&config, &ctx));
    CHECK(mesh_value_import(ctx, "automata.weighted@1/numeric-input", model, sizeof *model, &input));
    const MeshValue *args[] = {input};
    for (size_t pinned = 0; pinned < 2; ++pinned) {
        MeshValue *untouched = input;
        const MeshAccounting before = mesh_context_usage(ctx);
        const MeshApiStatus status = pinned ? mesh_call_specialist(ctx, sample->specialist, &sample->request, args, 1,
                                                                  NULL, &untouched)
                                            : mesh_call(ctx, &sample->request, args, 1, NULL, &untouched);
        const MeshAccounting after = mesh_context_usage(ctx);
        if (status != MESH_BUDGET || untouched != input || before.live_bytes != after.live_bytes ||
            before.emitted_bytes != after.emitted_bytes) exit(2);
    }
    const int64_t expected = sample->structured(sample->fixture, sample->dimension, sample->structure);
    if (sample->enumerate && sample->enumerate(sample->fixture, sample->dimension, sample->structure) != expected) exit(2);
    char exact[CANONICAL_BYTES];
    fraction_text(exact, expected, sample->denominator);
    printf("weighted_power_refusal %s cap_bits=%zu analytic_width_upper=%zu analytic_exact=%s "
           "explicit=%s direct=budget routed=budget\n", sample->description, config.budget.max_coefficient_bits,
           planned_bits, exact, sample->enumerate ? "checked" : sample->enumeration_skip);
    mesh_value_release(input);
    CHECK(mesh_context_destroy(ctx));
}

static int64_t weighted_power_coefficient(uint32_t *state, uint32_t leading, bool minplus)
{
    const uint32_t random = matrix_word(state);
    const int64_t magnitude = leading + (random >> 8) % leading;
    return minplus && (random >> 31) ? -magnitude : magnitude;
}

static void weighted_power_case(bool minplus, size_t states, size_t period, size_t repetitions, size_t branching,
                                unsigned width, uint32_t seed, size_t refusal_bits)
{
    if (!states || states > WEIGHTED_DIMENSION || !period || period > WEIGHTED_ALPHABET || !repetitions ||
        repetitions > 61 / period || !branching || branching > states || width < 2 || width > 8) exit(2);
    const size_t cells = states * states, endpoints = 2 * states, entries = endpoints + WEIGHTED_ALPHABET * cells;
    const size_t length = period * repetitions;
    const double begin = now();
    uint32_t state = seed;
    const uint32_t scale = 2, leading = UINT32_C(1) << (width - 1);
    const int64_t missing = minplus ? weighted_blocked : 0;
    int64_t *coefficients = malloc(entries * sizeof *coefficients);
    uint32_t *magnitudes = calloc(entries, sizeof *magnitudes);
    MeshNumberInput *input = calloc(entries, sizeof *input);
    if (!coefficients || !magnitudes || !input) exit(1);
    for (size_t i = 0; i < entries; ++i) coefficients[i] = missing;
    coefficients[0] = weighted_power_coefficient(&state, leading, minplus);
    for (size_t i = 0; i < states; ++i) {
        if (i == length % states || (matrix_word(&state) >> 31) != 0)
            coefficients[states + i] = weighted_power_coefficient(&state, leading, minplus);
        for (size_t a = 0; a < WEIGHTED_ALPHABET; ++a) {
            /* One edge per row advances cyclically, so the word can reach a
             * finite endpoint. Different seeds and symbols permute the rest. */
            const size_t first = (i + 1) % states;
            const size_t offset = states > 1 ? (matrix_word(&state) >> 8) % (states - 1) : 0;
            for (size_t edge = 0; edge < branching; ++edge) {
                const size_t j = edge ? (first + 1 + (offset + edge - 1) % (states - 1)) % states : first;
                coefficients[endpoints + (a * states + i) * states + j] = weighted_power_coefficient(&state, leading, minplus);
            }
        }
    }
    if (minplus) coefficients[0] = -(int64_t)(2 * leading - 1);
    for (size_t i = 0; i < entries; ++i) {
        const int64_t value = coefficients[i];
        if (value == missing) {
            input[i].positive_infinity = minplus;
        } else {
            magnitudes[i] = (uint32_t)(value < 0 ? -value : value);
            input[i].numerator = (MeshIntegerInput){value < 0 ? -1 : 1, 1, &magnitudes[i]};
            input[i].denominator = (MeshIntegerInput){1, 1, &scale};
        }
    }
    const uint64_t word[] = {seed & 1u, (seed & 1u) ^ 1u};
    const WeightedPowerFixture reference = {period, repetitions, word, coefficients, coefficients + states,
                                            coefficients + endpoints, minplus};
    const MeshWeightedAutomatonInput model = {minplus ? MESH_DOMAIN_MINPLUS : MESH_DOMAIN_Q, states, WEIGHTED_ALPHABET,
                                             input, input + states, input + endpoints};
    const MeshAttr attrs[] = {{.key = "word", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {word, period}},
                              {.key = "repeat", .kind = MESH_ATTR_U64, .as.u64 = repetitions}};
    const double construction = now() - begin;
    const size_t input_bytes = entries * (sizeof *input + sizeof *magnitudes) + sizeof scale + period * sizeof *word;
    uint64_t path_bound = 1;
    for (size_t i = 0; i < length; ++i) {
        if (path_bound > UINT64_MAX / branching) exit(2);
        path_bound *= branching;
    }
    if (!minplus) {
        /* This bounds both the reference numerator and every intermediate. */
        uint64_t numerator_bound = path_bound;
        const uint64_t largest = 2 * leading - 1;
        for (size_t i = 0; i < length + 2; ++i) {
            if (numerator_bound > (uint64_t)INT64_MAX / largest) exit(2);
            numerator_bound *= largest;
        }
    }
    char description[220], skipped[90];
    snprintf(description, sizeof description,
             "weighted_%s_power states=%zu alphabet=2 word=%zu repeats=%zu branching=%zu width=%u seed=%u logical_transitions=%zu max_runs=%" PRIu64,
             minplus ? "minplus" : "rational", states, period, repetitions, branching, width, (unsigned)seed, length, path_bound);
    snprintf(skipped, sizeof skipped, "not_run_analytic_up_to_%" PRIu64 "_runs", path_bound);
    const uint64_t denominator = minplus ? scale : UINT64_C(1) << (length + 2);
    const size_t baseline_bytes = (entries + 2 * WEIGHTED_DIMENSION * WEIGHTED_DIMENSION + WEIGHTED_DIMENSION) * sizeof(int64_t);
    ScalarCase sample = {description, "S31.dfa.repeat_word.v1", {"automata.repeat_word", attrs, 2}, &reference,
                         states, branching, input_bytes, PROCESS_BYTES, baseline_bytes, construction, 0,
                         weighted_power_conventional, path_bound <= (UINT64_C(1) << 16) ? weighted_power_enumerate : NULL,
                         skipped, denominator};
    if (refusal_bits) weighted_power_cap(&sample, &model, refusal_bits);
    else run_process_case(&sample, "automata.weighted@1/numeric-input", &model, sizeof model);
    free(input);
    free(magnitudes);
    free(coefficients);
}

static void run_fractional_automaton_comparisons(void)
{
    const size_t states[][4] = {{1, 2, 3, 4}, {1, 2, 4, 8}};
    const size_t repetitions[][4] = {{1, 2, 4, 6}, {1, 2, 8, 16}};
    const unsigned widths[] = {3, 5, 8};
    for (size_t domain = 0; domain < 2; ++domain) {
        const bool minplus = domain != 0;
        for (uint32_t seed = 1; seed <= 3; ++seed) {
            for (size_t i = 0; i < 4; ++i)
                weighted_power_case(minplus, states[domain][i], 1, 1, 1, 2, seed, 0);
            for (size_t branching = 1; branching <= 3; ++branching)
                weighted_power_case(minplus, 3, 2, 1, branching, 2, seed, 0);
            for (size_t i = 0; i < sizeof widths / sizeof *widths; ++i)
                weighted_power_case(minplus, 2, 2, 1, 2, widths[i], seed, 0);
            for (size_t i = 0; i < 4; ++i)
                weighted_power_case(minplus, 2, 2, repetitions[domain][i], 2, 2, seed, 0);
            /* At two states and width two, common-denominator Q needs a
             * 145-bit bound for 8 steps. One min-plus path has at most 34
             * terms at 32 steps, giving the conservative bound 34*2+6. */
            weighted_power_case(minplus, 2, 2, minplus ? 16u : 4u, 2, 2, seed, minplus ? 74u : 145u);
        }
    }
}

static void run_weighted_automaton_comparisons(void)
{
    const size_t states[] = {2, 4, 8, 16}, lengths[] = {8, 16, 24, 32}, extra_edges[] = {0, 2, 4};
    for (uint32_t seed = 1; seed <= 3; ++seed) {
        for (size_t i = 0; i < sizeof states / sizeof *states; ++i)
            weighted_total_case(states[i], 4, 1, 1, seed);
        for (size_t i = 0; i < sizeof lengths / sizeof *lengths; ++i)
            weighted_total_case(4, lengths[i], 1, 1, seed);
        for (size_t i = 0; i < sizeof extra_edges / sizeof *extra_edges; ++i)
            weighted_total_case(4, 4, extra_edges[i], 1, seed);
        weighted_total_case(4, 4, 1, 4, seed);
        weighted_total_case(4, 4, 1, 8, seed);
    }
    run_fractional_automaton_comparisons();
}
