enum { SYMBOLIC_AXES = 128, SYMBOLIC_TERMS = 16, SYMBOLIC_WORDS = 2, SYMBOLIC_BYTES = 4 * 1024 * 1024 };

typedef struct {
    uint64_t mask[SYMBOLIC_WORDS];
    int64_t coefficient;
} SymbolicTerm;

typedef struct {
    SymbolicTerm terms[2][SYMBOLIC_TERMS];
    size_t count[2];
} SymbolicFixture;

static int compare_masks(const void *a, const void *b)
{
    const SymbolicTerm *left = a, *right = b;
    for (size_t word = 0; word < SYMBOLIC_WORDS; ++word) {
        if (left->mask[word] != right->mask[word])
            return left->mask[word] < right->mask[word] ? -1 : 1;
    }
    return 0;
}

static bool has_support(const SymbolicTerm *terms, size_t count, const SymbolicTerm *term)
{
    for (size_t i = 0; i < count; ++i)
        if (!compare_masks(&terms[i], term))
            return true;
    return false;
}

static SymbolicTerm random_support(size_t axes, size_t degree, uint32_t *state)
{
    SymbolicTerm term = {0};
    for (size_t inserted = 0; inserted < degree;) {
        const size_t bit = (matrix_word(state) >> 12) % axes;
        const uint64_t flag = UINT64_C(1) << (bit % 64);
        inserted += (term.mask[bit / 64] & flag) == 0;
        term.mask[bit / 64] |= flag;
    }
    return term;
}

static void make_symbolic_terms(SymbolicFixture *f, size_t axes, size_t degree, unsigned width, uint32_t seed)
{
    uint32_t state = seed;
    const uint32_t max = (UINT32_C(1) << width) - 1;
    for (size_t operand = 0; operand < 2; ++operand) {
        SymbolicTerm *terms = f->terms[operand];
        /* A shared subset makes the spectrum inner mean nontrivial. */
        const size_t common = operand ? f->count[0] / 2 : 0;
        for (size_t i = 0; i < f->count[operand]; ++i) {
            SymbolicTerm term = {0};
            if (i < common)
                term = f->terms[0][i];
            else if (i) {
                do {
                    const size_t k = i == 1 && !operand ? degree : 1 + (matrix_word(&state) >> 12) % degree;
                    term = random_support(axes, k, &state);
                } while (has_support(terms, i, &term) || (operand && has_support(f->terms[0], f->count[0], &term)));
            }
            const uint32_t draw = matrix_word(&state);
            const int64_t magnitude = i == 0 ? (max + 1) / 2 : 1 + (draw >> 16) % max;
            term.coefficient = (draw & 128u) ? -magnitude : magnitude;
            terms[i] = term;
        }
    }
    for (size_t operand = 0; operand < 2; ++operand)
        qsort(f->terms[operand], f->count[operand], sizeof f->terms[operand][0], compare_masks);
}

static size_t mask_weight(uint64_t mask)
{
    size_t bits = 0;
    for (; mask; mask &= mask - 1)
        ++bits;
    return bits;
}

static int64_t boolean_mean(const void *fixture, size_t axes, size_t scale)
{
    const SymbolicFixture *f = fixture;
    (void)axes;
    int64_t sum = 0;
    for (size_t i = 0; i < f->count[0]; ++i) {
        const SymbolicTerm term = f->terms[0][i];
        const size_t degree = mask_weight(term.mask[0]) + mask_weight(term.mask[1]);
        sum += term.coefficient * (INT64_C(1) << (scale - degree));
    }
    return sum;
}

static int64_t boolean_enumerate(const void *fixture, size_t axes, size_t scale)
{
    const SymbolicFixture *f = fixture;
    int64_t sum = 0;
    for (uint64_t x = 0; x < (UINT64_C(1) << axes); ++x)
        for (size_t i = 0; i < f->count[0]; ++i)
            if ((x & f->terms[0][i].mask[0]) == f->terms[0][i].mask[0])
                sum += f->terms[0][i].coefficient;
    const int64_t divisor = INT64_C(1) << (axes - scale);
    if (sum % divisor)
        exit(2);
    return sum / divisor;
}

static int64_t walsh_inner(const void *fixture, size_t axes, size_t structure)
{
    const SymbolicFixture *f = fixture;
    (void)axes;
    (void)structure;
    size_t left = 0, right = 0;
    int64_t mean = 0;
    while (left < f->count[0] && right < f->count[1]) {
        const SymbolicTerm *a = &f->terms[0][left], *b = &f->terms[1][right];
        const int order = compare_masks(a, b);
        if (order == 0)
            mean += a->coefficient * b->coefficient;
        left += order <= 0;
        right += order >= 0;
    }
    return mean;
}

