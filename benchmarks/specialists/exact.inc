/* Compare the first solution coordinate on the same small integer system,
 * or the squared column-count sum on the corresponding star. */
#include <mesh/formats/blocks.h>
#include <mesh/formats/schur.h>
#include <mesh/formats/matrix.h>
#include <mesh/formats/vector.h>

typedef enum { BLOCK_SOLVE, ANALYZE_STAR, SPARSE_SOLVE, DENSE_SOLVE, INTERFACE_SOLVE } ExactJob;
static const char *const exact_pins[] = {
    "S64.blocks.solve.v1", "S66.pattern.analyze.v1", "S67.ldlt.solve.v1",
    "S71.bareiss.solve.v1", "S72.schur.solve.v1"
};

enum { SYSTEM_DIM = 5, SYSTEM_CELLS = SYSTEM_DIM * SYSTEM_DIM };
typedef struct {
    ExactJob job;
    size_t n;
    uint64_t order[SYSTEM_DIM], answer;
    uint32_t matrix[SYSTEM_CELLS], load[SYSTEM_DIM];
    MeshNumberInput a[SYSTEM_CELLS], u[SYSTEM_CELLS], v[SYSTEM_CELLS], rhs[SYSTEM_DIM];
    MeshNumberInput sparse[3 * SYSTEM_DIM], arrow[3 * SYSTEM_DIM];
    size_t row[SYSTEM_DIM + 1], col[3 * SYSTEM_DIM], sizes[SYSTEM_DIM], offsets[SYSTEM_DIM + 1];
    MeshCsrInput csr;
    MeshSchurInput schur;
    MeshBareissInput dense;
    MeshBlocksInput blocks;
    MeshNumericVectorInput vector;
} ExactCase;

static void exact_fixture(ExactCase *c, ExactJob job, size_t n, size_t seed)
{
    static const uint32_t one = 1;
    *c = (ExactCase){.job = job, .n = n};
    /* In the star the centre is coordinate zero, leaves have diagonal 2.
     * For S64 a shear U = I + E01 gives a nontrivial triangular operator. */
    for (size_t i = 0; i < n; ++i) {
        c->order[i] = i;
        c->sizes[i] = 1;
        c->offsets[i] = i;
        c->u[i * n + i] = c->v[i * n + i] = reduction_number(&one);
        c->matrix[i * n + i] = (uint32_t)(job == BLOCK_SOLVE ? i + 2 : i ? 2 : n + 1);
        if (i && job != BLOCK_SOLVE)
            c->matrix[i] = c->matrix[i * n] = 1;
    }
    if (job == BLOCK_SOLVE) {
        c->matrix[1] = 1;
        c->u[1] = c->v[1] = reduction_number(&one);
        c->v[1].numerator.sign = -1;
    }
    c->offsets[n] = n;
    /* Eliminate seed - 1 leaves before the centre. */
    c->order[0] = seed - 1;
    c->order[seed - 1] = 0;
    size_t nnz = 0;
    for (size_t i = 0; i < n; ++i) {
        c->row[i] = nnz;
        for (size_t j = 0; j < n; ++j) {
            size_t k = i * n + j;
            if (c->matrix[k]) {
                c->a[k] = reduction_number(c->matrix + k);
                c->sparse[nnz] = c->a[k];
                c->col[nnz++] = j;
                c->load[i] += c->matrix[k] * (uint32_t)(seed + j);
            }
        }
        c->rhs[i] = reduction_number(c->load + i);
    }
    c->row[n] = nnz;
    c->arrow[0] = c->a[0];
    for (size_t i = 1; i < n; ++i) {
        c->arrow[3 * i - 2] = c->a[i * n + i];
        c->arrow[3 * i - 1] = c->a[i * n];
        c->arrow[3 * i] = c->a[i];
    }
    c->csr = (MeshCsrInput){MESH_DOMAIN_Q, n, n, nnz, c->row, c->col, n + 1, nnz, c->sparse, nnz};
    c->schur = (MeshSchurInput){1, n - 1, c->sizes, c->arrow, 3 * n - 2};
    c->dense = (MeshBareissInput){n, c->a, n * n};
    c->blocks = (MeshBlocksInput){n, c->a, c->u, c->v, n * n, c->offsets, n + 1};
    c->vector = (MeshNumericVectorInput){MESH_DOMAIN_Q, n, NULL, c->rhs};
    c->answer = seed;
    if (job == ANALYZE_STAR) {
        size_t remaining = n - seed;
        c->answer = seed - 1 + remaining * (remaining + 1) * (2 * remaining + 1) / 6;
    }
}

