#include <mesh/formats/arithmetic.h>
#include <mesh/formats/legacy.h>

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void assert_materialized(MeshContext *ctx, const MeshValue *value, const char *expected)
{
    const MeshValue *inputs[] = {value};
    const MeshRequest materialize = {.operation_id = "count.materialize"};
    MeshPolicy dense = mesh_policy_default();
    dense.compact_only = false;
    dense.allow_dense = true;
    MeshValue *integer = NULL;
    assert(mesh_call_specialist(ctx, "S08", &materialize, inputs, 1, &dense, &integer) == MESH_OK);
    MeshBlob text = {0};
    assert(mesh_value_export(ctx, integer, "text/canonical", NULL, 0, &text) == MESH_OK);
    assert(text.size == strlen(expected) && !memcmp(text.data, expected, text.size));
    mesh_blob_release(ctx, &text);
    mesh_value_release(integer);
}

static void check_multilimb_counts(void)
{
    const uint32_t one = 1, extensive[] = {1, 0, 1};
    const MeshDyadicTermInput a_term = {0, {1, 3, extensive}}, b_term = {64, {1, 1, &one}};
    const MeshDyadicCountInput a_input = {1, &a_term}, b_input = {1, &b_term};
    const MeshRequest compare = {.operation_id = "count.compare"};
    const MeshRequest add = {.operation_id = "count.add"}, subtract = {.operation_id = "count.subtract"};
    const MeshAttr bits = {.key = "exponent", .kind = MESH_ATTR_U64, .as.u64 = 2};
    const MeshRequest scale = {"count.scale_pow2", &bits, 1};
    MeshContext *ctx = NULL;
    MeshValue *a = NULL, *b = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "count.dyadic_sparse@1", &a_input, sizeof a_input, &a) == MESH_OK);
    assert(mesh_value_import(ctx, "count.dyadic_sparse@1", &b_input, sizeof b_input, &b) == MESH_OK);
    const MeshValue *args[] = {a, b};
    MeshValue *out = NULL;
    /* (2^64 + 1) - 2^64 needs the lower coefficient to win. */
    assert(mesh_call_specialist(ctx, "S08", &compare, args, 2, NULL, &out) == MESH_OK);
    int64_t sign = 0;
    assert(mesh_value_get_i64(ctx, out, &sign) == MESH_OK && sign == 1);
    mesh_value_release(out);
    args[0] = b;
    args[1] = a;
    assert(mesh_call(ctx, &compare, args, 2, NULL, &out) == MESH_OK);
    assert(mesh_value_get_i64(ctx, out, &sign) == MESH_OK && sign == -1);
    mesh_value_release(out);
    assert(mesh_call_specialist(ctx, "S08", &subtract, args, 2, NULL, &out) == MESH_OK);
    assert_materialized(ctx, out, "-1");
    mesh_value_release(out);
    assert(mesh_call(ctx, &add, args, 2, NULL, &out) == MESH_OK);
    assert_materialized(ctx, out, "36893488147419103233");
    const MeshValue *sum[] = {out};
    MeshValue *scaled = NULL;
    assert(mesh_call_specialist(ctx, "S08", &scale, sum, 1, NULL, &scaled) == MESH_OK);
    assert_materialized(ctx, scaled, "147573952589676412932");
    mesh_value_release(scaled);
    mesh_value_release(out);

    const MeshDyadicTermInput duplicate[] = {b_term, b_term};
    const MeshDyadicCountInput invalid = {2, duplicate};
    out = a;
    assert(mesh_value_import(ctx, "count.dyadic_sparse@1", &invalid, sizeof invalid, &out) == MESH_INVALID);
    assert(out == a);
    MeshContext *foreign = NULL;
    assert(mesh_context_create(NULL, &foreign) == MESH_OK);
    assert(mesh_call_specialist(foreign, "S08", &compare, args, 2, NULL, &out) == MESH_INVALID && out == a);
    assert(mesh_context_destroy(foreign) == MESH_OK);
    mesh_value_release(b);
    mesh_value_release(a);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_count_limits(void)
{
    const uint32_t one = 1, two = 2;
    const MeshDyadicTermInput term = {100, {1, 1, &one}};
    const MeshDyadicCountInput input = {1, &term};
    const MeshRequest materialize = {.operation_id = "count.materialize"};
    MeshPolicy dense = mesh_policy_default();
    dense.compact_only = false;
    dense.allow_dense = true;
    for (size_t limit = 12; limit <= 13; ++limit) {
        MeshConfig config = mesh_config_default();
        config.budget.output_bytes = limit;
        MeshContext *ctx = NULL;
        MeshValue *value = NULL;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        assert(mesh_value_import(ctx, "count.dyadic_sparse@1", &input, sizeof input, &value) == MESH_OK);
        const MeshValue *args[] = {value};
        MeshValue *out = value;
        assert(mesh_call(ctx, &materialize, args, 1, NULL, &out) != MESH_OK && out == value);
        const MeshApiStatus status = mesh_call_specialist(ctx, "S08", &materialize, args, 1, &dense, &out);
        if (limit == 12) {
            assert(status == MESH_BUDGET && out == value && mesh_context_usage(ctx).emitted_bytes == 0);
        } else {
            assert(status == MESH_OK && mesh_context_usage(ctx).emitted_bytes == 13);
            mesh_value_release(out);
        }
        mesh_value_release(value);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
    const MeshDyadicTermInput left_term = {8192, {1, 1, &one}};
    const MeshDyadicTermInput right_terms[] = {{0, {1, 1, &one}}, {8191, {1, 1, &two}}};
    const MeshDyadicCountInput left = {1, &left_term}, right = {2, right_terms};
    const MeshRequest compare = {.operation_id = "count.compare"}, subtract = {.operation_id = "count.subtract"};
    MeshContext *ctx = NULL;
    MeshValue *a = NULL, *b = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "count.dyadic_sparse@1", &left, sizeof left, &a) == MESH_OK);
    assert(mesh_value_import(ctx, "count.dyadic_sparse@1", &right, sizeof right, &b) == MESH_OK);
    const MeshValue *operands[] = {a, b};
    MeshValue *out = a;
    assert(mesh_call_specialist(ctx, "S08", &compare, operands, 2, NULL, &out) == MESH_BUDGET && out == a);
    assert(mesh_call_specialist(ctx, "S08", &subtract, operands, 2, NULL, &out) == MESH_OK);
    assert_materialized(ctx, out, "-1");
    mesh_value_release(out);
    mesh_value_release(b);
    mesh_value_release(a);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void narrow_sign_admission(void)
{
    const uint32_t one = 1;
    const MeshDyadicTermInput terms[] = {{7, {1, 1, &one}}, {8, {1, 1, &one}}};
    const MeshDyadicCountInput inputs[] = {{1, terms}, {1, terms + 1}};
    const MeshRequest request = {"count.compare", NULL, 0};
    MeshConfig config = mesh_config_default();
    config.budget.max_coefficient_bits = 2;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *a = NULL, *b = NULL;
    assert(mesh_value_import(ctx, "count.dyadic_sparse@1", &inputs[0], sizeof inputs[0], &a) == MESH_OK);
    assert(mesh_value_import(ctx, "count.dyadic_sparse@1", &inputs[1], sizeof inputs[1], &b) == MESH_OK);
    const MeshValue *args[] = {a, b};
    MeshValue *sign = NULL;
    const MeshApiStatus status = mesh_call_specialist(ctx, "S08.compare.sparse.v1", &request, args, 2, NULL, &sign);
    if (status != MESH_OK)
        fprintf(stderr, "two-bit count comparison: %s\n", mesh_status_string(status));
    assert(status == MESH_OK);
    int64_t direction = 0;
    MeshValueInfo shape;
    assert(mesh_value_describe(sign, &shape) == MESH_OK && shape.coefficient_bits_upper == 1);
    assert(mesh_value_get_i64(ctx, sign, &direction) == MESH_OK && direction == -1);
    mesh_value_release(sign);
    mesh_value_release(b);
    mesh_value_release(a);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

enum { sparse_a, sparse_b, legacy_difference, legacy_agreement, source_count };
enum { add_count, subtract_count, compare_count, scale_count, materialize_count };

typedef struct { const char *suffix; size_t left, right; } CountOperands;
static const CountOperands count_pairs[] = {{"sparse", sparse_a, sparse_b}, {"legacy", legacy_difference, legacy_agreement},
                                            {"left", legacy_difference, sparse_b}, {"right", sparse_b, legacy_difference}};

typedef struct {
    char pin[48];
    MeshRequest request;
    size_t left, right, operands;
    MeshPolicy policy;
} CountCase;

static const MeshAttr shift67 = {.key = "exponent", .kind = MESH_ATTR_U64, .as.u64 = 67};

static CountCase count_case(size_t operation, const CountOperands *operands)
{
    const char *names[] = {"count.add", "count.subtract", "count.compare", "count.scale_pow2", "count.materialize"};
    CountCase test = {.left = operands->left, .right = operands->right, .operands = operation <= compare_count ? 2 : 1,
                      .policy = mesh_policy_default()};
    const bool scaling = operation == scale_count;
    test.request = (MeshRequest){names[operation], scaling ? &shift67 : NULL, scaling ? 1u : 0u};
    const int length = snprintf(test.pin, sizeof test.pin, "S08.%s.%s.v1", names[operation] + sizeof "count." - 1,
                                operands->suffix);
    assert(length > 0 && (size_t)length < sizeof test.pin);
    if (operation == materialize_count) {
        test.policy.compact_only = false;
        test.policy.allow_dense = true;
    }
    return test;
}

static MeshApiStatus wide_count(MeshContext *ctx, size_t which, MeshValue **out)
{
    const uint32_t one = 1, three = 3, seven = 7;
    const uint32_t full[] = {UINT32_MAX, UINT32_MAX, UINT32_MAX, UINT32_MAX},
                   large_a[] = {5, 0, 0, 1}, large_b[] = {4, 0, 0, 1},
                   offset[] = {9, 0, 1}, short_full[] = {UINT32_MAX, UINT32_MAX};
    const MeshDyadicTermInput a[] = {{0, {1, 4, full}}, {32, {-1, 4, large_a}}, {128, {1, 1, &seven}},
                                     {193, {-1, 3, offset}}, {260, {1, 1, &three}}};
    const MeshDyadicTermInput b[] = {{0, {1, 1, &one}}, {32, {1, 4, large_b}}, {128, {-1, 1, &seven}},
                                     {194, {1, 2, short_full}}, {260, {-1, 1, &three}}};
    const MeshDyadicCountInput input = {5, which == sparse_a ? a : b};
    return mesh_value_import(ctx, "count.dyadic_sparse@1", &input, sizeof input, out);
}

static MeshApiStatus legacy_count_pair(MeshContext *ctx, MeshValue **difference, MeshValue **agreement)
{
    const MeshIntegerAffine a = {1, 0}, b = {3, 0};
    const MeshAttr bits = {.key = "bits", .kind = MESH_ATTR_U64, .as.u64 = 8};
    const MeshRequest request = {"map.compare", &bits, 1};
    MeshValue *first = NULL, *second = NULL, *tuple = NULL;
    MeshApiStatus status = mesh_value_import(ctx, "legacy.integer_affine@1", &a, sizeof a, &first);
    if (status == MESH_OK)
        status = mesh_value_import(ctx, "legacy.integer_affine@1", &b, sizeof b, &second);
    const MeshValue *args[] = {first, second};
    if (status == MESH_OK)
        status = mesh_call_specialist(ctx, "S01.affine.compare.v1", &request, args, 2, NULL, &tuple);
    if (status == MESH_OK)
        status = mesh_tuple_get(ctx, tuple, 0, agreement);
    if (status == MESH_OK)
        status = mesh_tuple_get(ctx, tuple, 1, difference);
    mesh_value_release(tuple);
    mesh_value_release(second);
    mesh_value_release(first);
    return status;
}

static MeshApiStatus count_sources(MeshContext *ctx, MeshValue **values)
{
    MeshApiStatus status = wide_count(ctx, sparse_a, &values[sparse_a]);
    if (status == MESH_OK)
        status = wide_count(ctx, sparse_b, &values[sparse_b]);
    if (status == MESH_OK)
        status = legacy_count_pair(ctx, &values[legacy_difference], &values[legacy_agreement]);
    return status;
}

static MeshApiStatus pinned_count(MeshContext *ctx, const CountCase *test, MeshValue *const *values, MeshValue **out)
{
    const MeshValue *args[] = {values[test->left], values[test->right]};
    return mesh_call_specialist(ctx, test->pin, &test->request, args, test->operands, &test->policy, out);
}

static MeshValue *count_result(MeshContext *ctx, const CountCase *test, MeshValue *const *values)
{
    MeshValue *out = NULL;
    const MeshApiStatus status = pinned_count(ctx, test, values, &out);
    if (status != MESH_OK)
        fprintf(stderr, "%s failed: %s (%s)\n", test->pin, mesh_status_string(status), mesh_context_diagnostic(ctx).message);
    assert(status == MESH_OK && out);
    return out;
}

static void result_text(MeshContext *ctx, const MeshValue *value, const char *expected)
{
    MeshBlob text = {0};
    assert(mesh_value_export(ctx, value, "text/canonical", NULL, 0, &text) == MESH_OK);
    assert(text.size == strlen(expected) && !memcmp(text.data, expected, text.size));
    mesh_blob_release(ctx, &text);
}

static void count_registrations(void)
{
    /* Decimal values are independent signed-integer evaluations of the
     * imported sums. The legacy operand counts 256 - 2 disagreements. */
    const char *add[] = {"231584178474632390709045731838868838902492884387633405388126722845044973240320",
                         "256", "-5094851926441912598662231747323814668601264177182541114181323365770607271608065",
                         "-5094851926441912598662231747323814668601264177182541114181323365770607271608065"};
    const char *sub[] = {"10421288031358457588033509226486498176105021238752715633750773454386259516456958",
                         "252", "5094851926441912598662231747323814668601264177182541114181323365770607271608573",
                         "-5094851926441912598662231747323814668601264177182541114181323365770607271608573"};
    const char *materialized[] = {"5326436104916544989371277479162683507503757061570174519569450088615652244848639", "254"};
    const char *shifted[] = {"786043229218894910304693927020221646033152560083178814732415238094421078058394844068744211822804992",
                             "37483783957777808883712"};
    const int64_t signs[] = {1, 1, 1, -1};
    MeshContext *ctx = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    MeshValue *values[source_count] = {0};
    assert(count_sources(ctx, values) == MESH_OK);
    for (size_t i = 0; i < sizeof count_pairs / sizeof count_pairs[0]; ++i) {
        const CountOperands *operands = &count_pairs[i];
        const CountCase plus = count_case(add_count, operands), minus = count_case(subtract_count, operands),
                        compare = count_case(compare_count, operands);
        MeshValue *out = count_result(ctx, &plus, values);
        assert_materialized(ctx, out, add[i]);
        if (!i) {
            MeshValueInfo info;
            assert(mesh_value_describe(out, &info) == MESH_OK && info.terms_upper == 4 && info.coefficient_bits_upper == 129);
            result_text(ctx, out, "340282366920938463463374607431768211456*2^0 + -1*2^32 + "
                                 "-18446744073709551625*2^193 + 18446744073709551615*2^194");
        }
        printf("registration_oracle %s inputs=3,3 domain=3 case=signed-count-arithmetic checks=1\n", plus.pin);
        mesh_value_release(out);
        out = count_result(ctx, &minus, values);
        assert_materialized(ctx, out, sub[i]);
        printf("registration_oracle %s inputs=3,3 domain=3 case=signed-count-arithmetic checks=1\n", minus.pin);
        mesh_value_release(out);
        out = count_result(ctx, &compare, values);
        int64_t sign = 0;
        assert(mesh_value_get_i64(ctx, out, &sign) == MESH_OK && sign == signs[i]);
        printf("registration_oracle %s inputs=3,3 domain=3 case=signed-count-order checks=1\n", compare.pin);
        mesh_value_release(out);
    }
    for (size_t i = 0; i < 2; ++i) {
        const CountCase materialize = count_case(materialize_count, &count_pairs[i]),
                        scale = count_case(scale_count, &count_pairs[i]);
        MeshValue *out = count_result(ctx, &materialize, values);
        result_text(ctx, out, materialized[i]);
        printf("registration_oracle %s inputs=3 domain=3 case=signed-count-materialization checks=1\n", materialize.pin);
        mesh_value_release(out);
        out = count_result(ctx, &scale, values);
        assert_materialized(ctx, out, shifted[i]);
        printf("registration_oracle %s inputs=3 domain=3 case=signed-count-scaling checks=1\n", scale.pin);
        mesh_value_release(out);
    }
    for (size_t i = 0; i < source_count; ++i)
        mesh_value_release(values[i]);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static size_t list_count_cases(CountCase cases[16])
{
    size_t count = 0;
    for (size_t operation = add_count; operation <= materialize_count; ++operation) {
        const size_t variants = operation <= compare_count ? 4 : 2;
        for (size_t i = 0; i < variants; ++i)
            cases[count++] = count_case(operation, &count_pairs[i]);
    }
    return count;
}

static void count_rejected(MeshContext *ctx, const CountCase *test, MeshValue *const *values, MeshApiStatus expected)
{
    const MeshAccounting before = mesh_context_usage(ctx);
    MeshValue *out = values[sparse_a];
    const MeshApiStatus status = pinned_count(ctx, test, values, &out);
    if (status != expected)
        fprintf(stderr, "%s wanted %s, got %s\n", test->pin, mesh_status_string(expected), mesh_status_string(status));
    assert(status == expected && out == values[sparse_a]);
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(before.live_bytes == after.live_bytes && before.emitted_bytes == after.emitted_bytes);
}

static void import_rejected(MeshContext *ctx, const MeshDyadicCountInput *input, size_t size, MeshValue *sentinel,
                            MeshApiStatus expected)
{
    const MeshAccounting before = mesh_context_usage(ctx);
    MeshValue *out = sentinel;
    assert(mesh_value_import(ctx, "count.dyadic_sparse@1", input, size, &out) == expected && out == sentinel);
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(before.live_bytes == after.live_bytes && before.emitted_bytes == after.emitted_bytes);
}

static void count_guards(void)
{
    MeshContext *ctx = NULL, *foreign = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK && mesh_context_create(NULL, &foreign) == MESH_OK);
    MeshValue *local[source_count] = {0}, *remote[source_count] = {0};
    assert(count_sources(ctx, local) == MESH_OK && count_sources(foreign, remote) == MESH_OK);
    const MeshAccounting remote_before = mesh_context_usage(foreign);
    const uint32_t one = 1, padded[] = {1, 0};
    const MeshDyadicTermInput wrong[] = {{0, {0, 0, NULL}}, {0, {1, 0, NULL}}, {0, {2, 1, &one}},
                                        {0, {1, 2, padded}}, {0, {1, 1, NULL}}};
    for (size_t i = 0; i < sizeof wrong / sizeof wrong[0]; ++i) {
        const MeshDyadicCountInput input = {1, wrong + i};
        import_rejected(ctx, &input, sizeof input, local[sparse_a], MESH_INVALID);
    }
    const MeshDyadicTermInput descending[] = {{9, {1, 1, &one}}, {8, {1, 1, &one}}};
    const MeshDyadicCountInput unsorted = {2, descending}, missing = {1, NULL}, oversized = {SIZE_MAX, descending};
    import_rejected(ctx, &unsorted, sizeof unsorted, local[sparse_a], MESH_INVALID);
    import_rejected(ctx, &missing, sizeof missing, local[sparse_a], MESH_INVALID);
    import_rejected(ctx, &oversized, sizeof oversized, local[sparse_a], MESH_BUDGET);
    import_rejected(ctx, &unsorted, sizeof unsorted - 1, local[sparse_a], MESH_INVALID);

    const MeshAttr bad_attr = {.key = "exponent", .kind = MESH_ATTR_I64, .as.i64 = 1};
    CountCase cases[16];
    const size_t count = list_count_cases(cases);
    for (size_t i = 0; i < count; ++i) {
        const CountCase *normal = &cases[i];
        MeshValue *args[source_count];
        memcpy(args, local, sizeof args);
        args[normal->left] = remote[normal->left];
        count_rejected(ctx, normal, args, MESH_INVALID);
        if (normal->operands == 2) {
            args[normal->left] = local[normal->left];
            args[normal->right] = remote[normal->right];
            count_rejected(ctx, normal, args, MESH_INVALID);
        }
        CountCase wrong_request = *normal;
        wrong_request.request.attrs = &bad_attr;
        wrong_request.request.attr_count = 1;
        count_rejected(ctx, &wrong_request, local, MESH_INVALID);
    }
    const MeshAccounting remote_after = mesh_context_usage(foreign);
    assert(remote_before.live_bytes == remote_after.live_bytes && remote_before.charged_work == remote_after.charged_work);
    for (size_t i = 0; i < source_count; ++i) {
        mesh_value_release(remote[i]);
        mesh_value_release(local[i]);
    }
    assert(mesh_context_destroy(foreign) == MESH_OK && mesh_context_destroy(ctx) == MESH_OK);
}

static void comparison_fallback_boundary(void)
{
    const uint32_t one = 1, two = 2;
    const uint64_t origin[] = {0, UINT64_MAX - 4093};
    const CountCase compare = count_case(compare_count, &count_pairs[0]);
    MeshContext *ctx = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    for (size_t i = 0; i < sizeof origin / sizeof origin[0]; ++i)
        for (uint64_t gap = 4092; gap <= 4093; ++gap) {
            const MeshDyadicTermInput high = {origin[i] + gap, {1, 1, &one}};
            const MeshDyadicTermInput low[] = {{origin[i], {1, 1, &one}}, {origin[i] + gap - 1, {1, 1, &two}}};
            const MeshDyadicCountInput input_a = {1, &high}, input_b = {2, low};
            MeshValue *values[source_count] = {0};
            assert(mesh_value_import(ctx, "count.dyadic_sparse@1", &input_a, sizeof input_a, &values[sparse_a]) == MESH_OK);
            assert(mesh_value_import(ctx, "count.dyadic_sparse@1", &input_b, sizeof input_b, &values[sparse_b]) == MESH_OK);
            if (gap == 4092) {
                MeshValue *out = count_result(ctx, &compare, values);
                int64_t sign = 0;
                assert(mesh_value_get_i64(ctx, out, &sign) == MESH_OK && sign == -1);
                mesh_value_release(out);
            } else {
                count_rejected(ctx, &compare, values, MESH_BUDGET);
            }
            mesh_value_release(values[sparse_b]);
            mesh_value_release(values[sparse_a]);
        }
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void count_representation_caps(void)
{
    const CountCase add = count_case(add_count, &count_pairs[0]), materialize = count_case(materialize_count, &count_pairs[0]);
    for (size_t cap = 0; cap < 4; ++cap)
        for (size_t step = 0; step < 2; ++step) {
            MeshConfig config = mesh_config_default();
            if (!cap)
                config.budget.max_terms = 9 + step;
            else if (cap == 1)
                config.budget.max_coefficient_bits = 128 + step;
            else if (cap == 2)
                config.budget.max_coefficient_bits = 390 + step;
            else
                config.budget.output_bytes = 48 + step;
            MeshContext *ctx = NULL;
            assert(mesh_context_create(&config, &ctx) == MESH_OK);
            MeshValue *values[source_count] = {0};
            assert(wide_count(ctx, sparse_a, &values[sparse_a]) == MESH_OK);
            assert(wide_count(ctx, sparse_b, &values[sparse_b]) == MESH_OK);
            const CountCase *test = cap < 2 ? &add : &materialize;
            if (!step) {
                count_rejected(ctx, test, values, MESH_BUDGET);
            } else {
                MeshValue *out = count_result(ctx, test, values);
                MeshValueInfo info;
                assert(mesh_value_describe(out, &info) == MESH_OK);
                assert(info.coefficient_bits_upper == (cap < 2 ? 129u : 262u));
                const size_t emitted = mesh_context_usage(ctx).emitted_bytes;
                assert(emitted == (cap < 2 ? 0u : 33u));
                mesh_value_release(out);
            }
            mesh_value_release(values[sparse_b]);
            mesh_value_release(values[sparse_a]);
            assert(mesh_context_destroy(ctx) == MESH_OK);
        }
}

static void alternate_zero_and_copy(void)
{
    uint32_t magnitude[] = {0, 0, 0, 0, 1};
    const uint32_t one = 1;
    MeshDyadicTermInput terms[] = {{0, {-1, 5, magnitude}}, {128, {1, 1, &one}}};
    const MeshDyadicCountInput noncanonical = {2, terms}, empty = {0, NULL};
    MeshContext *ctx = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    MeshValue *values[source_count] = {0};
    assert(mesh_value_import(ctx, "count.dyadic_sparse@1", &noncanonical, sizeof noncanonical, &values[sparse_a]) == MESH_OK);
    assert(mesh_value_import(ctx, "count.dyadic_sparse@1", &empty, sizeof empty, &values[sparse_b]) == MESH_OK);
    magnitude[4] = 2;
    terms[1].exponent = 137;
    const CountCase compare = count_case(compare_count, &count_pairs[0]);
    MeshValue *sign = count_result(ctx, &compare, values);
    int64_t actual = 9;
    assert(mesh_value_get_i64(ctx, sign, &actual) == MESH_OK && actual == 0);
    mesh_value_release(sign);
    assert_materialized(ctx, values[sparse_a], "0");
    const CountOperands empty_shift = {"sparse", sparse_b, sparse_a};
    const MeshAttr huge_shift = {.key = "exponent", .kind = MESH_ATTR_U64, .as.u64 = UINT64_MAX};
    CountCase scale = count_case(scale_count, &empty_shift);
    scale.request.attrs = &huge_shift;
    MeshValue *scaled = count_result(ctx, &scale, values);
    result_text(ctx, scaled, "0");
    mesh_value_release(scaled);
    scale.left = sparse_a;
    count_rejected(ctx, &scale, values, MESH_RANGE);
    mesh_value_release(values[sparse_b]);
    mesh_value_release(values[sparse_a]);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

typedef struct { size_t calls, fail_at, live; } CountFault;

static void *count_alloc(void *state, size_t bytes)
{
    CountFault *fault = state;
    if (++fault->calls == fault->fail_at)
        return NULL;
    void *memory = malloc(bytes);
    assert(memory != NULL);
    ++fault->live;
    return memory;
}

static void *count_realloc(void *state, void *memory, size_t bytes)
{
    if (!memory)
        return count_alloc(state, bytes);
    CountFault *fault = state;
    if (++fault->calls == fault->fail_at)
        return NULL;
    void *updated = realloc(memory, bytes);
    assert(updated != NULL);
    return updated;
}

static void count_free(void *state, void *memory)
{
    CountFault *fault = state;
    assert(memory != NULL && fault->live);
    --fault->live;
    free(memory);
}

typedef struct { MeshApiStatus status; size_t work, allocations; } CountTrial;

static CountTrial count_trial(const CountCase *test, MeshConfig config, size_t fail_on)
{
    CountFault fault = {0};
    config.allocator = (MeshAllocator){&fault, count_alloc, count_realloc, count_free};
    MeshContext *ctx = NULL;
    CountTrial trial = {mesh_context_create(&config, &ctx), 0, 0};
    if (trial.status != MESH_OK) {
        assert(!ctx && !fault.live && !fail_on);
        return trial;
    }
    MeshValue *values[source_count] = {0};
    trial.status = count_sources(ctx, values);
    if (trial.status == MESH_OK) {
        MeshValue *out = values[sparse_a];
        const MeshAccounting before = mesh_context_usage(ctx);
        const size_t prior = fault.calls, live = fault.live;
        fault.fail_at = fail_on ? prior + fail_on : 0;
        trial.status = pinned_count(ctx, test, values, &out);
        trial.allocations = fault.calls - prior;
        if (trial.status == MESH_OK) {
            assert(out != values[sparse_a]);
            mesh_value_release(out);
        } else {
            assert(out == values[sparse_a]);
        }
        const MeshAccounting after = mesh_context_usage(ctx);
        assert(after.live_bytes == before.live_bytes && fault.live == live);
        if (trial.status != MESH_OK || !test->policy.allow_dense)
            assert(after.emitted_bytes == before.emitted_bytes);
        if (fail_on) {
            if (trial.status != MESH_NOMEM)
                fprintf(stderr, "%s fault %zu of %zu calls: %s\n", test->pin, fail_on, trial.allocations,
                        mesh_status_string(trial.status));
            assert(trial.status == MESH_NOMEM && trial.allocations >= fail_on && after.charged_work > before.charged_work);
        }
    } else {
        assert(!fail_on);
    }
    trial.work = mesh_context_usage(ctx).charged_work;
    for (size_t i = 0; i < source_count; ++i)
        mesh_value_release(values[i]);
    assert(mesh_context_destroy(ctx) == MESH_OK && !fault.live);
    return trial;
}

static size_t count_import_faults(void)
{
    MeshConfig config = mesh_config_default();
    CountFault fault = {0};
    config.allocator = (MeshAllocator){&fault, count_alloc, count_realloc, count_free};
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    const uint32_t full[] = {UINT32_MAX, UINT32_MAX, UINT32_MAX, UINT32_MAX}, wide[] = {9, 0, 1};
    const MeshDyadicTermInput terms[] = {{0, {1, 4, full}}, {17, {-1, 3, wide}}, {256, {1, 3, wide}}};
    const MeshDyadicCountInput fixtures[] = {{0, NULL}, {3, terms}};
    MeshValue *sentinel = NULL;
    assert(wide_count(ctx, sparse_a, &sentinel) == MESH_OK);
    size_t faults = 0;
    for (size_t i = 0; i < sizeof fixtures / sizeof fixtures[0]; ++i) {
        MeshValue *value = NULL;
        const size_t before = fault.calls, live = fault.live;
        assert(mesh_value_import(ctx, "count.dyadic_sparse@1", &fixtures[i], sizeof fixtures[i], &value) == MESH_OK);
        const size_t calls = fault.calls - before;
        mesh_value_release(value);
        assert(calls > 0 && fault.live == live);
        for (size_t j = 1; j <= calls; ++j) {
            fault.fail_at = fault.calls + j;
            const size_t work = mesh_context_usage(ctx).charged_work;
            import_rejected(ctx, &fixtures[i], sizeof fixtures[i], sentinel, MESH_NOMEM);
            assert(fault.calls >= fault.fail_at && fault.live == live && mesh_context_usage(ctx).charged_work >= work);
            fault.fail_at = 0;
        }
        faults += calls;
    }
    mesh_value_release(sentinel);
    assert(mesh_context_destroy(ctx) == MESH_OK && !fault.live);
    return faults;
}

static void count_resources(void)
{
    const size_t imports = count_import_faults();
    CountCase cases[16];
    const size_t count = list_count_cases(cases);
    size_t calls = 0;
    for (size_t i = 0; i < count; ++i) {
        const CountCase *test = &cases[i];
        MeshConfig config = mesh_config_default();
        config.budget.work_units = SIZE_MAX;
        const CountTrial baseline = count_trial(test, config, 0);
        assert(baseline.status == MESH_OK && baseline.allocations > 0 && baseline.work > 1);
        for (size_t j = 1; j <= baseline.allocations; ++j)
            assert(count_trial(test, config, j).status == MESH_NOMEM);
        calls += baseline.allocations;
        config.budget.work_units = baseline.work;
        assert(count_trial(test, config, 0).status == MESH_OK);
        config.budget.work_units = baseline.work - 1;
        assert(count_trial(test, config, 0).status == MESH_BUDGET);
        config.budget.work_units = SIZE_MAX;
        size_t refused = 0, admitted = config.budget.live_bytes;
        while (admitted - refused > 1) {
            config.budget.live_bytes = refused + (admitted - refused) / 2;
            const MeshApiStatus status = count_trial(test, config, 0).status;
            if (status == MESH_OK)
                admitted = config.budget.live_bytes;
            else {
                assert(status == MESH_BUDGET);
                refused = config.budget.live_bytes;
            }
        }
        assert(refused > 0);
        config.budget.live_bytes = refused;
        assert(count_trial(test, config, 0).status == MESH_BUDGET);
        config.budget.live_bytes = admitted;
        assert(count_trial(test, config, 0).status == MESH_OK);
    }
    printf("S08 exercised %zu count import and %zu call allocation failures across %zu registrations.\n", imports, calls, count);
}

/* Work model experiment. Input coefficients always have the same widths.
 * Increasing the exponents changes the count size without adding terms. */
int main(void)
{
    check_multilimb_counts();
    check_count_limits();
    narrow_sign_admission();
    count_registrations();
    count_guards();
    comparison_fallback_boundary();
    count_representation_caps();
    alternate_zero_and_copy();
    count_resources();
    const uint64_t exponents[] = {4, 8, 16, 64, 128, 1000000, UINT64_C(1000000000000), UINT64_MAX - 17};
    const uint32_t seeds[] = {5, 6, 7};
    const uint32_t four = 4;
    const MeshRequest compare = {.operation_id = "count.compare"};
    const MeshAttr shift = {.key = "exponent", .kind = MESH_ATTR_U64, .as.u64 = 17};
    const MeshRequest scale = {"count.scale_pow2", &shift, 1};
    puts("count sweep (mesh.work.v1): exponent stored_bytes import_work compare_work shift_work peak_bytes "
         "export_work emitted_bytes");
    for (size_t trial = 0; trial < sizeof seeds / sizeof seeds[0]; ++trial) {
        size_t reference_import = 0, reference_compare = 0, reference_shift = 0, reference_peak = 0;
        for (size_t i = 0; i < sizeof exponents / sizeof exponents[0]; ++i) {
            MeshContext *ctx = NULL;
            assert(mesh_context_create(NULL, &ctx) == MESH_OK);
            const MeshDyadicTermInput terms[] = {
                {0, {-1, 1, &four}},
                {exponents[i], {1, 1, &seeds[trial]}},
            };
            const MeshDyadicCountInput input = {2, terms}, empty = {0};
            MeshValue *count = NULL, *zero = NULL, *sign = NULL, *result = NULL;
            assert(mesh_value_import(ctx, "count.dyadic_sparse@1", &input, sizeof input, &count) ==
                   MESH_OK);
            const size_t import_work = mesh_context_usage(ctx).charged_work;
            assert(mesh_value_import(ctx, "count.dyadic_sparse@1", &empty, sizeof empty, &zero) == MESH_OK);
            const MeshValue *args[] = {count, zero};
            const size_t before_compare = mesh_context_usage(ctx).charged_work;
            assert(mesh_call(ctx, &compare, args, 2, NULL, &sign) == MESH_OK);
            const size_t compare_work = mesh_context_usage(ctx).charged_work - before_compare;
            int64_t signed_result;
            assert(mesh_value_get_i64(ctx, sign, &signed_result) == MESH_OK && signed_result == 1);
            const size_t before_shift = mesh_context_usage(ctx).charged_work;
            assert(mesh_call(ctx, &scale, args, 1, NULL, &result) == MESH_OK);
            const MeshAccounting pre_export = mesh_context_usage(ctx);
            const size_t shift_work = pre_export.charged_work - before_shift;
            MeshValueInfo info;
            assert(mesh_value_describe(result, &info) == MESH_OK && info.terms_upper == 2);
            MeshBlob text = {0};
            assert(mesh_value_export(ctx, result, "text/canonical", NULL, 0, &text) == MESH_OK);
            const MeshAccounting exported = mesh_context_usage(ctx);
            if (!i) {
                reference_import = import_work;
                reference_compare = compare_work;
                reference_shift = shift_work;
                reference_peak = pre_export.peak_bytes;
            }
            assert(import_work == reference_import && compare_work == reference_compare &&
                   shift_work == reference_shift && pre_export.peak_bytes == reference_peak);
            printf("%" PRIu64 " %zu %zu %zu %zu %zu %zu %zu\n", exponents[i], info.stored_bytes,
                   import_work, compare_work, shift_work, pre_export.peak_bytes,
                   exported.charged_work - pre_export.charged_work,
                   exported.emitted_bytes - pre_export.emitted_bytes);
            mesh_blob_release(ctx, &text);
            mesh_value_release(result);
            mesh_value_release(sign);
            mesh_value_release(zero);
            mesh_value_release(count);
            assert(mesh_context_destroy(ctx) == MESH_OK);
        }
    }
}
