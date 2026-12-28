enum { TROPICAL_AXES = 128, TROPICAL_RANK = 4 };

static void tropical_case(size_t axes, size_t rank, unsigned width, uint32_t seed)
{
    const double started = now();
    const size_t count = 2 * axes * rank;
    uint64_t ids[TROPICAL_AXES], arities[TROPICAL_AXES];
    int64_t coefficients[2 * TROPICAL_AXES * TROPICAL_RANK];
    bool infinite[2 * TROPICAL_AXES * TROPICAL_RANK] = {false};
    uint32_t random = seed;
    const uint32_t largest = (UINT32_C(1) << width) - 1;
    for (size_t i = 0; i < axes; ++i) {
        ids[i] = 5 + 3 * i;
        arities[i] = 2;
    }
    size_t absent = 0;
    for (size_t i = 0; i < count; ++i) {
        const uint32_t word = matrix_word(&random);
        infinite[i] = (i & 1) && (word >> 30) == 0;
        coefficients[i] = (word & 128) ? -(int64_t)(word & largest) : (int64_t)(word & largest);
        absent += infinite[i];
    }
    coefficients[0] = -(INT64_C(1) << (width - 1));
    const MeshTropicalI64Input model = {{ids, arities, axes, rank, coefficients, count}, infinite, count};
    const TropicalFixture fixture = {coefficients, infinite};
    const double construction = now() - started;
    const size_t bytes = 2 * axes * sizeof(uint64_t) + count * (sizeof(int64_t) + sizeof(bool));
    char label[164];
    snprintf(label, sizeof label, "tropical_minimum n=%zu rank=%zu width=%u seed=%u infinite=%zu logical=2^%zu",
             axes, rank, width, (unsigned)seed, absent, axes);
    const MeshAttr mode = {.key = "mode", .kind = MESH_ATTR_STRING, .as.string = "min"};
    ScalarCase sample = {label, "S34.tropical.extrema.v1", {"function.extrema", &mode, 1}, &fixture,
                         axes, rank, bytes, PROCESS_BYTES, sizeof(int64_t), construction, 0,
                         tropical_separated_minimum, axes <= 16 ? tropical_enumerate : NULL, NULL, 0};
    run_process_case(&sample, "function.cp_tropical@1", &model, sizeof model);
}

static int64_t dag_propagate(const void *fixture, size_t vertices, size_t unused)
{
    const MeshNumericDagInput *graph = fixture;
    (void)unused;
    int64_t *totals = calloc(vertices, sizeof *totals);
    if (!totals)
        exit(1);
    totals[0] = 1;
    for (size_t i = 0; i < graph->edge_count; ++i) {
        const MeshNumericDagEdge *edge = &graph->edges[i];
        totals[edge->to] += totals[edge->from] * *edge->weight.numerator.limbs;
    }
    const int64_t result = totals[vertices - 1];
    free(totals);
    return result;
}

static int64_t dag_enumerate(const void *fixture, size_t unused, size_t branches)
{
    const MeshNumericDagInput *graph = fixture;
    (void)unused;
    const uint64_t paths = UINT64_C(1) << branches;
    int64_t result = 0;
    for (uint64_t path = 0; path < paths; ++path) {
        uint64_t decisions = path;
        int64_t weight = 1;
        for (size_t i = 0; i < graph->edge_count;) {
            const MeshNumericDagEdge *edge = &graph->edges[i++];
            if (i < graph->edge_count && graph->edges[i].from == edge->from) {
                if (decisions & 1)
                    edge = &graph->edges[i];
                decisions >>= 1;
                ++i;
            }
            weight *= *edge->weight.numerator.limbs;
        }
        result += weight;
    }
    return result;
}

static void dag_case(size_t n, size_t branches, unsigned width, uint32_t seed)
{
    const double start = now();
    const size_t count = n - 1 + branches, source = 0, sink_index = n - 1;
    MeshNumericDagEdge *edges = malloc(count * sizeof *edges);
    if (!edges)
        exit(1);
    uint32_t random = seed;
    const uint32_t one = 1, leading = UINT32_C(1) << (width - 1);
    const uint32_t first_weight = leading + matrix_word(&random) % leading;
    const MeshNumberInput unit = {.numerator = {1, 1, &one}};
    const MeshNumberInput heavy = {.numerator = {1, 1, &first_weight}};
    edges[0] = (MeshNumericDagEdge){0, 1, heavy};
    size_t at = 1, vertex = 1;
    for (size_t b = 0; b < branches; ++b) {
        const size_t lo = 1 + b * (n - 2) / branches;
        const size_t end = 1 + (b + 1) * (n - 2) / branches;
        const size_t split = lo + matrix_word(&random) % (end - lo);
        for (; vertex <= split; ++vertex)
            edges[at++] = (MeshNumericDagEdge){vertex, vertex + 1, unit};
        edges[at++] = (MeshNumericDagEdge){split, split + 1, unit};
    }
    for (; vertex < n - 1; ++vertex)
        edges[at++] = (MeshNumericDagEdge){vertex, vertex + 1, unit};
    if (at != count)
        exit(2);
    const MeshNumericDagInput model = {MESH_DOMAIN_NAT, n, count, 1, 1, edges, &source, &sink_index};
    const double construction = now() - start;
    const uint64_t paths = UINT64_C(1) << branches;
    if (dag_propagate(&model, n, 0) != (int64_t)(paths * first_weight))
        exit(2);
    const bool enumerate = paths * count <= (UINT64_C(1) << 18);
    const size_t bytes = count * sizeof *edges + sizeof one + sizeof first_weight + 2 * sizeof(size_t);
    char label[160], skipped[80];
    snprintf(label, sizeof label, "dag_paths vertices=%zu edges=%zu branches=%zu width=%u seed=%u logical_paths=%" PRIu64,
             n, count, branches, width, (unsigned)seed, paths);
    snprintf(skipped, sizeof skipped, "not_run_analytic_%" PRIu64 "_paths", paths);
    ScalarCase sample = {label, "S35.numeric_dag.path_total.v1", {.operation_id = "graph.path_total"}, &model,
                         n, branches, bytes, PROCESS_BYTES, (n + 1) * sizeof(int64_t), construction, 0,
                         dag_propagate, enumerate ? dag_enumerate : NULL, skipped, 0};
    run_process_case(&sample, "graph.dag@1/numeric-input", &model, sizeof model);
    free(edges);
}