/* Expand one row at a time with a bit mask of remaining columns. The
 * largest entry is below 128 and n <= 5, so n! 128^n fits in int64_t. */
static int64_t exact_minor(const ExactCase *c, size_t i, unsigned columns, bool replace)
{
    if (!columns)
        return 1;
    int64_t sum = 0, sign = 1;
    for (size_t j = 0; j < c->n; ++j) {
        unsigned bit = 1u << j;
        if (columns & bit) {
            int64_t a = replace && !j ? c->load[i] : c->matrix[i * c->n + j];
            sum += sign * a * exact_minor(c, i + 1, columns ^ bit, replace);
            sign = -sign;
        }
    }
    return sum;
}

static uint64_t exact_fill(const ExactCase *c, bool dense)
{
    bool edges[SYSTEM_DIM][SYSTEM_DIM] = {{false}};
    const size_t n = c->n;
    uint64_t total = 0;
    if (dense)
        for (size_t i = 0; i < n; ++i)
            for (size_t j = 0; j < n; ++j)
                edges[i][j] = c->matrix[c->order[i] * n + c->order[j]] != 0;
    bool clique = false;
    for (size_t i = 0; i < n; ++i) {
        size_t count = 0;
        if (dense) {
            for (size_t j = i + 1; j < n; ++j)
                if (edges[i][j]) {
                    ++count;
                    for (size_t k = j + 1; k < n; ++k)
                        edges[j][k] |= edges[i][k];
                }
        } else {
            clique |= c->order[i] == 0;
            count = clique ? n - i - 1 : 1;
        }
        total += count * count;
    }
    return total;
}

static ReductionLimit exact_bound(const void *data, bool dense)
{
    const ExactCase *c = data;
    size_t n = c->n, visits = n + 1;
    if (dense && c->job == ANALYZE_STAR)
        visits += n * n * n;
    else if (dense) {
        size_t factorial = 1;
        for (size_t i = 2; i <= n; ++i)
            factorial *= i;
        visits += 6 * factorial * n; /* Two expansions, fewer than 3 n! calls each. */
    }
    return (ReductionLimit){sizeof *c + 64 * visits, sizeof *c + 256 * (dense ? n + 1 : 1), sizeof(int64_t)};
}

static MeshApiStatus exact_reference(const void *data, bool dense, ReductionLimit cap)
{
    const ExactCase *c = data;
    ReductionLimit bound = exact_bound(c, dense);
    if (cap.work < bound.work || cap.bytes < bound.bytes || cap.output < bound.output)
        return MESH_BUDGET;
    int64_t num, den = 1;
    if (c->job == ANALYZE_STAR) {
        num = (int64_t)exact_fill(c, dense);
    } else if (dense) {
        unsigned all = (1u << c->n) - 1;
        num = exact_minor(c, 0, all, true);
        den = exact_minor(c, 0, all, false);
    } else if (c->job == BLOCK_SOLVE) {
        num = 3 * c->load[0] - c->load[1];
        den = 6;
    } else {
        num = 2 * c->load[0];
        den = 2 * c->matrix[0];
        for (size_t i = 1; i < c->n; ++i) {
            num -= c->load[i];
            --den;
        }
    }
    if (!den || num != den * (int64_t)c->answer)
        exit(2);
    return MESH_OK;
}

static MeshApiStatus exact_step(ReductionTrial *trial, MeshContext *ctx, const char *pin, const char *op,
                                MeshValue *a, MeshValue *b, const MeshAttr *attr, MeshValue **out)
{
    trial->stage = op;
    const MeshValue *args[] = {a, b};
    const MeshRequest request = {op, attr, attr != NULL};
    MeshApiStatus status = pin ? mesh_call_specialist(ctx, pin, &request, args, b ? 2 : 1, NULL, out)
                               : mesh_call(ctx, &request, args, b ? 2 : 1, NULL, out);
    if (status != MESH_OK && *out)
        exit(2);
    return status;
}

