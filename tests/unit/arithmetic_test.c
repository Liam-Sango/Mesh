#include <mesh/formats/arithmetic.h>
#include <mesh/formats/legacy.h>
#include <mesh/formats/vector.h>

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <float.h>
#include <fenv.h>
#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static MeshValue *call(MeshContext *ctx, const char *operation, const MeshValue *a, const MeshValue *b,
                       const MeshPolicy *policy)
{
    const MeshRequest req = {.operation_id = operation};
    const MeshValue *args[] = {a, b};
    MeshValue *out = NULL;
    const MeshApiStatus status = mesh_call(ctx, &req, args, b ? 2 : 1, policy, &out);
    if (status != MESH_OK)
        fprintf(stderr, "%s: %s\n", operation, mesh_context_diagnostic(ctx).message);
    assert(status == MESH_OK);
    return out;
}

static MeshValue *count(MeshContext *ctx, const MeshDyadicTermInput *terms, size_t n)
{
    const MeshDyadicCountInput input = {n, terms};
    MeshValue *out = NULL;
    assert(mesh_value_import(ctx, "count.dyadic_sparse@1", &input, sizeof input, &out) == MESH_OK);
    return out;
}

static void check_i64(MeshContext *ctx, const MeshValue *v, int64_t expected)
{
    int64_t result;
    assert(mesh_value_get_i64(ctx, v, &result) == MESH_OK && result == expected);
}

static void check_text(MeshContext *ctx, const MeshValue *v, const char *expected)
{
    MeshBlob text = {0};
    assert(mesh_value_export(ctx, v, "text/canonical", NULL, 0, &text) == MESH_OK);
    assert(text.size == strlen(expected));
    assert(!memcmp(text.data, expected, text.size));
    /* The trailing zero occupies storage outside the charged payload. */
    assert(((const char *)text.data)[text.size] == '\0');
    mesh_blob_release(ctx, &text);
}

static void test_counts(MeshContext *ctx)
{
    const uint32_t one = 1, four = 4, five = 5;
    MeshDyadicTermInput terms[] = {
        {0, {-1, 1, &four}},
        {1000000, {1, 1, &five}},
    };
    MeshValue *huge = count(ctx, terms, 2);
    check_text(ctx, huge, "-4*2^0 + 5*2^1000000");
    MeshValue *zero = count(ctx, NULL, 0);
    MeshValue *comparison = call(ctx, "count.compare", huge, zero, NULL);
    check_i64(ctx, comparison, 1);
    mesh_value_release(comparison);
    MeshValue *difference = call(ctx, "count.subtract", huge, huge, NULL);
    check_text(ctx, difference, "0");
    check_i64(ctx, difference, 0);
    mesh_value_release(difference);

    const MeshAttr shift = {.key = "exponent", .kind = MESH_ATTR_U64, .as.u64 = 23};
    const MeshRequest shift_req = {"count.scale_pow2", &shift, 1};
    const MeshValue *args[] = {huge};
    MeshValue *shifted = NULL;
    assert(mesh_call(ctx, &shift_req, args, 1, NULL, &shifted) == MESH_OK);
    check_text(ctx, shifted, "-4*2^23 + 5*2^1000023");
    mesh_value_release(shifted);
    const MeshRequest materialize = {.operation_id = "count.materialize"};
    assert(mesh_call(ctx, &materialize, args, 1, NULL, &shifted) == MESH_NO_ROUTE);

    terms[1].exponent = 100;
    MeshValue *medium = count(ctx, terms, 2);
    MeshPolicy dense = mesh_policy_default();
    dense.compact_only = false;
    dense.allow_dense = true;
    MeshValue *integer = call(ctx, "count.materialize", medium, NULL, &dense);
    check_text(ctx, integer, "6338253001141147007483516026876");
    mesh_value_release(integer);
    mesh_value_release(medium);

    terms[1].exponent = 3;
    MeshValue *small = count(ctx, terms, 2);
    MeshValue *sum = call(ctx, "count.add", small, small, NULL);
    check_i64(ctx, sum, 72);
    mesh_value_release(sum);
    mesh_value_release(small);

    const MeshDyadicTermInput high[] = {
        {UINT64_MAX - 1, {-1, 1, &four}},
        {UINT64_MAX, {1, 1, &one}},
    };
    MeshValue *symbolic = count(ctx, high, 2);
    comparison = call(ctx, "count.compare", symbolic, zero, NULL);
    check_i64(ctx, comparison, -1);
    mesh_value_release(comparison);
    const MeshValue *overflow[] = {symbolic};
    MeshValue *untouched = zero;
    assert(mesh_call(ctx, &shift_req, overflow, 1, NULL, &untouched) == MESH_RANGE);
    assert(untouched == zero);
    mesh_value_release(symbolic);

    mesh_value_release(zero);
    mesh_value_release(huge);
}

/* Consecutive Fibonacci numbers exercise a long Euclidean chain. The
 * negative numerator also exceeds the signed machine integer range. */
