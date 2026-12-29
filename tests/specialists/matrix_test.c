#include <mesh/mesh.h>
#include <mesh/formats/matrix.h>
#include <mesh/formats/vector.h>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int64_t at(MeshContext *ctx, MeshValue *v, uint64_t i)
{
    MeshAttr a = {.key = "index", .kind = MESH_ATTR_U64, .as.u64 = i};
    MeshRequest req = {"vector.entry", &a, 1};
    const MeshValue *args[] = {v};
    MeshValue *s = NULL;
    int64_t x = 0;
    assert(mesh_call(ctx, &req, args, 1, NULL, &s) == MESH_OK);
    assert(mesh_value_get_i64(ctx, s, &x) == MESH_OK);
    mesh_value_release(s);
    return x;
}
static MeshValue *call(MeshContext *ctx, const char *op, MeshValue *a, MeshValue *b)
{
    MeshRequest req = {op, NULL, 0};
    const MeshValue *args[] = {a, b};
    MeshValue *out = NULL;
    MeshApiStatus s = mesh_call(ctx, &req, args, b ? 2 : 1, NULL, &out);
    if (s != MESH_OK) {
        MeshDiagnostic d = mesh_context_diagnostic(ctx);
        fprintf(stderr, "%s: %d %s\n", op, s, d.message);
    }
    assert(s == MESH_OK);
    return out;
}

static void check_certified_diagonal(void)
{
    const char *selector = "linear.dense_diagonal_certified@1";
    int64_t dense[] = {2, 0, 0, 0, -3, 0, 0, 0, 5};
    MeshCertifiedDiagonalI64Input input = {3, dense, 9};
    MeshContext *ctx = NULL;
    MeshValue *diagonal = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, selector, &input, sizeof input, &diagonal) == MESH_OK);
    const size_t admitted_work = mesh_context_usage(ctx).charged_work;
    MeshValueInfo info;
    assert(mesh_value_describe(diagonal, &info) == MESH_OK);
    assert(!strcmp(info.format_id, "linear.banded@1") && info.domain == MESH_DOMAIN_Z &&
           info.coefficient_bits_upper == 3);

    const uint32_t one = 1, two = 2;
    const MeshNumberInput entries[] = {{.numerator = {1, 1, &one}}, {.numerator = {1, 1, &two}},
                                      {.numerator = {-1, 1, &one}}};
    const MeshNumericVectorInput vector_input = {MESH_DOMAIN_Z, 3, NULL, entries};
    MeshValue *vector = NULL;
    assert(mesh_value_import(ctx, "vector.number@1", &vector_input, sizeof vector_input, &vector) == MESH_OK);
    dense[4] = 100;
    MeshValue *applied = call(ctx, "linear.apply", diagonal, vector);
    assert(at(ctx, applied, 0) == 2 && at(ctx, applied, 1) == -6 && at(ctx, applied, 2) == -5);
    mesh_value_release(applied);
    mesh_value_release(vector);
    dense[4] = -3;

    dense[7] = -1;
    MeshValue *untouched = diagonal;
    const MeshAccounting before = mesh_context_usage(ctx);
    assert(mesh_value_import(ctx, selector, &input, sizeof input, &untouched) == MESH_INVALID);
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(untouched == diagonal && after.live_bytes == before.live_bytes && after.charged_work > before.charged_work);
    dense[7] = 0;
    input.value_count = 8;
    assert(mesh_value_import(ctx, selector, &input, sizeof input, &untouched) == MESH_INVALID && untouched == diagonal);
    input.dimension = SIZE_MAX;
    assert(mesh_value_import(ctx, selector, &input, sizeof input, &untouched) == MESH_RANGE && untouched == diagonal);
    mesh_value_release(diagonal);

    const MeshCertifiedDiagonalI64Input empty = {0, NULL, 0};
    diagonal = NULL;
    assert(mesh_value_import(ctx, selector, &empty, sizeof empty, &diagonal) == MESH_OK);
    mesh_value_release(diagonal);
    const int64_t low = INT64_MIN;
    const MeshCertifiedDiagonalI64Input edge = {1, &low, 1};
    const MeshNumericVectorInput unit = {MESH_DOMAIN_Z, 1, NULL, entries};
    assert(mesh_value_import(ctx, selector, &edge, sizeof edge, &diagonal) == MESH_OK);
    assert(mesh_value_import(ctx, "vector.number@1", &unit, sizeof unit, &vector) == MESH_OK);
    applied = call(ctx, "linear.apply", diagonal, vector);
    assert(at(ctx, applied, 0) == INT64_MIN);
    mesh_value_release(applied);
    mesh_value_release(vector);
    mesh_value_release(diagonal);
    assert(mesh_context_destroy(ctx) == MESH_OK);

    input.dimension = 3;
    input.value_count = 9;
    MeshConfig limited = mesh_config_default();
    limited.budget.work_units = admitted_work - 1;
    diagonal = NULL;
    assert(mesh_context_create(&limited, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, selector, &input, sizeof input, &diagonal) == MESH_BUDGET && !diagonal);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    limited.budget.work_units = admitted_work;
    assert(mesh_context_create(&limited, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, selector, &input, sizeof input, &diagonal) == MESH_OK);
    mesh_value_release(diagonal);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_dense_vector_fallback(void)
{
    const uint32_t one = 1, two = 2, three = 3, five = 5, seven = 7;
    const uint64_t labels[] = {23, 17}, wrong_labels[] = {17, 23};
    const MeshNumberInput left[] = {
        {.numerator = {1, 1, &one}, .denominator = {1, 1, &two}},
        {.numerator = {-1, 1, &two}, .denominator = {1, 1, &three}},
    };
    const MeshNumberInput right[] = {
        {.numerator = {1, 1, &five}, .denominator = {1, 1, &seven}},
        {.numerator = {1, 1, &three}, .denominator = {1, 1, &five}},
    };
    const MeshNumericVectorInput x = {MESH_DOMAIN_Q, 2, labels, left};
    MeshNumericVectorInput y = {MESH_DOMAIN_Q, 2, labels, right};
    const MeshRequest sum = {.operation_id = "function.sum"}, dot = {.operation_id = "function.contract"};
    MeshContext *ctx = NULL;
    MeshValue *u = NULL, *v = NULL, *wrong = NULL, *empty = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "vector.number@1", &x, sizeof x, &u) == MESH_OK);
    assert(mesh_value_import(ctx, "vector.number@1", &y, sizeof y, &v) == MESH_OK);
    y.axis_ids = wrong_labels;
    assert(mesh_value_import(ctx, "vector.number@1", &y, sizeof y, &wrong) == MESH_OK);
    const MeshNumericVectorInput zero = {.domain = MESH_DOMAIN_Q};
    assert(mesh_value_import(ctx, "vector.number@1", &zero, sizeof zero, &empty) == MESH_OK);
    const MeshValue *args[] = {u, v};
    MeshValue *result = u;
    assert(mesh_call(ctx, &dot, args, 2, NULL, &result) == MESH_NO_ROUTE && result == u);
    MeshPolicy allow = mesh_policy_default();
    allow.allow_dense = true;
    assert(mesh_call(ctx, &dot, args, 2, &allow, &result) == MESH_NO_ROUTE && result == u);
    allow.compact_only = false;
    const MeshValue *mismatched[] = {u, wrong};
    assert(mesh_call_specialist(ctx, "mesh.vector.contract.v1", &dot, mismatched, 2, &allow,
                                &result) == MESH_INVALID && result == u);
    assert(mesh_call_specialist(ctx, "mesh.vector.contract.v1", &dot, args, 2, &allow, &result) == MESH_OK);
    MeshBlob blob = {0};
    assert(mesh_value_export(ctx, result, "text/canonical", NULL, 0, &blob) == MESH_OK);
    assert(!strcmp(blob.data, "-3/70")); /* 5/14 - 2/5 */
    puts("registration_oracle mesh.vector.contract.v1 inputs=4,4 domain=4 case=signed-dense-dot-product checks=1");
    mesh_blob_release(ctx, &blob);
    mesh_value_release(result);
    assert(mesh_call(ctx, &sum, args, 1, &allow, &result) == MESH_OK);
    assert(mesh_value_export(ctx, result, "text/canonical", NULL, 0, &blob) == MESH_OK);
    assert(!strcmp(blob.data, "-1/6"));
    mesh_blob_release(ctx, &blob);
    mesh_value_release(result);

    const MeshValue *no_entries[] = {empty, empty};
    assert(mesh_call(ctx, &dot, no_entries, 2, &allow, &result) == MESH_OK);
    int64_t integer = -1;
    assert(mesh_value_get_i64(ctx, result, &integer) == MESH_OK && integer == 0);
    mesh_value_release(result);

    MeshGraph *graph = NULL;
    MeshPlan *plan = NULL;
    MeshNodeId slots[2], result_id;
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    assert(mesh_graph_input(graph, 0, &slots[0]) == MESH_OK);
    assert(mesh_graph_input(graph, 1, &slots[1]) == MESH_OK);
    assert(mesh_graph_add(graph, &dot, slots, 2, &result_id) == MESH_OK);
    assert(mesh_graph_set_outputs(graph, &result_id, 1) == MESH_OK);
    assert(mesh_plan_compile(ctx, graph, args, 2, &allow, &plan) == MESH_OK);
    assert(mesh_plan_explain(ctx, plan, &blob) == MESH_OK);
    assert(strstr(blob.data, "mesh.vector.contract.v1") && strstr(blob.data, "fallback=dense"));
    mesh_blob_release(ctx, &blob);
    assert(mesh_plan_run(ctx, plan, args, 2, &result, 1) == MESH_OK);
    assert(mesh_value_export(ctx, result, "text/canonical", NULL, 0, &blob) == MESH_OK);
    assert(!strcmp(blob.data, "-3/70"));
    mesh_blob_release(ctx, &blob);
    mesh_value_release(result);
    mesh_plan_release(plan);
    mesh_graph_release(graph);
    mesh_value_release(empty);
    mesh_value_release(wrong);
    mesh_value_release(v);
    mesh_value_release(u);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

