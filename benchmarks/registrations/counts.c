#include <mesh/formats/arithmetic.h>
#include <mesh/formats/legacy.h>
#include "harness/timing.h"

#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { TERMS = 96, WORDS = 104 };
typedef enum { ADD, SUB, CMP, SHIFT, EXPAND, INTERVAL, RATIONAL } Operation;
typedef enum { SPARSE, LEGACY, LEFT, RIGHT, BIGINT, I64, FRACTION, NATURAL } Encoding;
typedef struct { uint32_t word[WORDS]; size_t size; } Dense;
typedef struct {
    MeshDyadicTermInput term[TERMS];
    uint32_t magnitude[TERMS];
    size_t size;
} Count;
typedef struct {
    Operation operation;
    Count count[2];
    Dense magnitude;
    uint32_t divisor;
    int sign;
    unsigned shift;
    size_t words;
} Case;
typedef struct { Dense exact; MeshInterval interval; int order; uint32_t denominator; } Answer;

static char pin[80];
static const char *scale;

static void require(bool condition, const char *message)
{
    if (!condition) {
        fprintf(stderr, "%s %s: %s\n", pin, scale, message);
        exit(EXIT_FAILURE);
    }
}
static void check(MeshContext *ctx, MeshApiStatus status)
{
    if (status != MESH_OK) {
        MeshDiagnostic diagnostic = mesh_context_diagnostic(ctx);
        fprintf(stderr, "%s %s: Mesh status %d (%s)\n", pin, scale, status,
                diagnostic.message ? diagnostic.message : "");
        exit(EXIT_FAILURE);
    }
}
static void zero(Dense *n, size_t words)
{
    n->size = words;
    memset(n->word, 0, words * sizeof *n->word);
}
static bool equal(const Dense *a, const Dense *b)
{
    return a->size == b->size && !memcmp(a->word, b->word, a->size * sizeof *a->word);
}
static int sign_of(const Dense *n)
{
    if (n->word[n->size - 1] >> 31)
        return -1;
    for (size_t i = n->size; i-- > 0;)
        if (n->word[i])
            return 1;
    return 0;
}

/* Extra sign words make these modular operations exact signed arithmetic. */
static void scatter(Dense *n, uint32_t magnitude, size_t shift, int sign)
{
    uint64_t pending = (uint64_t)magnitude << (shift % 32);
    for (size_t i = shift / 32; pending && i < n->size; ++i) {
        const uint32_t low = (uint32_t)pending;
        const uint64_t before = n->word[i];
        if (sign > 0) {
            const uint64_t sum = before + low;
            n->word[i] = (uint32_t)sum;
            pending = (pending >> 32) + (sum >> 32);
        } else {
            n->word[i] = (uint32_t)(before - low);
            pending = (pending >> 32) + (before < low);
        }
    }
}
static void combine(Dense *left, const Dense *right, bool subtract)
{
    uint64_t carry = subtract;
    for (size_t i = 0; i < left->size; ++i) {
        const uint32_t word = subtract ? ~right->word[i] : right->word[i];
        const uint64_t total = (uint64_t)left->word[i] + word + carry;
        left->word[i] = (uint32_t)total;
        carry = total >> 32;
    }
}
static void negate(Dense *number)
{
    uint64_t carry = 1;
    for (size_t i = 0; i < number->size; ++i) {
        const uint64_t word = (uint32_t)~number->word[i] + carry;
        number->word[i] = (uint32_t)word;
        carry = word >> 32;
    }
}
static void scale_left(Dense *n, unsigned bits)
{
    uint64_t carry = 0;
    for (size_t i = 0; i < n->size; ++i) {
        const uint64_t value = ((uint64_t)n->word[i] << bits) | carry;
        n->word[i] = (uint32_t)value;
        carry = value >> 32;
    }
}
static void expand(Dense *n, const Count *count, size_t words)
{
    zero(n, words);
    for (size_t i = 0; i < count->size; ++i)
        scatter(n, count->magnitude[i], count->term[i].exponent, count->term[i].coefficient.sign);
}

/* Compare a finite binary64 endpoint to the exact fraction by multiplying
 * its integer significand by the one-word denominator. */
