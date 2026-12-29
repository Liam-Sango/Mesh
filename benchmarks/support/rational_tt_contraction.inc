#ifndef MESH_COMPARATIVE_RATIONAL_TT_CONTRACTION_INCLUDED
#define MESH_COMPARATIVE_RATIONAL_TT_CONTRACTION_INCLUDED

enum {
    QTC_AXES = 18, QTC_RANK = 4, QTC_LIMBS = 40, QTC_TEXT = 18 * QTC_LIMBS + 4,
    QTC_DENSE_CELLS = 16384,
};
#define QTC_RADIX UINT32_C(1000000000)

static const uint32_t qtc_primes[] = {2, 3, 5, 7, 11, 13, 17, 19, 23, 29, 31};

typedef struct {
    uint32_t limb[QTC_LIMBS];
    size_t count;
    int sign;
} QtcInteger;

typedef struct {
    uint32_t numerator, denominator;
    int32_t lifted;
    int sign;
} QtcCell;

typedef struct {
    uint64_t ranks[QTC_AXES + 1];
    size_t offset[QTC_AXES], slots, packed_words;
    QtcCell *cells;
} QtcTrain;

typedef struct {
    size_t axes, powers[sizeof qtc_primes / sizeof *qtc_primes];
    uint64_t ids[QTC_AXES], dims[QTC_AXES], logical_cells;
    QtcTrain trains[2];
} QtcFixture;

typedef struct {
    char text[QTC_TEXT];
    size_t numerator_bits, denominator_bits;
} QtcRational;

static QtcInteger qtc_one(void)
{
    return (QtcInteger){.limb = {1}, .count = 1, .sign = 1};
}

static void qtc_normalize(QtcInteger *x)
{
    while (x->count && !x->limb[x->count - 1])
        --x->count;
    if (!x->count)
        x->sign = 0;
}

static int qtc_magnitude_cmp(const QtcInteger *left, const QtcInteger *right)
{
    if (left->count != right->count)
        return left->count > right->count ? 1 : -1;
    for (size_t i = left->count; i-- > 0;)
        if (left->limb[i] != right->limb[i])
            return left->limb[i] > right->limb[i] ? 1 : -1;
    return 0;
}

static QtcInteger qtc_add(const QtcInteger *left, const QtcInteger *right)
{
    if (!left->sign)
        return *right;
    if (!right->sign)
        return *left;
    QtcInteger result = {0};
    if (left->sign == right->sign) {
        result.sign = left->sign;
        result.count = left->count > right->count ? left->count : right->count;
        uint32_t carry = 0;
        for (size_t i = 0; i < result.count; ++i) {
            const uint32_t a = i < left->count ? left->limb[i] : 0;
            const uint32_t b = i < right->count ? right->limb[i] : 0;
            const uint32_t value = a + b + carry;
            result.limb[i] = value % QTC_RADIX;
            carry = value / QTC_RADIX;
        }
        if (carry) {
            if (result.count == QTC_LIMBS)
                exit(2);
            result.limb[result.count++] = carry;
        }
        return result;
    }
    const int order = qtc_magnitude_cmp(left, right);
    if (!order)
        return result;
    const QtcInteger *large = order > 0 ? left : right, *small = order > 0 ? right : left;
    result.sign = large->sign;
    result.count = large->count;
    int64_t borrow = 0;
    for (size_t i = 0; i < large->count; ++i) {
        const uint32_t subtract = i < small->count ? small->limb[i] : 0;
        const int64_t value = (int64_t)large->limb[i] - subtract - borrow;
        borrow = value < 0;
        result.limb[i] = (uint32_t)(value + borrow * QTC_RADIX);
    }
    qtc_normalize(&result);
    return result;
}