/* Small exact oracles use one shared power-of-two denominator. The integer
 * numerators below are small enough for ordinary C arithmetic. */
typedef struct {
    size_t rows, columns;
    uint32_t denominator;
    int numerators[9];
} DenseOracle;

static void make_numbers(MeshDomain domain, const int *values, size_t n, const uint32_t *denominator,
                         uint32_t *magnitudes, MeshNumberInput *out)
{
    for (size_t i = 0; i < n; ++i) {
        const int value = values[i];
        magnitudes[i] = (uint32_t)(value < 0 ? -value : value);
        out[i] = (MeshNumberInput){0};
        if (domain == MESH_DOMAIN_INTERVAL) {
            const double exact = value / (double)*denominator;
            out[i].interval = (MeshInterval){exact, exact};
        } else if (value) {
            out[i].numerator = (MeshIntegerInput){value < 0 ? -1 : 1, 1, &magnitudes[i]};
            if (domain == MESH_DOMAIN_Q && *denominator != 1)
                out[i].denominator = (MeshIntegerInput){1, 1, denominator};
        }
    }
}

static MeshValue *matrix_call(MeshContext *ctx, const char *pin, const char *operation,
                              const MeshValue *a, const MeshValue *b, const MeshPolicy *policy)
{
    const MeshRequest request = {.operation_id = operation};
    const MeshValue *args[] = {a, b};
    MeshValue *result = NULL;
    const size_t n = b ? 2 : 1;
    const MeshApiStatus status = pin ? mesh_call_specialist(ctx, pin, &request, args, n, policy, &result)
                                    : mesh_call(ctx, &request, args, n, policy, &result);
    if (status != MESH_OK)
        fprintf(stderr, "%s %s returned %s (%s)\n", pin ? pin : "routed", operation,
                mesh_status_string(status), mesh_context_diagnostic(ctx).message);
    assert(status == MESH_OK);
    return result;
}

static void matrix_oracle_receipt(const char *pin, const MeshValue *left, const MeshValue *right,
                                  const MeshValue *result, MeshDomain domain, const char *oracle, size_t checks)
{
    MeshValueInfo output, first, second;
    assert(mesh_value_describe(left, &first) == MESH_OK && first.domain == domain);
    assert(mesh_value_describe(result, &output) == MESH_OK && output.domain == domain);
    if (right) {
        assert(mesh_value_describe(right, &second) == MESH_OK && second.domain == domain);
        printf("registration_oracle %s inputs=%d,%d domain=%d case=%s checks=%zu\n",
               pin, (int)first.domain, (int)second.domain, (int)output.domain, oracle, checks);
    } else {
        printf("registration_oracle %s inputs=%d domain=%d case=%s checks=%zu\n",
               pin, (int)first.domain, (int)output.domain, oracle, checks);
    }
}

static bool sparse_test_entry(size_t row, size_t column)
{
    return (3 * row + column) % 7 != 0 && (row ^ (3 * column)) % 11 != 0;
}

