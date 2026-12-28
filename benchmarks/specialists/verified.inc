/* Tiny systems with independently known integer observations. The full
 * specialist tests exercise fractional errors and nonconvergence too. */
#include <mesh/formats/inverse.h>
#include <mesh/formats/laplacian.h>
#include <mesh/formats/qr.h>

typedef enum { FIT_QR, SOLVE_CG, SOLVE_GMRES, VERIFY_LEFT, PATH_OHMS } VerifiedJob;
static const char *const verified_pins[] = {
    "S68.qr.factor.v1", "S69.cg.solve.v1", "S70.gmres.solve.v1",
    "S74.inverse.certify.v1", "S75.network.resistance.v1"
};

typedef struct {
    VerifiedJob job;
    size_t n, seed;
    uint64_t answer;
    size_t rows[6], cols[16], ids[5], offsets[5], front[20], starts[5], prior[6];
    uint32_t load[5], denominator;
    MeshNumberInput values[16], b[5], weights[4], proposal[4];
    MeshInverseInput pair;
    MeshNumericVectorInput rhs, x;
    MeshLaplacianInput path;
    MeshQrScheduleInput schedule;
} VerifiedCase;

static void verified_fixture(VerifiedCase *c, VerifiedJob job, size_t n, size_t seed)
{
    static const uint32_t one = 1, two = 2;
    *c = (VerifiedCase){.job = job, .n = n, .seed = seed, .answer = seed};
    c->denominator = (uint32_t)(job == PATH_OHMS ? seed : 2);
    for (size_t i = 0; i <= n; ++i)
        c->ids[i] = i;
    size_t nz = 0, count = 0, links = 0;
    for (size_t i = 0; i < n; ++i) {
        c->weights[i] = reduction_number(&one);
        c->weights[i].denominator = reduction_number(&c->denominator).numerator;
        if (job == PATH_OHMS)
            continue;
        c->rows[i] = nz;
        if (job == FIT_QR) {
            /* Stack an all-ones row below I. The extra residual (-1,…,-1,1)
             * is orthogonal to every column. */
            c->cols[nz] = i;
            c->values[nz++] = reduction_number(&one);
            c->load[i] = (uint32_t)(seed + i - 1);
            c->load[n] += (uint32_t)(seed + i);
            for (size_t j = 0; j <= i; ++j)
                c->front[count++] = j;
            c->front[count++] = n;
            for (size_t j = 0; j < i; ++j)
                c->prior[links++] = j;
            c->offsets[i + 1] = count;
            c->starts[i + 1] = links;
        } else {
            /* A = 2I + E01, with E10 also present for CG. */
            if (job == SOLVE_CG && i == 1) {
                c->cols[nz] = 0;
                c->values[nz++] = reduction_number(&one);
            }
            c->cols[nz] = i;
            c->values[nz++] = reduction_number(&two);
            if (!i) {
                c->cols[nz] = 1;
                c->values[nz++] = reduction_number(&one);
            }
            c->load[i] = (uint32_t)(2 * (seed + i) + (!i ? seed + 1 : 0) +
                                     (job == SOLVE_CG && i == 1 ? seed : 0));
            if (i)
                c->proposal[i] = reduction_number(&c->load[i]);
        }
    }
    if (job == PATH_OHMS) {
        c->path = (MeshLaplacianInput){n + 1, n, 0, c->ids, c->ids + 1, c->weights};
        c->answer = n * seed;
        return;
    }
    c->rows[n] = nz;
    const size_t m = n + (job == FIT_QR);
    if (job == FIT_QR) {
        for (size_t i = 0; i < n; ++i) {
            c->cols[nz] = i;
            c->values[nz++] = reduction_number(&one);
        }
        c->rows[m] = nz;
        ++c->load[n];
        c->schedule = (MeshQrScheduleInput){m, n, c->ids, c->offsets, c->front, c->starts, c->prior,
                                           count, links};
    }
    for (size_t i = 0; i < m; ++i)
        if (c->load[i])
            c->b[i] = reduction_number(c->load + i);
    c->rhs = (MeshNumericVectorInput){MESH_DOMAIN_Q, m, NULL, c->b};
    c->pair.a = (MeshCsrInput){MESH_DOMAIN_Q, m, n, nz, c->rows, c->cols, m + 1, nz, c->values, nz};
    c->pair.m = (MeshCsrInput){MESH_DOMAIN_Q, n, n, n, c->ids, c->ids, n + 1, n, c->weights, n};
    if (job == VERIFY_LEFT) {
        /* The proposal drops coordinate zero from the exact solution. */
        for (size_t i = 1; i < n; ++i)
            c->proposal[i].denominator = reduction_number(&two).numerator;
        c->x = (MeshNumericVectorInput){MESH_DOMAIN_Q, n, NULL, c->proposal};
        c->answer = 2 * seed;
    }
}

/* Independent binary64 CG, with the same iteration limit and an absolute
 * 1e-10 true-residual check. Diagonal scaling here is a scalar multiple
 * of identity. */