static QtcInteger qtc_scale(const QtcInteger *x, int32_t factor)
{
    QtcInteger result = {0};
    if (!x->sign || !factor)
        return result;
    result.sign = factor < 0 ? -x->sign : x->sign;
    const uint32_t magnitude = (uint32_t)(factor < 0 ? -(int64_t)factor : factor);
    uint64_t carry = 0;
    for (size_t i = 0; i < x->count; ++i) {
        const uint64_t product = (uint64_t)x->limb[i] * magnitude + carry;
        result.limb[i] = (uint32_t)(product % QTC_RADIX);
        carry = product / QTC_RADIX;
    }
    result.count = x->count;
    while (carry) {
        if (result.count == QTC_LIMBS)
            exit(2);
        result.limb[result.count++] = (uint32_t)(carry % QTC_RADIX);
        carry /= QTC_RADIX;
    }
    return result;
}

static QtcInteger qtc_multiply(const QtcInteger *a, const QtcInteger *b)
{
    QtcInteger result = {0};
    if (!a->sign || !b->sign)
        return result;
    if (a->count + b->count > QTC_LIMBS)
        exit(2);
    result.count = a->count + b->count;
    result.sign = a->sign * b->sign;
    for (size_t i = 0; i < a->count; ++i) {
        uint64_t carry = 0;
        for (size_t j = 0; j < b->count; ++j) {
            const uint64_t value = result.limb[i + j] + (uint64_t)a->limb[i] * b->limb[j] + carry;
            result.limb[i + j] = (uint32_t)(value % QTC_RADIX);
            carry = value / QTC_RADIX;
        }
        result.limb[i + b->count] = (uint32_t)carry;
    }
    qtc_normalize(&result);
    return result;
}

static uint32_t qtc_divide_small(QtcInteger *x, uint32_t divisor)
{
    uint64_t remainder = 0;
    for (size_t i = x->count; i-- > 0;) {
        const uint64_t numerator = remainder * QTC_RADIX + x->limb[i];
        x->limb[i] = (uint32_t)(numerator / divisor);
        remainder = numerator % divisor;
    }
    qtc_normalize(x);
    return (uint32_t)remainder;
}

static size_t qtc_bits(QtcInteger value)
{
    size_t bits = 0;
    while (value.count) {
        qtc_divide_small(&value, 2);
        ++bits;
    }
    return bits;
}

static size_t qtc_decimal(char *out, const QtcInteger *value)
{
    if (!value->count) {
        memcpy(out, "0", 2);
        return 1;
    }
    const size_t sign = value->sign < 0;
    if (sign)
        *out = '-';
    size_t offset = sign + (size_t)snprintf(out + sign, 11, "%" PRIu32, value->limb[value->count - 1]);
    for (size_t i = value->count - 1; i-- > 0;)
        offset += (size_t)snprintf(out + offset, 10, "%09" PRIu32, value->limb[i]);
    return offset;
}

/* The lifted denominator's factorization is known. Removing each listed
 * prime as long as it divides the lifted numerator gives the unique
 * reduced result without a second rational arithmetic engine. */
static QtcRational qtc_canonical(const QtcFixture *f, QtcInteger value)
{
    QtcRational result = {0};
    QtcInteger denominator = qtc_one();
    for (size_t i = 0; value.sign && i < sizeof qtc_primes / sizeof *qtc_primes; ++i) {
        size_t power = f->powers[i];
        const uint32_t prime = qtc_primes[i];
        while (power) {
            QtcInteger quotient = value;
            if (qtc_divide_small(&quotient, prime))
                break;
            value = quotient;
            --power;
        }
        for (size_t p = 0; p < power; ++p)
            denominator = qtc_scale(&denominator, (int32_t)prime);
    }
    size_t n = qtc_decimal(result.text, &value);
    if (denominator.count > 1 || denominator.limb[0] != 1) {
        result.text[n++] = '/';
        qtc_decimal(result.text + n, &denominator);
    }
    result.numerator_bits = qtc_bits(value);
    result.denominator_bits = qtc_bits(denominator);
    return result;
}

static size_t qtc_index(const QtcFixture *f, const QtcTrain *t, size_t a, size_t x, size_t l, size_t r)
{
    return t->offset[a] + (l * (size_t)f->dims[a] + x) * (size_t)t->ranks[a + 1] + r;
}