static void check_short_reduction(void)
{
    const uint64_t a = UINT64_C(12200160415121876738), b = UINT64_C(7540113804746346429);
    const uint32_t num[] = {(uint32_t)a, (uint32_t)(a >> 32)};
    const uint32_t den[] = {(uint32_t)b, (uint32_t)(b >> 32)};
    const MeshNumberInput input = {.numerator = {-1, 2, num}, .denominator = {1, 2, den}};
    size_t charge = 0;
    for (size_t run = 0; run < 3; ++run) {
        MeshConfig config = mesh_config_default();
        if (run)
            config.budget.work_units = 2 * charge - (run == 2);
        MeshContext *ctx = NULL;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        MeshValue *first = NULL;
        assert(mesh_value_import(ctx, "scalar.rational@1", &input, sizeof input, &first) == MESH_OK);
        const MeshAccounting prior = mesh_context_usage(ctx);
        if (!run)
            charge = prior.charged_work;
        assert(charge && prior.charged_work == charge);
        MeshValue *second = first;
        MeshApiStatus status = mesh_value_import(ctx, "scalar.rational@1", &input, sizeof input, &second);
        if (run == 2) {
            assert(status == MESH_BUDGET && second == first);
        } else {
            assert(status == MESH_OK && mesh_context_usage(ctx).charged_work == 2 * charge);
            mesh_value_release(second);
        }
        assert(mesh_context_usage(ctx).live_bytes == prior.live_bytes);
        if (!run)
            check_text(ctx, first, "-12200160415121876738/7540113804746346429");
        mesh_value_release(first);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
}

static void test_scalars(MeshContext *ctx)
{
    const uint32_t limbs[] = {0, 0, 1};
    const uint32_t three = 3, six = 6;
    const MeshNumberInput rational = {.numerator = {1, 1, &six}, .denominator = {1, 1, &three}};
    const MeshNumberInput big = {.numerator = {-1, 3, limbs}};
    MeshValue *whole = NULL, *integer = NULL;
    assert(mesh_value_import(ctx, "scalar.rational@1", &rational, sizeof rational, &whole) == MESH_OK);
    assert(mesh_value_import(ctx, "scalar.bigint@1", &big, sizeof big, &integer) == MESH_OK);
    check_i64(ctx, whole, 2);
    check_text(ctx, integer, "-18446744073709551616");
    MeshValue *promoted = call(ctx, "convert.rational", integer, NULL, NULL);
    check_text(ctx, promoted, "-18446744073709551616");
    mesh_value_release(promoted);

    const uint32_t numerator[] = {2, 0, 2};
    const uint32_t denominator[] = {6, 0, 6};
    const MeshNumberInput fraction = {
        .numerator = {1, 3, numerator},
        .denominator = {1, 3, denominator},
    };
    MeshValue *third = NULL;
    assert(mesh_value_import(ctx, "scalar.rational@1", &fraction, sizeof fraction, &third) == MESH_OK);
    check_text(ctx, third, "1/3");
    MeshPolicy enclosure = mesh_policy_default();
    enclosure.precision = MESH_PRECISION_ENCLOSED;
    MeshValue *interval = call(ctx, "convert.interval", third, NULL, &enclosure);
    MeshInterval result;
    assert(mesh_value_get_interval(ctx, interval, &result) == MESH_OK);
    assert(result.lower <= 1.0 / 3.0 && result.upper >= nextafter(1.0 / 3.0, INFINITY));
    assert(result.upper - result.lower <= 4 * (nextafter(1.0 / 3.0, INFINITY) - 1.0 / 3.0));
    mesh_value_release(interval);
    mesh_value_release(third);
    mesh_value_release(integer);
    mesh_value_release(whole);

    uint32_t finite_max[32] = {0};
    finite_max[30] = UINT32_C(0xfffff800);
    finite_max[31] = UINT32_MAX;
    const MeshNumberInput upper_bound = {.numerator = {1, 32, finite_max}};
    MeshValue *max_value = NULL;
    assert(mesh_value_import(ctx, "scalar.bigint@1", &upper_bound, sizeof upper_bound, &max_value) ==
           MESH_OK);
    interval = call(ctx, "convert.interval", max_value, NULL, &enclosure);
    assert(mesh_value_get_interval(ctx, interval, &result) == MESH_OK);
    assert(result.lower == DBL_MAX && result.upper == DBL_MAX);
    mesh_value_release(interval);
    mesh_value_release(max_value);
}

static void check_integral_promotions(MeshContext *ctx)
{
    const uint32_t limbs[] = {9, 1, 1, 1};
    const MeshNumberInput integer = {.numerator = {-1, 4, limbs}};
    const MeshNumberInput natural = {.numerator = {1, 4, limbs}};
    const int64_t minimum = INT64_MIN;
    const struct {
        const char *format, *implementation, *decimal;
        const void *input;
        size_t size, bits;
    } cases[] = {
        {"scalar.bigint@1", "S08.rational.bigint.v1", "-79228162532711081671548469257", &integer, sizeof integer, 97},
        {"scalar.natural@1", "S08.rational.natural.v1", "79228162532711081671548469257", &natural, sizeof natural, 97},
        {"scalar.i64@1", "S08.rational.i64.v1", "-9223372036854775808", &minimum, sizeof minimum, 64},
    };
    const MeshRequest promote = {.operation_id = "convert.rational"};
    for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i) {
        MeshValue *source = NULL;
        assert(mesh_value_import(ctx, cases[i].format, cases[i].input, cases[i].size, &source) == MESH_OK);
        const MeshValue *args[] = {source};
        for (size_t pinned = 0; pinned < 2; ++pinned) {
            MeshValue *result = NULL;
            const MeshApiStatus status = pinned ?
                mesh_call_specialist(ctx, cases[i].implementation, &promote, args, 1, NULL, &result) :
                mesh_call(ctx, &promote, args, 1, NULL, &result);
            assert(status == MESH_OK);
            MeshValueInfo info;
            assert(mesh_value_describe(result, &info) == MESH_OK);
            assert(!strcmp(info.format_id, "scalar.rational@1") && info.domain == MESH_DOMAIN_Q);
            assert(info.guarantee == MESH_PRECISION_EXACT && info.coefficient_bits_upper == cases[i].bits);
            check_text(ctx, result, cases[i].decimal);
            if (i == 2) {
                check_i64(ctx, result, minimum);
            } else {
                int64_t unchanged = 123;
                assert(mesh_value_get_i64(ctx, result, &unchanged) == MESH_RANGE && unchanged == 123);
            }
            mesh_value_release(result);
        }
        const MeshAttr unknown = {"unknown", MESH_ATTR_U64, {.u64 = 1}};
        const MeshRequest malformed = {"convert.rational", &unknown, 1};
        MeshValue *unchanged = source;
        assert(mesh_call_specialist(ctx, cases[i].implementation, &malformed, args, 1, NULL, &unchanged) == MESH_INVALID);
        assert(unchanged == source);
        mesh_value_release(source);
    }
}

static void check_finite_enclosure(MeshContext *ctx, MeshValue *value,
                                   double lower_neighbor, double upper_neighbor)
{
    MeshInterval interval;
    assert(mesh_value_get_interval(ctx, value, &interval) == MESH_OK);
    assert(isfinite(interval.lower) && isfinite(interval.upper));
    assert(interval.lower <= lower_neighbor && interval.upper >= upper_neighbor);
    /* The directed converter may round intermediate quotients outward too. */
    double lower_limit = lower_neighbor, upper_limit = upper_neighbor;
    for (size_t i = 0; i < 4; ++i) {
        lower_limit = nextafter(lower_limit, -INFINITY);
        upper_limit = nextafter(upper_limit, INFINITY);
    }
    assert(interval.lower >= lower_limit && interval.upper <= upper_limit);
}

