enum { GF2_AXES = 256, GF2_WORDS = GF2_AXES / 64 };

static void gf2_case(bool constraints, size_t rows, size_t cols, size_t rank,
                     unsigned fill, bool inconsistent, uint32_t seed)
{
    const double started = now();
    const size_t words = (cols + 63) / 64, result_words = (rows + 63) / 64;
    uint64_t ids[GF2_AXES], labels[GF2_AXES], bias[GF2_WORDS] = {0}, witness[GF2_WORDS];
    uint64_t *matrix = calloc(rows * words, sizeof *matrix);
    if (!matrix)
        exit(1);
    uint32_t random = seed;
    const size_t rotation = matrix_word(&random) % cols;
    for (size_t i = 0; i < cols; ++i)
        ids[i] = 9 + 3 * i;
    for (size_t i = 0; i < rows; ++i)
        labels[i] = 7 + 5 * i;
    for (size_t w = 0; w < words; ++w) {
        const uint64_t low = matrix_word(&random);
        const uint64_t high = matrix_word(&random);
        witness[w] = (high << 32) | low;
    }
    for (size_t i = 0; i < rank; ++i) {
        uint64_t *row = matrix + i * words;
        packed_put(row, (i + rotation) % cols, 1);
        for (size_t j = rank; j < cols; ++j)
            packed_put(row, (j + rotation) % cols, (matrix_word(&random) >> 24) < fill);
    }
    for (size_t i = rank; i < rows; ++i) {
        uint64_t *row = matrix + i * words;
        for (size_t j = 0; j < rank; ++j)
            if ((matrix_word(&random) >> 24) < fill)
                for (size_t w = 0; w < words; ++w)
                    row[w] ^= matrix[j * words + w];
    }
    if (inconsistent)
        memcpy(matrix + (rows - 1) * words, matrix, words * sizeof(uint64_t));
    for (size_t i = 0; i < rows; ++i) {
        unsigned bit = 0;
        for (size_t w = 0; w < words; ++w)
            bit ^= parity_word(matrix[i * words + w] & witness[w]);
        packed_put(bias, i, bit ^ (inconsistent && i + 1 == rows));
    }
    const MeshAffineGF2Input model = {rows, cols, ids, labels, matrix, bias};
    const BinarySystemFixture fixture = {&model, constraints};
    const double construction = now() - started;
    const size_t bytes = (rows + cols + rows * words + result_words) * sizeof(uint64_t);
    const size_t structured = rows * (words + 1) * sizeof(uint64_t) + sizeof(int64_t);
    const size_t power = constraints ? cols - rank : rank;
    const int64_t expected = inconsistent ? 0 : INT64_C(1) << power;
    if (gf2_eliminate_packed(&fixture, cols, words) != expected)
        exit(2);
    char label[192];
    snprintf(label, sizeof label, "%s rows=%zu cols=%zu rank=%zu fill=%u consistent=%s width=1 seed=%u logical=2^%zu",
             constraints ? "binary_constraints" : "affine_image", rows, cols, rank, fill,
             inconsistent ? "no" : "yes", (unsigned)seed, cols);
    ScalarCase sample = {label, constraints ? "S11.constraints.count.v1" : "S10.affine.image_count.v1",
                         {.operation_id = constraints ? "constraints.count" : "map.image_count"},
                         &fixture, cols, words, bytes, PROCESS_BYTES, structured, construction, 0,
                         gf2_eliminate_packed, rows <= 16 && cols <= 16 ? gf2_enumerate : NULL, NULL, 0};
    run_process_case(&sample, constraints ? "bool.constraints@1" : "bool.affine@1", &model, sizeof model);
    free(matrix);
}

static int64_t control_context_count(const void *fixture, size_t axes, size_t k)
{
    const ControlFixture *f = fixture;
    size_t eligible = 0;
    for (size_t s = 0; s < ((size_t)1 << k); ++s) {
        const uint64_t *mask = f->masks + s * f->words;
        bool valid = true;
        for (size_t i = 0; i < f->fixed && valid; ++i)
            valid = (f->input[i] ^ packed_bit(mask, k + i)) == f->output[i];
        eligible += valid;
    }
    /* In each eligible context, the output's first bit fixes the
     * common parity coordinate, and then all k control bits follow. */
    return (int64_t)eligible * (INT64_C(1) << (axes - k - f->fixed - 1));
}

static int64_t control_enumerate(const void *fixture, size_t axes, size_t k)
{
    const ControlFixture *f = fixture;
    const uint64_t points = UINT64_C(1) << axes;
    int64_t result = 0;
    for (uint64_t x = 0; x < points; ++x) {
        bool valid = true;
        for (size_t i = 0; i < f->fixed && valid; ++i)
            valid = packed_bit(&x, k + i) == f->input[i];
        if (!valid)
            continue;
        size_t context = 0;
        for (size_t i = 0; i < k; ++i)
            context |= (size_t)parity_word(x & f->control[i]) << i;
        const uint64_t y = x ^ f->masks[context];
        valid = packed_bit(&y, 0) == f->output_zero;
        for (size_t i = 0; i < f->fixed && valid; ++i)
            valid = packed_bit(&y, k + i) == f->output[i];
        result += valid;
    }
    return result;
}