static void qtc_train(QtcFixture *f, size_t side, size_t rank, unsigned width, uint32_t seed)
{
    QtcTrain *t = &f->trains[side];
    t->ranks[0] = t->ranks[f->axes] = 1;
    for (size_t a = 1; a < f->axes; ++a)
        t->ranks[a] = rank - (rank > 2 && (a + side) % 2 == 1);
    for (size_t a = 0; a < f->axes; ++a) {
        t->offset[a] = t->slots;
        t->slots += (size_t)(f->dims[a] * t->ranks[a] * t->ranks[a + 1]);
    }
    t->cells = malloc(t->slots * sizeof *t->cells);
    if (!t->cells)
        exit(2);
    size_t bits = 0;
    for (size_t a = 0; a < f->axes; ++a) {
        const size_t next = (size_t)t->ranks[a + 1], left = (size_t)t->ranks[a];
        const size_t prime_count = sizeof qtc_primes / sizeof *qtc_primes - 2;
        const size_t prime_index = 2 + (a * 2 + side + seed) % prime_count;
        const unsigned exponent = width + (unsigned)((a + side) % 2);
        const uint32_t prime = qtc_primes[prime_index], local = (UINT32_C(1) << exponent) * 3 * prime;
        f->powers[0] += exponent;
        ++f->powers[1];
        ++f->powers[prime_index];
        uint32_t largest = 0;
        for (size_t l = 0; l < left; ++l)
            for (size_t x = 0; x < f->dims[a]; ++x)
                for (size_t r = 0; r < next; ++r) {
                    const bool anchor = !l && !x && !r;
                    const uint32_t word = matrix_word(&seed);
                    const uint32_t divisors[] = {local / 6, local / (6 * prime), prime, 1};
                    const uint32_t d = anchor ? local : divisors[(word >> 18) % 4];
                    const uint32_t magnitude = anchor ? 1 : (word >> 22) % 4;
                    const int sign = !magnitude ? 0 : word & 128u ? -1 : 1;
                    const uint32_t scaled = magnitude * (local / d);
                    if (scaled > largest)
                        largest = scaled;
                    const size_t index = qtc_index(f, t, a, x, l, r);
                    t->cells[index] = (QtcCell){magnitude, d, sign * (int32_t)scaled, sign};
                }
        for (uint32_t remaining = largest; remaining; remaining >>= 1)
            ++bits;
        for (size_t remaining = left - 1; remaining; remaining >>= 1)
            ++bits;
    }
    t->packed_words = 1 + (bits + 28) / 29;
    if (t->packed_words > QTC_LIMBS + 1)
        exit(2);
}

static QtcFixture qtc_fixture(size_t axes, size_t left, size_t right, unsigned width, uint32_t seed)
{
    QtcFixture f = {.axes = axes, .logical_cells = 1};
    for (size_t i = 0; i < axes; ++i) {
        f.ids[i] = 600 + (i % 2 ? axes + i : i);
        f.dims[i] = i % 8 ? 2 : 3;
        f.logical_cells *= f.dims[i];
    }
    qtc_train(&f, 0, left, width, seed + UINT32_C(62803));
    qtc_train(&f, 1, right, width, seed + UINT32_C(71521));
    if (f.trains[0].packed_words + f.trains[1].packed_words - 1 > QTC_LIMBS)
        exit(2);
    return f;
}

/* In the common local denominator, the anchor is odd and prime to three.
 * Every other entry is divisible by six. Exactly one contraction path uses
 * all anchors. The reduced result therefore retains every factor of two
 * and three in the denominator, even if some of the other primes cancel. */
static void qtc_check_growth(const QtcFixture *f, const QtcInteger *lifted, const QtcRational *reduced)
{
    QtcInteger value = *lifted;
    const uint32_t mod6 = qtc_divide_small(&value, 6);
    if (!lifted->sign || (mod6 != 1 && mod6 != 5) ||
        reduced->denominator_bits <= f->powers[0] + f->powers[1])
        exit(2);
}