static void check_interval_promotions(MeshContext *ctx)
{
    const uint32_t one = 1, three = 3, wide_divisor[] = {3, 0, 1}, above_one[] = {1, UINT32_C(1) << 21},
                   below_one[] = {UINT32_MAX, (UINT32_C(1) << 22) - 1},
                   below_normal[] = {UINT32_MAX, (UINT32_C(1) << 21) - 1},
                   power_53[] = {0, UINT32_C(1) << 21}, power_54[] = {0, UINT32_C(1) << 22};
    uint32_t power_1074[34] = {0}, power_1075[34] = {0}, power_1089[35] = {0};
    uint32_t near_max[32] = {0}, over_max[32] = {0}, one_third_below_max[33];
    uint32_t wide_below_max[34], wide_above_max[34] = {0};
    power_1074[33] = UINT32_C(1) << 18;
    power_1075[33] = UINT32_C(1) << 19;
    power_1089[34] = 2;
    near_max[30] = UINT32_C(0xfffff400); /* 2^1024 - 3*2^970, halfway below DBL_MAX. */
    near_max[31] = UINT32_MAX;
    over_max[0] = 1; /* DBL_MAX + 1, outside the finite binary64 range. */
    over_max[30] = UINT32_C(0xfffff800);
    over_max[31] = UINT32_MAX;
    for (size_t i = 0; i < 30; ++i) one_third_below_max[i] = UINT32_MAX;
    one_third_below_max[30] = UINT32_C(0xffffe7ff);
    one_third_below_max[31] = UINT32_MAX;
    one_third_below_max[32] = 2; /* 3*DBL_MAX - 1. */
    /* Denominator 2^64 + 3, with numerators denominator*DBL_MAX ± 1. */
    memcpy(wide_below_max, one_third_below_max, sizeof one_third_below_max);
    wide_below_max[32] = wide_above_max[32] = UINT32_C(0xfffff802);
    wide_below_max[33] = wide_above_max[33] = UINT32_MAX;
    wide_above_max[0] = 1;
    wide_above_max[30] = UINT32_C(0xffffe800);
    wide_above_max[31] = UINT32_MAX;
    const struct {
        MeshIntegerInput numerator, denominator;
        double floor, ceil;
    } bound[] = {
        {{1, 2, above_one}, {1, 2, power_53}, 1.0, 0x1.0000000000001p0},
        {{1, 2, below_one}, {1, 2, power_54}, 0x1.fffffffffffffp-1, 1.0},
        {{1, 2, below_normal}, {1, 34, power_1075}, 0x0.fffffffffffffp-1022, DBL_MIN},
        {{1, 1, &one}, {1, 34, power_1074}, 0x1p-1074, 0x1p-1074},
        {{1, 1, &one}, {1, 34, power_1075}, 0.0, 0x1p-1074},
        {{1, 1, &one}, {1, 35, power_1089}, 0.0, 0x1p-1074},
        {{1, 32, near_max}, {0}, 0x1.ffffffffffffep1023, DBL_MAX},
        {{1, 33, one_third_below_max}, {1, 1, &three}, 0x1.ffffffffffffep1023, DBL_MAX},
        {{1, 34, wide_below_max}, {1, 3, wide_divisor}, 0x1.ffffffffffffep1023, DBL_MAX},
    };
    const MeshRequest request = {.operation_id = "convert.interval"};
    MeshPolicy enclosure = mesh_policy_default();
    enclosure.precision = MESH_PRECISION_ENCLOSED;
    for (size_t i = 0; i < sizeof bound / sizeof *bound; ++i)
        for (int sign = -1; sign <= 1; sign += 2) {
            MeshNumberInput input = {.numerator = bound[i].numerator, .denominator = bound[i].denominator};
            input.numerator.sign = sign;
            MeshValue *source = NULL, *result = NULL;
            assert(mesh_value_import(ctx, "scalar.rational@1", &input, sizeof input, &source) == MESH_OK);
            const MeshValue *args[] = {source};
            const MeshApiStatus status = sign < 0 ?
                mesh_call_specialist(ctx, "S08.interval.rational.v1", &request, args, 1, &enclosure, &result) :
                mesh_call(ctx, &request, args, 1, &enclosure, &result);
            assert(status == MESH_OK);
            MeshValueInfo info;
            assert(mesh_value_describe(result, &info) == MESH_OK && info.domain == MESH_DOMAIN_INTERVAL);
            assert(info.guarantee == MESH_PRECISION_ENCLOSED);
            check_finite_enclosure(ctx, result, sign < 0 ? -bound[i].ceil : bound[i].floor,
                                   sign < 0 ? -bound[i].floor : bound[i].ceil);
            mesh_value_release(result);
            mesh_value_release(source);
        }
    const MeshNumberInput overflow[] = {{.numerator = {1, 32, over_max}},
                                        {.numerator = {1, 34, wide_above_max}, .denominator = {1, 3, wide_divisor}}};
    for (size_t i = 0; i < sizeof overflow / sizeof *overflow; ++i)
        for (int sign = -1; sign <= 1; sign += 2) {
            MeshNumberInput input = overflow[i];
            input.numerator.sign = sign;
            MeshValue *source = NULL;
            assert(mesh_value_import(ctx, "scalar.rational@1", &input, sizeof input, &source) == MESH_OK);
            const MeshValue *args[] = {source};
            MeshValue *unchanged = source;
            const MeshAccounting before = mesh_context_usage(ctx);
            assert(mesh_call_specialist(ctx, "S08.interval.rational.v1", &request, args, 1, &enclosure, &unchanged) == MESH_RANGE);
            assert(unchanged == source && mesh_context_usage(ctx).live_bytes == before.live_bytes);
            assert(mesh_context_usage(ctx).emitted_bytes == before.emitted_bytes);
            mesh_value_release(source);
        }

    const MeshNumberInput rational = {.numerator = {1, 2, above_one}, .denominator = {1, 2, power_53}};
    MeshValue *source = NULL;
    assert(mesh_value_import(ctx, "scalar.rational@1", &rational, sizeof rational, &source) == MESH_OK);
    const MeshValue *args[] = {source};
    MeshValue *unchanged = source;
    const MeshAccounting before = mesh_context_usage(ctx);
    assert(mesh_call_specialist(ctx, "S08.interval.rational.v1", &request, args, 1, NULL, &unchanged) == MESH_GUARANTEE);
    assert(unchanged == source);
    const int original_rounding = fegetround();
    const int directions[] = {FE_UPWARD, FE_DOWNWARD, FE_TOWARDZERO};
    for (size_t i = 0; i < sizeof directions / sizeof *directions; ++i) {
        if (fesetround(directions[i]) != 0) continue;
        assert(mesh_call_specialist(ctx, "S08.interval.rational.v1", &request, args, 1, &enclosure, &unchanged) == MESH_GUARANTEE);
        assert(unchanged == source && fegetround() == directions[i]);
        assert(fesetround(original_rounding) == 0);
    }
    assert(mesh_context_usage(ctx).live_bytes == before.live_bytes &&
           mesh_context_usage(ctx).emitted_bytes == before.emitted_bytes);
    mesh_value_release(source);
}