static int endpoint_order(const Case *test, double value)
{
    const int sign = (value > 0) - (value < 0);
    if (sign != test->sign)
        return (sign > test->sign) - (sign < test->sign);
    int exponent;
    const double mantissa = frexp(fabs(value), &exponent);
    const uint64_t product = (uint64_t)ldexp(mantissa, 53) * test->divisor;
    const int offset = exponent - 53;
    Dense numerator, endpoint;
    zero(&numerator, test->words);
    zero(&endpoint, test->words);
    for (size_t i = 0; i < test->magnitude.size; ++i)
        scatter(&numerator, test->magnitude.word[i], 32 * i + (offset < 0 ? -offset : 0), 1);
    const size_t shift = offset > 0 ? (size_t)offset : 0;
    scatter(&endpoint, (uint32_t)product, shift, 1);
    scatter(&endpoint, (uint32_t)(product >> 32), shift + 32, 1);
    for (size_t i = test->words; i-- > 0;)
        if (endpoint.word[i] != numerator.word[i])
            return endpoint.word[i] > numerator.word[i] ? sign : -sign;
    return 0;
}
static MeshInterval interval_reference(const Case *test)
{
    long double magnitude = 0;
    for (size_t i = test->magnitude.size; i-- > 0;)
        magnitude = ldexpl(magnitude, 32) + test->magnitude.word[i];
    const double guess = (double)(test->sign * magnitude / test->divisor);
    MeshInterval result = {guess, guess};
    while (endpoint_order(test, result.lower) > 0) {
        result.upper = result.lower;
        result.lower = nextafter(result.lower, -INFINITY);
    }
    while (endpoint_order(test, result.upper) < 0) {
        result.lower = result.upper;
        result.upper = nextafter(result.upper, INFINITY);
    }
    if (endpoint_order(test, result.lower) == 0)
        result.upper = result.lower;
    if (endpoint_order(test, result.upper) == 0)
        result.lower = result.upper;
    return result;
}
static void reference(const Case *test, Answer *answer)
{
    if (test->operation == INTERVAL) {
        answer->interval = interval_reference(test);
        return;
    }
    if (test->operation == RATIONAL) {
        zero(&answer->exact, test->words);
        memcpy(answer->exact.word, test->magnitude.word, test->magnitude.size * sizeof(uint32_t));
        if (test->sign < 0)
            negate(&answer->exact);
        answer->denominator = 1;
        return;
    }
    expand(&answer->exact, &test->count[0], test->words);
    if (test->operation <= CMP) {
        Dense right;
        expand(&right, &test->count[1], test->words);
        combine(&answer->exact, &right, test->operation != ADD);
        if (test->operation == CMP)
            answer->order = sign_of(&answer->exact);
    } else if (test->operation == SHIFT) {
        scale_left(&answer->exact, test->shift);
    }
}

enum { PRIME = 65521 };

static uint64_t reduced_power(size_t power)
{
    uint64_t value = 1, base = 2;
    while (power) {
        if (power & 1)
            value = value * base % PRIME;
        base = base * base % PRIME;
        power >>= 1;
    }
    return value;
}
static uint64_t reduced_words(const Dense *number)
{
    uint64_t result = 0;
    const uint64_t base = reduced_power(32);
    for (size_t i = number->size; i-- > 0;)
        result = (base * result + number->word[i]) % PRIME;
    return result;
}
static uint64_t reduced_count(const Count *count)
{
    uint64_t result = 0;
    for (size_t i = 0; i < count->size; ++i) {
        const uint64_t term = reduced_power(count->term[i].exponent) * count->magnitude[i] % PRIME;
        result = (result + (count->term[i].coefficient.sign < 0 ? PRIME - term : term)) % PRIME;
    }
    return result;
}
static void verify_residue(const Case *test, const Dense *dense)
{
    uint64_t expected;
    if (test->operation == RATIONAL) {
        expected = reduced_words(&test->magnitude);
        if (test->sign < 0)
            expected = (PRIME - expected) % PRIME;
    } else {
        expected = reduced_count(&test->count[0]);
        if (test->operation <= CMP) {
            const uint64_t right = reduced_count(&test->count[1]);
            expected = (expected + (test->operation == ADD ? right : PRIME - right)) % PRIME;
        } else if (test->operation == SHIFT) {
            expected = expected * reduced_power(test->shift) % PRIME;
        }
    }
    uint64_t actual = reduced_words(dense);
    if (sign_of(dense) < 0)
        actual = (actual + PRIME - reduced_power(32 * dense->size)) % PRIME;
    require(actual == expected, "dense reference disagrees with modular evaluation");
}