/* Conventional paired transfer factors A[x] tail B[x]^T into two products.
 * Work on exact integer lifts and carry their known common denominator only
 * to the final reduction. Mesh evaluates the original rational cores. */
static QtcInteger qtc_transfer(const QtcFixture *f)
{
    QtcInteger tail[QTC_RANK * QTC_RANK] = {qtc_one()};
    const QtcTrain *left = &f->trains[0], *right = &f->trains[1];
    for (size_t a = f->axes; a-- > 0;) {
        QtcInteger next[QTC_RANK * QTC_RANK] = {{{0}, 0, 0}};
        const size_t ll = (size_t)left->ranks[a], lr = (size_t)left->ranks[a + 1];
        const size_t rl = (size_t)right->ranks[a], rr = (size_t)right->ranks[a + 1];
        for (size_t x = 0; x < f->dims[a]; ++x) {
            QtcInteger middle[QTC_RANK * QTC_RANK] = {{{0}, 0, 0}};
            for (size_t i = 0; i < ll; ++i)
                for (size_t j = 0; j < lr; ++j) {
                    const int32_t coefficient = left->cells[qtc_index(f, left, a, x, i, j)].lifted;
                    for (size_t h = 0; h < rr; ++h) {
                        const QtcInteger term = qtc_scale(&tail[j * rr + h], coefficient);
                        middle[i * rr + h] = qtc_add(&middle[i * rr + h], &term);
                    }
                }
            for (size_t g = 0; g < rl; ++g)
                for (size_t h = 0; h < rr; ++h) {
                    const int32_t coefficient = right->cells[qtc_index(f, right, a, x, g, h)].lifted;
                    for (size_t i = 0; i < ll; ++i) {
                        const QtcInteger term = qtc_scale(&middle[i * rr + h], coefficient);
                        next[i * rl + g] = qtc_add(&next[i * rl + g], &term);
                    }
                }
        }
        memcpy(tail, next, sizeof tail);
    }
    return tail[0];
}

/* Independent reference entry evaluation is a forward vector/core product.
 * The dense baseline stores all resulting values, then takes a dot product. */
static QtcInteger qtc_evaluate(const QtcFixture *f, const QtcTrain *t, const uint64_t *coordinate)
{
    QtcInteger row[QTC_RANK] = {qtc_one()};
    size_t offset = 0;
    for (size_t a = 0; a < f->axes; ++a) {
        QtcInteger next[QTC_RANK] = {{{0}, 0, 0}};
        const size_t l = (size_t)t->ranks[a], r = (size_t)t->ranks[a + 1], d = (size_t)f->dims[a];
        const QtcCell *slice = t->cells + offset + coordinate[a] * r;
        for (size_t i = 0; i < l; ++i)
            for (size_t j = 0; j < r; ++j) {
                const QtcInteger term = qtc_scale(&row[i], slice[i * d * r + j].lifted);
                next[j] = qtc_add(&next[j], &term);
            }
        memcpy(row, next, sizeof row);
        offset += l * d * r;
    }
    return row[0];
}

static void qtc_pack(const QtcInteger *x, uint32_t *row, size_t words)
{
    if (x->count >= words)
        exit(2);
    row[0] = (uint32_t)x->count | (x->sign < 0 ? UINT32_C(0x80000000) : 0);
    memcpy(row + 1, x->limb, x->count * sizeof *row);
}

static QtcInteger qtc_unpack(const uint32_t *row)
{
    QtcInteger result = {0};
    result.count = row[0] & UINT32_C(0x7fffffff);
    result.sign = row[0] >> 31 ? -1 : result.count ? 1 : 0;
    memcpy(result.limb, row + 1, result.count * sizeof *row);
    return result;
}