static double verified_cg(const VerifiedCase *c)
{
    double x[4] = {0}, r[4], p[4], ap[4], rr = 0;
    const size_t n = c->n;
    for (size_t i = 0; i < n; ++i) {
        r[i] = p[i] = c->load[i];
        rr += r[i] * r[i];
    }
    for (size_t k = 0; k < n && rr > 1e-20; ++k) {
        double dot = 0, next = 0;
        for (size_t i = 0; i < n; ++i) {
            ap[i] = 2 * p[i] + (i < 2 ? p[1 - i] : 0);
            dot += ap[i] * p[i];
        }
        for (size_t i = 0; i < n; ++i) {
            x[i] += (rr / dot) * p[i];
            r[i] -= (rr / dot) * ap[i];
            next += r[i] * r[i];
        }
        for (size_t i = 0; i < n; ++i)
            p[i] = r[i] + (next / rr) * p[i];
        rr = next;
    }
    for (size_t i = 0; i < n; ++i)
        if (!(fabs(c->load[i] - 2 * x[i] - (i < 2 ? x[1 - i] : 0)) <= 1e-10))
            exit(2);
    return x[0];
}

static double verified_dense(const VerifiedCase *c)
{
    double a[5][5] = {{0}};
    const size_t n = c->n, m = n + (c->job == FIT_QR);
    for (size_t i = 0; i < m; ++i) {
        if (c->job == PATH_OHMS) {
            a[i][i] = (i + 1 == n ? 1.0 : 2.0) / c->seed;
            if (i)
                a[i][i - 1] = a[i - 1][i] = -1.0 / c->seed;
            a[i][n] = i + 1 == n;
        } else {
            for (size_t j = c->rows[i]; j < c->rows[i + 1]; ++j)
                a[i][c->cols[j]] = *c->values[j].numerator.limbs;
            a[i][n] = c->load[i];
        }
    }
    if (c->job == VERIFY_LEFT) {
        double q = 0, residual = 0;
        for (size_t i = 0; i < n; ++i) {
            double sum = 0, r = a[i][n];
            for (size_t j = 0; j < n; ++j) {
                sum += fabs((i == j) - a[i][j] / 2);
                r -= a[i][j] * (j ? c->load[j] / 2.0 : 0);
            }
            q = fmax(q, sum);
            residual = fmax(residual, fabs(r));
        }
        return residual / (2 * (1 - q));
    }
    /* Givens elimination on the augmented matrix. */
    for (size_t i = 0; i < n; ++i)
        for (size_t j = i + 1; j < m; ++j) {
            double norm = hypot(a[i][i], a[j][i]);
            if (!norm)
                continue;
            double u = a[i][i] / norm, v = a[j][i] / norm;
            for (size_t k = i; k <= n; ++k) {
                double t = u * a[i][k] + v * a[j][k];
                a[j][k] = u * a[j][k] - v * a[i][k];
                a[i][k] = t;
            }
        }
    for (size_t i = n; i-- > 0;) {
        for (size_t j = i + 1; j < n; ++j)
            a[i][n] -= a[i][j] * a[j][n];
        a[i][n] /= a[i][i];
    }
    return a[c->job == PATH_OHMS ? n - 1 : 0][n];
}

static ReductionLimit verified_bound(const void *data, bool dense)
{
    const VerifiedCase *c = data;
    size_t n = c->n + 1;
    return (ReductionLimit){sizeof *c + 512 * (dense ? n * n * n : n * n),
                            sizeof *c + (dense ? 1024 : 512), sizeof(int64_t)};
}

static MeshApiStatus verified_reference(const void *data, bool dense, ReductionLimit cap)
{
    const VerifiedCase *c = data;
    const ReductionLimit limit = verified_bound(c, dense);
    if (cap.work < limit.work || cap.bytes < limit.bytes || cap.output < limit.output)
        return MESH_BUDGET;
    double result = 0;
    if (dense)
        result = verified_dense(c);
    else if (c->job == SOLVE_CG)
        result = verified_cg(c);
    else if (c->job == FIT_QR) {
        double diff = c->load[c->n];
        for (size_t i = 0; i < c->n; ++i)
            diff -= c->load[i];
        result = c->load[0] + diff / (c->n + 1);
    } else if (c->job == PATH_OHMS) {
        for (size_t i = 0; i < c->n; ++i)
            result += c->denominator;
    } else {
        result = c->load[0] - c->load[1] / 2.0;
        if (c->job == SOLVE_GMRES)
            result /= 2;
    }
    if (!(fabs(result - c->answer) <= 1e-10))
        exit(2);
    return MESH_OK;
}