typedef struct {
    const uint64_t *coefficients, *initial;
    uint64_t index;
} RecurrenceFixture;

static int64_t recurrence_iterate(const void *fixture, size_t order, size_t structure)
{
    const RecurrenceFixture *f = fixture;
    (void)structure;
    uint64_t window[RECURRENCE_MAX_ORDER];
    memcpy(window, f->initial, order * sizeof *window);
    for (uint64_t i = order; i <= f->index; ++i) {
        const size_t first = (size_t)(i % order);
        uint64_t sum = 0;
        for (size_t j = 0; j < order; ++j)
            sum += f->coefficients[j] * window[(first + j) % order];
        window[first] = sum % RECURRENCE_MODULUS;
    }
    return (int64_t)window[f->index % order];
}

/* Convolve and reduce by x^order - sum(c[j] * x^j). At this modulus and
 * maximum order, every sum of unreduced products fits in uint64_t. */
static void recurrence_poly_product(const uint64_t *a, const uint64_t *b, const uint64_t *c,
                                    size_t order, uint64_t *out)
{
    uint64_t terms[2 * RECURRENCE_MAX_ORDER - 1] = {0};
    for (size_t i = 0; i < order; ++i)
        for (size_t j = 0; j < order; ++j)
            terms[i + j] += a[i] * b[j];
    for (size_t i = 2 * order - 1; i > order; --i) {
        const size_t degree = i - 1;
        const uint64_t leading = terms[degree] % RECURRENCE_MODULUS;
        for (size_t j = 0; j < order; ++j)
            terms[degree - order + j] += leading * c[j];
    }
    for (size_t j = 0; j < order; ++j)
        out[j] = terms[j] % RECURRENCE_MODULUS;
}

static int64_t recurrence_power(const void *fixture, size_t order, size_t structure)
{
    const RecurrenceFixture *f = fixture;
    (void)structure;
    uint64_t power[RECURRENCE_MAX_ORDER] = {0}, acc[RECURRENCE_MAX_ORDER] = {1};
    if (order == 1)
        power[0] = f->coefficients[0];
    else
        power[1] = 1;
    for (uint64_t k = f->index; k; k >>= 1) {
        if (k & 1)
            recurrence_poly_product(acc, power, f->coefficients, order, acc);
        if (k > 1)
            recurrence_poly_product(power, power, f->coefficients, order, power);
    }
    uint64_t result = 0;
    for (size_t j = 0; j < order; ++j)
        result += acc[j] * f->initial[j];
    return (int64_t)(result % RECURRENCE_MODULUS);
}

static void recurrence_case(size_t order, uint64_t index, unsigned width, uint32_t seed)
{
    enum { EXPLICIT_INDEX_LIMIT = 4096 };
    uint64_t coeffs[RECURRENCE_MAX_ORDER], initial[RECURRENCE_MAX_ORDER];
    const double t0 = now();
    const uint32_t mask = (UINT32_C(1) << width) - 1;
    uint32_t state = seed;
    for (size_t i = 0; i < order; ++i) {
        coeffs[i] = 1 + (matrix_word(&state) >> 16) % mask;
        initial[i] = (matrix_word(&state) >> 16) & mask;
    }
    coeffs[0] = (mask + 1) / 2;
    const RecurrenceFixture f = {coeffs, initial, index};
    const MeshModularRecurrenceInput model = {order, RECURRENCE_MODULUS, coeffs, initial};
    const MeshAttr at = {.key = "n", .kind = MESH_ATTR_U64, .as.u64 = index};
    const double construction = now() - t0;
    char label[192];
    snprintf(label, sizeof label,
             "recurrence order=%zu index=%" PRIu64 " modulus=%u width=%u seed=%u logical_terms=%" PRIu64
             " explicit_index_limit=%u",
             order, index, (unsigned)RECURRENCE_MODULUS, width, (unsigned)seed, index + 1,
             (unsigned)EXPLICIT_INDEX_LIMIT);
    ScalarCase sample = {label, "S30", {"sequence.term", &at, 1}, &f, order, 0,
                         2 * order * sizeof *coeffs + sizeof index, PROCESS_BYTES,
                         (4 * RECURRENCE_MAX_ORDER - 1) * sizeof(uint64_t) + sizeof(int64_t),
                         construction, 0, recurrence_power, index <= EXPLICIT_INDEX_LIMIT ? recurrence_iterate : NULL,
                         "not_run_analytic_index_above_limit", 0};
    run_process_case(&sample, "sequence.linear_recurrence@1/modular-input", &model, sizeof model);
}