static QtcInteger qtc_dense(const QtcFixture *f)
{
    const size_t n = (size_t)f->logical_cells;
    const size_t aw = f->trains[0].packed_words, bw = f->trains[1].packed_words;
    uint32_t *a = malloc(n * (aw + bw) * sizeof *a);
    if (!a)
        exit(2);
    uint32_t *b = a + n * aw;
    uint64_t coordinate[QTC_AXES] = {0};
    for (size_t x = 0; x < n; ++x) {
        const QtcInteger left = qtc_evaluate(f, &f->trains[0], coordinate);
        const QtcInteger right = qtc_evaluate(f, &f->trains[1], coordinate);
        qtc_pack(&left, a + x * aw, aw);
        qtc_pack(&right, b + x * bw, bw);
        for (size_t k = f->axes; k-- > 0;) {
            if (++coordinate[k] < f->dims[k])
                break;
            coordinate[k] = 0;
        }
    }
    QtcInteger dot = {0};
    for (size_t x = 0; x < n; ++x) {
        const QtcInteger left = qtc_unpack(a + x * aw), right = qtc_unpack(b + x * bw);
        const QtcInteger product = qtc_multiply(&left, &right);
        dot = qtc_add(&dot, &product);
    }
    free(a);
    return dot;
}

static MeshNumberInput *qtc_encode(const QtcTrain *t)
{
    MeshNumberInput *typed = malloc(t->slots * sizeof *typed);
    if (!typed)
        exit(2);
    for (size_t i = 0; i < t->slots; ++i) {
        const QtcCell *c = &t->cells[i];
        typed[i] = (MeshNumberInput){
            .numerator = {c->sign, c->sign ? 1u : 0u, c->sign ? &c->numerator : NULL},
            .denominator = {1, 1, &c->denominator},
        };
    }
    return typed;
}

static MeshApiStatus qtc_import(MeshContext *ctx, const QtcFixture *f, const MeshNumberInput *typed, size_t side,
                                MeshValue **out)
{
    const QtcTrain *t = &f->trains[side];
    const MeshTtInput input = {MESH_DOMAIN_Q, f->ids, f->dims, t->ranks, f->axes, typed, t->slots};
    return mesh_value_import(ctx, "function.tt@1", &input, sizeof input, out);
}

static double qtc_decode(MeshContext *ctx, const MeshValue *result, const char *expected)
{
    MeshBlob text = {0};
    const double start = now();
    CHECK(mesh_value_export(ctx, result, "text/canonical", NULL, 0, &text));
    const double elapsed = now() - start;
    if (text.size != strlen(expected) || memcmp(text.data, expected, text.size)) {
        fprintf(stderr, "Rational TT result %s differs from %s\n", (const char *)text.data, expected);
        exit(2);
    }
    mesh_blob_release(ctx, &text);
    return elapsed;
}

static MeshApiStatus qtc_trial(const QtcFixture *f, MeshNumberInput *const *data, MeshConfig config,
                               size_t method, size_t *used, EtcTrialStage *stage)
{
    MeshContext *ctx = NULL;
    CHECK(mesh_context_create(&config, &ctx));
    *stage = ETC_IMPORT;
    MeshValue *pair[2] = {NULL, NULL};
    MeshApiStatus status = qtc_import(ctx, f, data[0], 0, &pair[0]);
    if (status == MESH_OK)
        status = qtc_import(ctx, f, data[1], 1, &pair[1]);
    const MeshValue *in[] = {pair[0], pair[1]};
    const MeshPolicy policy = mesh_policy_default();
    PbPlan plan = {0};
    if (status == MESH_OK && method == 2) {
        *stage = ETC_PLAN;
        status = etc_make_plan(ctx, in, &policy, &plan);
    }
    if (status == MESH_OK) {
        *stage = ETC_RUN;
        MeshValue *out = pair[0];
        const MeshAccounting before = mesh_context_usage(ctx);
        status = etc_run(ctx, in, &policy, &plan, method, &out);
        const MeshAccounting after = mesh_context_usage(ctx);
        if (status == MESH_OK) {
            if (out == pair[0])
                exit(2);
            mesh_value_release(out);
        } else if (out != pair[0] || after.live_bytes != before.live_bytes || after.emitted_bytes != before.emitted_bytes) {
            exit(2);
        }
    }
    *used = mesh_context_usage(ctx).charged_work;
    mesh_plan_release(plan.plan);
    mesh_graph_release(plan.graph);
    mesh_value_release(pair[1]);
    mesh_value_release(pair[0]);
    CHECK(mesh_context_destroy(ctx));
    return status;
}