typedef struct {
    const char *format, *pin, *decimal;
    const void *input;
    size_t bytes;
    MeshInterval neighbors;
} PromotionFixture;

static MeshApiStatus promotion_trial(const PromotionFixture *fixture, const MeshConfig *config, size_t *work,
                                     bool check_result)
{
    MeshContext *ctx = NULL;
    MeshApiStatus status = mesh_context_create(config, &ctx);
    if (status != MESH_OK)
        return status;
    MeshValue *source = NULL;
    status = mesh_value_import(ctx, fixture->format, fixture->input, fixture->bytes, &source);
    if (status == MESH_OK) {
        const bool rational = fixture->decimal != NULL;
        MeshPolicy policy = mesh_policy_default();
        policy.precision = rational ? MESH_PRECISION_EXACT : MESH_PRECISION_ENCLOSED;
        const MeshRequest request = {rational ? "convert.rational" : "convert.interval", NULL, 0};
        const MeshValue *args[] = {source};
        const MeshAccounting before = mesh_context_usage(ctx);
        MeshValue *out = source;
        status = mesh_call_specialist(ctx, fixture->pin, &request, args, 1, &policy, &out);
        *work = mesh_context_usage(ctx).charged_work;
        if (status == MESH_OK) {
            assert(out != source);
            if (check_result) {
                if (rational)
                    check_text(ctx, out, fixture->decimal);
                else
                    check_finite_enclosure(ctx, out, fixture->neighbors.lower, fixture->neighbors.upper);
                MeshValueInfo input_info, output_info;
                assert(mesh_value_describe(source, &input_info) == MESH_OK);
                assert(mesh_value_describe(out, &output_info) == MESH_OK);
                printf("registration_oracle %s inputs=%d domain=%d case=scalar-promotion checks=1\n",
                       fixture->pin, (int)input_info.domain, (int)output_info.domain);
            }
            mesh_value_release(out);
        } else {
            assert(out == source && mesh_context_usage(ctx).emitted_bytes == before.emitted_bytes);
        }
        assert(mesh_context_usage(ctx).live_bytes == before.live_bytes);
    }
    mesh_value_release(source);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    return status;
}

static void check_promotion_caps(void)
{
    const uint32_t wide[] = {1, UINT32_C(1) << 21}, two = 2, three = 3;
    const MeshNumberInput integer = {.numerator = {-1, 2, wide}}, natural = {.numerator = {1, 2, wide}},
                          rational = {.numerator = {-1, 1, &two}, .denominator = {1, 1, &three}};
    const int64_t minimum = INT64_MIN;
    const PromotionFixture fixtures[] = {
        {"scalar.bigint@1", "S08.rational.bigint.v1", "-9007199254740993", &integer, sizeof integer, {0, 0}},
        {"scalar.natural@1", "S08.rational.natural.v1", "9007199254740993", &natural, sizeof natural, {0, 0}},
        {"scalar.i64@1", "S08.rational.i64.v1", "-9223372036854775808", &minimum, sizeof minimum, {0, 0}},
        {"scalar.bigint@1", "S08.interval.bigint.v1", NULL, &integer, sizeof integer, {-0x1.0000000000001p53, -0x1p53}},
        {"scalar.natural@1", "S08.interval.natural.v1", NULL, &natural, sizeof natural, {0x1p53, 0x1.0000000000001p53}},
        {"scalar.i64@1", "S08.interval.i64.v1", NULL, &minimum, sizeof minimum, {-0x1p63, -0x1p63}},
        {"scalar.rational@1", "S08.interval.rational.v1", NULL, &rational, sizeof rational,
         {-0x1.5555555555556p-1, -0x1.5555555555555p-1}},
    };
    for (size_t i = 0; i < sizeof fixtures / sizeof fixtures[0]; ++i) {
        const PromotionFixture *fixture = &fixtures[i];
        MeshConfig config = mesh_config_default();
        size_t minimum_work = 0, work = 0;
        assert(promotion_trial(fixture, &config, &minimum_work, true) == MESH_OK && minimum_work > 1);
        config.budget.work_units = minimum_work;
        assert(promotion_trial(fixture, &config, &work, false) == MESH_OK && work == minimum_work);
        config.budget.work_units = minimum_work - 1;
        assert(promotion_trial(fixture, &config, &work, false) == MESH_BUDGET);
        config.budget.work_units = SIZE_MAX;
        size_t refused = 0, admitted = config.budget.live_bytes;
        while (admitted - refused > 1) {
            config.budget.live_bytes = refused + (admitted - refused) / 2;
            const MeshApiStatus status = promotion_trial(fixture, &config, &work, false);
            if (status == MESH_OK)
                admitted = config.budget.live_bytes;
            else {
                assert(status == MESH_BUDGET);
                refused = config.budget.live_bytes;
            }
        }
        config.budget.live_bytes = refused;
        assert(refused && promotion_trial(fixture, &config, &work, false) == MESH_BUDGET);
        config.budget.live_bytes = admitted;
        assert(promotion_trial(fixture, &config, &work, false) == MESH_OK);
    }
}

static void test_modular_affine(MeshContext *ctx)
{
    const MeshIntegerAffine offset = {5, 5};
    const MeshIntegerAffine pipeline[] = {{3, 1}, {3, -2}};
    const MeshModularAffineInput typed = {8, pipeline, 2};
    MeshValue *left = NULL, *legacy = NULL, *right = NULL;
    assert(mesh_value_import(ctx, "map.modular_affine@1", &typed, sizeof typed, &left) == MESH_OK);
    assert(mesh_value_import(ctx, "legacy.integer_affine@1", &offset, sizeof offset, &legacy) == MESH_OK);
    const MeshAttr width = {.key = "bits", .kind = MESH_ATTR_U64, .as.u64 = 8};
    const MeshRequest convert = {"convert.modular_affine", &width, 1};
    const MeshValue *args[] = {legacy};
    assert(mesh_call(ctx, &convert, args, 1, NULL, &right) == MESH_OK);
    MeshValue *comparison = call(ctx, "map.compare", left, right, NULL);
    MeshValue *matches = NULL, *differences = NULL;
    assert(mesh_tuple_get(ctx, comparison, 0, &matches) == MESH_OK);
    assert(mesh_tuple_get(ctx, comparison, 1, &differences) == MESH_OK);
    check_i64(ctx, matches, 4);
    check_i64(ctx, differences, 252);
    MeshValue *total = call(ctx, "count.add", matches, differences, NULL);
    check_i64(ctx, total, 256);
    mesh_value_release(total);
    mesh_value_release(differences);
    mesh_value_release(matches);
    mesh_value_release(comparison);
    mesh_value_release(right);
    mesh_value_release(legacy);
    mesh_value_release(left);
}

