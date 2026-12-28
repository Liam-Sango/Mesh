enum { UNARY_AXES = 4096 };

static void unary_case(size_t n, size_t constants, bool consistent, uint32_t seed)
{
    const double started = now();
    uint64_t ids[UNARY_AXES], target[UNARY_AXES];
    uint8_t tables[UNARY_AXES];
    uint32_t random = seed;
    const size_t rotation = matrix_word(&random) % n;
    for (size_t i = 0; i < n; ++i) {
        const size_t axis = (i + rotation) % n;
        ids[axis] = 19 + axis * 3;
        const unsigned bit = (matrix_word(&random) >> 16) & 1;
        if (i < constants) {
            tables[axis] = bit ? 3 : 0;
            target[axis] = bit ^ (!consistent && i == constants - 1);
        } else {
            tables[axis] = bit ? 2 : 1;
            target[axis] = (matrix_word(&random) >> 16) & 1;
        }
    }
    const MeshUnaryInput model = {n, ids, tables};
    const UnaryFixture fixture = {tables, target};
    const double construction = now() - started;
    const MeshAttr query = {.key = "target", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {target, n}};
    const size_t bytes = n * (2 * sizeof(uint64_t) + sizeof(uint8_t));
    char label[160];
    snprintf(label, sizeof label, "unary_fiber n=%zu constants=%zu consistent=%s width=1 seed=%u logical=2^%zu",
             n, constants, consistent ? "yes" : "no", (unsigned)seed, n);
    ScalarCase sample = {label, "S09.unary.preimage_count.v1", {"map.preimage_count", &query, 1}, &fixture,
                         n, constants, bytes, PROCESS_BYTES, sizeof(int64_t), construction, 0, unary_fiber_product,
                         n <= 16 ? unary_fiber_enumerate : NULL, NULL, 0};
    run_process_case(&sample, "bool.unary_product@1", &model, sizeof model);
}

static int64_t product_cardinality(const void *fixture, size_t axes, size_t unused)
{
    const MeshProductSetInput *model = fixture;
    (void)unused;
    int64_t result = 1;
    for (size_t i = 0; i < axes; ++i)
        result *= (int64_t)(model->offsets[i + 1] - model->offsets[i]);
    return result;
}

static int64_t product_enumerate(const void *fixture, size_t axes, size_t width)
{
    const MeshProductSetInput *model = fixture;
    const uint64_t arity = UINT64_C(1) << width, points = UINT64_C(1) << (axes * width);
    int64_t result = 0;
    for (uint64_t p = 0; p < points; ++p) {
        uint64_t digits = p;
        bool admitted = true;
        for (size_t i = 0; i < axes && admitted; ++i) {
            const uint64_t coordinate = digits & (arity - 1);
            digits >>= width;
            admitted = false;
            for (size_t j = model->offsets[i]; j < model->offsets[i + 1]; ++j)
                if (model->values[j] == coordinate) {
                    admitted = true;
                    break;
                }
        }
        result += admitted;
    }
    return result;
}

enum { PRODUCT_AXES = 256, PRODUCT_ACTIVE = 16, PRODUCT_LOCAL = 8 };

static void product_case(size_t axes, size_t active, size_t support, unsigned width, uint32_t seed)
{
    const double started = now();
    uint64_t ids[PRODUCT_AXES], arities[PRODUCT_AXES], values[PRODUCT_AXES + PRODUCT_ACTIVE * (PRODUCT_LOCAL - 1)];
    size_t offsets[PRODUCT_AXES + 1];
    const uint64_t arity = UINT64_C(1) << width;
    uint32_t random = seed;
    size_t used = 0;
    for (size_t i = 0; i < axes; ++i) {
        ids[i] = 7 + 3 * i;
        arities[i] = arity;
        offsets[i] = used;
        const size_t count = i < active ? support : 1;
        const uint64_t segment = arity / count;
        for (size_t j = 0; j < count; ++j) {
            const uint64_t low = matrix_word(&random);
            const uint64_t high = matrix_word(&random);
            const uint64_t draw = (high << 32) | low;
            values[used++] = j * segment + draw % segment;
        }
    }
    offsets[axes] = used;
    const MeshProductSetInput model = {axes, ids, arities, offsets, values};
    const double construction = now() - started;
    const size_t bytes = 2 * axes * sizeof(uint64_t) + (axes + 1) * sizeof(size_t) + used * sizeof(uint64_t);
    char label[164], skipped[72];
    snprintf(label, sizeof label, "product_set n=%zu active=%zu support=%zu width=%u seed=%u arity=%" PRIu64
             " logical=2^%zu", axes, active, support, width, (unsigned)seed, arity, axes * width);
    snprintf(skipped, sizeof skipped, "not_run_analytic_2^%zu", axes * width);
    ScalarCase sample = {label, "S13.product.count.v1", {.operation_id = "set.count"}, &model,
                         axes, width, bytes, PROCESS_BYTES, sizeof(int64_t), construction, 0, product_cardinality,
                         axes * width <= 16 ? product_enumerate : NULL, skipped, 0};
    run_process_case(&sample, "set.product@1", &model, sizeof model);
}

