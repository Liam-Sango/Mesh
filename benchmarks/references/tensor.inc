enum { TENSOR_AXES = 48, TENSOR_RANK = 4, TENSOR_BYTES = 8 * 1024 * 1024 };

static uint32_t next_tensor_word(uint32_t *state)
{
    *state = *state * UINT32_C(1664525) + UINT32_C(1013904223);
    return *state >> 16;
}

static size_t tensor_cells(size_t n, size_t rank, size_t stride)
{
    return (2 * rank + (n - 2) * rank * rank) * stride;
}

/* Sum the local slices while contracting from the last core to the first.
 * The same transfer computes an MPO trace when the slices are diagonal. */
static int64_t tensor_total(const int64_t *coefficients, size_t n, size_t rank, size_t stride)
{
    int64_t tail[TENSOR_RANK] = {1};
    size_t offset = tensor_cells(n, rank, stride);
    for (size_t axis = n; axis-- > 0;) {
        const size_t left = axis ? rank : 1, right = axis + 1 < n ? rank : 1;
        int64_t next[TENSOR_RANK] = {0};
        offset -= left * stride * right;
        for (size_t l = 0; l < left; ++l)
            for (size_t r = 0; r < right; ++r) {
                const int64_t *row = coefficients + offset + l * stride * right + r;
                next[l] += (row[0] + row[(stride - 1) * right]) * tail[r];
            }
        memcpy(tail, next, sizeof tail);
    }
    return tail[0];
}

/* The seeded fixture has at most one nonzero successor per row and slice.
 * Explicitly evaluate the scalar for every assignment or diagonal index. */
static int64_t tensor_enumeration(const int64_t *coefficients, size_t n, size_t rank, size_t stride)
{
    int64_t sum = 0;
    const uint64_t limit = UINT64_C(1) << n;
    for (uint64_t assignment = 0; assignment < limit; ++assignment) {
        size_t offset = 0, previous = 0;
        int64_t value = 1;
        for (size_t axis = 0; value && axis < n; ++axis) {
            const size_t left = axis ? rank : 1, right = axis + 1 < n ? rank : 1;
            const size_t selected = ((assignment >> axis) & 1) * (stride - 1);
            const int64_t *row = coefficients + offset + (previous * stride + selected) * right;
            size_t successor = 0;
            while (successor < right && !row[successor])
                ++successor;
            value *= successor < right ? row[successor] : 0;
            previous = successor;
            offset += left * stride * right;
        }
        sum += value;
    }
    return sum;
}

static int64_t tt_total(const void *a, size_t n, size_t rank)
{
    return tensor_total(a, n, rank, 2);
}

static int64_t tt_enumeration(const void *a, size_t n, size_t rank)
{
    return tensor_enumeration(a, n, rank, 2);
}

static int64_t mpo_trace(const void *a, size_t n, size_t rank)
{
    return tensor_total(a, n, rank, 4);
}

static int64_t mpo_enumeration(const void *a, size_t n, size_t rank)
{
    return tensor_enumeration(a, n, rank, 4);
}

static void compact_operator_case(const char *specialist, size_t n, size_t rank, unsigned width, uint32_t seed)
{
    const bool kron = !strcmp(specialist, "S17"), tt = !strcmp(specialist, "S18");
    const size_t stride = tt ? 2 : 4;
    const size_t count = kron ? n * rank * 4 : tensor_cells(n, rank, stride);
    uint64_t axes[TENSOR_AXES], dims[TENSOR_AXES], ranks[TENSOR_AXES + 1];
    int64_t coeff[TENSOR_AXES * TENSOR_RANK * TENSOR_RANK * 4];
    const int64_t base = INT64_C(1) << (width - 1);
    uint32_t state = seed;
    double start = now();
    memset(coeff, 0, count * sizeof *coeff);
    for (size_t i = 0; i < n; ++i) {
        axes[i] = i;
        dims[i] = 2;
        ranks[i] = i ? rank : 1;
    }
    ranks[n] = 1;
    if (kron) {
        for (size_t term = 0; term < rank; ++term)
            for (size_t i = 0; i < n; ++i)
                for (size_t k = 0; k < 4; ++k) {
                    const uint32_t word = next_tensor_word(&state);
                    coeff[(term * n + i) * 4 + k] = k == 0 || (word & 7) ? (i ? 1 : base) : 0;
                }
    } else {
        size_t offset = 0;
        for (size_t i = 0; i < n; ++i) {
            const size_t left = (size_t)ranks[i], right = (size_t)ranks[i + 1];
            for (size_t l = 0; l < left; ++l)
                for (size_t k = 0; k < stride; ++k) {
                    const uint32_t word = next_tensor_word(&state);
                    if (!k || (word & 7))
                        coeff[offset + (l * stride + k) * right + ((word >> 3) % right)] = i ? 1 : base;
                }
            offset += left * stride * right;
        }
    }
    const double construction = now() - start;
    const size_t input_bytes = (2 * n + (kron ? 0 : n + 1)) * sizeof(uint64_t) + count * sizeof(int64_t);
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX / 4;
    config.budget.live_bytes = TENSOR_BYTES - input_bytes;
    MeshContext *ctx = NULL;
    MeshValue *value = NULL;
    CHECK(mesh_context_create(&config, &ctx));
    start = now();
    if (kron) {
        const MeshKroneckerI64Input input = {axes, axes, dims, dims, n, rank, coeff, count};
        CHECK(mesh_value_import(ctx, "linear.kronecker_sum@1", &input, sizeof input, &value));
    } else if (tt) {
        const MeshTtI64Input input = {axes, dims, ranks, n, coeff, count};
        CHECK(mesh_value_import(ctx, "function.tt@1", &input, sizeof input, &value));
    } else {
        const MeshMpoI64Input input = {axes, axes, dims, dims, ranks, n, coeff, count};
        CHECK(mesh_value_import(ctx, "linear.mpo@1", &input, sizeof input, &value));
    }
    const double import = now() - start;
    char label[128];
    snprintf(label, sizeof label, "%s n=%zu %s=%zu width=%u seed=%u logical=2^%zu",
             kron ? "kronecker" : tt ? "tt" : "mpo", n, kron ? "terms" : "rank", rank,
             width, (unsigned)seed, tt ? n : 2 * n);
    const ScalarCase sample = {
        label, specialist, {tt ? "function.sum" : "linear.trace", NULL, 0}, coeff, n, rank,
        input_bytes, TENSOR_BYTES, (2 * TENSOR_RANK + 1) * sizeof(int64_t), construction, import,
        kron ? kron_trace : tt ? tt_total : mpo_trace,
        n <= 16 ? (kron ? kron_enumeration : tt ? tt_enumeration : mpo_enumeration) : NULL, NULL, 0,
    };
    compare_scalar(ctx, value, &sample);
    mesh_value_release(value);
    CHECK(mesh_context_destroy(ctx));
}