static size_t qtc_adjacent(const QtcFixture *f, MeshNumberInput *const *data, MeshConfig config, size_t method,
                           bool width, size_t low, size_t high, const char **where)
{
    size_t used;
    EtcTrialStage stage;
    size_t *limit = width ? &config.budget.max_coefficient_bits : &config.budget.work_units;
    *limit = high;
    CHECK(qtc_trial(f, data, config, method, &used, &stage));
    *limit = low;
    if (qtc_trial(f, data, config, method, &used, &stage) != MESH_BUDGET)
        exit(2);
    while (high - low > 1) {
        *limit = low + (high - low) / 2;
        const MeshApiStatus status = qtc_trial(f, data, config, method, &used, &stage);
        if (status == MESH_OK)
            high = *limit;
        else if (status == MESH_BUDGET)
            low = *limit;
        else
            exit(2);
    }
    *limit = high;
    CHECK(qtc_trial(f, data, config, method, &used, &stage));
    *limit = high - 1;
    if (qtc_trial(f, data, config, method, &used, &stage) != MESH_BUDGET || stage == ETC_IMPORT)
        exit(2);
    *where = stage == ETC_PLAN ? "compile" : "call";
    return high;
}

static void qtc_caps(const QtcFixture *f, MeshNumberInput *const *data, MeshConfig config, const QtcRational *truth,
                      uint32_t seed)
{
    size_t allow_work[3], allow_width[3];
    const char *work_where[3], *width_where[3];
    for (size_t method = 0; method < 3; ++method) {
        EtcTrialStage stage;
        size_t work;
        CHECK(qtc_trial(f, data, config, method, &work, &stage));
        allow_work[method] = qtc_adjacent(f, data, config, method, false, 0, work, &work_where[method]);
        const size_t low = truth->denominator_bits > truth->numerator_bits ? truth->denominator_bits : truth->numerator_bits;
        allow_width[method] = qtc_adjacent(f, data, config, method, true, low - 1, 1024, &width_where[method]);
    }
    printf("tt_rational_contract_cap seed=%u axes=%zu allow_work=%zu/%zu/%zu refuse_work=%zu/%zu/%zu"
           " work_refusal_stage=%s/%s/%s allow_width=%zu/%zu/%zu refuse_width=%zu/%zu/%zu"
           " width_refusal_stage=%s/%s/%s methods=direct/routed/reuse\n",
           seed, f->axes, allow_work[0], allow_work[1], allow_work[2], allow_work[0] - 1, allow_work[1] - 1,
           allow_work[2] - 1, work_where[0], work_where[1], work_where[2], allow_width[0], allow_width[1],
           allow_width[2], allow_width[0] - 1, allow_width[1] - 1, allow_width[2] - 1,
           width_where[0], width_where[1], width_where[2]);
}

