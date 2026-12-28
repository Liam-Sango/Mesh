enum { PGF_MAX_GROUPS = 128, PGF_MAX_CUTOFF = 32, PGF_EXPLICIT_TRIALS = 8192 };

typedef struct {
    const MeshBernoulliGroup *groups;
    uint64_t trials;
} PgfFixture;

static uint64_t uint_power(uint64_t base, uint64_t exponent)
{
    uint64_t out = 1;
    for (; exponent; --exponent)
        out *= base;
    return out;
}

static int64_t pgf_grouped(const void *fixture, size_t groups, size_t cutoff)
{
    const PgfFixture *f = fixture;
    uint64_t distribution[PGF_MAX_CUTOFF + 1] = {1}, shift = 0;
    for (size_t g = 0; g < groups; ++g) {
        const MeshBernoulliGroup row = f->groups[g];
        if (!row.numerator)
            continue;
        if (row.numerator == row.denominator) {
            shift += row.repeat;
            continue;
        }
        uint64_t next[PGF_MAX_CUTOFF + 1] = {0}, choose = 1;
        for (size_t j = 0; j <= cutoff && j <= row.repeat; ++j) {
            const uint64_t term = choose * uint_power(row.numerator, j) *
                                  uint_power(row.denominator - row.numerator, row.repeat - j);
            for (size_t i = 0; i <= cutoff - j; ++i)
                next[i + j] += term * distribution[i];
            choose = choose * (row.repeat - j) / (j + 1);
        }
        memcpy(distribution, next, sizeof distribution);
    }
    uint64_t result = 0;
    if (shift <= cutoff)
        for (size_t j = 0; j <= cutoff - shift; ++j)
            result += distribution[j];
    return (int64_t)result;
}

typedef struct {
    uint64_t failure, success;
} TrialWeights;

static int64_t pgf_explicit(const void *fixture, size_t groups, size_t cutoff)
{
    const PgfFixture *f = fixture;
    TrialWeights *rows = malloc((size_t)f->trials * sizeof *rows);
    if (!rows)
        exit(1);
    size_t count = 0;
    for (size_t g = 0; g < groups; ++g) {
        const MeshBernoulliGroup row = f->groups[g];
        for (uint64_t j = 0; j < row.repeat; ++j)
            rows[count++] = (TrialWeights){row.denominator - row.numerator, row.numerator};
    }
    uint64_t distribution[PGF_MAX_CUTOFF + 1] = {1};
    for (size_t i = 0; i < count; ++i) {
        for (size_t j = cutoff; j > 0; --j)
            distribution[j] = rows[i].failure * distribution[j] + rows[i].success * distribution[j - 1];
        distribution[0] *= rows[i].failure;
    }
    uint64_t result = 0;
    for (size_t j = 0; j <= cutoff; ++j)
        result += distribution[j];
    free(rows);
    return (int64_t)result;
}

static void pgf_case(size_t groups, size_t uncertain, size_t cutoff, unsigned bits, uint64_t failures, uint32_t seed)
{
    MeshBernoulliGroup data[PGF_MAX_GROUPS];
    const double t0 = now();
    const uint64_t divisor = UINT64_C(1) << bits, forced = 1 + seed % 2;
    uint32_t random = seed;
    for (size_t i = 0; i < uncertain; ++i)
        data[i] = (MeshBernoulliGroup){2, 1 | ((matrix_word(&random) >> 16) & (divisor - 1)), divisor};
    data[uncertain] = (MeshBernoulliGroup){forced, 1, 1};
    const size_t zero_groups = groups - uncertain - 1;
    for (size_t i = 0; i < zero_groups; ++i)
        data[uncertain + 1 + i] = (MeshBernoulliGroup){failures / zero_groups + (i < failures % zero_groups), 0, 1};
    const uint64_t trials = 2 * uncertain + forced + failures;
    const PgfFixture fixture = {data, trials};
    const MeshBernoulliPgfInput model = {groups, data};
    const MeshAttr k = {.key = "k", .kind = MESH_ATTR_U64, .as.u64 = cutoff};
    const double construction = now() - t0;
    const size_t bytes = groups * sizeof *data + sizeof k.as.u64;
    const uint64_t explicit_bytes = bytes + trials * sizeof(TrialWeights) +
                                    (PGF_MAX_CUTOFF + 1) * sizeof(uint64_t);
    const bool enumerate = trials <= PGF_EXPLICIT_TRIALS && explicit_bytes <= PROCESS_BYTES;
    const char *skip = explicit_bytes > PROCESS_BYTES ? "refused_by_byte_cap" : "not_run_analytic_trials_above_limit";
    char label[256];
    snprintf(label, sizeof label,
             "bernoulli groups=%zu uncertain=%zu cutoff=%zu width=%u seed=%u certain_successes=%" PRIu64
             " logical_trials=%" PRIu64 " explicit_required_bytes=%" PRIu64,
             groups, uncertain, cutoff, bits, (unsigned)seed, forced, trials, explicit_bytes);
    ScalarCase sample = {label, "S38", {"distribution.cdf_prefix", &k, 1}, &fixture, groups, cutoff,
                         bytes, PROCESS_BYTES, 2 * (PGF_MAX_CUTOFF + 1) * sizeof(uint64_t),
                         construction, 0, pgf_grouped, enumerate ? pgf_explicit : NULL,
                         skip, UINT64_C(1) << (2 * uncertain * bits)};
    run_process_case(&sample, "distribution.bernoulli_pgf@1", &model, sizeof model);
}

