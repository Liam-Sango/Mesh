enum { DYADIC_TERMS = 32 };

typedef struct {
    uint64_t exponents[DYADIC_TERMS], words;
    uint32_t digits[2][DYADIC_TERMS];
} DyadicFixture;

static int64_t separated_dyadic_compare(const void *fixture, size_t terms, size_t unused)
{
    const DyadicFixture *f = fixture;
    (void)unused;
    /* The two inputs use the same disjoint coefficient windows. */
    for (size_t i = terms; i > 0; --i) {
        const uint32_t a = f->digits[0][i - 1], b = f->digits[1][i - 1];
        if (a != b)
            return a > b ? 1 : -1;
    }
    return 0;
}

static int64_t expanded_dyadic_compare(const void *fixture, size_t terms, size_t unused)
{
    const DyadicFixture *f = fixture;
    (void)unused;
    const size_t words = (size_t)f->words;
    uint32_t *expanded = calloc(2 * words, sizeof *expanded);
    if (!expanded)
        exit(1);
    for (size_t operand = 0; operand < 2; ++operand) {
        uint32_t *number = expanded + operand * words;
        for (size_t i = 0; i < terms; ++i) {
            const size_t at = (size_t)(f->exponents[i] / 32);
            const uint64_t shifted = (uint64_t)f->digits[operand][i] << (f->exponents[i] % 32);
            number[at] |= (uint32_t)shifted;
            if (shifted >> 32)
                number[at + 1] |= (uint32_t)(shifted >> 32);
        }
    }
    int64_t result = 0;
    for (size_t i = words; i > 0; --i) {
        const uint32_t a = expanded[i - 1], b = expanded[words + i - 1];
        if (a != b) {
            result = a > b ? 1 : -1;
            break;
        }
    }
    free(expanded);
    return result;
}

static void dyadic_case(uint64_t highest, size_t terms, unsigned width, uint32_t seed)
{
    const uint64_t bits = highest + width;
    const size_t input_bytes = terms * (sizeof(uint64_t) + 2 * (sizeof(uint32_t) + sizeof(MeshDyadicTermInput)));
    double t0 = now();
    DyadicFixture f = {.words = (bits + 31) / 32};
    MeshDyadicTermInput typed[2][DYADIC_TERMS];
    const uint32_t max = (UINT32_C(1) << width) - 1;
    uint32_t random = seed;
    for (size_t i = 0; i < terms; ++i) {
        f.exponents[i] = i == terms - 1 ? highest : 64 * i;
        const uint32_t digit = i == terms - 1 ? (max + 1) / 2 : 1 + matrix_word(&random) % max;
        f.digits[0][i] = f.digits[1][i] = digit;
        if (i <= (terms - 1) / 2)
            f.digits[(seed + i) % 2][i] = digit == max ? digit - 1 : digit + 1;
        for (size_t operand = 0; operand < 2; ++operand)
            typed[operand][i] = (MeshDyadicTermInput){f.exponents[i], {1, 1, &f.digits[operand][i]}};
    }
    const MeshDyadicCountInput model[] = {{terms, typed[0]}, {terms, typed[1]}};
    const double construction = now() - t0;
    const uint64_t explicit_bytes = input_bytes + 2 * f.words * sizeof(uint32_t) + sizeof(int64_t);
    const bool expand = explicit_bytes <= SYMBOLIC_BYTES;
    char label[176];
    snprintf(label, sizeof label,
             "dyadic_compare terms=%zu exponent=%" PRIu64 " width=%u seed=%u logical_bits=%" PRIu64
             " explicit_required_bytes=%" PRIu64,
             terms, highest, width, (unsigned)seed, bits, explicit_bytes);
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX / 2;
    config.budget.live_bytes = SYMBOLIC_BYTES - input_bytes;
    MeshContext *ctx = NULL;
    MeshValue *a = NULL, *b = NULL;
    CHECK(mesh_context_create(&config, &ctx));
    t0 = now();
    CHECK(mesh_value_import(ctx, "count.dyadic_sparse@1", &model[0], sizeof model[0], &a));
    CHECK(mesh_value_import(ctx, "count.dyadic_sparse@1", &model[1], sizeof model[1], &b));
    const double import = now() - t0;
    const MeshValue *args[] = {a, b};
    const ScalarCase sample = {label, "S08", {"count.compare", NULL, 0}, &f, terms, 0,
                               input_bytes, SYMBOLIC_BYTES, sizeof(int64_t), construction, import,
                               separated_dyadic_compare, expand ? expanded_dyadic_compare : NULL,
                               "refused_by_byte_cap", 0};
    compare_scalar_inputs(ctx, args, 2, &sample);
    mesh_value_release(a);
    mesh_value_release(b);
    CHECK(mesh_context_destroy(ctx));
}