static void qtc_case(size_t axes, size_t left, size_t right, unsigned width, uint32_t seed, bool caps)
{
    double start = now();
    const QtcFixture f = qtc_fixture(axes, left, right, width, seed);
    const double construction = now() - start;
    const size_t slots = f.trains[0].slots + f.trains[1].slots;
    const size_t source_bytes = sizeof f + slots * sizeof(QtcCell);
    const size_t typed_bytes = slots * sizeof(MeshNumberInput);
    const size_t reference_scratch = sizeof(QtcInteger) * (3 * QTC_RANK * QTC_RANK + 4);
    const uint64_t table_bytes = f.logical_cells * (f.trains[0].packed_words + f.trains[1].packed_words) * sizeof(uint32_t);
    const uint64_t explicit_bytes = table_bytes + source_bytes + reference_scratch + 2 * sizeof(QtcRational);
    const bool dense = explicit_bytes <= PB_CASE_BYTES && f.logical_cells <= QTC_DENSE_CELLS;
    const QtcInteger lifted = qtc_transfer(&f);
    const QtcRational truth = qtc_canonical(&f, lifted);
    qtc_check_growth(&f, &lifted, &truth);
    double conventional[REPS], conventional_encode[REPS], explicit_time[REPS], explicit_encode[REPS];
    for (size_t i = 0; i < REPS; ++i) {
        start = now();
        const QtcInteger numerator = qtc_transfer(&f);
        conventional[i] = now() - start;
        start = now();
        const QtcRational packed = qtc_canonical(&f, numerator);
        conventional_encode[i] = now() - start;
        if (strcmp(packed.text, truth.text))
            exit(2);
        if (dense) {
            start = now();
            const QtcInteger expanded = qtc_dense(&f);
            explicit_time[i] = now() - start;
            start = now();
            const QtcRational exact = qtc_canonical(&f, expanded);
            explicit_encode[i] = now() - start;
            if (strcmp(exact.text, truth.text))
                exit(2);
        }
    }

    start = now();
    MeshNumberInput *typed[] = {qtc_encode(&f.trains[0]), qtc_encode(&f.trains[1])};
    const double encoding = now() - start;
    const size_t external = source_bytes + typed_bytes + sizeof truth;
    MeshConfig config = pb_config(external, 0);
    config.budget.work_units = UINT32_C(3500000000);
    const MeshPolicy policy = mesh_policy_default();
    double imported = 0, plan_elapsed = 0;
    size_t import_work = 0, stored = 0, plan_work = 0, peak = 0, decoding_work[3] = {0};
    size_t input_bits[2] = {0};
    PbTimings timings = {0};
    /* Work is cumulative within a context. At least two calls share each
     * compiled plan while the seven samples stay portable to a 32-bit cap. */
    const size_t batch_starts[] = {0, 3, 5, REPS};
    for (size_t method = 0; method < 3; ++method) {
        for (size_t batch = 0; batch + 1 < sizeof batch_starts / sizeof *batch_starts; ++batch) {
            MeshContext *ctx = NULL;
            MeshValue *pair[2] = {NULL, NULL};
            CHECK(mesh_context_create(&config, &ctx));
            start = now();
            CHECK(qtc_import(ctx, &f, typed[0], 0, &pair[0]));
            CHECK(qtc_import(ctx, &f, typed[1], 1, &pair[1]));
            if (!method && !batch) {
                imported = now() - start;
                import_work = mesh_context_usage(ctx).charged_work;
                for (size_t j = 0; j < 2; ++j) {
                    MeshValueInfo info;
                    CHECK(mesh_value_describe(pair[j], &info));
                    stored += info.stored_bytes;
                    input_bits[j] = info.coefficient_bits_upper;
                }
            }
            const MeshValue *in[] = {pair[0], pair[1]};
            PbPlan plan = {0};
            if (method == 2) {
                CHECK(etc_make_plan(ctx, in, &policy, &plan));
                if (!batch) {
                    MeshBlob explain = {0};
                    CHECK(mesh_plan_explain(ctx, plan.plan, &explain));
                    printf("route=%s\n", (const char *)explain.data);
                    mesh_blob_release(ctx, &explain);
                    plan_elapsed = plan.elapsed;
                    plan_work = plan.work;
                }
            }
            for (size_t i = batch_starts[batch]; i < batch_starts[batch + 1]; ++i) {
                MeshValue *out = NULL;
                const MeshAccounting before = mesh_context_usage(ctx);
                start = now();
                const MeshApiStatus status = etc_run(ctx, in, &policy, &plan, method, &out);
                timings.calls[method][i] = now() - start;
                if (status != MESH_OK)
                    fprintf(stderr, "Rational TT axes=%zu rank=%zu/%zu width=%u seed=%u method=%zu repeat=%zu\n",
                            axes, left, right, width, seed, method, i);
                CHECK(status);
                const MeshAccounting operation = mesh_context_usage(ctx);
                timings.decode[method][i] = qtc_decode(ctx, out, truth.text);
                const MeshAccounting after = mesh_context_usage(ctx);
                if (!i) {
                    timings.work[method] = operation.charged_work - before.charged_work;
                    timings.emitted[method] = after.emitted_bytes - before.emitted_bytes;
                    decoding_work[method] = after.charged_work - operation.charged_work;
                }
                if (after.peak_bytes > peak)
                    peak = after.peak_bytes;
                mesh_value_release(out);
            }
            mesh_plan_release(plan.plan);
            mesh_graph_release(plan.graph);
            mesh_value_release(pair[1]);
            mesh_value_release(pair[0]);
            CHECK(mesh_context_destroy(ctx));
        }
    }

    printf("tt_rational_contract axes=%zu rank=%zu/%zu width=%u seed=%u domain=Q logical_cells=%" PRIu64
           " left_slots=%zu right_slots=%zu input_bits=%zu/%zu numerator_bits=%zu denominator_bits=%zu"
           " forced_2_power=%zu forced_3_power=%zu"
           " value=%s stored_bytes=%zu peak_bytes=%zu external_bytes=%zu cap_bytes=%d work_cap_per_batch=%zu"
           " batch_repetitions=3/2/2"
           " explicit_table_bytes=%" PRIu64 " explicit_bytes=%" PRIu64 " canonical_bytes=%zu output_bytes=%zu"
           " input_us=%.3f encode_us=%.3f import_us=%.3f plan_us=%.3f import_work=%zu plan_work=%zu"
           " work=%zu/%zu/%zu decode_work=%zu/%zu/%zu",
           axes, left, right, width, seed, f.logical_cells, f.trains[0].slots, f.trains[1].slots, input_bits[0], input_bits[1],
           truth.numerator_bits, truth.denominator_bits, f.powers[0], f.powers[1], truth.text,
           stored, peak + external, external, PB_CASE_BYTES, config.budget.work_units, table_bytes, explicit_bytes,
           strlen(truth.text), timings.emitted[0], construction * 1e6, encoding * 1e6, imported * 1e6, plan_elapsed * 1e6,
           import_work, plan_work, timings.work[0], timings.work[1], timings.work[2],
           decoding_work[0], decoding_work[1], decoding_work[2]);
    report("conventional", conventional);
    report("conventional_encode", conventional_encode);
    if (dense) {
        report("explicit", explicit_time);
        report("explicit_encode", explicit_encode);
    } else {
        printf(" explicit=%s", explicit_bytes > PB_CASE_BYTES ? "refused_by_byte_cap" : "refused_by_cell_cap");
    }
    pb_report_calls(&timings);
    if (caps)
        qtc_caps(&f, typed, config, &truth, seed);
    for (size_t j = 0; j < 2; ++j) {
        free(typed[j]);
        free(f.trains[j].cells);
    }
}