enum { MARKOV_MAX_STATES = 24, MARKOV_EXPLICIT_STEPS = 4096 };

typedef struct {
    const uint64_t *transitions;
    const int64_t *rewards;
    uint64_t steps, denominator;
    size_t start;
} MarkovFixture;

static int64_t markov_reward(const uint64_t *distribution, const int64_t *rewards, size_t n)
{
    int64_t result = 0;
    for (size_t i = 0; i < n; ++i)
        result += (int64_t)distribution[i] * rewards[i];
    return result;
}

static int64_t markov_sequential(const void *fixture, size_t states, size_t support)
{
    const MarkovFixture *f = fixture;
    (void)support;
    uint64_t distribution[MARKOV_MAX_STATES] = {0};
    distribution[f->start] = 1;
    for (uint64_t step = 0; step < f->steps; ++step) {
        uint64_t next[MARKOV_MAX_STATES] = {0};
        for (size_t i = 0; i < states; ++i)
            for (size_t j = 0; j < states; ++j)
                next[j] += distribution[i] * f->transitions[i * states + j];
        memcpy(distribution, next, states * sizeof *distribution);
    }
    return markov_reward(distribution, f->rewards, states);
}

static void cyclic_multiply(const uint64_t *a, const uint64_t *b, size_t states, uint64_t *out)
{
    uint64_t product[MARKOV_MAX_STATES] = {0};
    for (size_t i = 0; i < states; ++i)
        for (size_t j = 0; j < states; ++j)
            product[(i + j) % states] += a[i] * b[j];
    memcpy(out, product, states * sizeof *out);
}

static int64_t markov_cyclic(const void *fixture, size_t states, size_t support)
{
    const MarkovFixture *f = fixture;
    if (support == 1 && f->denominator == 1) {
        size_t offset = 0;
        while (!f->transitions[offset])
            ++offset;
        return f->rewards[(f->start + (f->steps % states) * offset) % states];
    }
    uint64_t distribution[MARKOV_MAX_STATES] = {0}, power[MARKOV_MAX_STATES];
    distribution[f->start] = 1;
    memcpy(power, f->transitions, states * sizeof *power);
    for (uint64_t steps = f->steps; steps; steps >>= 1) {
        if (steps & 1)
            cyclic_multiply(distribution, power, states, distribution);
        if (steps > 1)
            cyclic_multiply(power, power, states, power);
    }
    return markov_reward(distribution, f->rewards, states);
}

static void markov_case(size_t states, size_t support, uint64_t steps, unsigned bits, uint32_t seed)
{
    const double t0 = now();
    const uint64_t denominator = UINT64_C(1) << bits;
    uint64_t matrix[MARKOV_MAX_STATES * MARKOV_MAX_STATES] = {0};
    uint64_t matrix_den[MARKOV_MAX_STATES * MARKOV_MAX_STATES];
    uint64_t initial[MARKOV_MAX_STATES] = {0}, one[MARKOV_MAX_STATES];
    uint64_t magnitude[MARKOV_MAX_STATES], negative[MARKOV_MAX_STATES];
    int64_t reward[MARKOV_MAX_STATES];
    uint32_t random = seed;
    const size_t start = (matrix_word(&random) >> 16) % states;
    initial[start] = 1;
    for (size_t i = 0; i < states; ++i) {
        one[i] = 1;
        magnitude[i] = 1 + ((matrix_word(&random) >> 16) & 511u);
        negative[i] = matrix_word(&random) >> 31;
        reward[i] = negative[i] ? -(int64_t)magnitude[i] : (int64_t)magnitude[i];
    }
    for (size_t i = 0; i < states * states; ++i)
        matrix_den[i] = denominator;
    uint64_t available = denominator;
    const size_t offset = (matrix_word(&random) >> 16) % states;
    for (size_t j = 0; j < support; ++j) {
        const size_t remaining = support - j - 1;
        const uint64_t entry = !remaining ? available : j == 0 ? 1 :
                               1 + (matrix_word(&random) >> 16) % (available - remaining);
        for (size_t i = 0; i < states; ++i)
            matrix[i * states + (i + offset + j) % states] = entry;
        available -= entry;
    }
    const MeshMarkovRationalInput model = {states, initial, one, matrix, matrix_den};
    const MarkovFixture fixture = {matrix, reward, steps, denominator, start};
    const MeshAttr attrs[] = {
        {.key = "steps", .kind = MESH_ATTR_U64, .as.u64 = steps},
        {.key = "numerators", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {magnitude, states}},
        {.key = "denominators", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {one, states}},
        {.key = "negative", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {negative, states}},
    };
    const double construction = now() - t0;
    const size_t bytes = (2 * states * states + 4 * states + 1) * sizeof(uint64_t) + states * sizeof(int64_t);
    char label[192];
    snprintf(label, sizeof label,
             "markov states=%zu support=%zu steps=%" PRIu64 " probability_bits=%u seed=%u logical_updates=%" PRIu64,
             states, support, steps, bits, (unsigned)seed, steps * states * states);
    ScalarCase sample = {label, "S37", {"distribution.expectation", attrs, 4}, &fixture, states, support,
                         bytes, PROCESS_BYTES, 3 * MARKOV_MAX_STATES * sizeof(uint64_t),
                         construction, 0, markov_cyclic, steps <= MARKOV_EXPLICIT_STEPS ? markov_sequential : NULL,
                         "not_run_analytic_steps_above_limit", UINT64_C(1) << (bits * steps)};
    run_process_case(&sample, "distribution.markov@1", &model, sizeof model);
}