typedef struct {
    const size_t *transitions;
    const uint8_t *accept;
    const uint64_t *word;
    size_t states, start, length;
    uint64_t repeats;
} AutomatonFixture;

static size_t automaton_step(const AutomatonFixture *f, size_t state)
{
    for (size_t j = 0; j < f->length; ++j)
        state = f->transitions[f->word[j] * f->states + state];
    return state;
}

static size_t automaton_walk(const AutomatonFixture *f, size_t state, uint64_t repeats)
{
    for (; repeats; --repeats)
        state = automaton_step(f, state);
    return state;
}

static int64_t automaton_explicit(const void *fixture, size_t states, size_t structure)
{
    const AutomatonFixture *f = fixture;
    (void)states;
    (void)structure;
    return f->accept[automaton_walk(f, f->start, f->repeats)];
}

static int64_t automaton_cycle(const void *fixture, size_t states, size_t structure)
{
    const AutomatonFixture *f = fixture;
    if (f->repeats <= states)
        return automaton_explicit(f, states, structure);
    size_t slow = automaton_step(f, f->start), fast = automaton_step(f, slow);
    while (slow != fast) {
        slow = automaton_step(f, slow);
        fast = automaton_step(f, automaton_step(f, fast));
    }
    size_t prefix = 0;
    for (slow = f->start; slow != fast; ++prefix) {
        slow = automaton_step(f, slow);
        fast = automaton_step(f, fast);
    }
    size_t period = 1;
    for (fast = automaton_step(f, slow); slow != fast; ++period)
        fast = automaton_step(f, fast);
    return f->accept[automaton_walk(f, slow, (f->repeats - prefix) % period)];
}

static void automaton_case(size_t states, size_t alphabet, size_t length, uint64_t repeats, uint32_t seed)
{
    enum { EXPLICIT_SYMBOL_LIMIT = 65536, MAX_WORD_LENGTH = 16 };
    uint64_t word[MAX_WORD_LENGTH];
    const double t0 = now();
    size_t *transitions = calloc(states * alphabet, sizeof *transitions);
    uint8_t *accept = malloc(states * sizeof *accept);
    if (!transitions || !accept)
        exit(1);
    uint32_t random = seed;
    for (size_t symbol = 0; symbol < alphabet; ++symbol) {
        size_t *map = transitions + symbol * states;
        for (size_t i = 0; i < states; ++i)
            map[i] = i;
        for (size_t remaining = states; remaining > 1; --remaining) {
            const size_t j = (matrix_word(&random) >> 8) % remaining;
            const size_t last = map[remaining - 1];
            map[remaining - 1] = map[j];
            map[j] = last;
        }
    }
    for (size_t i = 0; i < states; ++i)
        accept[i] = (matrix_word(&random) >> 17) & 1;
    for (size_t j = 0; j < length; ++j)
        word[j] = (matrix_word(&random) >> 17) % alphabet;
    const size_t start = (matrix_word(&random) >> 8) % states;
    const AutomatonFixture f = {transitions, accept, word, states, start, length, repeats};
    const MeshDeterministicAutomatonInput model = {states, alphabet, start, transitions, accept};
    const MeshAttr attrs[] = {
        {.key = "word", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {word, length}},
        {.key = "repeat", .kind = MESH_ATTR_U64, .as.u64 = repeats},
    };
    const double construction = now() - t0;
    char label[192];
    snprintf(label, sizeof label,
             "automaton states=%zu alphabet=%zu word=%zu repeats=%" PRIu64 " width=1 seed=%u logical_symbols=%" PRIu64
             " explicit_symbol_limit=%u", states, alphabet, length, repeats, (unsigned)seed,
             repeats * length, (unsigned)EXPLICIT_SYMBOL_LIMIT);
    const size_t bytes = states * (alphabet * sizeof *transitions + sizeof *accept) + length * sizeof *word;
    ScalarCase sample = {label, "S31", {"automata.repeat_word", attrs, 2}, &f, states, alphabet,
                         bytes, PROCESS_BYTES, sizeof(int64_t), construction, 0, automaton_cycle,
                         repeats <= EXPLICIT_SYMBOL_LIMIT / length ? automaton_explicit : NULL,
                         "not_run_analytic_symbols_above_limit", 0};
    run_process_case(&sample, "automata.weighted@1", &model, sizeof model);
    free(accept);
    free(transitions);
}