static void report(const Case *test, const Answer *expected, const char *axis, size_t size)
{
    const char *method = test->operation == INTERVAL ? "binary64_exact_bracketing" :
                         test->operation == RATIONAL ? "limb_copy_unit_denominator" : "dense_binary_limbs";
    uint64_t elapsed[BENCH_TIMING_REPS];
    BenchWindow windows[BENCH_TIMING_REPS];
    size_t batch = 1;
    for (int rep = -1; rep < BENCH_TIMING_REPS;) {
        Answer answer = {0};
        const uint64_t start = bench_time_ns();
        for (size_t i = 0; i < batch; ++i) {
            reference(test, &answer);
            BENCH_KEEP(answer);
        }
        const uint64_t end = bench_time_ns();
        const uint64_t duration = end - start;
        if (test->operation == INTERVAL)
            require(answer.interval.lower == expected->interval.lower &&
                    answer.interval.upper == expected->interval.upper, "unstable interval reference");
        else
            require(equal(&answer.exact, &expected->exact) && answer.order == expected->order &&
                    answer.denominator == expected->denominator, "unstable exact reference");
        if (rep < 0) {
            const size_t next = bench_timing_batch(batch, duration);
            if (next != batch) {
                batch = next;
                continue;
            }
        } else {
            elapsed[rep] = duration;
            windows[rep] = (BenchWindow){start, end};
        }
        ++rep;
    }
    grid_timing_windows(pin, windows);
    const size_t bytes = (test->words * sizeof(uint32_t) + sizeof(size_t)) *
        (test->operation <= CMP || test->operation == INTERVAL ? 2 : 1) +
        (test->operation == INTERVAL ? sizeof(MeshInterval) : sizeof(uint32_t));
    Answer limited = {0};
    GRID_CAPACITY(pin, scale, bytes, reference(test, &limited); BENCH_KEEP(limited));
    printf("mesh_reference {\"pin\":\"%s\",\"scale\":\"%s\",\"axis\":\"%s\",\"size\":%zu,\"method\":\"%s\","
           "\"scope\":\"typed operands to mathematical result\",\"reference_bytes\":%zu,\"elapsed_ns\":[", pin, scale, axis, size, method,
           bytes);
    for (size_t i = 0; i < BENCH_TIMING_REPS; ++i)
        printf("%s%" PRIu64, i ? "," : "", elapsed[i]);
    printf("],\"iterations\":[");
    for (size_t i = 0; i < BENCH_TIMING_REPS; ++i)
        printf("%s%zu", i ? "," : "", batch);
    printf("],\"dense_words\":%zu,\"terms_left\":%zu,\"terms_right\":%zu,\"numerator_limbs\":%zu}\n",
           test->words, test->count[0].size, test->count[1].size, test->magnitude.size);
}
static void term(Count *count, size_t exponent, int sign, uint32_t magnitude)
{
    const size_t i = count->size++;
    count->magnitude[i] = magnitude;
    count->term[i] = (MeshDyadicTermInput){exponent, {sign, 1, &count->magnitude[i]}};
}
static MeshValue *legacy_operand(MeshContext *ctx, size_t width)
{
    /* 3x equals x mod 2^width on precisely two residues. Child 1
     * describes the other 2^width - 2 residues in the legacy format. */
    const MeshIntegerAffine maps[] = {{3, 0}, {1, 0}};
    MeshValue *operands[2] = {NULL, NULL}, *tuple = NULL, *count = NULL;
    for (size_t i = 0; i < 2; ++i)
        check(ctx, mesh_value_import(ctx, "legacy.integer_affine@1", &maps[i], sizeof maps[i], &operands[i]));
    const MeshValue *inputs[] = {operands[0], operands[1]};
    const MeshAttr bits = {"bits", MESH_ATTR_U64, {.u64 = width}};
    const MeshRequest request = {"map.compare", &bits, 1};
    check(ctx, mesh_call(ctx, &request, inputs, 2, NULL, &tuple));
    check(ctx, mesh_tuple_get(ctx, tuple, 1, &count));
    mesh_value_release(tuple);
    mesh_value_release(operands[1]);
    mesh_value_release(operands[0]);
    return count;
}
static MeshValue *count_operand(MeshContext *ctx, Count *count, size_t width, size_t terms, bool legacy, size_t side)
{
    if (legacy) {
        term(count, 1, -1, 1);
        term(count, width, 1, 1);
        return legacy_operand(ctx, width);
    }
    for (size_t i = 0; i + 1 < terms; ++i) {
        const size_t exponent = 4 + 4 * i + ((i % 3) ? side : 0);
        const int sign = (i + side) % 3 ? 1 : -1;
        term(count, exponent, sign, 1 + (uint32_t)((17 * i + 13 * side) % 101));
    }
    term(count, width, 1, 1);
    const MeshDyadicCountInput input = {count->size, count->term};
    MeshValue *value = NULL;
    check(ctx, mesh_value_import(ctx, "count.dyadic_sparse@1", &input, sizeof input, &value));
    return value;
}
static const char *decimal(Dense *number, const char *text, const char *end, size_t words)
{
    const bool negative = text < end && *text == '-';
    text += negative;
    require(text < end && *text >= '0' && *text <= '9', "invalid decimal");
    zero(number, words);
    while (text < end && *text >= '0' && *text <= '9') {
        uint64_t carry = (unsigned)(*text++ - '0');
        for (size_t i = 0; i < words; ++i) {
            const uint64_t digit = (uint64_t)number->word[i] * 10 + carry;
            number->word[i] = (uint32_t)digit;
            carry = digit >> 32;
        }
        require(!carry, "decimal exceeds verification width");
    }
    require(sign_of(number) >= 0, "decimal exceeds signed verification width");
    if (negative)
        negate(number);
    return text;
}
static void check_exact(MeshContext *ctx, const MeshValue *out, const Case *test, const Answer *expected)
{
    MeshBlob blob = {0};
    check(ctx, mesh_value_export(ctx, out, "text/canonical", NULL, 0, &blob));
    const char *text = blob.data, *end = text + blob.size;
    Dense actual;
    if (test->operation >= EXPAND) {
        text = decimal(&actual, text, end, test->words);
        if (test->operation == RATIONAL && end - text == 2 && !memcmp(text, "/1", 2))
            text += 2;
    } else {
        zero(&actual, test->words);
        if (end - text == 1 && *text == '0')
            ++text;
        while (text < end) {
            Dense coefficient;
            text = decimal(&coefficient, text, end, 2);
            require(end - text >= 4 && !memcmp(text, "*2^", 3), "invalid sparse term");
            text += 3;
            size_t exponent = 0;
            require(*text >= '0' && *text <= '9', "invalid sparse exponent");
            while (text < end && *text >= '0' && *text <= '9') {
                exponent = 10 * exponent + (unsigned)(*text++ - '0');
                require(exponent < (test->words - 2) * 32, "sparse exponent exceeds verification width");
            }
            const int sign = sign_of(&coefficient);
            const uint32_t magnitude = sign < 0 ? 0u - coefficient.word[0] : coefficient.word[0];
            require(coefficient.word[1] == (sign < 0 ? UINT32_MAX : 0), "unexpected coefficient width");
            scatter(&actual, magnitude, exponent, sign);
            if (text < end) {
                require(end - text >= 3 && !memcmp(text, " + ", 3), "invalid sparse separator");
                text += 3;
            }
        }
    }
    require(text == end && equal(&actual, &expected->exact), "incorrect exact result");
    mesh_blob_release(ctx, &blob);
}