static void benchmark_rational_tt_contraction(void)
{
    const size_t dimensions[] = {3, 6, 9, 12, 15};
    const size_t higher_rank_axes[] = {3, 5, 7};
    const size_t ranks[][2] = {{1, 1}, {1, 2}, {2, 2}, {2, 3}, {3, 2}, {3, 3}, {3, 4}};
    const unsigned widths[] = {5, 8, 11};
    for (uint32_t seed = 1; seed <= 3; ++seed) {
        for (size_t i = 0; i < sizeof dimensions / sizeof *dimensions; ++i)
            qtc_case(dimensions[i], 1, 2, 2, seed, false);
        for (size_t i = 0; i < sizeof higher_rank_axes / sizeof *higher_rank_axes; ++i)
            qtc_case(higher_rank_axes[i], 2, 3, 2, seed, false);
        for (size_t i = 0; i < sizeof ranks / sizeof *ranks; ++i)
            qtc_case(4, ranks[i][0], ranks[i][1], 2, seed, ranks[i][0] == 2 && ranks[i][1] == 3);
        for (size_t i = 0; i < sizeof widths / sizeof *widths; ++i) {
            qtc_case(4, 1, 2, widths[i], seed, false);
            qtc_case(4, 2, 3, widths[i], seed, false);
        }
        qtc_case(18, 1, 1, 2, seed, false);
    }
}

#undef QTC_RADIX
#endif