static int64_t walsh_enumerate(const void *fixture, size_t axes, size_t structure)
{
    const SymbolicFixture *f = fixture;
    (void)structure;
    const uint64_t limit = UINT64_C(1) << axes;
    int64_t sum = 0;
    for (uint64_t x = 0; x < limit; ++x) {
        int64_t points[2] = {0};
        for (size_t operand = 0; operand < 2; ++operand)
            for (size_t i = 0; i < f->count[operand]; ++i) {
                const SymbolicTerm term = f->terms[operand][i];
                points[operand] += mask_weight(x & term.mask[0]) % 2 ? -term.coefficient : term.coefficient;
            }
        sum += points[0] * points[1];
    }
    if (sum % (int64_t)limit)
        exit(2);
    return sum / (int64_t)limit;
}

static void symbolic_case(size_t axes, size_t left, size_t right, size_t degree, unsigned width, uint32_t seed)
{
    const size_t words = (axes + 63) / 64, operands = right ? 2 : 1;
    const double t0 = now();
    SymbolicFixture f = {.count = {left, right}};
    make_symbolic_terms(&f, axes, degree, width, seed);
    uint64_t ids[SYMBOLIC_AXES], numerators[SYMBOLIC_AXES], denominators[SYMBOLIC_AXES];
    for (size_t i = 0; i < axes; ++i) {
        ids[i] = 3 * i + 7;
        numerators[i] = 1;
        denominators[i] = 2;
    }
    uint64_t masks[2][SYMBOLIC_TERMS * SYMBOLIC_WORDS];
    uint32_t magnitudes[2][SYMBOLIC_TERMS];
    MeshNumberInput coefficients[2][SYMBOLIC_TERMS] = {0};
    MeshSymbolicInput model[2];
    for (size_t operand = 0; operand < operands; ++operand) {
        for (size_t i = 0; i < f.count[operand]; ++i) {
            const SymbolicTerm term = f.terms[operand][i];
            memcpy(masks[operand] + i * words, term.mask, words * sizeof *term.mask);
            magnitudes[operand][i] = (uint32_t)(term.coefficient < 0 ? -term.coefficient : term.coefficient);
            coefficients[operand][i].numerator = (MeshIntegerInput){term.coefficient < 0 ? -1 : 1,
                                                                     1, &magnitudes[operand][i]};
        }
        model[operand] = (MeshSymbolicInput){axes, f.count[operand], ids, masks[operand], coefficients[operand],
                                             MESH_DOMAIN_Z};
    }
    const MeshAttr probs[] = {
        {.key = "numerators", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {numerators, axes}},
        {.key = "denominators", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {denominators, axes}},
    };
    const double construction = now() - t0;
    const size_t bytes = ((right ? 1 : 3) * axes) * sizeof(uint64_t) +
                         (left + right) * (sizeof(SymbolicTerm) + words * sizeof(uint64_t) +
                                           sizeof(uint32_t) + sizeof(MeshNumberInput));
    char label[160];
    if (right)
        snprintf(label, sizeof label, "walsh n=%zu left=%zu right=%zu degree_cap=%zu width=%u seed=%u logical=2^%zu",
                 axes, left, right, degree, width, (unsigned)seed, axes);
    else
        snprintf(label, sizeof label, "polynomial n=%zu terms=%zu degree_cap=%zu width=%u seed=%u logical=2^%zu",
                 axes, left, degree, width, (unsigned)seed, axes);
    const MeshRequest request = right ? (MeshRequest){.operation_id = "function.inner_mean"}
                                      : (MeshRequest){"distribution.expectation", probs, 2};
    const char *format = right ? "function.walsh@1" : "polynomial.boolean_sparse@1";
    const ScalarOracle dense = right ? walsh_enumerate : boolean_enumerate;
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX / 2;
    config.budget.live_bytes = SYMBOLIC_BYTES - bytes;
    MeshContext *ctx = NULL;
    MeshValue *value[2] = {NULL, NULL};
    CHECK(mesh_context_create(&config, &ctx));
    const double t1 = now();
    for (size_t i = 0; i < operands; ++i)
        CHECK(mesh_value_import(ctx, format, &model[i], sizeof model[i], &value[i]));
    const double import = now() - t1;
    const MeshValue *args[] = {value[0], value[1]};
    const ScalarCase sample = {label, right ? "S24" : "S23", request, &f, axes, degree,
                               bytes, SYMBOLIC_BYTES, sizeof(int64_t), construction, import,
                               right ? walsh_inner : boolean_mean, axes <= 16 ? dense : NULL, NULL,
                               right ? 0 : UINT64_C(1) << degree};
    compare_scalar_inputs(ctx, args, operands, &sample);
    for (size_t i = 0; i < operands; ++i)
        mesh_value_release(value[i]);
    CHECK(mesh_context_destroy(ctx));
}