static MeshValue *scalar_operand(MeshContext *ctx, Case *test, Encoding encoding, size_t bits, size_t index)
{
    const char *formats[] = {"scalar.bigint@1", "scalar.i64@1", "scalar.rational@1", "scalar.natural@1"};
    MeshValue *value = NULL;
    test->magnitude.size = (bits + 31) / 32;
    test->sign = encoding == NATURAL || index == 1 ? 1 : -1;
    test->divisor = encoding == FRACTION ? 3 : 1;
    uint32_t random = UINT32_C(0x6e524973);
    for (size_t i = 0; i < test->magnitude.size; ++i) {
        random = random * UINT32_C(1664525) + UINT32_C(1013904223);
        test->magnitude.word[i] = random;
    }
    const uint32_t leading = UINT32_C(1) << ((bits - 1) % 32);
    test->magnitude.word[test->magnitude.size - 1] &= leading - 1;
    test->magnitude.word[test->magnitude.size - 1] |= leading;
    if (encoding == FRACTION) {
        uint64_t sum = 0;
        for (size_t i = 0; i < test->magnitude.size; ++i)
            sum += test->magnitude.word[i];
        if (sum % 3 == 0)
            test->magnitude.word[0] ^= 1u;
    }
    if (encoding == I64) {
        const uint64_t magnitude = (uint64_t)test->magnitude.word[1] << 32 | test->magnitude.word[0];
        const int64_t integer = test->sign * (int64_t)magnitude;
        check(ctx, mesh_value_import(ctx, formats[encoding - BIGINT], &integer, sizeof integer, &value));
    } else {
        MeshNumberInput input = {
            .numerator = {test->sign, test->magnitude.size, test->magnitude.word},
        };
        if (encoding == FRACTION)
            input.denominator = (MeshIntegerInput){1, 1, &test->divisor};
        check(ctx, mesh_value_import(ctx, formats[encoding - BIGINT], &input, sizeof input, &value));
    }
    return value;
}
static void check_answer(MeshContext *ctx, const MeshValue *out, const Case *test, const Answer *expected)
{
    const char *format[] = {
        "count.dyadic_sparse@1", "count.dyadic_sparse@1", "scalar.i64@1",
        "count.dyadic_sparse@1", "scalar.bigint@1", "scalar.interval@1", "scalar.rational@1",
    };
    MeshValueInfo info;
    check(ctx, mesh_value_describe(out, &info));
    require(!strcmp(info.format_id, format[test->operation]), "incorrect result format");
    require(info.guarantee == (test->operation == INTERVAL ? MESH_PRECISION_ENCLOSED : MESH_PRECISION_EXACT),
            "incorrect result guarantee");
    if (test->operation == CMP) {
        int64_t answer;
        check(ctx, mesh_value_get_i64(ctx, out, &answer));
        require(answer == expected->order, "incorrect comparison");
    } else if (test->operation == INTERVAL) {
        MeshInterval answer;
        check(ctx, mesh_value_get_interval(ctx, out, &answer));
        require(isfinite(answer.lower) && isfinite(answer.upper) &&
                answer.lower <= expected->interval.lower && answer.upper >= expected->interval.upper &&
                endpoint_order(test, answer.lower) <= 0 && endpoint_order(test, answer.upper) >= 0,
                "incorrect interval enclosure");
        MeshInterval slack = expected->interval;
        for (size_t i = 0; i < 6; ++i) {
            slack.lower = nextafter(slack.lower, -INFINITY);
            slack.upper = nextafter(slack.upper, INFINITY);
        }
        require(answer.lower >= slack.lower && answer.upper <= slack.upper, "loose interval enclosure");
    } else {
        check_exact(ctx, out, test, expected);
    }
}
static void run(Operation operation, Encoding encoding, size_t index)
{
    const char *scales[] = {"small", "medium", "large"};
    const char *operations[] = {"count.add", "count.subtract", "count.compare", "count.scale_pow2",
                                "count.materialize", "convert.interval", "convert.rational"};
    const char *names[] = {"add", "subtract", "compare", "scale_pow2", "materialize", "interval", "rational"};
    const char *encodings[] = {"sparse", "legacy", "left", "right", "bigint", "i64", "rational", "natural"};
    const size_t widths[] = {192, 768, 3072}, terms[] = {8, 32, 96};
    const size_t scalar_widths[] = {29, 257, 901}, i64_widths[] = {11, 43, 63};
    const size_t width = widths[index], arity = operation <= CMP ? 2 : 1;
    const size_t scalar_bits = encoding == I64 ? i64_widths[index] : scalar_widths[index];
    scale = scales[index];
    snprintf(pin, sizeof pin, "S08.%s.%s.v1", names[operation], encodings[encoding]);
    Case test = {.operation = operation, .shift = 7 + 3 * (unsigned)index,
                 .words = (operation >= INTERVAL ? scalar_bits : width) / 32 + 4};
    MeshContext *ctx = NULL;
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX / 4;
    config.budget.output_bytes = SIZE_MAX / 4;
    check(ctx, mesh_context_create(&config, &ctx));
    MeshValue *operands[2] = {NULL, NULL}, *out = NULL;
    /* Keep distinct adjacent powers for mixed formats. Equal comparisons
     * can also exercise cancellation when both operands use the same form. */
    const bool equal_pair = operation == CMP && index == 2 && (encoding == SPARSE || encoding == LEGACY);
    const size_t right_width = equal_pair ? width : operation == CMP && index == 1 ? width - 1 : width + 1;
    if (operation >= INTERVAL) {
        operands[0] = scalar_operand(ctx, &test, encoding, scalar_bits, index);
    } else {
        const bool legacy[] = {encoding == LEGACY || encoding == LEFT, encoding == LEGACY || encoding == RIGHT};
        for (size_t i = 0; i < arity; ++i)
            operands[i] = count_operand(ctx, &test.count[i], i ? right_width : width, terms[index],
                                        legacy[i], equal_pair ? 0 : i);
    }
    Answer expected = {0};
    reference(&test, &expected);
    if (operation != INTERVAL)
        verify_residue(&test, &expected.exact);

    if (operation == CMP)
        require(expected.order == (width > right_width) - (width < right_width),
                "dense reference disagrees with the analytic ordering");
    if (operation == INTERVAL)
        require(endpoint_order(&test, expected.interval.lower) <= 0 &&
                endpoint_order(&test, expected.interval.upper) >= 0, "reference does not enclose exact scalar");

    const MeshAttr shift = {"exponent", MESH_ATTR_U64, {.u64 = test.shift}};
    const MeshRequest request = {operations[operation], operation == SHIFT ? &shift : NULL, operation == SHIFT};
    MeshPolicy policy = mesh_policy_default();
    if (operation == INTERVAL)
        policy.precision = MESH_PRECISION_ENCLOSED;
    if (operation == EXPAND) {
        policy.compact_only = false;
        policy.allow_dense = true;
    }
    const MeshValue *inputs[] = {operands[0], operands[1]};
#ifdef MESH_BENCH_PROBE
    mesh_bench_variant(scale);
#endif
    check(ctx, mesh_call_specialist(ctx, pin, &request, inputs, arity, &policy, &out));
    check_answer(ctx, out, &test, &expected);
    const char *axis = operation >= INTERVAL ? "numerator_bits" :
                       encoding == LEGACY ? "expanded_top_exponent" : "sparse_terms_and_top_exponent";
    report(&test, &expected, axis, operation >= INTERVAL ? scalar_bits : width);
    mesh_value_release(out);
    mesh_value_release(operands[1]);
    mesh_value_release(operands[0]);
    check(ctx, mesh_context_destroy(ctx));
}

int main(void)
{
    for (Operation op = ADD; op <= RATIONAL; ++op) {
        const Encoding first = op < INTERVAL ? SPARSE : BIGINT;
        const Encoding last = op <= CMP ? RIGHT : op < INTERVAL ? LEGACY : NATURAL;
        for (Encoding encoding = first; encoding <= last; ++encoding) {
            if (op == RATIONAL && encoding == FRACTION)
                continue;
            for (size_t i = 0; i < 3; ++i)
                run(op, encoding, i);
        }
    }
    return EXIT_SUCCESS;
}