enum { CONTROL_AXES = 128, CONTROL_BITS = 6, CONTROL_WORDS = CONTROL_AXES / 64 };

typedef struct {
    const uint64_t *masks, *control;
    const uint8_t *input, *output;
    size_t words, fixed;
    unsigned output_zero;
} ControlFixture;

static unsigned packed_bit(const uint64_t *bits, size_t index)
{
    return (unsigned)((bits[index / 64] >> (index % 64)) & 1);
}

static void packed_put(uint64_t *bits, size_t index, unsigned value)
{
    bits[index / 64] |= (uint64_t)value << (index % 64);
}

static unsigned parity_word(uint64_t word)
{
    unsigned result = 0;
    for (; word; word &= word - 1)
        result ^= 1;
    return result;
}

typedef struct {
    const MeshAffineGF2Input *model;
    bool constraints;
} BinarySystemFixture;

static int64_t gf2_eliminate_packed(const void *fixture, size_t unused, size_t words)
{
    const BinarySystemFixture *f = fixture;
    const MeshAffineGF2Input *model = f->model;
    (void)unused;
    const size_t stride = words + 1, rows = model->rows;
    uint64_t *augmented = malloc(rows * stride * sizeof *augmented);
    if (!augmented)
        exit(1);
    for (size_t i = 0; i < rows; ++i) {
        memcpy(augmented + i * stride, model->matrix + i * words, words * sizeof *augmented);
        augmented[i * stride + words] = f->constraints ? packed_bit(model->bias, i) : 0;
    }
    size_t rank = 0;
    for (size_t col = 0; col < model->cols && rank < rows; ++col) {
        size_t pivot = rank;
        while (pivot < rows && !packed_bit(augmented + pivot * stride, col))
            ++pivot;
        if (pivot == rows)
            continue;
        uint64_t *basis = augmented + rank * stride;
        uint64_t *chosen = augmented + pivot * stride;
        for (size_t j = 0; j < stride; ++j) {
            const uint64_t x = basis[j];
            basis[j] = chosen[j];
            chosen[j] = x;
        }
        for (size_t i = rank + 1; i < rows; ++i) {
            uint64_t *row = augmented + i * stride;
            if (packed_bit(row, col))
                for (size_t j = col / 64; j < stride; ++j)
                    row[j] ^= basis[j];
        }
        ++rank;
    }
    bool consistent = true;
    for (size_t i = rank; i < rows && consistent; ++i)
        consistent = augmented[i * stride + words] == 0;
    free(augmented);
    const size_t power = f->constraints ? model->cols - rank : rank;
    if (power > 62)
        exit(2);
    return consistent ? INT64_C(1) << power : 0;
}

static int64_t gf2_enumerate(const void *fixture, size_t axes, size_t unused)
{
    const BinarySystemFixture *f = fixture;
    const MeshAffineGF2Input *model = f->model;
    (void)unused;
    const uint64_t points = UINT64_C(1) << axes;
    uint8_t *seen = f->constraints ? NULL : calloc((size_t)1 << model->rows, sizeof *seen);
    if (!f->constraints && !seen)
        exit(1);
    int64_t result = 0;
    for (uint64_t x = 0; x < points; ++x) {
        size_t image = 0;
        bool consistent = true;
        for (size_t row = 0; row < model->rows; ++row) {
            const unsigned bit = parity_word(x & model->matrix[row]) ^ packed_bit(model->bias, row);
            if (f->constraints && bit) {
                consistent = false;
                break;
            }
            image |= (size_t)bit << row;
        }
        if (f->constraints) {
            result += consistent;
        } else {
            result += !seen[image];
            seen[image] = 1;
        }
    }
    free(seen);
    return result;
}