static MeshValue *bind_affine_width(MeshContext *ctx, const MeshValue *source, uint64_t bits,
                                    bool pinned)
{
    const MeshAttr width = {"bits", MESH_ATTR_U64, {.u64 = bits}};
    const MeshRequest request = {"convert.modular_affine", &width, 1};
    const MeshValue *args[] = {source};
    MeshValue *result = NULL;
    const MeshApiStatus status = pinned ?
        mesh_call_specialist(ctx, "B01.affine.modular.v1", &request, args, 1, NULL, &result) :
        mesh_call(ctx, &request, args, 1, NULL, &result);
    assert(status == MESH_OK);
    MeshValueInfo info;
    assert(mesh_value_describe(result, &info) == MESH_OK);
    assert(!strcmp(info.format_id, "map.modular_affine@1") && info.domain == MESH_DOMAIN_MODULAR);
    assert(info.logical_axis_count_known && info.logical_axis_count == bits);
    assert(info.stored_bytes == 2 * sizeof(int64_t));
    if (bits) {
        MeshAxisGroup axes;
        assert(mesh_value_axis_group(result, "input", 0, &axes) == MESH_OK);
        assert(axes.id_base == 0 && axes.count == bits && axes.arity == 2);
    }
    return result;
}

static uint64_t small_pipeline_value(const MeshIntegerAffine *stages, size_t count,
                                     uint64_t point, uint64_t mask)
{
    for (size_t i = 0; i < count; ++i)
        point = ((uint64_t)stages[i].scale * point + (uint64_t)stages[i].offset) & mask;
    return point;
}

static void test_affine_bridge_boundaries(MeshContext *ctx)
{
    const MeshIntegerAffine stages[] = {{-2, 3}, {3, 1}, {-1, 0}};
    const MeshIntegerAffine reference = {2, 6}, zero = {0, 0};
    const MeshIntegerAffine extreme_scale = {INT64_MIN, 0}, extreme_offset = {0, INT64_MIN};
    MeshValue *parts[3] = {0}, *other = NULL, *baseline = NULL, *scale = NULL, *offset = NULL;
    for (size_t i = 0; i < 3; ++i)
        assert(mesh_value_import(ctx, "legacy.integer_affine@1", &stages[i], sizeof stages[i], &parts[i]) == MESH_OK);
    assert(mesh_value_import(ctx, "legacy.integer_affine@1", &reference, sizeof reference, &other) == MESH_OK);
    assert(mesh_value_import(ctx, "legacy.integer_affine@1", &zero, sizeof zero, &baseline) == MESH_OK);
    assert(mesh_value_import(ctx, "legacy.integer_affine@1", &extreme_scale, sizeof extreme_scale, &scale) == MESH_OK);
    assert(mesh_value_import(ctx, "legacy.integer_affine@1", &extreme_offset, sizeof extreme_offset, &offset) == MESH_OK);
    MeshValue *prefix = call(ctx, "map.compose", parts[1], parts[0], NULL);
    MeshValue *pipeline = call(ctx, "map.compose", parts[2], prefix, NULL);

    for (uint64_t bits = 0; bits <= 8; ++bits) {
        const uint64_t points = UINT64_C(1) << bits, mask = points - 1;
        int64_t agreements = 0;
        for (uint64_t x = 0; x < points; ++x)
            agreements += small_pipeline_value(stages, 3, x, mask) == small_pipeline_value(&reference, 1, x, mask);
        MeshValue *converted = bind_affine_width(ctx, pipeline, bits, true);
        MeshValue *right = bind_affine_width(ctx, other, bits, false);
        MeshValue *comparison = call(ctx, "map.compare", converted, right, NULL);
        MeshValue *item = NULL;
        size_t n;
        assert(mesh_tuple_size(comparison, &n) == MESH_OK && n == (agreements == (int64_t)points ? 2u : 3u));
        assert(mesh_tuple_get(ctx, comparison, 0, &item) == MESH_OK);
        check_i64(ctx, item, agreements);
        mesh_value_release(item);
        assert(mesh_tuple_get(ctx, comparison, 1, &item) == MESH_OK);
        check_i64(ctx, item, (int64_t)points - agreements);
        mesh_value_release(item);
        if (n == 3) {
            int64_t witness;
            assert(mesh_tuple_get(ctx, comparison, 2, &item) == MESH_OK);
            assert(mesh_value_get_i64(ctx, item, &witness) == MESH_OK && witness >= 0 && (uint64_t)witness < points);
            assert(small_pipeline_value(stages, 3, (uint64_t)witness, mask) !=
                   small_pipeline_value(&reference, 1, (uint64_t)witness, mask));
            mesh_value_release(item);
        }
        mesh_value_release(comparison);
        mesh_value_release(right);
        mesh_value_release(converted);
    }

    const uint64_t widths[] = {62, 63, 64, 65, UINT64_MAX};
    for (size_t i = 0; i < sizeof widths / sizeof *widths; ++i) {
        const uint64_t bits = widths[i];
        MeshValue *right = bind_affine_width(ctx, baseline, bits, false);
        MeshValue *left_scale = bind_affine_width(ctx, scale, bits, true);
        MeshValue *left_offset = bind_affine_width(ctx, offset, bits, true);
        MeshValue *comparison = call(ctx, "map.compare", left_scale, right, NULL);
        char expected[96];
        if (bits <= 63)
            snprintf(expected, sizeof expected, "(1*2^%" PRIu64 ", 0)", bits);
        else
            snprintf(expected, sizeof expected, "(1*2^63, -1*2^63 + 1*2^%" PRIu64 ", 1)", bits);
        check_text(ctx, comparison, expected);
        mesh_value_release(comparison);
        comparison = call(ctx, "map.compare", left_offset, right, NULL);
        if (bits > 63)
            snprintf(expected, sizeof expected, "(0, 1*2^%" PRIu64 ", 0)", bits);
        check_text(ctx, comparison, expected);
        mesh_value_release(comparison);
        mesh_value_release(left_offset);
        mesh_value_release(left_scale);
        mesh_value_release(right);
    }
    puts("registration_oracle B01.affine.modular.v1 inputs=5 domain=5 case=modular-width-preservation checks=17");

    const MeshAttr malformed[] = {{"bits", MESH_ATTR_I64, {.i64 = -1}},
                                  {"width", MESH_ATTR_U64, {.u64 = 64}}};
    const MeshAttr repeated[] = {{"bits", MESH_ATTR_U64, {.u64 = 1}}, {"bits", MESH_ATTR_U64, {.u64 = 64}}};
    const MeshRequest bad[] = {{"convert.modular_affine", NULL, 0},
                               {"convert.modular_affine", &malformed[0], 1},
                               {"convert.modular_affine", &malformed[1], 1},
                               {"convert.modular_affine", repeated, 2}};
    const MeshValue *args[] = {pipeline};
    const MeshAccounting before = mesh_context_usage(ctx);
    MeshValue *unchanged = pipeline;
    for (size_t i = 0; i < sizeof bad / sizeof *bad; ++i) {
        assert(mesh_call_specialist(ctx, "B01.affine.modular.v1", &bad[i], args, 1, NULL, &unchanged) == MESH_INVALID);
        assert(unchanged == pipeline);
    }
    assert(mesh_value_import(ctx, "legacy.integer_affine@1", &zero, sizeof zero - 1, &unchanged) == MESH_INVALID);
    const MeshIntegerAffine overflows[][2] = {{{INT64_MIN, 0}, {-1, 0}}, {{1, INT64_MAX}, {1, 1}}};
    for (size_t i = 0; i < sizeof overflows / sizeof *overflows; ++i) {
        /* Even at width one both signed pipeline coefficients must fit. */
        const MeshModularAffineInput overflowing = {1, overflows[i], 2};
        assert(mesh_value_import(ctx, "map.modular_affine@1", &overflowing, sizeof overflowing, &unchanged) == MESH_RANGE);
        assert(unchanged == pipeline);
    }
    MeshValue *narrow = bind_affine_width(ctx, pipeline, 63, true);
    MeshValue *wide = bind_affine_width(ctx, pipeline, 64, false);
    const MeshValue *mixed[] = {narrow, wide};
    const MeshRequest compare = {.operation_id = "map.compare"};
    assert(mesh_call_specialist(ctx, "S01.modular.compare.v1", &compare, mixed, 2, NULL, &unchanged) == MESH_NO_ROUTE);
    assert(unchanged == pipeline);
    mesh_value_release(wide);
    mesh_value_release(narrow);
    assert(mesh_context_usage(ctx).live_bytes == before.live_bytes &&
           mesh_context_usage(ctx).emitted_bytes == before.emitted_bytes);

    mesh_value_release(pipeline);
    mesh_value_release(prefix);
    mesh_value_release(offset);
    mesh_value_release(scale);
    mesh_value_release(baseline);
    mesh_value_release(other);
    for (size_t i = 0; i < 3; ++i) mesh_value_release(parts[i]);
}