static ReductionTrial verified_trial(const void *data, bool pinned, ReductionLimit cap)
{
    const VerifiedCase *c = data;
    MeshConfig cfg = mesh_config_default();
    cfg.budget.resident_bytes = sizeof *c;
    cfg.budget.work_units = cap.work;
    cfg.budget.live_bytes = cap.bytes;
    cfg.budget.output_bytes = cap.output;
    const VerifiedJob job = c->job;
    const char *pin = pinned ? verified_pins[job] : NULL;
    MeshContext *ctx = NULL;
    MeshValue *model = NULL, *rhs = NULL, *extra = NULL, *factor = NULL, *result = NULL, *scalar = NULL;
    ReductionTrial t = {.stage = "context", .status = mesh_context_create(&cfg, &ctx)};
    if (t.status == MESH_OK) {
        t.stage = "import";
        if (job == PATH_OHMS)
            t.status = mesh_value_import(ctx, "linear.laplacian@1", &c->path, sizeof c->path, &model);
        else if (job == SOLVE_GMRES || job == VERIFY_LEFT)
            t.status = mesh_value_import(ctx, "linear.inverse@1", &c->pair, sizeof c->pair, &model);
        else
            t.status = mesh_value_import(ctx, "linear.csr@1", &c->pair.a, sizeof c->pair.a, &model);
    }
    if (t.status == MESH_OK && job != PATH_OHMS)
        t.status = mesh_value_import(ctx, "vector.number@1", &c->rhs, sizeof c->rhs, &rhs);
    if (t.status == MESH_OK && job == VERIFY_LEFT)
        t.status = mesh_value_import(ctx, "vector.number@1", &c->x, sizeof c->x, &extra);
    if (t.status == MESH_OK && job == FIT_QR) {
        t.status = mesh_value_import(ctx, "linear.qr_schedule@1", &c->schedule, sizeof c->schedule, &extra);
        if (t.status == MESH_OK)
            t.status = exact_step(&t, ctx, pin, "linear.qr_factor", model, extra, NULL, &factor);
        if (t.status == MESH_OK)
            t.status = exact_step(&t, ctx, pinned ? "S68.qr.solve.v1" : NULL,
                                  "linear.qr_solve", factor, rhs, NULL, &result);
    } else if (t.status == MESH_OK) {
        const MeshAttr cg[] = {{"iterations", MESH_ATTR_U64, {.u64 = c->n}},
                               {"jacobi", MESH_ATTR_U64, {.u64 = 1}},
                               {"bits", MESH_ATTR_U64, {.u64 = 128}}};
        const MeshAttr gmres[] = {{"restart", MESH_ATTR_U64, {.u64 = 2}},
                                  {"cycles", MESH_ATTR_U64, {.u64 = 1}},
                                  {"reorthogonalize", MESH_ATTR_U64, {.u64 = 1}}};
        const MeshAttr path[] = {{"source", MESH_ATTR_U64, {.u64 = c->n}},
                                 {"sink", MESH_ATTR_U64, {.u64 = 0}}};
        const MeshRequest request = job == SOLVE_CG ? (MeshRequest){"linear.cg", cg, 3}
                                  : job == SOLVE_GMRES ? (MeshRequest){"linear.gmres", gmres, 3}
                                  : job == PATH_OHMS ? (MeshRequest){"network.resistance", path, 2}
                                  : (MeshRequest){"linear.certify_inverse", NULL, 0};
        const MeshValue *args[] = {model, rhs, extra};
        size_t arity = job == PATH_OHMS ? 1 : job == VERIFY_LEFT ? 3 : 2;
        t.stage = request.operation_id;
        t.status = pin ? mesh_call_specialist(ctx, pin, &request, args, arity, NULL, &result)
                       : mesh_call(ctx, &request, args, arity, NULL, &result);
        if (t.status != MESH_OK && result)
            exit(2);
    }
    if (t.status == MESH_OK && job != PATH_OHMS) {
        const MeshAttr index = {"index", MESH_ATTR_U64, {.u64 = job == VERIFY_LEFT ? c->n + 2 : 0}};
        t.status = exact_step(&t, ctx, pinned ? "mesh.vector.entry.v1" : NULL, "vector.entry",
                              result, NULL, &index, &scalar);
    }
    if (t.status == MESH_OK) {
        int64_t answer = INT64_MIN;
        t.stage = "decode";
        t.status = mesh_value_get_i64(ctx, scalar ? scalar : result, &answer);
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
        mesh_value_release(scalar);
        mesh_value_release(result);
        mesh_value_release(factor);
        mesh_value_release(extra);
        mesh_value_release(rhs);
        mesh_value_release(model);
        CHECK(mesh_context_destroy(ctx));
    }
    return t;
}

static void verified_sweep(VerifiedJob job)
{
    for (size_t seed = 1; seed <= seed_count; ++seed)
        for (size_t n = 2; n <= 4; ++n) {
            VerifiedCase c;
            verified_fixture(&c, job, n, seed);
            const ScalarObservation observation = {&c, verified_pins[job], n, seed, c.answer,
                                                   verified_bound, verified_reference, verified_trial};
            measure_observation(&observation);
        }
}

static void run_s68(void) { verified_sweep(FIT_QR); }
static void run_s69(void) { verified_sweep(SOLVE_CG); }
static void run_s70(void) { verified_sweep(SOLVE_GMRES); }
static void run_s74(void) { verified_sweep(VERIFY_LEFT); }
static void run_s75(void) { verified_sweep(PATH_OHMS); }