static ReductionTrial exact_trial(const void *data, bool pinned, ReductionLimit cap)
{
    const ExactCase *c = data;
    const ExactJob job = c->job;
    const char *pin = pinned ? exact_pins[job] : NULL;
    MeshConfig cfg = mesh_config_default();
    cfg.budget.resident_bytes = sizeof *c;
    cfg.budget.work_units = cap.work;
    cfg.budget.live_bytes = cap.bytes;
    cfg.budget.output_bytes = cap.output;
    MeshContext *ctx = NULL;
    MeshValue *a = NULL, *p = NULL, *f = NULL, *b = NULL, *x = NULL, *entry = NULL;
    ReductionTrial t = {.stage = "context", .status = mesh_context_create(&cfg, &ctx)};
    if (t.status == MESH_OK) {
        t.stage = "import";
        if (job == BLOCK_SOLVE)
            t.status = mesh_value_import(ctx, "linear.blocks@1", &c->blocks, sizeof c->blocks, &a);
        else if (job == DENSE_SOLVE)
            t.status = mesh_value_import(ctx, "linear.bareiss@1", &c->dense, sizeof c->dense, &a);
        else if (job == INTERFACE_SOLVE)
            t.status = mesh_value_import(ctx, "linear.schur@1", &c->schur, sizeof c->schur, &a);
        else
            t.status = mesh_value_import(ctx, "linear.csr@1", &c->csr, sizeof c->csr, &a);
    }
    if (t.status == MESH_OK && job != ANALYZE_STAR)
        t.status = mesh_value_import(ctx, "vector.number@1", &c->vector, sizeof c->vector, &b);
    if (t.status == MESH_OK && (job == ANALYZE_STAR || job == SPARSE_SOLVE)) {
        const MeshAttr order = {"order", MESH_ATTR_U64_LIST, {.u64_list = {c->order, c->n}}};
        t.status = exact_step(&t, ctx, pinned ? exact_pins[ANALYZE_STAR] : NULL,
                              "linear.elimination_pattern", a, NULL, &order, &p);
    }
    if (t.status == MESH_OK && job == SPARSE_SOLVE)
        t.status = exact_step(&t, ctx, pinned ? "S67.ldlt.factor.v1" : NULL, "linear.ldlt", a, p, NULL, &f);
    if (t.status == MESH_OK) {
        if (job == ANALYZE_STAR)
            t.status = exact_step(&t, ctx, pinned ? "S66.pattern.describe.v1" : NULL,
                                  "linear.describe_pattern", p, NULL, NULL, &x);
        else
            t.status = exact_step(&t, ctx, pin, job == INTERFACE_SOLVE ? "linear.schur_solve" : "linear.solve",
                                  f ? f : a, b, NULL, &x);
    }
    if (t.status == MESH_OK) {
        const MeshAttr index = {"index", MESH_ATTR_U64, {.u64 = job == ANALYZE_STAR ? 4 : 0}};
        t.status = exact_step(&t, ctx, pinned ? "mesh.vector.entry.v1" : NULL, "vector.entry", x, NULL,
                              &index, &entry);
    }
    if (t.status == MESH_OK) {
        int64_t answer = INT64_MIN;
        t.stage = "decode";
        t.status = mesh_value_get_i64(ctx, entry, &answer);
        if (t.status == MESH_OK ? (uint64_t)answer != c->answer : answer != INT64_MIN)
            exit(2);
    }
    if (t.status != MESH_BUDGET)
        CHECK(t.status);
    if (t.status == MESH_OK)
        t.stage = "complete";
    if (ctx) {
        MeshAccounting used = mesh_context_usage(ctx);
        t.work = used.charged_work;
        t.peak = used.peak_bytes;
        if (t.work > cap.work || t.peak > cap.bytes ||
            used.emitted_bytes != (t.status == MESH_OK ? sizeof(int64_t) : 0))
            exit(2);
        mesh_value_release(entry);
        mesh_value_release(x);
        mesh_value_release(f);
        mesh_value_release(p);
        mesh_value_release(a);
        mesh_value_release(b);
        CHECK(mesh_context_destroy(ctx));
    }
    return t;
}

static void exact_sweep(ExactJob job)
{
    for (size_t seed = 1; seed <= seed_count; ++seed)
        for (size_t n = 3; n <= SYSTEM_DIM; ++n) {
            ExactCase c;
            exact_fixture(&c, job, n, seed);
            const ScalarObservation observation = {&c, exact_pins[job], n - 1, seed, c.answer,
                                                   exact_bound, exact_reference, exact_trial};
            measure_observation(&observation);
        }
}

static void run_s64(void) { exact_sweep(BLOCK_SOLVE); }
static void run_s66(void) { exact_sweep(ANALYZE_STAR); }
static void run_s67(void) { exact_sweep(SPARSE_SOLVE); }
static void run_s71(void) { exact_sweep(DENSE_SOLVE); }
static void run_s72(void) { exact_sweep(INTERFACE_SOLVE); }