static void test_binary64_export(void)
{
    MeshContext *ctx = NULL;
    MeshConfig config = mesh_config_default();
    config.budget.output_bytes = 10 * sizeof(double);
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    const MeshAttr rounding = {.key = "rounding", .kind = MESH_ATTR_STRING, .as.string = "nearest-even"};
    const char *target = "array/row-major-f64";
    MeshBlob blob = {0};
    const int64_t tie = INT64_C(9007199254740993);
    MeshValue *value = NULL;
    assert(mesh_value_import(ctx, "scalar.i64@1", &tie, sizeof tie, &value) == MESH_OK);
    assert(mesh_value_export(ctx, value, target, NULL, 0, &blob) == MESH_INVALID);
    const MeshAttr invalid = {.kind = MESH_ATTR_STRING, .as.string = "nearest-even"};
    assert(mesh_value_export(ctx, value, target, &invalid, 1, &blob) == MESH_INVALID);
    if (fesetround(FE_UPWARD) == 0) {
        assert(mesh_value_export(ctx, value, target, &rounding, 1, &blob) == MESH_GUARANTEE);
        assert(fesetround(FE_TONEAREST) == 0);
    }
    assert(mesh_context_usage(ctx).emitted_bytes == 0);
    assert(mesh_value_export(ctx, value, target, &rounding, 1, &blob) == MESH_OK);
    assert(blob.size == sizeof(double) && *(const double *)blob.data == 0x1p53);
    mesh_blob_release(ctx, &blob);
    mesh_value_release(value);

    const uint32_t one = 1, three = 3;
    uint32_t half_subnormal_denominator[34] = {0};
    half_subnormal_denominator[33] = UINT32_C(1) << 19; /* 2^1075 */
    const uint32_t even_tie[] = {1, UINT32_C(1) << 21};
    const uint32_t odd_tie[] = {3, UINT32_C(1) << 21};
    const MeshNumberInput rationals[] = {
        {.numerator = {1, 1, &one}, .denominator = {1, 1, &three}},
        {.numerator = {1, 2, even_tie}},
        {.numerator = {1, 2, odd_tie}},
        {.numerator = {-1, 1, &one}, .denominator = {1, 34, half_subnormal_denominator}},
        {.numerator = {1, 1, &three}, .denominator = {1, 34, half_subnormal_denominator}},
    };
    const MeshNumericVectorInput vector = {MESH_DOMAIN_Q, 5, NULL, rationals};
    assert(mesh_value_import(ctx, "vector.number@1", &vector, sizeof vector, &value) == MESH_OK);
    assert(mesh_value_export(ctx, value, target, &rounding, 1, &blob) == MESH_OK);
    assert(blob.size == 5 * sizeof(double));
    const double *numbers = blob.data;
    assert(numbers[0] == 0x1.5555555555555p-2);
    assert(numbers[1] == 0x1p53 && numbers[2] == 0x1.0000000000002p53);
    assert(numbers[3] == 0.0 && signbit(numbers[3]));
    assert(numbers[4] == 0x1p-1073);
    const MeshBlob original = blob;
    assert(mesh_value_export(ctx, value, target, &rounding, 1, &blob) == MESH_BUDGET);
    assert(blob.data == original.data && blob.size == original.size && blob._owned == original._owned);
    assert(mesh_context_usage(ctx).emitted_bytes == 6 * sizeof(double));
    mesh_blob_release(ctx, &blob);
    mesh_value_release(value);

    const MeshNumberInput intervals[] = {{.interval = {1, 1}}, {.interval = {2, 3}}};
    const MeshNumericVectorInput uncertain = {MESH_DOMAIN_INTERVAL, 2, NULL, intervals};
    assert(mesh_value_import(ctx, "vector.number@1", &uncertain, sizeof uncertain, &value) == MESH_OK);
    const size_t live = mesh_context_usage(ctx).live_bytes;
    assert(mesh_value_export(ctx, value, target, &rounding, 1, &blob) == MESH_GUARANTEE);
    assert(!blob.data && mesh_context_usage(ctx).live_bytes == live);
    assert(mesh_context_usage(ctx).emitted_bytes == 6 * sizeof(double));
    mesh_value_release(value);

    uint32_t overflow[33] = {0};
    overflow[32] = 1; /* 2^1024 */
    const MeshNumberInput too_large = {.numerator = {1, 33, overflow}};
    assert(mesh_value_import(ctx, "scalar.bigint@1", &too_large, sizeof too_large, &value) == MESH_OK);
    assert(mesh_value_export(ctx, value, target, &rounding, 1, &blob) == MESH_RANGE && !blob.data);
    mesh_value_release(value);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void test_materialization_budget(void)
{
    MeshConfig config = mesh_config_default();
    config.budget.output_bytes = 100;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    const uint32_t one = 1;
    const MeshDyadicTermInput term = {1000000, {1, 1, &one}};
    MeshValue *huge = count(ctx, &term, 1);
    const MeshRequest request = {.operation_id = "count.materialize"};
    const MeshValue *args[] = {huge};
    MeshPolicy policy = mesh_policy_default();
    policy.compact_only = false;
    policy.allow_dense = true;
    MeshValue *out = NULL;
    assert(mesh_call(ctx, &request, args, 1, &policy, &out) == MESH_BUDGET);
    assert(!out && mesh_context_usage(ctx).emitted_bytes == 0);
    mesh_value_release(huge);

    const MeshDyadicTermInput enough = {799, {1, 1, &one}};
    MeshValue *full = count(ctx, &enough, 1);
    const MeshValue *just_fits[] = {full};
    assert(mesh_call(ctx, &request, just_fits, 1, &policy, &out) == MESH_OK);
    mesh_value_release(out);
    out = NULL;
    assert(mesh_context_usage(ctx).emitted_bytes == 100);
    assert(mesh_call(ctx, &request, just_fits, 1, &policy, &out) == MESH_BUDGET && !out);
    mesh_value_release(full);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void rejected_typed_input(MeshContext *ctx, const char *selector, const void *input,
                                 size_t size, MeshValue *marker, MeshApiStatus expected)
{
    const MeshAccounting before = mesh_context_usage(ctx);
    MeshValue *out = marker;
    assert(mesh_value_import(ctx, selector, input, size, &out) == expected);
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(out == marker && mesh_context_diagnostic(ctx).code == expected);
    assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
    assert(after.charged_work >= before.charged_work);
}

static void test_bit_imports(MeshContext *ctx)
{
    const char *selectors[] = {"scalar.bool@1", "scalar.gf2@1"};
    const MeshDomain domains[] = {MESH_DOMAIN_BOOL, MESH_DOMAIN_GF2};
    const uint32_t two = 2, leading_zero[] = {1, 0};
    uint32_t one = 1;
    const MeshNumberInput invalid[] = {
        {.numerator = {1, 1, &two}}, {.numerator = {-1, 1, &one}},
        {.numerator = {1, 2, leading_zero}}, {.numerator = {1, 1, &one}, .denominator = {1, 1, &two}},
        {.positive_infinity = true},
    };
    for (size_t domain = 0; domain < sizeof selectors / sizeof *selectors; ++domain) {
        MeshValue *zero = NULL, *set = NULL;
        const MeshNumberInput clear = {0}, bit = {.numerator = {1, 1, &one}};
        assert(mesh_value_import(ctx, selectors[domain], &clear, sizeof clear, &zero) == MESH_OK);
        assert(mesh_value_import(ctx, selectors[domain], &bit, sizeof bit, &set) == MESH_OK);
        MeshValueInfo info;
        assert(mesh_value_describe(set, &info) == MESH_OK);
        assert(info.domain == domains[domain] && !strcmp(info.format_id, selectors[domain]));
        for (size_t i = 0; i < sizeof invalid / sizeof *invalid; ++i)
            rejected_typed_input(ctx, selectors[domain], invalid + i, sizeof invalid[i], set, MESH_INVALID);
        one = 0;
        check_i64(ctx, zero, 0);
        check_i64(ctx, set, 1);
        one = 1;
        mesh_value_release(set);
        mesh_value_release(zero);
    }
}

static void check_v2_interval_import(void)
{
    MeshContextConfigV2 config = {
        .version = MESH_CONTEXT_CONFIG_V2_VERSION,
        .config = mesh_config_default(),
        .work_model = MESH_WORK_MODEL_V2,
        .work_policy = MESH_WORK_INCREMENTAL,
        .work_limit = SIZE_MAX,
    };
    MeshContext *ctx = NULL;
    assert(mesh_context_create_v2(&config, &ctx) == MESH_OK);
    const MeshAccounting before = mesh_context_usage(ctx);
    const MeshInterval inputs[] = {{NAN, 1}, {0, NAN}, {2, 1}, {0, 1}};
    size_t charges[4], header = 0;
    for (size_t i = 0; i < 4; ++i) {
        MeshValue *out = NULL;
        const MeshApiStatus status =
            mesh_value_import(ctx, "scalar.interval@1", inputs + i, sizeof *inputs, &out);
        charges[i] = mesh_context_work_diagnostic_v2(ctx).charged_delta;
        assert(status == (i == 3 ? MESH_OK : MESH_INVALID));
        assert((out != NULL) == (i == 3));
        if (out)
            header = mesh_context_usage(ctx).live_bytes - before.live_bytes;
        mesh_value_release(out);
    }
    /* Lower endpoint, upper endpoint, order, then the four floating-point
     * environment checks, one handle allocation and its initialization pass. */
    assert(charges[1] == charges[0] + 1);
    assert(charges[2] == charges[1] + 1);
    assert(header && charges[3] == charges[2] + 5 + (header + 3) / 4);
    assert(mesh_context_destroy(ctx) == MESH_OK);

    for (size_t limit = charges[0] - 1; limit <= charges[3]; ++limit) {
        config.work_limit = before.charged_work + limit;
        assert(mesh_context_create_v2(&config, &ctx) == MESH_OK);
        MeshValue *out = NULL;
        const MeshApiStatus status =
            mesh_value_import(ctx, "scalar.interval@1", inputs + 3, sizeof *inputs, &out);
        const MeshWorkDiagnosticV2 diag = mesh_context_work_diagnostic_v2(ctx);
        assert(!diag.reserved_work && !diag.broken_proof);
        if (limit == charges[3]) {
            assert(status == MESH_OK && out != NULL && diag.charged_delta == limit);
            mesh_value_release(out);
        } else {
            assert(status == MESH_BUDGET && out == NULL && diag.resource == MESH_RESOURCE_WORK);
            assert(diag.charged_delta <= limit && diag.requested > diag.remaining);
        }
        assert(mesh_context_usage(ctx).live_bytes == before.live_bytes);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }

    config.work_limit = SIZE_MAX;
    config.config.budget.max_coefficient_bits = 64;
    assert(mesh_context_create_v2(&config, &ctx) == MESH_OK);
    const uint32_t limbs[] = {0, 0, 1};
    const MeshNumberInput wide = {.numerator = {1, 3, limbs}};
    MeshValue *out = NULL;
    assert(mesh_value_import(ctx, "scalar.bigint@1", &wide, sizeof wide, &out) == MESH_BUDGET);
    const MeshWorkDiagnosticV2 diag = mesh_context_work_diagnostic_v2(ctx);
    assert(out == NULL && diag.resource == MESH_RESOURCE_COEFFICIENT_WIDTH);
    assert(diag.requested == 65 && diag.remaining == 64);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_v2_short_reduction(void)
{
    const uint64_t a = UINT64_C(12200160415121876738);
    const uint64_t fib = UINT64_C(7540113804746346429);
    const uint32_t num[] = {(uint32_t)a, (uint32_t)(a >> 32)};
    size_t charge[2] = {0}, creation_work = 0;
    for (size_t run = 0; run < 4; ++run) {
        const uint64_t b = run == 0 ? a - 1 : fib;
        const uint32_t den[] = {(uint32_t)b, (uint32_t)(b >> 32)};
        const MeshNumberInput input = {.numerator = {-1, 2, num}, .denominator = {1, 2, den}};
        MeshContextConfigV2 config = {
            .version = MESH_CONTEXT_CONFIG_V2_VERSION,
            .config = mesh_config_default(),
            .work_model = MESH_WORK_MODEL_V2,
            .work_policy = MESH_WORK_INCREMENTAL,
            .work_limit = SIZE_MAX,
        };
        if (run >= 2)
            config.work_limit = creation_work + charge[1] - (run == 3);
        MeshContext *ctx = NULL;
        assert(mesh_context_create_v2(&config, &ctx) == MESH_OK);
        const MeshAccounting before = mesh_context_usage(ctx);
        if (run == 0)
            creation_work = before.charged_work;
        assert(before.charged_work == creation_work);
        MeshValue *value = NULL;
        const MeshApiStatus status =
            mesh_value_import(ctx, "scalar.rational@1", &input, sizeof input, &value);
        const MeshAccounting after = mesh_context_usage(ctx);
        const MeshWorkDiagnosticV2 diagnostic = mesh_context_work_diagnostic_v2(ctx);
        assert(diagnostic.charged_delta == after.charged_work - before.charged_work);
        assert(diagnostic.reserved_work == 0);
        if (run < 2)
            charge[run] = diagnostic.charged_delta;
        if (run == 3) {
            assert(status == MESH_BUDGET && value == NULL);
            assert(diagnostic.resource == MESH_RESOURCE_WORK);
        } else {
            assert(status == MESH_OK && value != NULL);
            mesh_value_release(value);
        }
        assert(mesh_context_usage(ctx).live_bytes == before.live_bytes);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
    /* The Fibonacci pair takes 91 remainders. The consecutive pair takes two.
     * Both imports perform the same remaining work and keep two limbs per operand. */
    assert(charge[1] - charge[0] == 2 * (91 - 2));
}

static void test_unsigned_vector_import(void)
{
    for (size_t short_cap = 0; short_cap < 2; ++short_cap) {
        uint64_t values[] = {UINT64_MAX, 0, UINT64_C(0x8000000000000000)};
        const MeshU64VectorInput input = {.data = values, .length = sizeof values / sizeof *values}, empty = {0};
        const char *selector = "vector.u64@1", *target = "array/row-major-u64";
        MeshConfig config = mesh_config_default();
        config.budget.output_bytes = sizeof values - short_cap;
        MeshContext *ctx = NULL;
        MeshValue *v = NULL, *zero = NULL;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        assert(mesh_value_import(ctx, selector, &input, sizeof input, &v) == MESH_OK);
        assert(mesh_value_import(ctx, selector, &empty, sizeof empty, &zero) == MESH_OK);
        const MeshU64VectorInput missing = {.length = 1}, oversized = {.data = values, .length = SIZE_MAX};
        rejected_typed_input(ctx, selector, &missing, sizeof missing, v, MESH_INVALID);
        rejected_typed_input(ctx, selector, &oversized, sizeof oversized, v, MESH_BUDGET);
        MeshBlob blob = {0};
        assert(mesh_value_export(ctx, zero, target, NULL, 0, &blob) == MESH_OK && blob.size == 0);
        mesh_blob_release(ctx, &blob);
        memset(values, 0, sizeof values);
        const MeshApiStatus status = mesh_value_export(ctx, v, target, NULL, 0, &blob);
        if (short_cap) {
            assert(status == MESH_BUDGET && !blob.data && mesh_context_usage(ctx).emitted_bytes == 0);
        } else {
            const uint64_t *decoded = blob.data;
            assert(status == MESH_OK && blob.size == sizeof values);
            assert(decoded[0] == UINT64_MAX && decoded[1] == 0 && decoded[2] == UINT64_C(0x8000000000000000));
            assert(mesh_context_usage(ctx).emitted_bytes == sizeof values);
            mesh_blob_release(ctx, &blob);
        }
        mesh_value_release(zero);
        mesh_value_release(v);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
}

int main(void)
{
    MeshContext *ctx = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    test_counts(ctx);
    test_scalars(ctx);
    check_short_reduction();
    check_v2_short_reduction();
    check_v2_interval_import();
    test_bit_imports(ctx);
    check_integral_promotions(ctx);
    check_interval_promotions(ctx);
    test_modular_affine(ctx);
    test_affine_bridge_boundaries(ctx);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    check_promotion_caps();
    test_materialization_budget();
    test_binary64_export();
    test_unsigned_vector_import();
    puts("g2 arithmetic: ok");
}
