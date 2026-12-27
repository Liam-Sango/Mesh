#include <mesh/mesh.h>
#include <mesh/formats/discrete.h>
#include <mesh/formats/matrix.h>
#include <mesh/formats/tensor.h>
#include <mesh/formats/vector.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <pthread.h>
#endif

#define REQUIRE(c)                                                                                         \
    do {                                                                                                   \
        if (!(c)) {                                                                                        \
            fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #c);                                        \
            return 1;                                                                                      \
        }                                                                                                  \
    } while (0)

typedef struct {
    uint32_t seed;
    int result;
} Worker;

enum { MUTATION_TRIALS = 24, CSR_ROWS = 4, CSR_COLUMNS = 5, AFFINE_ROWS = 5, AFFINE_COLUMNS = 67 };

static uint32_t mutation_word(uint32_t *seed)
{
    *seed = *seed * UINT32_C(1664525) + UINT32_C(1013904223);
    return *seed;
}

static int check_refusal(MeshContext *ctx, MeshApiStatus status, MeshApiStatus expected, const MeshValue *out,
                         const MeshValue *prior, MeshAccounting before)
{
    const MeshDiagnostic error = mesh_context_diagnostic(ctx);
    if (status != expected)
        fprintf(stderr, "mutation expected %s, got %s (%s)\n", mesh_status_string(expected),
                mesh_status_string(status), error.message ? error.message : "no diagnostic");
    REQUIRE(status == expected && out == prior && error.code == expected && error.message && *error.message);
    const MeshAccounting after = mesh_context_usage(ctx);
    REQUIRE(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
    REQUIRE(after.charged_work >= before.charged_work);
    return 0;
}

static int reject_import(MeshContext *ctx, const char *format, const void *input, size_t size, MeshApiStatus expected,
                         MeshValue *prior)
{
    const MeshAccounting before = mesh_context_usage(ctx);
    MeshValue *out = prior;
    const MeshApiStatus status = mesh_value_import(ctx, format, input, size, &out);
    return check_refusal(ctx, status, expected, out, prior, before);
}

static int reject_request(MeshContext *ctx, const char *pin, const MeshRequest *request,
                          const MeshValue *const *args, size_t count, MeshValue *prior)
{
    const MeshAccounting before = mesh_context_usage(ctx);
    MeshValue *out = prior;
    const MeshApiStatus status = pin ? mesh_call_specialist(ctx, pin, request, args, count, NULL, &out) :
                                       mesh_call(ctx, request, args, count, NULL, &out);
    return check_refusal(ctx, status, MESH_INVALID, out, prior, before);
}

static MeshNumberInput small_integer(int value, uint32_t *magnitude)
{
    *magnitude = (uint32_t)(value < 0 ? -value : value);
    const MeshIntegerInput integer = {value < 0 ? -1 : value > 0, value != 0, value ? magnitude : NULL};
    return (MeshNumberInput){.numerator = integer};
}

static int verify_csr_mutations(MeshContext *ctx, MeshContext *other, uint32_t seed)
{
    const char *format = "linear.csr@1", *pin = "S21.csr.apply.v1";
    const MeshRequest apply = {.operation_id = "linear.apply"};
    for (size_t trial = 0; trial < MUTATION_TRIALS; ++trial) {
        const size_t rows = 2 + mutation_word(&seed) % (CSR_ROWS - 1);
        const size_t columns = 3 + mutation_word(&seed) % (CSR_COLUMNS - 2);
        int dense[CSR_ROWS][CSR_COLUMNS], coordinates[CSR_COLUMNS];
        size_t offsets[CSR_ROWS + 1], indices[CSR_ROWS * CSR_COLUMNS], nnz = 0;
        MeshNumberInput values[CSR_ROWS * CSR_COLUMNS], coefficients[CSR_COLUMNS];
        uint32_t magnitudes[CSR_ROWS * CSR_COLUMNS], coordinate_magnitudes[CSR_COLUMNS];
        for (size_t i = 0; i < rows; ++i) {
            offsets[i] = nnz;
            for (size_t j = 0; j < columns; ++j) {
                int coefficient = (int)((mutation_word(&seed) >> 24) % 7) - 3;
                if (i == 0 && j < 2 && !coefficient)
                    coefficient = 1;
                dense[i][j] = coefficient;
                if (coefficient) {
                    indices[nnz] = j;
                    values[nnz] = small_integer(coefficient, &magnitudes[nnz]);
                    ++nnz;
                }
            }
        }
        offsets[rows] = nnz;
        for (size_t j = 0; j < columns; ++j) {
            coordinates[j] = (int)((mutation_word(&seed) >> 24) % 9) - 4;
            coefficients[j] = small_integer(coordinates[j], &coordinate_magnitudes[j]);
        }
        int64_t expected[CSR_ROWS] = {0};
        for (size_t i = 0; i < rows; ++i)
            for (size_t j = 0; j < columns; ++j)
                expected[i] += (int64_t)dense[i][j] * coordinates[j];
        const MeshCsrInput input = {MESH_DOMAIN_Z, rows, columns, nnz, offsets, indices, rows + 1, nnz, values, nnz};
        const MeshNumericVectorInput vector = {MESH_DOMAIN_Z, columns, NULL, coefficients};
        const MeshAccounting trial_start = mesh_context_usage(ctx);
        MeshValue *matrix = NULL, *point = NULL;
        REQUIRE(mesh_value_import(ctx, format, &input, sizeof input, &matrix) == MESH_OK);
        REQUIRE(mesh_value_import(ctx, "vector.number@1", &vector, sizeof vector, &point) == MESH_OK);
        MeshCsrInput bad = input;
        MeshApiStatus expected_error = MESH_INVALID;
        const size_t mutation = trial % 8;
        switch (mutation) {
        case 0: bad.row_offset_count = rows; break;
        case 1: offsets[0] = 1; break;
        case 2: offsets[1] = nnz + 1; break;
        case 3: indices[1] = indices[0]; break;
        case 4: indices[nnz - 1] = columns; break;
        case 5: values[nnz - 1] = (MeshNumberInput){0}; break;
        case 6: bad.value_count = nnz - 1; break;
        case 7: bad.rows = SIZE_MAX; expected_error = MESH_RANGE; break;
        }
        REQUIRE(reject_import(ctx, format, &bad, sizeof bad, expected_error, matrix) == 0);

        MeshValueInfo described;
        REQUIRE(mesh_value_describe(matrix, &described) == MESH_OK && described.domain == MESH_DOMAIN_Z &&
                described.terms_upper == nnz && !strcmp(described.format_id, format));

        /* Apply the imported matrix after mutating its former backing arrays. */
        const MeshValue *args[] = {matrix, point};
        for (size_t pinned = 0; pinned < 2; ++pinned) {
            MeshValue *result = NULL;
            const MeshApiStatus status = pinned ? mesh_call_specialist(ctx, pin, &apply, args, 2, NULL, &result) :
                                                   mesh_call(ctx, &apply, args, 2, NULL, &result);
            REQUIRE(status == MESH_OK && mesh_context_diagnostic(ctx).code == MESH_OK);
            MeshBlob blob = {0};
            REQUIRE(mesh_value_export(ctx, result, "array/row-major-i64", NULL, 0, &blob) == MESH_OK);
            REQUIRE(blob.size == rows * sizeof *expected && !memcmp(blob.data, expected, blob.size));
            mesh_blob_release(ctx, &blob);
            mesh_value_release(result);
        }
        const MeshAttr extra = {.key = "column", .kind = MESH_ATTR_U64, .as.u64 = columns - 1};
        const MeshRequest malformed = {"linear.apply", &extra, 1};
        REQUIRE(reject_request(ctx, (trial % 2) ? pin : NULL, &malformed, args, 2, matrix) == 0);

        const uint64_t unordered_ids[] = {1, 0, 2, 3, 4};
        MeshNumericVectorInput incompatible = vector;
        if (trial % 2) incompatible.axis_ids = unordered_ids;
        else --incompatible.length;
        MeshValue *wrong = NULL;
        REQUIRE(mesh_value_import(ctx, "vector.number@1", &incompatible, sizeof incompatible, &wrong) == MESH_OK);
        args[1] = wrong;
        REQUIRE(reject_request(ctx, (trial % 2) ? NULL : pin, &apply, args, 2, point) == 0);
        mesh_value_release(wrong);
        if (!trial) {
            MeshValue *foreign = NULL;
            REQUIRE(mesh_value_import(other, "vector.number@1", &vector, sizeof vector, &foreign) == MESH_OK);
            const MeshAccounting foreign_before = mesh_context_usage(other);
            args[1] = foreign;
            REQUIRE(reject_request(ctx, pin, &apply, args, 2, point) == 0);
            const MeshAccounting foreign_after = mesh_context_usage(other);
            REQUIRE(foreign_before.live_bytes == foreign_after.live_bytes &&
                    foreign_before.emitted_bytes == foreign_after.emitted_bytes && foreign_before.charged_work == foreign_after.charged_work);
            mesh_value_release(foreign);
        }
        mesh_value_release(point);
        mesh_value_release(matrix);
        REQUIRE(mesh_context_usage(ctx).live_bytes == trial_start.live_bytes);
    }
    return 0;
}

static int verify_packed_affine_mutations(MeshContext *ctx, MeshContext *other, uint32_t seed)
{
    const char *format = "bool.affine@1", *pin = "S10.affine.evaluate.v1";
    const size_t widths[] = {63, 65, 67};
    for (size_t trial = 0; trial < MUTATION_TRIALS; ++trial) {
        const size_t rows = 3 + mutation_word(&seed) % (AFFINE_ROWS - 2);
        const size_t columns = widths[trial / 8];
        const size_t stride = columns / 64 + (columns % 64 != 0);
        uint64_t input_ids[AFFINE_COLUMNS], output_ids[AFFINE_ROWS], point[AFFINE_COLUMNS + 1] = {0};
        uint64_t matrix[AFFINE_ROWS * 2] = {0}, bias = 0, expected[AFFINE_ROWS];
        uint8_t dense[AFFINE_ROWS][AFFINE_COLUMNS], offsets[AFFINE_ROWS];
        for (size_t j = 0; j < columns; ++j) {
            input_ids[j] = 2 * (columns - j) + 1;
            point[j] = mutation_word(&seed) >> 31;
        }
        for (size_t i = 0; i < rows; ++i) {
            output_ids[i] = UINT64_MAX - 3 * i;
            offsets[i] = (uint8_t)(mutation_word(&seed) >> 31);
            bias |= (uint64_t)offsets[i] << i;
            for (size_t j = 0; j < columns; ++j) {
                dense[i][j] = (uint8_t)(mutation_word(&seed) >> 31);
                matrix[i * stride + j / 64] |= (uint64_t)dense[i][j] << (j % 64);
            }
        }
        for (size_t i = 0; i < rows; ++i) {
            uint64_t sum = offsets[i];
            for (size_t j = 0; j < columns; ++j)
                sum += dense[i][j] * point[j];
            expected[i] = sum % 2;
        }
        const MeshAffineGF2Input input = {rows, columns, input_ids, output_ids, matrix, &bias};
        const MeshAccounting trial_start = mesh_context_usage(ctx);
        MeshValue *map = NULL;
        REQUIRE(mesh_value_import(ctx, format, &input, sizeof input, &map) == MESH_OK);
        MeshValue *foreign = NULL;
        if (!trial)
            REQUIRE(mesh_value_import(other, format, &input, sizeof input, &foreign) == MESH_OK);
        MeshAffineGF2Input bad = input;
        size_t descriptor_size = sizeof bad;
        MeshApiStatus expected_error = MESH_INVALID;
        switch (trial % 8) {
        case 0: input_ids[columns - 1] = input_ids[0]; break;
        case 1: output_ids[rows - 1] = output_ids[0]; break;
        case 2: matrix[stride - 1] |= UINT64_C(1) << (columns % 64); break;
        case 3: bias |= UINT64_C(1) << rows; break;
        case 4: bad.input_ids = NULL; break;
        case 5: --descriptor_size; break;
        case 6: bad.cols = SIZE_MAX; expected_error = MESH_RANGE; break;
        case 7: bad.matrix = NULL; break;
        }
        REQUIRE(reject_import(ctx, format, &bad, descriptor_size, expected_error, map) == 0);

        input_ids[0] = 0;
        output_ids[0] = 0;
        bias ^= UINT64_C(1);
        MeshAxisGroup input_axis, output_axis;
        REQUIRE(mesh_value_axis_group(map, "input", 0, &input_axis) == MESH_OK && input_axis.id_base == 2 * columns + 1);
        REQUIRE(mesh_value_axis_group(map, "output", 0, &output_axis) == MESH_OK && output_axis.id_base == UINT64_MAX);

        const MeshAttr input_attr = {.key = "input", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {point, columns}};
        const MeshRequest evaluate = {"map.evaluate", &input_attr, 1};
        const MeshValue *args[] = {map};
        for (size_t pinned = 0; pinned < 2; ++pinned) {
            MeshValue *result = NULL;
            const MeshApiStatus status = pinned ? mesh_call_specialist(ctx, pin, &evaluate, args, 1, NULL, &result) :
                                                   mesh_call(ctx, &evaluate, args, 1, NULL, &result);
            REQUIRE(status == MESH_OK && mesh_context_diagnostic(ctx).code == MESH_OK);
            MeshBlob blob = {0};
            REQUIRE(mesh_value_export(ctx, result, "array/row-major-u64", NULL, 0, &blob) == MESH_OK);
            REQUIRE(blob.size == rows * sizeof *expected && !memcmp(blob.data, expected, blob.size));
            mesh_blob_release(ctx, &blob);
            mesh_value_release(result);
        }
        MeshAttr wrong[] = {input_attr, input_attr};
        MeshRequest malformed = {"map.evaluate", wrong, 1};
        switch (trial % 6) {
        case 0: --wrong[0].as.u64_list.length; break;
        case 1: ++wrong[0].as.u64_list.length; break;
        case 2: wrong[0] = (MeshAttr){.key = "input", .kind = MESH_ATTR_U64, .as.u64 = 1}; break;
        case 3: wrong[0].key = "indices"; break;
        case 4: malformed.attr_count = 2; break;
        case 5: wrong[0].as.u64_list.data = NULL; break;
        }
        REQUIRE(reject_request(ctx, ((trial / 6) % 2) ? pin : NULL, &malformed, args, 1, map) == 0);
        if (foreign) {
            const MeshAccounting foreign_before = mesh_context_usage(other);
            args[0] = foreign;
            REQUIRE(reject_request(ctx, pin, &evaluate, args, 1, map) == 0);
            const MeshAccounting foreign_after = mesh_context_usage(other);
            REQUIRE(foreign_before.live_bytes == foreign_after.live_bytes &&
                    foreign_before.emitted_bytes == foreign_after.emitted_bytes && foreign_before.charged_work == foreign_after.charged_work);
            mesh_value_release(foreign);
            args[0] = map;
        }
        point[seed % columns] = trial % 2 ? 2 : UINT64_MAX;
        REQUIRE(reject_request(ctx, (trial % 2) ? NULL : pin, &evaluate, args, 1, map) == 0);
        mesh_value_release(map);
        REQUIRE(mesh_context_usage(ctx).live_bytes == trial_start.live_bytes);
    }
    return 0;
}

static int verify_explicit_caps(void)
{
    const uint64_t ids[] = {31, 2}, dims[] = {2, 3}, ranks[] = {1, 2, 1};
    const int64_t factors[] = {2, -1, 3, 4, -2, 1, 2, 0, -3, 5};
    const int64_t cores[] = {1, 0, 0, 1, 6, 5, 1, -3, -10, 12};
    const MeshCpI64Input cp = {ids, dims, 2, 2, factors, 10};
    const MeshTtI64Input tt = {ids, dims, ranks, 2, cores, 10};
    const uint32_t one = 1, two = 2, three = 3;
    const MeshNumberInput rationals[] = {
        {.numerator = {1, 1, &one}, .denominator = {1, 1, &two}},
        {.numerator = {-1, 1, &three}, .denominator = {1, 1, &two}},
        {.numerator = {1, 1, &two}},
    };
    const MeshNumericVectorInput vector = {MESH_DOMAIN_Q, 3, NULL, rationals};
    MeshAttr block[] = {{"offset", MESH_ATTR_U64, {.u64 = 2}}, {"length", MESH_ATTR_U64, {.u64 = 3}}};
    const MeshAttr rounding = {"rounding", MESH_ATTR_STRING, {.string = "nearest-even"}};
    const int64_t slice[] = {1, -3, -10};
    const double rounded[] = {0.5, -1.5, 2.0};
    const struct {
        const char *format, *target;
        const void *input, *oracle;
        size_t size, bytes;
        const MeshAttr *attrs;
        size_t attr_count;
    } exports[] = {
        {"function.cp@1", "array/row-major-i64", &cp, slice, sizeof cp, sizeof slice, block, 2},
        {"vector.number@1", "array/row-major-f64", &vector, rounded, sizeof vector, sizeof rounded, &rounding, 1},
    };
    for (size_t i = 0; i < sizeof exports / sizeof *exports; ++i)
        for (size_t shortfall = 0; shortfall < 2; ++shortfall) {
            MeshConfig config = mesh_config_default();
            config.budget.output_bytes = exports[i].bytes - shortfall;
            MeshContext *ctx = NULL;
            MeshValue *value = NULL;
            REQUIRE(mesh_context_create(&config, &ctx) == MESH_OK);
            REQUIRE(mesh_value_import(ctx, exports[i].format, exports[i].input, exports[i].size, &value) == MESH_OK);
            MeshBlob blob = {0};
            const MeshAccounting before = mesh_context_usage(ctx);
            const MeshApiStatus status = mesh_value_export(ctx, value, exports[i].target, exports[i].attrs,
                                                           exports[i].attr_count, &blob);
            if (shortfall) {
                REQUIRE(status == MESH_BUDGET && !blob.data && !blob._owned && !blob.size);
                REQUIRE(mesh_context_usage(ctx).charged_work == before.charged_work);
            } else {
                REQUIRE(status == MESH_OK && blob.size == exports[i].bytes);
                REQUIRE(!memcmp(blob.data, exports[i].oracle, blob.size));
                if (i == 0) {
                    block[1].as.u64 = UINT64_MAX;
                    const MeshBlob previous = blob;
                    REQUIRE(mesh_value_export(ctx, value, exports[i].target, block, 2, &blob) == MESH_INVALID);
                    REQUIRE(blob.data == previous.data && blob.size == previous.size && blob._owned == previous._owned);
                    block[1].as.u64 = 3;
                }
                const MeshBlob previous = blob;
                REQUIRE(mesh_value_export(ctx, value, exports[i].target, exports[i].attrs,
                                          exports[i].attr_count, &blob) == MESH_BUDGET);
                REQUIRE(blob.data == previous.data && blob.size == previous.size && blob._owned == previous._owned);
                mesh_blob_release(ctx, &blob);
            }
            REQUIRE(mesh_context_usage(ctx).emitted_bytes == (shortfall ? 0 : exports[i].bytes));
            REQUIRE(mesh_context_usage(ctx).live_bytes == before.live_bytes);
            mesh_value_release(value);
            REQUIRE(mesh_context_destroy(ctx) == MESH_OK);
        }

    const uint64_t starts[] = {0, 1}, sizes[] = {2, 2}, points[] = {1, 2, 0, 1, 0, 1};
    const MeshAttr tile[] = {{"starts", MESH_ATTR_U64_LIST, {.u64_list = {starts, 2}}},
                             {"sizes", MESH_ATTR_U64_LIST, {.u64_list = {sizes, 2}}}};
    const MeshAttr projected[] = {{"axes", MESH_ATTR_U64_LIST, {.u64_list = {ids, 1}}},
                                  {"starts", MESH_ATTR_U64_LIST, {.u64_list = {starts + 1, 1}}},
                                  {"sizes", MESH_ATTR_U64_LIST, {.u64_list = {sizes, 1}}}};
    const MeshAttr sampling[] = {{"points", MESH_ATTR_U64_LIST, {.u64_list = {points, 6}}},
                                 {"count", MESH_ATTR_U64, {.u64 = 3}}};
    const int64_t expected_tile[] = {5, 1, -10, 12}, expected_projected[] = {-5, 13}, expected_samples[] = {12, 5, 5};
    const struct {
        MeshRequest request;
        const int64_t *oracle;
        size_t bytes;
    } output[] = {
        {{"field.materialize_tile", tile, 2}, expected_tile, sizeof expected_tile},
        {{"field.materialize_projected_tile", projected, 3}, expected_projected, sizeof expected_projected},
        {{"field.sample_points", sampling, 2}, expected_samples, sizeof expected_samples},
    };
    const char *formats[] = {"function.cp@1", "function.tt@1"};
    const char *pins[][3] = {{"S49.field.cp.tile.v1", "S49.field.cp.projected_tile.v1", "S49.field.cp.sample_points.v1"},
                             {"S49.field.tt.tile.v1", "S49.field.tt.projected_tile.v1", "S49.field.tt.sample.v1"}};
    for (size_t f = 0; f < sizeof formats / sizeof *formats; ++f)
        for (size_t o = 0; o < sizeof output / sizeof *output; ++o) {
            MeshConfig config = mesh_config_default();
            size_t charged = 0;
            for (size_t pass = 0; pass < 4; ++pass) {
                if (pass == 1 || pass == 2)
                    config.budget.output_bytes = charged - (pass == 2);
                if (pass == 3)
                    config.budget.output_bytes = mesh_config_default().budget.output_bytes;
                MeshContext *ctx = NULL;
                MeshValue *value = NULL;
                REQUIRE(mesh_context_create(&config, &ctx) == MESH_OK);
                REQUIRE(mesh_value_import(ctx, formats[f], f ? (const void *)&tt : &cp, f ? sizeof tt : sizeof cp,
                                          &value) == MESH_OK);
                MeshPolicy dense = mesh_policy_default();
                dense.allow_dense = true;
                dense.compact_only = false;
                const MeshValue *args[] = {value};
                MeshValue *result = value;
                const MeshAccounting before = mesh_context_usage(ctx);
                const MeshApiStatus status = pass == 3 ?
                    mesh_call(ctx, &output[o].request, args, 1, &dense, &result) :
                    mesh_call_specialist(ctx, pins[f][o], &output[o].request, args, 1, &dense, &result);
                if (pass == 2) {
                    REQUIRE(status == MESH_BUDGET && result == value);
                    REQUIRE(mesh_context_usage(ctx).emitted_bytes == before.emitted_bytes);
                } else {
                    if (status != MESH_OK)
                        fprintf(stderr, "%s with %zu output bytes returned %s (%s)\n", pins[f][o],
                                config.budget.output_bytes, mesh_status_string(status), mesh_context_diagnostic(ctx).message);
                    REQUIRE(status == MESH_OK && result != value);
                    const size_t produced = mesh_context_usage(ctx).emitted_bytes - before.emitted_bytes;
                    REQUIRE(produced >= output[o].bytes);
                    if (pass == 1) {
                        REQUIRE(produced == charged);
                        MeshValue *previous = result;
                        REQUIRE(mesh_call(ctx, &output[o].request, args, 1, &dense, &result) == MESH_BUDGET);
                        REQUIRE(result == previous && mesh_context_usage(ctx).emitted_bytes == charged);
                    } else {
                        if (pass == 0) charged = produced;
                        MeshBlob blob = {0};
                        REQUIRE(mesh_value_export(ctx, result, "array/row-major-i64", NULL, 0, &blob) == MESH_OK);
                        REQUIRE(blob.size == output[o].bytes && !memcmp(blob.data, output[o].oracle, blob.size));
                        mesh_blob_release(ctx, &blob);
                    }
                    mesh_value_release(result);
                }
                REQUIRE(mesh_context_usage(ctx).live_bytes == before.live_bytes);
                mesh_value_release(value);
                REQUIRE(mesh_context_destroy(ctx) == MESH_OK);
            }
        }
    return 0;
}

static int exercise(uint32_t seed)
{
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = SIZE_MAX / 4;
    MeshContext *ctx = NULL;
    REQUIRE(mesh_context_create(&cfg, &ctx) == MESH_OK);
    for (unsigned trial = 0; trial < 96; ++trial) {
        uint64_t ids[2] = {0, 1}, shape[2] = {2, 2}, indices[2];
        int64_t coeff[4];
        for (size_t i = 0; i < 4; ++i) {
            coeff[i] = (int64_t)((mutation_word(&seed) >> 24) % 5);
        }
        indices[0] = (seed >> 1) & 1u;
        indices[1] = (seed >> 2) & 1u;
        MeshCpI64Input in = {ids, shape, 2, 1, coeff, 4};
        unsigned mode = trial % 5;
        if (mode == 1)
            ids[1] = ids[0];
        if (mode == 2)
            shape[1] = 0;
        if (mode == 3)
            in.coefficient_count = 3;
        if (mode == 4)
            in.coefficient_count = 0;
        MeshValue *v = NULL;
        MeshApiStatus status = mesh_value_import(ctx, "function.cp@1", &in, sizeof in, &v);
        if (mode) {
            REQUIRE(status != MESH_OK && v == NULL);
            continue;
        }
        REQUIRE(status == MESH_OK && v != NULL);
        MeshAttr attr = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {indices, 2}};
        MeshRequest request = {"function.evaluate", &attr, 1};
        const MeshValue *args[] = {v};
        MeshValue *out = NULL;
        REQUIRE(mesh_call(ctx, &request, args, 1, NULL, &out) == MESH_OK);
        int64_t got = -1;
        REQUIRE(mesh_value_get_i64(ctx, out, &got) == MESH_OK);
        REQUIRE(got == coeff[indices[0]] * coeff[2 + indices[1]]);
        mesh_value_release(out);
        out = NULL;
        attr.as.u64_list.length = 1;
        REQUIRE(mesh_call(ctx, &request, args, 1, NULL, &out) != MESH_OK && out == NULL);
        attr.as.u64_list.length = 2;
        indices[0] = 2;
        REQUIRE(mesh_call(ctx, &request, args, 1, NULL, &out) != MESH_OK && out == NULL);
        mesh_value_release(v);
    }
    /* Overflow in offset + length must be rejected before any output allocation. */
    uint64_t ids[] = {0}, shape[] = {2};
    int64_t coeff[] = {1, 2};
    MeshCpI64Input in = {ids, shape, 1, 1, coeff, 2};
    MeshValue *v = NULL;
    REQUIRE(mesh_value_import(ctx, "function.cp@1", &in, sizeof in, &v) == MESH_OK);
    MeshAttr attrs[] = {{.key = "offset", .kind = MESH_ATTR_U64, .as.u64 = UINT64_MAX},
                        {.key = "length", .kind = MESH_ATTR_U64, .as.u64 = 2}};
    MeshBlob blob = {0};
    REQUIRE(mesh_value_export(ctx, v, "array/row-major-i64", attrs, 2, &blob) != MESH_OK);
    REQUIRE(blob.data == NULL && blob.size == 0);
    attrs[0].as.u64 = 0;
    attrs[1].as.u64 = SIZE_MAX;
    REQUIRE(mesh_value_export(ctx, v, "array/row-major-i64", attrs, 2, &blob) != MESH_OK);
    REQUIRE(blob.data == NULL && blob.size == 0);
    mesh_value_release(v);
    MeshContext *other = NULL;
    REQUIRE(mesh_context_create(&cfg, &other) == MESH_OK);
    REQUIRE(verify_csr_mutations(ctx, other, seed ^ UINT32_C(0x632be59b)) == 0);
    REQUIRE(verify_packed_affine_mutations(ctx, other, seed ^ UINT32_C(0x9e3779b9)) == 0);
    REQUIRE(mesh_context_usage(ctx).charged_work <= cfg.budget.work_units);
    REQUIRE(mesh_context_destroy(other) == MESH_OK);
    REQUIRE(mesh_context_destroy(ctx) == MESH_OK);
    return 0;
}
#ifdef _WIN32
static DWORD WINAPI worker_main(LPVOID arg)
{
    Worker *w = arg;
    w->result = exercise(w->seed);
    return 0;
}
#else
static void *worker_main(void *arg)
{
    Worker *w = arg;
    w->result = exercise(w->seed);
    return NULL;
}
#endif
int main(void)
{
    Worker workers[4] = {{1, -1}, {17, -1}, {12345, -1}, {987654321, -1}};
#ifdef _WIN32
    HANDLE threads[4];
    for (size_t i = 0; i < 4; ++i) {
        threads[i] = CreateThread(NULL, 0, worker_main, &workers[i], 0, NULL);
        if (!threads[i]) {
            for (size_t j = 0; j < i; ++j) {
                WaitForSingleObject(threads[j], INFINITE);
                CloseHandle(threads[j]);
            }
            return 1;
        }
    }
    for (size_t i = 0; i < 4; ++i) {
        WaitForSingleObject(threads[i], INFINITE);
        CloseHandle(threads[i]);
    }
#else
    pthread_t threads[4];
    for (size_t i = 0; i < 4; ++i) {
        if (pthread_create(&threads[i], NULL, worker_main, &workers[i])) {
            for (size_t j = 0; j < i; ++j)
                pthread_join(threads[j], NULL);
            return 1;
        }
    }
    for (size_t i = 0; i < 4; ++i)
        if (pthread_join(threads[i], NULL))
            return 1;
#endif
    for (size_t i = 0; i < 4; ++i)
        if (workers[i].result)
            return 1;
    if (verify_explicit_caps())
        return 1;
    const size_t workers_count = sizeof workers / sizeof *workers;
    const size_t trials = workers_count * MUTATION_TRIALS;
    printf("CSR and packed affine each passed %zu seeded cases, %zu oracle calls, %zu malformed imports, "
           "%zu malformed calls, and %zu foreign-context refusals.\n",
           trials, 2 * trials, trials, 2 * trials, workers_count);
    puts("independent contexts and bounded metadata checks passed");
    return 0;
}