static void control_case(size_t axes, size_t k, size_t fixed, uint32_t seed)
{
    const double started = now();
    const size_t words = (axes + 63) / 64, contexts = (size_t)1 << k;
    uint64_t ids[CONTROL_AXES], rows[CONTROL_AXES];
    uint64_t coefficients[CONTROL_BITS * CONTROL_WORDS] = {0};
    uint64_t masks[(1 << CONTROL_BITS) * CONTROL_WORDS] = {0};
    uint64_t input_rows[CONTROL_AXES * CONTROL_WORDS] = {0}, output_rows[CONTROL_AXES * CONTROL_WORDS] = {0};
    uint64_t input_rhs[CONTROL_WORDS] = {0}, output_rhs[CONTROL_WORDS] = {0};
    uint8_t input[CONTROL_AXES], output[CONTROL_AXES];
    uint32_t random = seed;
    for (size_t i = 0; i < axes; ++i) {
        ids[i] = 5 + 3 * i;
        rows[i] = 9 + 7 * i;
    }
    for (size_t i = 0; i < k; ++i) {
        packed_put(coefficients + i * words, i, 1);
        packed_put(coefficients + i * words, axes - 1, 1);
    }
    for (size_t i = 0; i < fixed; ++i) {
        input[i] = (uint8_t)((matrix_word(&random) >> 16) & 1);
        output[i] = (uint8_t)((matrix_word(&random) >> 16) & 1);
        packed_put(input_rows + i * words, k + i, 1);
        packed_put(output_rows + i * words, k + i, 1);
        packed_put(input_rhs, i, input[i]);
        packed_put(output_rhs, i, output[i]);
    }
    const unsigned output_zero = (matrix_word(&random) >> 16) & 1;
    packed_put(output_rows + fixed * words, 0, 1);
    packed_put(output_rhs, fixed, output_zero);
    const size_t good = seed % contexts;
    for (size_t s = 0; s < contexts; ++s) {
        const bool reject = s != good && (s == (good ^ 1) || (matrix_word(&random) >> 30) == 0);
        const size_t changed = matrix_word(&random) % fixed;
        for (size_t i = 0; i < axes; ++i) {
            unsigned bit = (matrix_word(&random) >> 16) & 1;
            if (i >= k && i < k + fixed) {
                const size_t row = i - k;
                bit = input[row] ^ output[row] ^ (reject && row == changed);
            }
            packed_put(masks + s * words, i, bit);
        }
    }
    const MeshControlXorInput model = {axes, k, ids, coefficients, masks};
    const MeshConstraintsInput x = {fixed, axes, ids, rows, input_rows, input_rhs};
    const MeshConstraintsInput y = {fixed + 1, axes, ids, rows, output_rows, output_rhs};
    const ControlFixture fixture = {masks, coefficients, input, output, words, fixed, output_zero};
    const double construction = now() - started;
    const size_t bytes = (axes + fixed + 1 + (k + contexts + 2 * fixed + 1) * words +
                          (fixed + 63) / 64 + (fixed + 64) / 64) * sizeof(uint64_t) + 2 * fixed;
    char label[180];
    snprintf(label, sizeof label, "control_constraints n=%zu controls=%zu fixed=%zu contexts=%zu width=1 seed=%u logical=2^%zu",
             axes, k, fixed, contexts, (unsigned)seed, axes);
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX / 2;
    config.budget.live_bytes = PROCESS_BYTES - bytes;
    MeshContext *ctx = NULL;
    MeshValue *map = NULL, *lo = NULL, *hi = NULL;
    CHECK(mesh_context_create(&config, &ctx));
    const double import_start = now();
    CHECK(mesh_value_import(ctx, "bool.control_xor@1", &model, sizeof model, &map));
    CHECK(mesh_value_import(ctx, "bool.constraints@1", &x, sizeof x, &lo));
    CHECK(mesh_value_import(ctx, "bool.constraints@1", &y, sizeof y, &hi));
    const double import = now() - import_start;
    const MeshValue *args[] = {map, lo, hi};
    const ScalarCase sample = {label, "S12.control.count_constraints.v1", {.operation_id = "map.count_constraints"},
                               &fixture, axes, k, bytes, PROCESS_BYTES, sizeof(int64_t), construction, import,
                               control_context_count, axes <= 16 ? control_enumerate : NULL, NULL, 0};
    compare_scalar_inputs(ctx, args, 3, &sample);
    mesh_value_release(hi);
    mesh_value_release(lo);
    mesh_value_release(map);
    CHECK(mesh_context_destroy(ctx));
}

typedef struct {
    const int64_t *values;
    const bool *infinite;
} TropicalFixture;

static int64_t tropical_separated_minimum(const void *fixture, size_t axes, size_t rank)
{
    const TropicalFixture *f = fixture;
    int64_t best = INT64_MAX;
    for (size_t r = 0; r < rank; ++r) {
        int64_t value = 0;
        for (size_t i = 0; i < axes; ++i) {
            const size_t j = 2 * (r * axes + i);
            int64_t local = f->values[j];
            if (!f->infinite[j + 1] && f->values[j + 1] < local)
                local = f->values[j + 1];
            value += local;
        }
        if (value < best)
            best = value;
    }
    return best;
}

static int64_t tropical_enumerate(const void *fixture, size_t axes, size_t rank)
{
    const TropicalFixture *f = fixture;
    int64_t best = INT64_MAX;
    for (uint64_t point = 0; point < (UINT64_C(1) << axes); ++point)
        for (size_t r = 0; r < rank; ++r) {
            int64_t value = 0;
            bool feasible = true;
            for (size_t i = 0; i < axes; ++i) {
                const size_t j = 2 * (r * axes + i) + (size_t)((point >> i) & 1);
                if (f->infinite[j]) {
                    feasible = false;
                    break;
                }
                value += f->values[j];
            }
            if (feasible && value < best)
                best = value;
        }
    return best;
}