static void check_sparse_import_transpose_work(void)
{
    enum { rows = 31, columns = 29, capacity = rows * columns };
    size_t row_offsets[rows + 1], row_indices[capacity], column_offsets[columns + 1], column_indices[capacity];
    const uint32_t one = 1;
    const MeshNumberInput unit = {.numerator = {1, 1, &one}};
    MeshNumberInput values[capacity], entries[rows] = {0};
    size_t nnz = 0, csc_nnz = 0;
    for (size_t i = 0; i < rows; ++i) {
        row_offsets[i] = nnz;
        if (i % 4 < 2) entries[i] = unit;
        for (size_t j = 0; j < columns; ++j)
            if (sparse_test_entry(i, j)) {
                row_indices[nnz] = j;
                values[nnz++] = unit;
            }
    }
    row_offsets[rows] = nnz;
    for (size_t j = 0; j < columns; ++j) {
        column_offsets[j] = csc_nnz;
        for (size_t i = 0; i < rows; ++i)
            if (sparse_test_entry(i, j)) column_indices[csc_nnz++] = i;
    }
    column_offsets[columns] = csc_nnz;
    assert(csc_nnz == nnz && nnz > 650);
    const MeshCsrInput csr = {MESH_DOMAIN_GF2, rows, columns, nnz, row_offsets, row_indices,
                              rows + 1, nnz, values, nnz};
    const MeshCscInput csc = {MESH_DOMAIN_GF2, rows, columns, nnz, column_offsets, column_indices,
                              columns + 1, nnz, values, nnz};
    const char *formats[] = {"linear.csr@1", "linear.csc@1"};
    const void *data[] = {&csr, &csc};
    const size_t sizes[] = {sizeof csr, sizeof csc};
    for (size_t format = 0; format < 2; ++format) {
        MeshConfig config = mesh_config_default();
        config.budget.work_units = SIZE_MAX;
        MeshContext *ctx = NULL;
        MeshValue *matrix = NULL;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        assert(mesh_value_import(ctx, formats[format], data[format], sizes[format], &matrix) == MESH_OK);
        const size_t work = mesh_context_usage(ctx).charged_work;
        assert(work >= 2 * ((format ? columns : rows) + 1 + nnz) * sizeof(size_t));
        for (unsigned tight = 0; tight < 2; ++tight) {
            config.budget.work_units = work - tight;
            MeshContext *trial = NULL;
            assert(mesh_context_create(&config, &trial) == MESH_OK);
            const MeshAccounting before = mesh_context_usage(trial);
            MeshValue *result = matrix;
            const MeshApiStatus status = mesh_value_import(trial, formats[format], data[format], sizes[format], &result);
            if (tight) {
                assert(status == MESH_BUDGET && result == matrix);
                assert(mesh_context_usage(trial).live_bytes == before.live_bytes);
            } else {
                assert(status == MESH_OK && result != matrix && mesh_context_usage(trial).charged_work == work);
                mesh_value_release(result);
            }
            assert(mesh_context_destroy(trial) == MESH_OK);
        }
        MeshValue *read = format ? matrix : matrix_call(ctx, "S21.csr.transpose.v1", "linear.transpose", matrix, NULL, NULL);
        const size_t input_length = format ? columns : rows, output_length = format ? rows : columns;
        const MeshNumericVectorInput x = {MESH_DOMAIN_GF2, input_length, NULL, entries};
        MeshValue *point = NULL;
        assert(mesh_value_import(ctx, "vector.number@1", &x, sizeof x, &point) == MESH_OK);
        MeshValue *result = matrix_call(ctx, format ? NULL : "S21.csr.apply.v1", "linear.apply", read, point, NULL);
        for (size_t i = 0; i < output_length; ++i) {
            int64_t expected = 0;
            for (size_t j = 0; j < input_length; ++j)
                if (j % 4 < 2 && sparse_test_entry(format ? i : j, format ? j : i))
                    expected ^= 1;
            assert(at(ctx, result, i) == expected);
        }
        mesh_value_release(result);
        mesh_value_release(point);
        if (!format) mesh_value_release(read);
        mesh_value_release(matrix);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
}

static void check_csr_axis_scan_work(void)
{
    enum { columns = 32768 };
    static const MeshNumberInput entries[columns] = {0};
    const size_t offsets[] = {0, 0};
    const MeshCsrInput empty = {MESH_DOMAIN_GF2, 1, columns, 0, offsets, NULL, 2, 0, NULL, 0};
    const MeshNumericVectorInput x = {MESH_DOMAIN_GF2, columns, NULL, entries};
    for (unsigned routed = 0; routed < 2; ++routed) {
        size_t cap = 0;
        for (unsigned trial = 0; trial < 3; ++trial) {
            MeshConfig config = mesh_config_default();
            config.budget.work_units = trial ? cap - (trial == 2) : SIZE_MAX;
            MeshContext *ctx = NULL;
            MeshValue *matrix = NULL, *point = NULL;
            assert(mesh_context_create(&config, &ctx) == MESH_OK);
            assert(mesh_value_import(ctx, "linear.csr@1", &empty, sizeof empty, &matrix) == MESH_OK);
            assert(mesh_value_import(ctx, "vector.number@1", &x, sizeof x, &point) == MESH_OK);
            const MeshAccounting before = mesh_context_usage(ctx);
            const MeshRequest request = {.operation_id = "linear.apply"};
            const MeshValue *operands[] = {matrix, point};
            MeshValue *result = matrix;
            const MeshApiStatus status = routed ? mesh_call(ctx, &request, operands, 2, NULL, &result)
                : mesh_call_specialist(ctx, "S21.csr.apply.v1", &request, operands, 2, NULL, &result);
            const MeshAccounting after = mesh_context_usage(ctx);
            if (trial == 2) {
                assert(status == MESH_BUDGET && result == matrix && after.live_bytes == before.live_bytes);
            } else {
                assert(status == MESH_OK && result != matrix);
                assert(after.charged_work - before.charged_work >= 8 * columns);
                if (trial == 0) {
                    cap = after.charged_work;
                    assert(at(ctx, result, 0) == 0);
                } else {
                    assert(after.charged_work == cap);
                }
                mesh_value_release(result);
            }
            mesh_value_release(point);
            mesh_value_release(matrix);
            assert(mesh_context_destroy(ctx) == MESH_OK);
        }
    }
}

static void check_banded_transpose_work(void)
{
    enum { n = 64, lower = 2, upper = 1, width = lower + upper + 1, slots = n * width };
    const uint32_t unit = 1;
    int coefficients[slots] = {0}, input[n];
    uint32_t magnitudes[slots], input_magnitudes[n];
    MeshNumberInput values[slots], entries[n];
    int64_t expected[n] = {0};
    for (size_t row = 0; row < n; ++row) {
        input[row] = (int)(row % 5) - 2;
        for (size_t diagonal = 0; diagonal < width; ++diagonal)
            if (row + diagonal >= lower && row + diagonal < n + lower)
                coefficients[row * width + diagonal] = (int)((3 * row + 2 * diagonal) % 7) - 3;
    }
    make_numbers(MESH_DOMAIN_Z, coefficients, slots, &unit, magnitudes, values);
    make_numbers(MESH_DOMAIN_Z, input, n, &unit, input_magnitudes, entries);
    for (size_t column = 0; column < n; ++column)
        for (size_t row = 0; row < n; ++row) {
            const int delta = (int)column - (int)row;
            if (delta >= -lower && delta <= upper)
                expected[column] += (int64_t)coefficients[row * width + (size_t)(delta + lower)] * input[row];
        }
    const MeshBandedInput band = {MESH_DOMAIN_Z, n, lower, upper, values, slots};
    const MeshNumericVectorInput point = {MESH_DOMAIN_Z, n, NULL, entries};
    const MeshRequest transpose = {.operation_id = "linear.transpose"};
    const MeshRequest apply = {.operation_id = "linear.apply"};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    MeshValue *reference = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "linear.banded@1", &band, sizeof band, &reference) == MESH_OK);
    const size_t import_work = mesh_context_usage(ctx).charged_work;
    for (unsigned tight = 0; tight < 2; ++tight) {
        MeshContext *trial = NULL;
        config.budget.work_units = import_work - tight;
        assert(mesh_context_create(&config, &trial) == MESH_OK);
        const MeshAccounting before = mesh_context_usage(trial);
        MeshValue *result = reference;
        const MeshApiStatus status = mesh_value_import(trial, "linear.banded@1", &band, sizeof band, &result);
        if (tight) {
            assert(status == MESH_BUDGET && result == reference);
            assert(mesh_context_usage(trial).live_bytes == before.live_bytes);
        } else {
            assert(status == MESH_OK && result != reference && mesh_context_usage(trial).charged_work == import_work);
            mesh_value_release(result);
        }
        assert(mesh_context_destroy(trial) == MESH_OK);
    }
    mesh_value_release(reference);
    assert(mesh_context_destroy(ctx) == MESH_OK);

    for (unsigned routed = 0; routed < 2; ++routed) {
        size_t cap = 0;
        for (unsigned trial = 0; trial < 3; ++trial) {
            config.budget.work_units = trial ? cap - (trial == 2) : SIZE_MAX;
            MeshValue *matrix = NULL;
            assert(mesh_context_create(&config, &ctx) == MESH_OK);
            assert(mesh_value_import(ctx, "linear.banded@1", &band, sizeof band, &matrix) == MESH_OK);
            const MeshAccounting before = mesh_context_usage(ctx);
            const MeshValue *args[] = {matrix};
            MeshValue *result = matrix;
            const MeshApiStatus status = routed ? mesh_call(ctx, &transpose, args, 1, NULL, &result)
                : mesh_call_specialist(ctx, "S22.banded.transpose.v1", &transpose, args, 1, NULL, &result);
            const MeshAccounting after = mesh_context_usage(ctx);
            if (trial == 2) {
                assert(status == MESH_BUDGET && result == matrix && after.live_bytes == before.live_bytes &&
                       after.emitted_bytes == before.emitted_bytes);
            } else {
                assert(status == MESH_OK && result != matrix);
                if (trial == 0) {
                    cap = after.charged_work;
                    MeshValue *vector = NULL;
                    assert(mesh_value_import(ctx, "vector.number@1", &point, sizeof point, &vector) == MESH_OK);
                    MeshValue *product = matrix_call(ctx, routed ? NULL : "S22.banded.apply.v1",
                                                     "linear.apply", result, vector, NULL);
                    MeshBlob blob = {0};
                    assert(mesh_value_export(ctx, product, "array/row-major-i64", NULL, 0, &blob) == MESH_OK);
                    assert(blob.size == sizeof expected && !memcmp(blob.data, expected, sizeof expected));
                    mesh_blob_release(ctx, &blob);
                    mesh_value_release(product);
                    mesh_value_release(vector);
                    uint64_t labels[n];
                    for (size_t i = 0; i < n; ++i) labels[i] = (i + 1) % n;
                    MeshNumericVectorInput permuted = point;
                    permuted.axis_ids = labels;
                    assert(mesh_value_import(ctx, "vector.number@1", &permuted, sizeof permuted, &vector) == MESH_OK);
                    const MeshValue *bad_args[] = {result, vector};
                    MeshValue *untouched = result;
                    const MeshAccounting held = mesh_context_usage(ctx);
                    const MeshApiStatus rejected = routed ? mesh_call(ctx, &apply, bad_args, 2, NULL, &untouched)
                        : mesh_call_specialist(ctx, "S22.banded.apply.v1", &apply, bad_args, 2, NULL, &untouched);
                    assert(rejected == MESH_INVALID && untouched == result &&
                           mesh_context_usage(ctx).live_bytes == held.live_bytes);
                    mesh_value_release(vector);
                } else {
                    assert(after.charged_work == cap);
                }
                mesh_value_release(result);
            }
            mesh_value_release(matrix);
            assert(mesh_context_destroy(ctx) == MESH_OK);
        }
    }
}

static void verify_dyadic(MeshContext *ctx, const MeshValue *actual, MeshDomain domain,
                          int numerator, uint32_t denominator)
{
    if (domain == MESH_DOMAIN_INTERVAL) {
        MeshInterval interval;
        const double exact = numerator / (double)denominator;
        assert(mesh_value_get_interval(ctx, actual, &interval) == MESH_OK);
        assert(interval.lower <= exact && exact <= interval.upper);
    } else if (domain == MESH_DOMAIN_Q) {
        while (denominator > 1 && numerator % 2 == 0) {
            numerator /= 2;
            denominator /= 2;
        }
        char expected[48];
        if (denominator == 1)
            snprintf(expected, sizeof expected, "%d", numerator);
        else
            snprintf(expected, sizeof expected, "%d/%lu", numerator, (unsigned long)denominator);
        MeshBlob blob = {0};
        assert(mesh_value_export(ctx, actual, "text/canonical", NULL, 0, &blob) == MESH_OK);
        assert(!strcmp(blob.data, expected));
        mesh_blob_release(ctx, &blob);
    } else {
        int64_t integer;
        assert(mesh_value_get_i64(ctx, actual, &integer) == MESH_OK);
        const int expected = domain == MESH_DOMAIN_GF2 ? (int)((unsigned)numerator & 1u) : numerator;
        assert(denominator == 1 && integer == expected);
    }
}

static void verify_vector(MeshContext *ctx, const MeshValue *vector, const MeshPolicy *policy,
                          MeshDomain domain, const int *expected, size_t count, uint32_t denominator)
{
    const MeshValue *args[] = {vector};
    MeshAxisGroup group;
    for (size_t row = 0; row < count; ++row) {
        assert(mesh_value_axis_group(vector, "domain", row, &group) == MESH_OK);
        assert(group.id_base == row && group.count == 1);
        const MeshAttr index = {.key = "index", .kind = MESH_ATTR_U64, .as.u64 = row};
        const MeshRequest entry = {"vector.entry", &index, 1};
        MeshValue *actual = NULL;
        assert(mesh_call(ctx, &entry, args, 1, policy, &actual) == MESH_OK);
        verify_dyadic(ctx, actual, domain, expected[row], denominator);
        mesh_value_release(actual);
    }
    assert(mesh_value_axis_group(vector, "domain", count, &group) == MESH_RANGE);
}

static void verify_columns(MeshContext *ctx, const MeshValue *matrix, const char *pin,
                           const MeshPolicy *policy, MeshDomain domain, const DenseOracle *expected,
                           const char *oracle)
{
    const uint32_t one = 1;
    for (size_t j = 0; j < expected->columns; ++j) {
        int basis[3] = {0}, column[3];
        MeshNumberInput entries[3];
        uint32_t magnitudes[3];
        basis[j] = 1;
        for (size_t i = 0; i < expected->rows; ++i)
            column[i] = expected->numerators[i * expected->columns + j];
        make_numbers(domain, basis, expected->columns, &one, magnitudes, entries);
        const MeshNumericVectorInput input = {domain, expected->columns, NULL, entries};
        MeshValue *point = NULL;
        assert(mesh_value_import(ctx, "vector.number@1", &input, sizeof input, &point) == MESH_OK);
        MeshValue *result = matrix_call(ctx, pin, "linear.apply", matrix, point, policy);
        verify_vector(ctx, result, policy, domain, column, expected->rows, expected->denominator);
        if (pin && oracle && j + 1 == expected->columns)
            matrix_oracle_receipt(pin, matrix, point, result, domain, oracle, expected->rows * expected->columns);
        mesh_value_release(result);
        mesh_value_release(point);
    }
}

typedef struct {
    const char *apply, *transpose, *compose, *add, *trace;
} MatrixPins;

static const MatrixPins low_rank_pins = {
    "S20.low_rank.apply.v1", "S20.low_rank.transpose.v1", "S20.low_rank.compose.v1",
    "S20.low_rank.add.v1", "S20.low_rank.trace.v1",
};
static const MatrixPins csr_pins = {
    "S21.csr.apply.v1", "S21.csr.transpose.v1", "S21.csr.compose.v1", "S21.csr.add.v1", NULL,
};
static const MatrixPins banded_pins = {
    "S22.banded.apply.v1", "S22.banded.transpose.v1", "S22.banded.compose.v1", NULL, NULL,
};

static void check_matrix_algebra(MeshContext *ctx, const MatrixPins *pins, MeshDomain domain,
                                const MeshValue *left, const MeshValue *right,
                                const DenseOracle *a, const DenseOracle *b)
{
    MeshPolicy policy = mesh_policy_default();
    if (domain == MESH_DOMAIN_INTERVAL)
        policy.precision = MESH_PRECISION_ENCLOSED;
    DenseOracle transpose = {.rows = a->columns, .columns = a->rows, .denominator = a->denominator};
    DenseOracle sum = *a;
    DenseOracle product = {.rows = a->rows, .columns = b->columns, .denominator = a->denominator * b->denominator};
    for (size_t i = 0; i < a->rows; ++i) {
        for (size_t j = 0; j < a->columns; ++j) {
            const size_t k = i * a->columns + j;
            transpose.numerators[j * a->rows + i] = a->numerators[k];
            sum.numerators[k] = 2 * a->numerators[k];
        }
        for (size_t j = 0; j < b->columns; ++j)
            for (size_t k = 0; k < a->columns; ++k)
                product.numerators[i * b->columns + j] +=
                    a->numerators[i * a->columns + k] * b->numerators[k * b->columns + j];
    }

    for (size_t routed = 0; routed < 2; ++routed) {
        const char *apply = routed ? NULL : pins->apply;
        verify_columns(ctx, left, apply, &policy, domain, a, "dense-basis-apply");
        MeshValue *transposed = matrix_call(ctx, routed ? NULL : pins->transpose, "linear.transpose", left, NULL, &policy);
        verify_columns(ctx, transposed, apply, &policy, domain, &transpose, NULL);
        if (!routed)
            matrix_oracle_receipt(pins->transpose, left, NULL, transposed, domain, "dense-basis-transpose",
                                  transpose.rows * transpose.columns);
        mesh_value_release(transposed);
        MeshValue *composed = matrix_call(ctx, routed ? NULL : pins->compose, "linear.compose", left, right, &policy);
        verify_columns(ctx, composed, apply, &policy, domain, &product, NULL);
        if (!routed)
            matrix_oracle_receipt(pins->compose, left, right, composed, domain, "dense-basis-product",
                                  product.rows * product.columns);
        if (pins->trace) {
            int trace = 0;
            for (size_t i = 0; i < product.rows; ++i)
                trace += product.numerators[i * product.columns + i];
            MeshValue *actual = matrix_call(ctx, routed ? NULL : pins->trace, "linear.trace", composed, NULL, &policy);
            verify_dyadic(ctx, actual, domain, trace, product.denominator);
            if (!routed)
                matrix_oracle_receipt(pins->trace, composed, NULL, actual, domain, "dense-diagonal-sum", 1);
            mesh_value_release(actual);
        }
        mesh_value_release(composed);
        if (pins->add) {
            MeshValue *added = matrix_call(ctx, routed ? NULL : pins->add, "linear.add", left, left, &policy);
            verify_columns(ctx, added, apply, &policy, domain, &sum, NULL);
            if (!routed)
                matrix_oracle_receipt(pins->add, left, left, added, domain, "dense-basis-add",
                                      sum.rows * sum.columns);
            mesh_value_release(added);
        }
    }
}

static MeshValue *small_low_rank(MeshContext *ctx, MeshDomain domain, size_t rows, size_t columns,
                                const int *u, const int *v, uint32_t denominator)
{
    MeshNumberInput un[6], vn[6];
    uint32_t um[6], vm[6];
    make_numbers(domain, u, 2 * rows, &denominator, um, un);
    make_numbers(domain, v, 2 * columns, &denominator, vm, vn);
    const MeshLowRankInput input = {domain, rows, columns, 2, un, vn, 2 * rows, 2 * columns};
    MeshValue *matrix = NULL;
    assert(mesh_value_import(ctx, "linear.low_rank@1", &input, sizeof input, &matrix) == MESH_OK);
    return matrix;
}

static MeshValue *small_csr(MeshContext *ctx, MeshDomain domain, const DenseOracle *dense)
{
    size_t offsets[4] = {0}, columns[9], nnz = 0;
    int stored[9];
    for (size_t i = 0; i < dense->rows; ++i) {
        for (size_t j = 0; j < dense->columns; ++j) {
            const int numerator = dense->numerators[i * dense->columns + j];
            if (numerator) {
                columns[nnz] = j;
                stored[nnz++] = numerator;
            }
        }
        offsets[i + 1] = nnz;
    }
    uint32_t magnitudes[9];
    MeshNumberInput values[9];
    make_numbers(domain, stored, nnz, &dense->denominator, magnitudes, values);
    const MeshCsrInput input = {domain, dense->rows, dense->columns, nnz, offsets, columns,
                                dense->rows + 1, nnz, values, nnz};
    MeshValue *matrix = NULL;
    assert(mesh_value_import(ctx, "linear.csr@1", &input, sizeof input, &matrix) == MESH_OK);
    return matrix;
}

static MeshValue *small_banded(MeshContext *ctx, MeshDomain domain, const DenseOracle *dense, size_t lower,
                              size_t upper)
{
    int stored[9] = {0};
    const size_t width = lower + upper + 1, n = dense->rows;
    for (size_t i = 0; i < n; ++i)
        for (size_t j = 0; j < n; ++j)
            if (j + lower >= i && j <= i + upper)
                stored[i * width + j + lower - i] = dense->numerators[i * n + j];
    uint32_t magnitudes[9];
    MeshNumberInput values[9];
    make_numbers(domain, stored, n * width, &dense->denominator, magnitudes, values);
    const MeshBandedInput input = {domain, n, lower, upper, values, n * width};
    MeshValue *matrix = NULL;
    assert(mesh_value_import(ctx, "linear.banded@1", &input, sizeof input, &matrix) == MESH_OK);
    return matrix;
}

static void check_matrix_routes(MeshDomain domain)
{
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    if (domain == MESH_DOMAIN_GF2 || domain == MESH_DOMAIN_INTERVAL)
        config.budget.max_coefficient_bits = domain == MESH_DOMAIN_GF2 ? 1 : 64;
    const uint32_t denominator = domain == MESH_DOMAIN_Z ? 1 : 2;
    MeshContext *ctx = NULL;
    if (domain != MESH_DOMAIN_GF2) {
        const int u[] = {1, 0, 2, -1}, v[] = {1, 2, 0, 1, 3, -1};
        const int p[] = {1, 2, 0, -1, 3, 0}, q[] = {0, 1, 1, -1};
        const DenseOracle a = {2, 3, denominator * denominator, {1, 0, 3, 0, -1, 7}},
                          b = {3, 2, denominator * denominator, {2, -1, -1, 1, 0, 3}};
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        MeshValue *left = small_low_rank(ctx, domain, 2, 3, u, v, denominator);
        MeshValue *right = small_low_rank(ctx, domain, 3, 2, p, q, denominator);
        check_matrix_algebra(ctx, &low_rank_pins, domain, left, right, &a, &b);
        mesh_value_release(right);
        mesh_value_release(left);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }

    DenseOracle a = {2, 3, denominator, {2, -1, 0, 0, 1, 3}},
                b = {3, 2, denominator, {1, 0, -1, 2, 3, -1}};
    if (domain == MESH_DOMAIN_GF2) {
        a = (DenseOracle){2, 3, 1, {1, 1, 0, 0, 1, 1}};
        b = (DenseOracle){3, 2, 1, {1, 0, 1, 1, 0, 1}};
    }
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *left = small_csr(ctx, domain, &a), *right = small_csr(ctx, domain, &b);
    check_matrix_algebra(ctx, &csr_pins, domain, left, right, &a, &b);
    mesh_value_release(right);
    mesh_value_release(left);
    assert(mesh_context_destroy(ctx) == MESH_OK);

    if (domain != MESH_DOMAIN_GF2) {
        const DenseOracle upper = {2, 2, denominator, {4, -1, 0, 3}},
                          lower = {2, 2, denominator, {2, 0, 3, -4}};
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        left = small_banded(ctx, domain, &upper, 0, 1);
        right = small_banded(ctx, domain, &lower, 1, 0);
        check_matrix_algebra(ctx, &banded_pins, domain, left, right, &upper, &lower);
        mesh_value_release(right);
        mesh_value_release(left);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
}

static void check_tridiagonal_oracle(MeshDomain domain, const MeshWorkPolicy *work_policy)
{
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL, *foreign_ctx = NULL;
    MeshPolicy policy = mesh_policy_default();
    if (domain == MESH_DOMAIN_INTERVAL) {
        policy.precision = MESH_PRECISION_ENCLOSED;
        config.budget.max_coefficient_bits = 64;
    }
    if (work_policy) {
        const MeshContextConfigV2 v2 = {MESH_CONTEXT_CONFIG_V2_VERSION, config, MESH_WORK_MODEL_V2,
                                         *work_policy, config.budget.work_units};
        assert(mesh_context_create_v2(&v2, &ctx) == MESH_OK);
    } else {
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
    }
    const DenseOracle dense = {3, 3, 2, {5, -1, 0, 2, 6, -2, 0, 1, 4}};
    const int expected[] = {1, -2, 3}; /* Exact solution [1/2, -1, 3/2]. */
    int rhs[3] = {0};
    for (size_t i = 0; i < 3; ++i)
        for (size_t j = 0; j < 3; ++j)
            rhs[i] += dense.numerators[i * 3 + j] * expected[j];
    MeshValue *matrix = small_banded(ctx, domain, &dense, 1, 1);
    const uint32_t four = 4;
    uint32_t magnitudes[3];
    MeshNumberInput entries[3];
    make_numbers(domain, rhs, 3, &four, magnitudes, entries);
    MeshNumericVectorInput input = {domain, 3, NULL, entries};
    MeshValue *rhs_value = NULL;
    assert(mesh_value_import(ctx, "vector.number@1", &input, sizeof input, &rhs_value) == MESH_OK);
    for (size_t routed = 0; routed < 2; ++routed) {
        const char *pin = "S22.banded.solve.v1";
        MeshValue *solution = matrix_call(ctx, routed ? NULL : pin, "linear.solve_tridiagonal",
                                          matrix, rhs_value, &policy);
        verify_vector(ctx, solution, &policy, domain, expected, 3, 2);
        if (!routed && !work_policy)
            matrix_oracle_receipt(pin, matrix, rhs_value, solution, domain, "tridiagonal-known-solution", 3);
        mesh_value_release(solution);
    }

    const MeshRequest solve = {.operation_id = "linear.solve_tridiagonal"};
    const uint64_t wrong_labels[] = {0, 2, 1};
    input.axis_ids = wrong_labels;
    MeshValue *wrong = NULL, *untouched = rhs_value;
    assert(mesh_value_import(ctx, "vector.number@1", &input, sizeof input, &wrong) == MESH_OK);
    const MeshValue *args[] = {matrix, wrong};
    assert(mesh_call_specialist(ctx, "S22", &solve, args, 2, &policy, &untouched) == MESH_INVALID);
    assert(untouched == rhs_value);
    mesh_value_release(wrong);

    assert(mesh_context_create(&config, &foreign_ctx) == MESH_OK);
    input.axis_ids = NULL;
    assert(mesh_value_import(foreign_ctx, "vector.number@1", &input, sizeof input, &wrong) == MESH_OK);
    args[1] = wrong;
    assert(mesh_call(ctx, &solve, args, 2, &policy, &untouched) == MESH_INVALID && untouched == rhs_value);
    mesh_value_release(wrong);
    assert(mesh_context_destroy(foreign_ctx) == MESH_OK);

    if (domain == MESH_DOMAIN_INTERVAL) {
        const MeshNumberInput uncertain = {.interval = {-0.5, 0.5}};
        const MeshBandedInput bad_band = {domain, 1, 0, 0, &uncertain, 1};
        const MeshNumericVectorInput unit = {domain, 1, NULL, entries};
        MeshValue *singular = NULL, *unit_rhs = NULL;
        assert(mesh_value_import(ctx, "linear.banded@1", &bad_band, sizeof bad_band, &singular) == MESH_OK);
        assert(mesh_value_import(ctx, "vector.number@1", &unit, sizeof unit, &unit_rhs) == MESH_OK);
        const MeshValue *uncertain_args[] = {singular, unit_rhs};
        const MeshAccounting before = mesh_context_usage(ctx);
        assert(mesh_call_specialist(ctx, "S22", &solve, uncertain_args, 2, &policy, &untouched) == MESH_GUARANTEE);
        const MeshAccounting after = mesh_context_usage(ctx);
        assert(untouched == rhs_value && after.live_bytes == before.live_bytes &&
               after.charged_work > before.charged_work);
        mesh_value_release(unit_rhs);
        mesh_value_release(singular);
    }
    mesh_value_release(rhs_value);
    mesh_value_release(matrix);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static int64_t determinant3(const int64_t a[9])
{
    return a[0] * (a[4] * a[8] - a[5] * a[7]) -
           a[1] * (a[3] * a[8] - a[5] * a[6]) +
           a[2] * (a[3] * a[7] - a[4] * a[6]);
}

static void check_interval_solve_corners(MeshContext *ctx, const MeshValue *solution, const MeshPolicy *policy,
                                          const int64_t low[9], const int64_t high[9],
                                          const int64_t rhs_low[3], const int64_t rhs_high[3])
{
    MeshInterval bounds[3];
    for (size_t i = 0; i < 3; ++i) {
        const MeshAttr index = {.key = "index", .kind = MESH_ATTR_U64, .as.u64 = i};
        const MeshRequest entry = {"vector.entry", &index, 1};
        const MeshValue *args[] = {solution};
        MeshValue *value = NULL;
        assert(mesh_call(ctx, &entry, args, 1, policy, &value) == MESH_OK);
        assert(mesh_value_get_interval(ctx, value, &bounds[i]) == MESH_OK);
        assert(isfinite(bounds[i].lower) && isfinite(bounds[i].upper));
        mesh_value_release(value);
    }
    const size_t occupied[] = {0, 1, 3, 4, 5, 7, 8};
    for (unsigned mask = 0; mask < (1u << 10); ++mask) {
        int64_t a[9] = {0};
        for (size_t bit = 0; bit < 7; ++bit) {
            const size_t at = occupied[bit];
            a[at] = (mask >> bit) & 1u ? high[at] : low[at];
        }
        const int64_t denominator = determinant3(a);
        assert(denominator > 0);
        for (size_t column = 0; column < 3; ++column) {
            int64_t augmented[9];
            memcpy(augmented, a, sizeof a);
            for (size_t row = 0; row < 3; ++row)
                augmented[3 * row + column] = (mask >> (7 + row)) & 1u ? rhs_high[row] : rhs_low[row];
            const int64_t numerator = determinant3(augmented);
            /* The common quarter-unit scale cancels from the two determinants. */
            assert((long double)bounds[column].lower * denominator <= numerator &&
                   (long double)bounds[column].upper * denominator >= numerator);
        }
    }
}

static void check_nonpoint_tridiagonal_plan(void)
{
    const int64_t low[] = {16, -3, 0, 2, 20, -4, 0, -2, 12}, high[] = {20, -1, 0, 4, 24, -2, 0, 1, 16};
    const int64_t rhs_low[] = {-6, 2, -3}, rhs_high[] = {-4, 5, 1};
    const size_t band_positions[] = {1, 2, 3, 4, 5, 6, 7};
    const size_t dense_positions[] = {0, 1, 3, 4, 5, 7, 8};
    MeshNumberInput entries[9] = {0}, rhs_entries[3] = {0};
    for (size_t i = 0; i < sizeof band_positions / sizeof *band_positions; ++i) {
        const size_t k = dense_positions[i];
        entries[band_positions[i]].interval = (MeshInterval){low[k] / 4.0, high[k] / 4.0};
    }
    for (size_t i = 0; i < 3; ++i)
        rhs_entries[i].interval = (MeshInterval){rhs_low[i] / 4.0, rhs_high[i] / 4.0};
    const MeshBandedInput a = {MESH_DOMAIN_INTERVAL, 3, 1, 1, entries, 9};
    const MeshNumericVectorInput rhs = {MESH_DOMAIN_INTERVAL, 3, NULL, rhs_entries};
    MeshConfig config = mesh_config_default();
    config.budget.max_coefficient_bits = 64;
    MeshContext *ctx = NULL;
    MeshValue *good = NULL, *bad = NULL, *point = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "linear.banded@1", &a, sizeof a, &good) == MESH_OK);
    entries[1].interval = (MeshInterval){-0.5, 0.5};
    assert(mesh_value_import(ctx, "linear.banded@1", &a, sizeof a, &bad) == MESH_OK);
    assert(mesh_value_import(ctx, "vector.number@1", &rhs, sizeof rhs, &point) == MESH_OK);
    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_ENCLOSED;
    for (size_t routed = 0; routed < 2; ++routed) {
        const char *pin = "S22.banded.solve.v1";
        MeshValue *value = matrix_call(ctx, routed ? NULL : pin,
                                       "linear.solve_tridiagonal", good, point, &policy);
        check_interval_solve_corners(ctx, value, &policy, low, high, rhs_low, rhs_high);
        if (!routed)
            matrix_oracle_receipt(pin, good, point, value, MESH_DOMAIN_INTERVAL,
                                  "tridiagonal-cramer-corners", 3 * (1u << 10));
        mesh_value_release(value);
    }

    MeshGraph *graph = NULL;
    MeshNodeId slots[2], results[2];
    const MeshRequest apply = {.operation_id = "linear.apply"};
    const MeshRequest solve = {.operation_id = "linear.solve_tridiagonal"};
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    assert(mesh_graph_input(graph, 0, &slots[0]) == MESH_OK);
    assert(mesh_graph_input(graph, 1, &slots[1]) == MESH_OK);
    assert(mesh_graph_add(graph, &apply, slots, 2, &results[0]) == MESH_OK);
    assert(mesh_graph_add(graph, &solve, slots, 2, &results[1]) == MESH_OK);
    assert(mesh_graph_set_outputs(graph, results, 2) == MESH_OK);
    MeshPlan *plan = NULL;
    const MeshValue *args[] = {good, point};
    assert(mesh_plan_compile(ctx, graph, args, 2, &policy, &plan) == MESH_OK);
    mesh_graph_release(graph);
    const MeshAccounting before = mesh_context_usage(ctx);
    MeshValue *out[] = {good, point};
    args[0] = bad;
    assert(mesh_plan_run(ctx, plan, args, 2, out, 2) == MESH_GUARANTEE);
    const MeshDiagnostic diagnostic = mesh_context_diagnostic(ctx);
    assert(diagnostic.node == results[1] && diagnostic.implementation_id &&
           !strcmp(diagnostic.implementation_id, "S22.banded.solve.v1"));
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(out[0] == good && out[1] == point && after.live_bytes == before.live_bytes &&
           after.emitted_bytes == before.emitted_bytes && after.charged_work > before.charged_work);
    args[0] = good;
    assert(mesh_plan_run(ctx, plan, args, 2, out, 2) == MESH_OK);
    check_interval_solve_corners(ctx, out[1], &policy, low, high, rhs_low, rhs_high);
    mesh_value_release(out[1]);
    mesh_value_release(out[0]);
    mesh_plan_release(plan);
    mesh_value_release(point);
    mesh_value_release(bad);
    mesh_value_release(good);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_interval_sparse_endpoints(void)
{
    const size_t offsets[] = {0, 2, 4}, columns[] = {0, 2, 1, 2};
    const MeshInterval coefficients[] = {{-2.0, -1.0}, {0.5, 1.5}, {-1.0, 2.0}, {3.0, 4.0}};
    const MeshInterval points[] = {{-0.5, 2.0}, {-3.0, -1.0}, {-1.0, 1.5}};
    MeshNumberInput entries[4] = {0}, input_entries[3] = {0};
    for (size_t i = 0; i < 4; ++i)
        entries[i].interval = coefficients[i];
    for (size_t i = 0; i < 3; ++i)
        input_entries[i].interval = points[i];
    const MeshCsrInput csr = {MESH_DOMAIN_INTERVAL, 2, 3, 4, offsets, columns, 3, 4, entries, 4};
    const MeshNumericVectorInput input = {MESH_DOMAIN_INTERVAL, 3, NULL, input_entries};
    MeshContext *ctx = NULL;
    MeshValue *matrix = NULL, *point = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "linear.csr@1", &csr, sizeof csr, &matrix) == MESH_OK);
    assert(mesh_value_import(ctx, "vector.number@1", &input, sizeof input, &point) == MESH_OK);
    entries[0].interval = (MeshInterval){9.0, 9.0};
    input_entries[1].interval = (MeshInterval){9.0, 9.0};
    const MeshRequest apply = {.operation_id = "linear.apply"};
    const MeshValue *args[] = {matrix, point};
    MeshValue *untouched = point;
    assert(mesh_call_specialist(ctx, "S21", &apply, args, 2, NULL, &untouched) == MESH_GUARANTEE);
    assert(untouched == point);
    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_ENCLOSED;
    MeshValue *result = matrix_call(ctx, csr_pins.apply, "linear.apply", matrix, point, &policy);
    const MeshValue *output[] = {result};
    for (size_t row = 0; row < 2; ++row) {
        double minimum = 0, maximum = 0;
        /* Each row has two independent products of dyadic endpoints. */
        for (unsigned mask = 0; mask < 16; ++mask) {
            double sum = 0;
            for (unsigned term = 0; term < 2; ++term) {
                const size_t k = 2 * row + term;
                const MeshInterval a = coefficients[k], x = points[columns[k]];
                sum += ((mask >> (2 * term)) & 1 ? a.upper : a.lower) *
                       ((mask >> (2 * term + 1)) & 1 ? x.upper : x.lower);
            }
            if (!mask || sum < minimum) minimum = sum;
            if (!mask || sum > maximum) maximum = sum;
        }
        const MeshAttr index = {.key = "index", .kind = MESH_ATTR_U64, .as.u64 = row};
        const MeshRequest entry = {"vector.entry", &index, 1};
        MeshValue *value = NULL;
        MeshInterval enclosed;
        assert(mesh_call(ctx, &entry, output, 1, &policy, &value) == MESH_OK);
        assert(mesh_value_get_interval(ctx, value, &enclosed) == MESH_OK);
        assert(enclosed.lower <= minimum && enclosed.upper >= maximum);
        mesh_value_release(value);
    }
    matrix_oracle_receipt(csr_pins.apply, matrix, point, result, MESH_DOMAIN_INTERVAL, "csr-endpoint-products", 32);
    mesh_value_release(result);
    mesh_value_release(point);
    mesh_value_release(matrix);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_matrix_admission(void)
{
    MeshConfig config = mesh_config_default();
    config.budget.max_rank = 2;
    config.budget.max_terms = 3;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    const int row[] = {1, -1};
    MeshValue *rank_two = small_low_rank(ctx, MESH_DOMAIN_Z, 1, 1, row, row, 1);
    const MeshRequest add = {.operation_id = "linear.add"};
    const MeshValue *same[] = {rank_two, rank_two};
    MeshValue *untouched = rank_two;
    MeshAccounting before = mesh_context_usage(ctx);
    assert(mesh_call_specialist(ctx, "S20", &add, same, 2, NULL, &untouched) == MESH_BUDGET);
    assert(untouched == rank_two && mesh_context_usage(ctx).live_bytes == before.live_bytes);
    const DenseOracle col = {2, 1, 1, {1, -2}}, sparse_row = {1, 2, 1, {2, 3}};
    MeshValue *left = small_csr(ctx, MESH_DOMAIN_Z, &col), *right = small_csr(ctx, MESH_DOMAIN_Z, &sparse_row);
    const MeshRequest compose = {.operation_id = "linear.compose"};
    const MeshValue *pair[] = {left, right};
    before = mesh_context_usage(ctx);
    assert(mesh_call_specialist(ctx, "S21", &compose, pair, 2, NULL, &untouched) == MESH_BUDGET);
    assert(untouched == rank_two && mesh_context_usage(ctx).live_bytes == before.live_bytes);

    const size_t zero = 0;
    const MeshCsrInput overflow_csr = {MESH_DOMAIN_Z, SIZE_MAX, 1, 0, &zero, NULL, 1, 0, NULL, 0};
    assert(mesh_value_import(ctx, "linear.csr@1", &overflow_csr, sizeof overflow_csr, &untouched) == MESH_RANGE);
    const MeshBandedInput overflow_band = {MESH_DOMAIN_Z, SIZE_MAX, 1, 1, NULL, 0};
    assert(mesh_value_import(ctx, "linear.banded@1", &overflow_band, sizeof overflow_band, &untouched) == MESH_RANGE);
    const uint32_t one = 1;
    const MeshNumberInput entry = {.numerator = {1, 1, &one}};
    const MeshLowRankInput wrong_count = {MESH_DOMAIN_Z, 1, 1, 1, &entry, &entry, 0, 1};
    assert(mesh_value_import(ctx, "linear.low_rank@1", &wrong_count, sizeof wrong_count, &untouched) == MESH_INVALID);
    assert(untouched == rank_two);
    mesh_value_release(right);
    mesh_value_release(left);
    mesh_value_release(rank_two);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_matrix_growth_limits(void)
{
    const MeshRequest trace = {.operation_id = "linear.trace"}, compose = {.operation_id = "linear.compose"};
    const uint32_t magnitude[] = {UINT32_MAX, 1};
    const MeshNumberInput negative = {.numerator = {-1, 2, magnitude}}, positive = {.numerator = {1, 2, magnitude}};
    const MeshDomain domains[] = {MESH_DOMAIN_Z, MESH_DOMAIN_Q};
    for (size_t d = 0; d < sizeof domains / sizeof *domains; ++d) {
        const MeshLowRankInput input = {domains[d], 1, 1, 1, &negative, &positive, 1, 1};
        for (size_t limit = 65; limit <= 66; ++limit) {
            MeshConfig config = mesh_config_default();
            config.budget.max_coefficient_bits = limit;
            MeshContext *ctx = NULL;
            MeshValue *matrix = NULL;
            assert(mesh_context_create(&config, &ctx) == MESH_OK);
            assert(mesh_value_import(ctx, "linear.low_rank@1", &input, sizeof input, &matrix) == MESH_OK);
            const MeshValue *args[] = {matrix};
            for (size_t routed = 0; routed < 2; ++routed) {
                const MeshAccounting before = mesh_context_usage(ctx);
                MeshValue *result = matrix;
                const MeshApiStatus status = routed ? mesh_call(ctx, &trace, args, 1, NULL, &result)
                    : mesh_call_specialist(ctx, "S20", &trace, args, 1, NULL, &result);
                if (limit == 66) {
                    MeshValueInfo info;
                    MeshBlob blob = {0};
                    assert(status == MESH_OK && result != matrix);
                    assert(mesh_value_describe(result, &info) == MESH_OK && info.coefficient_bits_upper == 66);
                    assert(mesh_value_export(ctx, result, "text/canonical", NULL, 0, &blob) == MESH_OK);
                    assert(!strcmp(blob.data, "-73786976277658337281")); /* -(2^33 - 1)^2 */
                    mesh_blob_release(ctx, &blob);
                    mesh_value_release(result);
                } else {
                    assert(status == MESH_BUDGET && result == matrix);
                    assert(mesh_context_usage(ctx).emitted_bytes == before.emitted_bytes);
                }
                assert(mesh_context_usage(ctx).live_bytes == before.live_bytes);
            }
            mesh_value_release(matrix);
            assert(mesh_context_destroy(ctx) == MESH_OK);
        }
    }

    const DenseOracle a = {3, 1, 1, {1, -2, 3}}, b = {1, 3, 1, {-2, 3, 1}};
    const DenseOracle full = {3, 3, 1, {-2, 3, 1, 4, -6, -2, -6, 9, 3}};
    for (size_t limit = 8; limit <= 9; ++limit) {
        MeshConfig config = mesh_config_default();
        config.budget.max_terms = limit;
        MeshContext *ctx = NULL;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        MeshValue *left = small_csr(ctx, MESH_DOMAIN_Z, &a), *right = small_csr(ctx, MESH_DOMAIN_Z, &b);
        const MeshValue *args[] = {left, right};
        for (size_t routed = 0; routed < 2; ++routed) {
            const MeshAccounting before = mesh_context_usage(ctx);
            MeshValue *result = right;
            const MeshApiStatus status = routed ? mesh_call(ctx, &compose, args, 2, NULL, &result)
                : mesh_call_specialist(ctx, "S21", &compose, args, 2, NULL, &result);
            assert(mesh_context_usage(ctx).emitted_bytes == before.emitted_bytes);
            if (limit == 9) {
                MeshValueInfo info;
                const MeshPolicy policy = mesh_policy_default();
                assert(status == MESH_OK && result != right);
                assert(mesh_value_describe(result, &info) == MESH_OK && info.terms_upper == limit);
                verify_columns(ctx, result, routed ? NULL : csr_pins.apply, &policy, MESH_DOMAIN_Z, &full, NULL);
                mesh_value_release(result);
            } else
                assert(status == MESH_BUDGET && result == right);
            assert(mesh_context_usage(ctx).live_bytes == before.live_bytes);
        }
        mesh_value_release(right);
        mesh_value_release(left);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
}

int main(void)
{
    check_certified_diagonal();
    check_dense_vector_fallback();
    check_sparse_import_transpose_work();
    check_csr_axis_scan_work();
    check_matrix_routes(MESH_DOMAIN_Z);
    check_matrix_routes(MESH_DOMAIN_Q);
    check_matrix_routes(MESH_DOMAIN_INTERVAL);
    check_matrix_routes(MESH_DOMAIN_GF2);
    check_banded_transpose_work();
    check_tridiagonal_oracle(MESH_DOMAIN_Q, NULL);
    check_tridiagonal_oracle(MESH_DOMAIN_INTERVAL, NULL);
    check_tridiagonal_oracle(MESH_DOMAIN_Q, &(MeshWorkPolicy){MESH_WORK_GUARANTEED});
    check_tridiagonal_oracle(MESH_DOMAIN_Q, &(MeshWorkPolicy){MESH_WORK_INCREMENTAL});
    check_nonpoint_tridiagonal_plan();
    check_interval_sparse_endpoints();
    check_matrix_admission();
    check_matrix_growth_limits();
    uint32_t ints[] = {1, 2, 3, 4, 5, 6};
    MeshNumberInput x[6];
    for (size_t i = 0; i < 6; i++)
        x[i] = (MeshNumberInput){.numerator = {1, 1, &ints[i]}};
    MeshContext *ctx = NULL;
    MeshConfig config = mesh_config_default();
    config.budget.work_units = UINT64_C(4000000000);
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshLowRankInput lr = {MESH_DOMAIN_Z, 2, 2, 1, x, x + 2, 2, 2};
    MeshValue *a = NULL;
    assert(mesh_value_import(ctx, "linear.low_rank@1", &lr, sizeof lr, &a) == MESH_OK);
    MeshNumericVectorInput vi = {MESH_DOMAIN_Z, 2, NULL, x + 4};
    MeshValue *v = NULL;
    assert(mesh_value_import(ctx, "vector.number@1", &vi, sizeof vi, &v) == MESH_OK);
    MeshValue *y = call(ctx, "linear.apply", a, v);
    assert(at(ctx, y, 0) == 39 && at(ctx, y, 1) == 78);
    mesh_value_release(y);
    MeshValue *t = call(ctx, "linear.trace", a, NULL);
    int64_t z = 0;
    assert(mesh_value_get_i64(ctx, t, &z) == MESH_OK && z == 11);
    mesh_value_release(t);
    MeshValue *tr = call(ctx, "linear.transpose", a, NULL);
    y = call(ctx, "linear.apply", tr, v);
    assert(at(ctx, y, 0) == 51 && at(ctx, y, 1) == 68);
    mesh_value_release(y);
    MeshValue *sum = call(ctx, "linear.add", a, a);
    y = call(ctx, "linear.apply", sum, v);
    assert(at(ctx, y, 0) == 78 && at(ctx, y, 1) == 156);
    mesh_value_release(y);
    MeshValue *prod = call(ctx, "linear.compose", a, a);
    y = call(ctx, "linear.apply", prod, v);
    assert(at(ctx, y, 0) == 429 && at(ctx, y, 1) == 858);
    mesh_value_release(y);
    size_t offsets[] = {0, 2, 3}, cols[] = {0, 2, 1};
    MeshNumberInput cv[] = {x[1], x[2], x[3]};
    MeshCsrInput csr = {MESH_DOMAIN_Z, 2, 3, 3, offsets, cols, 3, 3, cv, 3};
    MeshValue *c = NULL, *v3 = NULL;
    assert(mesh_value_import(ctx, "linear.csr@1", &csr, sizeof csr, &c) == MESH_OK);
    MeshNumericVectorInput vi3 = {MESH_DOMAIN_Z, 3, NULL, x};
    assert(mesh_value_import(ctx, "vector.number@1", &vi3, sizeof vi3, &v3) == MESH_OK);
    y = call(ctx, "linear.apply", c, v3);
    assert(at(ctx, y, 0) == 11 && at(ctx, y, 1) == 8);
    mesh_value_release(y);
    MeshValue *cs = call(ctx, "linear.add", c, c);
    y = call(ctx, "linear.apply", cs, v3);
    assert(at(ctx, y, 0) == 22 && at(ctx, y, 1) == 16);
    mesh_value_release(y);
    mesh_value_release(cs);
    MeshNumberInput negcv[] = {{.numerator = {-1, 1, &ints[1]}},
                               {.numerator = {-1, 1, &ints[2]}},
                               {.numerator = {-1, 1, &ints[3]}}};
    MeshCsrInput negcsr = csr;
    negcsr.values = negcv;
    MeshValue *negc = NULL;
    assert(mesh_value_import(ctx, "linear.csr@1", &negcsr, sizeof negcsr, &negc) == MESH_OK);
    cs = call(ctx, "linear.add", c, negc);
    y = call(ctx, "linear.apply", cs, v3);
    assert(at(ctx, y, 0) == 0 && at(ctx, y, 1) == 0);
    mesh_value_release(y);
    mesh_value_release(cs);
    mesh_value_release(negc);
    MeshValue *ct = call(ctx, "linear.transpose", c, NULL), *v2 = NULL;
    MeshNumericVectorInput vi2 = {MESH_DOMAIN_Z, 2, NULL, x};
    assert(mesh_value_import(ctx, "vector.number@1", &vi2, sizeof vi2, &v2) == MESH_OK);
    y = call(ctx, "linear.apply", ct, v2);
    assert(at(ctx, y, 0) == 2 && at(ctx, y, 1) == 8 && at(ctx, y, 2) == 3);
    mesh_value_release(y);
    MeshValue *cc = call(ctx, "linear.compose", c, ct);
    y = call(ctx, "linear.apply", cc, v2);
    assert(at(ctx, y, 0) == 13 && at(ctx, y, 1) == 32);
    mesh_value_release(cc);
    mesh_value_release(y);
    mesh_value_release(v2);
    mesh_value_release(ct);
    size_t cp[] = {0, 1, 2, 3}, ri[] = {0, 1, 0};
    MeshNumberInput cvcol[] = {x[1], x[3], x[2]};
    MeshCscInput csc = {MESH_DOMAIN_Z, 2, 3, 3, cp, ri, 4, 3, cvcol, 3};
    MeshValue *from_csc = NULL;
    assert(mesh_value_import(ctx, "linear.csc@1", &csc, sizeof csc, &from_csc) == MESH_OK);
    y = call(ctx, "linear.apply", from_csc, v3);
    assert(at(ctx, y, 0) == 11 && at(ctx, y, 1) == 8);
    mesh_value_release(y);
    mesh_value_release(from_csc);
    size_t badcols[] = {2, 0, 1};
    csr.column_indices = badcols;
    MeshValue *unchanged = c;
    assert(mesh_value_import(ctx, "linear.csr@1", &csr, sizeof csr, &unchanged) == MESH_INVALID &&
           unchanged == c);
    MeshNumberInput zero = {0};
    MeshNumberInput bands[] = {zero,
                               x[1],
                               (MeshNumberInput){.numerator = {-1, 1, &ints[0]}},
                               (MeshNumberInput){.numerator = {-1, 1, &ints[0]}},
                               x[1],
                               (MeshNumberInput){.numerator = {-1, 1, &ints[0]}},
                               (MeshNumberInput){.numerator = {-1, 1, &ints[0]}},
                               x[1],
                               zero};
    MeshBandedInput band = {MESH_DOMAIN_Z, 3, 1, 1, bands, 9};
    MeshValue *b = NULL;
    assert(mesh_value_import(ctx, "linear.banded@1", &band, sizeof band, &b) == MESH_OK);
    y = call(ctx, "linear.apply", b, v3);
    assert(at(ctx, y, 0) == 0 && at(ctx, y, 1) == 0 && at(ctx, y, 2) == 4);
    mesh_value_release(y);
    MeshValue *bb = call(ctx, "linear.compose", b, b);
    y = call(ctx, "linear.apply", bb, v3);
    assert(at(ctx, y, 0) == 0 && at(ctx, y, 1) == -4 && at(ctx, y, 2) == 8);
    mesh_value_release(y);
    mesh_value_release(bb);
    MeshBandedInput qb = band;
    qb.domain = MESH_DOMAIN_Q;
    MeshValue *qmat = NULL, *qvec = NULL;
    assert(mesh_value_import(ctx, "linear.banded@1", &qb, sizeof qb, &qmat) == MESH_OK);
    MeshNumberInput qr[] = {x[0], zero, x[0]};
    MeshNumericVectorInput qin = {MESH_DOMAIN_Q, 3, NULL, qr};
    assert(mesh_value_import(ctx, "vector.number@1", &qin, sizeof qin, &qvec) == MESH_OK);
    MeshValue *sol = call(ctx, "linear.solve_tridiagonal", qmat, qvec);
    assert(at(ctx, sol, 0) == 1 && at(ctx, sol, 1) == 1 && at(ctx, sol, 2) == 1);
    mesh_value_release(sol);
    MeshNumberInput singular[] = {zero, zero, zero, zero, x[1], zero, zero, x[1], zero};
    MeshBandedInput sing = {MESH_DOMAIN_Q, 3, 1, 1, singular, 9};
    MeshValue *sm = NULL;
    assert(mesh_value_import(ctx, "linear.banded@1", &sing, sizeof sing, &sm) == MESH_OK);
    MeshRequest solve_req = {"linear.solve_tridiagonal", NULL, 0};
    const MeshValue *solve_args[] = {sm, qvec};
    MeshValue *unchanged_sol = qmat;
    assert(mesh_call(ctx, &solve_req, solve_args, 2, NULL, &unchanged_sol) != MESH_OK &&
           unchanged_sol == qmat);
    mesh_value_release(sm);
    mesh_value_release(qvec);
    mesh_value_release(qmat);
    MeshValue *bt = call(ctx, "linear.transpose", b, NULL);
    y = call(ctx, "linear.apply", bt, v3);
    assert(at(ctx, y, 0) == 0 && at(ctx, y, 1) == 0 && at(ctx, y, 2) == 4);
    mesh_value_release(y);
    mesh_value_release(bt);
    bands[0] = x[0];
    MeshValue *sentinel = b;
    assert(mesh_value_import(ctx, "linear.banded@1", &band, sizeof band, &sentinel) == MESH_INVALID &&
           sentinel == b);
    mesh_value_release(b);
    MeshNumberInput nonsym[] = {zero, x[1], x[2], x[3], x[4], zero};
    MeshBandedInput band2 = {MESH_DOMAIN_Z, 2, 1, 1, nonsym, 6};
    assert(mesh_value_import(ctx, "linear.banded@1", &band2, sizeof band2, &b) == MESH_OK);
    bt = call(ctx, "linear.transpose", b, NULL);
    MeshNumericVectorInput vi4 = {MESH_DOMAIN_Z, 2, NULL, x};
    MeshValue *v4 = NULL;
    assert(mesh_value_import(ctx, "vector.number@1", &vi4, sizeof vi4, &v4) == MESH_OK);
    y = call(ctx, "linear.apply", bt, v4);
    assert(at(ctx, y, 0) == 10 && at(ctx, y, 1) == 13);
    mesh_value_release(y);
    mesh_value_release(v4);
    mesh_value_release(bt);
    mesh_value_release(b);
    MeshNumberInput bits[] = {x[0], x[0], x[0]};
    size_t gp[] = {0, 2, 3}, gc[] = {0, 1, 1};
    MeshCsrInput gf = {MESH_DOMAIN_GF2, 2, 2, 3, gp, gc, 3, 3, bits, 3};
    MeshValue *g = NULL, *gv = NULL;
    assert(mesh_value_import(ctx, "linear.csr@1", &gf, sizeof gf, &g) == MESH_OK);
    MeshNumericVectorInput gi = {MESH_DOMAIN_GF2, 2, NULL, bits};
    assert(mesh_value_import(ctx, "vector.number@1", &gi, sizeof gi, &gv) == MESH_OK);
    y = call(ctx, "linear.apply", g, gv);
    assert(at(ctx, y, 0) == 0 && at(ctx, y, 1) == 1);
    mesh_value_release(y);
    mesh_value_release(gv);
    mesh_value_release(g);
    MeshNumberInput iq[] = {{.interval = {1.0, 1.0}},
                            {.interval = {2.0, 2.0}},
                            {.interval = {3.0, 3.0}},
                            {.interval = {4.0, 4.0}}};
    MeshLowRankInput ilr = {MESH_DOMAIN_INTERVAL, 2, 2, 1, iq, iq + 2, 2, 2};
    MeshValue *ia = NULL, *iv = NULL;
    assert(mesh_value_import(ctx, "linear.low_rank@1", &ilr, sizeof ilr, &ia) == MESH_OK);
    MeshNumericVectorInput iin = {MESH_DOMAIN_INTERVAL, 2, NULL, iq};
    assert(mesh_value_import(ctx, "vector.number@1", &iin, sizeof iin, &iv) == MESH_OK);
    MeshPolicy enclosed = mesh_policy_default();
    enclosed.precision = MESH_PRECISION_ENCLOSED;
    MeshRequest iapply = {"linear.apply", NULL, 0};
    const MeshValue *iargs[] = {ia, iv};
    assert(mesh_call(ctx, &iapply, iargs, 2, &enclosed, &y) == MESH_OK);
    MeshAttr index = {.key = "index", .kind = MESH_ATTR_U64, .as.u64 = 0};
    MeshRequest entry = {"vector.entry", &index, 1};
    const MeshValue *entry_args[] = {y};
    MeshValue *is = NULL;
    MeshInterval enclosure;
    assert(mesh_call(ctx, &entry, entry_args, 1, &enclosed, &is) == MESH_OK);
    assert(mesh_value_get_interval(ctx, is, &enclosure) == MESH_OK && enclosure.lower <= 11.0 &&
           enclosure.upper >= 11.0);
    mesh_value_release(is);
    mesh_value_release(y);
    mesh_value_release(iv);
    mesh_value_release(ia);
    MeshRequest apply = {"linear.apply", NULL, 0};
    const MeshValue *pinned_args[] = {a, v};
    assert(mesh_call_specialist(ctx, "S20", &apply, pinned_args, 2, NULL, &y) == MESH_OK);
    assert(at(ctx, y, 0) == 39 && at(ctx, y, 1) == 78);
    mesh_value_release(y);
    mesh_value_release(c);
    mesh_value_release(v3);
    mesh_value_release(prod);
    mesh_value_release(sum);
    mesh_value_release(tr);
    mesh_value_release(v);
    mesh_value_release(a);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    puts("g3 matrix tests passed");
    return 0;
}
