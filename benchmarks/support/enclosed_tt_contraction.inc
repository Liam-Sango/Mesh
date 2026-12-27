#ifndef MESH_COMPARATIVE_ENCLOSED_TT_CONTRACTION_INCLUDED
#define MESH_COMPARATIVE_ENCLOSED_TT_CONTRACTION_INCLUDED

enum { ETC_AXES = 32, ETC_RANK = 4, ETC_CORNERS = 16, ETC_DENSE_CELLS = 16384 };

static const PbOperation etc_operation = {
    .request = {"function.contract", NULL, 0},
    .pin = "S18.tt.contract.v1", .inputs = 2, .leading_inputs = 2,
};

typedef struct {
    uint64_t ranks[ETC_AXES + 1];
    size_t offsets[ETC_AXES], slots, uncertain[2], max_rank;
    EnclosedTileRange *units;
} EtcTrain;

typedef struct {
    size_t axes;
    uint64_t ids[ETC_AXES], dims[ETC_AXES], logical_cells;
    int64_t scale;
    EtcTrain trains[2];
} EtcFixture;

typedef struct {
    uint64_t ids[ETC_AXES], dims[ETC_AXES], ranks[ETC_AXES + 1];
    MeshNumberInput *typed;
} EtcInput;

typedef enum { ETC_IMPORT, ETC_PLAN, ETC_RUN } EtcTrialStage;

static size_t etc_index(const EtcFixture *f, const EtcTrain *train, size_t axis, size_t x, size_t l, size_t r)
{
    return train->offsets[axis] + (l * (size_t)f->dims[axis] + x) * (size_t)train->ranks[axis + 1] + r;
}

static void etc_build_train(EtcFixture *f, size_t which, size_t max_rank, uint32_t seed)
{
    EtcTrain *t = &f->trains[which];
    t->max_rank = max_rank;
    t->ranks[0] = t->ranks[f->axes] = 1;
    for (size_t a = 1; a < f->axes; ++a)
        t->ranks[a] = max_rank - (max_rank > 2 && (a + which) % 3 == 0);
    for (size_t a = 0; a < f->axes; ++a) {
        t->offsets[a] = t->slots;
        t->slots += (size_t)(f->dims[a] * t->ranks[a] * t->ranks[a + 1]);
    }
    t->uncertain[0] = etc_index(f, t, 0, 0, 0, 0);
    t->uncertain[1] = etc_index(f, t, 0, 1, 0, (size_t)t->ranks[1] - 1);
    t->units = calloc(t->slots, sizeof *t->units);
    if (!t->units)
        exit(2);
    for (size_t a = 0; a < f->axes; ++a) {
        const size_t left = (size_t)t->ranks[a], right = (size_t)t->ranks[a + 1];
        const size_t cycle = left > right ? left : right;
        for (size_t x = 0; x < f->dims[a]; ++x) {
            const size_t shift = cycle > 1 ? (matrix_word(&seed) >> 16) % (cycle - 1) : 0;
            for (size_t l = 0; l < left; ++l) {
                for (size_t r = 0; r < right; ++r) {
                    const uint32_t word = matrix_word(&seed);
                    int64_t value = word & 128u ? -1 : 1;
                    if (!a) {
                        if (!x && r)
                            continue;
                        value *= f->scale / 4 + (word >> 8) % (uint32_t)(f->scale / 2);
                    } else {
                        if (l == 0 && r == 0)
                            value = (a + x) % 2 ? -1 : 1;
                        if (a + 1 < f->axes && (l || r)) {
                            if (!l || !r || (a != f->axes / 2 && r - 1 != (l - 1 + shift) % (cycle - 1)))
                                continue;
                        }
                    }
                    const size_t i = etc_index(f, t, a, x, l, r);
                    EnclosedTileRange coefficient = {value, value};
                    if (i == t->uncertain[0] || i == t->uncertain[1]) {
                        coefficient.lower -= 1 + f->scale / 32;
                        coefficient.upper += 1 + f->scale / 16;
                    }
                    t->units[i] = coefficient;
                }
            }
        }
    }
}

static EtcFixture etc_fixture(size_t axes, size_t left, size_t right, unsigned width, uint32_t seed)
{
    EtcFixture f = {.axes = axes, .logical_cells = 1, .scale = INT64_C(1) << width};
    for (size_t a = 0; a < axes; ++a) {
        f.ids[a] = 200 + (a % 2 ? 2 * axes - a : a);
        f.dims[a] = a % 8 ? 2 : 3;
        f.logical_cells *= f.dims[a];
    }
    etc_build_train(&f, 0, left, seed + UINT32_C(29701));
    etc_build_train(&f, 1, right, seed + UINT32_C(40817));
    return f;
}

/* A separate permutation on each bond preserves the train if both
 * surrounding cores rename the corresponding indices together. Reversing
 * the chain and transposing its virtual axes also preserves every scalar. */
static EtcInput etc_encode(const EtcFixture *f, size_t which, bool reverse, uint32_t seed)
{
    const EtcTrain *t = &f->trains[which];
    EtcInput result = {.typed = calloc(t->slots, sizeof *result.typed)};
    if (!result.typed)
        exit(2);
    size_t rotate[ETC_AXES + 1];
    for (size_t b = 0; b <= f->axes; ++b) {
        result.ranks[b] = t->ranks[reverse ? f->axes - b : b];
        rotate[b] = ((matrix_word(&seed) >> 16) + which + b) % (size_t)result.ranks[b];
    }
    size_t offset = 0;
    for (size_t a = 0; a < f->axes; ++a) {
        const size_t from = reverse ? f->axes - 1 - a : a;
        result.ids[a] = f->ids[from];
        result.dims[a] = f->dims[from];
        const size_t left = (size_t)t->ranks[from], right = (size_t)t->ranks[from + 1];
        const size_t n = (size_t)f->dims[from], nl = (size_t)result.ranks[a], nr = (size_t)result.ranks[a + 1];
        for (size_t l = 0; l < left; ++l)
            for (size_t x = 0; x < n; ++x)
                for (size_t r = 0; r < right; ++r) {
                    const size_t source = etc_index(f, t, from, x, l, r);
                    const size_t out_l = ((reverse ? r : l) + rotate[a]) % nl;
                    const size_t out_r = ((reverse ? l : r) + rotate[a + 1]) % nr;
                    const size_t dest = offset + (out_l * n + x) * nr + out_r;
                    result.typed[dest].interval = enclosed_tile_encode(t->units[source], (double)(from ? 1 : f->scale));
                }
        offset += nl * nr * n;
    }
    return result;
}

static MeshApiStatus etc_import_one(MeshContext *ctx, const EtcFixture *f, const EtcInput *data, size_t which,
                                      MeshValue **out)
{
    const MeshTtInput input = {MESH_DOMAIN_INTERVAL, data->ids, data->dims, data->ranks, f->axes, data->typed,
                               f->trains[which].slots};
    return mesh_value_import(ctx, "function.tt@1", &input, sizeof input, out);
}

/* T[k] = sum_x A[k,x] T[k+1] B[k,x]^T, factored into two
 * matrix products for each x. Perform exact integer box operations, with
 * the two global dyadic denominators accounted for after contraction. */
static EnclosedTileRange etc_transfer(const EtcFixture *f, const EnclosedTileRange *a, const EnclosedTileRange *b)
{
    EnclosedTileRange tail[ETC_RANK * ETC_RANK] = {{1, 1}};
    const EtcTrain *left = &f->trains[0], *right = &f->trains[1];
    for (size_t k = f->axes; k-- > 0;) {
        EnclosedTileRange next[ETC_RANK * ETC_RANK] = {{0}};
        const size_t la = (size_t)left->ranks[k], ra = (size_t)left->ranks[k + 1];
        const size_t lb = (size_t)right->ranks[k], rb = (size_t)right->ranks[k + 1];
        for (size_t x = 0; x < f->dims[k]; ++x) {
            EnclosedTileRange middle[ETC_RANK * ETC_RANK] = {{0}};
            for (size_t i = 0; i < la; ++i)
                for (size_t j = 0; j < ra; ++j) {
                    const EnclosedTileRange ai = a[etc_index(f, left, k, x, i, j)];
                    for (size_t h = 0; h < rb; ++h)
                        middle[i * rb + h] = enclosed_tile_add(middle[i * rb + h],
                                                                 enclosed_tile_multiply(ai, tail[j * rb + h]));
                }
            for (size_t g = 0; g < lb; ++g)
                for (size_t h = 0; h < rb; ++h) {
                    const EnclosedTileRange bi = b[etc_index(f, right, k, x, g, h)];
                    for (size_t i = 0; i < la; ++i)
                        next[i * lb + g] = enclosed_tile_add(next[i * lb + g],
                                                              enclosed_tile_multiply(middle[i * rb + h], bi));
                }
        }
        memcpy(tail, next, sizeof tail);
    }
    return tail[0];
}

static void etc_corner(const EtcFixture *f, size_t which, size_t mask, EnclosedTileRange *cells)
{
    const EtcTrain *t = &f->trains[which];
    for (size_t i = 0; i < t->slots; ++i)
        cells[i] = (EnclosedTileRange){t->units[i].lower, t->units[i].lower};
    for (size_t i = 0; i < 2; ++i)
        if (mask & ((size_t)1 << (2 * which + i))) {
            const size_t j = t->uncertain[i];
            cells[j] = (EnclosedTileRange){t->units[j].upper, t->units[j].upper};
        }
}

static void etc_abs_coefficients(const EtcTrain *t, bool upper, EnclosedTileRange *cells)
{
    for (size_t i = 0; i < t->slots; ++i) {
        const EnclosedTileRange value = t->units[i];
        const int64_t from = value.lower < 0 ? -value.upper : value.lower;
        const int64_t to = value.lower < 0 ? -value.lower : value.upper;
        const int64_t chosen = upper ? to : from;
        cells[i] = (EnclosedTileRange){chosen, chosen};
    }
}

static void etc_update(EnclosedTileRange *range, int64_t result, bool first)
{
    if (first || result < range->lower)
        range->lower = result;
    if (first || result > range->upper)
        range->upper = result;
}

static EnclosedTileRange etc_truth(const EtcFixture *f, EnclosedTileRange *a, EnclosedTileRange *b)
{
    EnclosedTileRange range = {0};
    /* Each coefficient appears at most once in each summand, so repeated
     * endpoint choices attain both global extrema. */
    for (size_t c = 0; c < ETC_CORNERS; ++c) {
        etc_corner(f, 0, c, a);
        etc_corner(f, 1, c, b);
        const EnclosedTileRange value = etc_transfer(f, a, b);
        etc_update(&range, value.lower, !c);
    }
    return range;
}

static double etc_width_limit(const EtcFixture *f, EnclosedTileRange *a, EnclosedTileRange *b, double denominator)
{
    etc_abs_coefficients(&f->trains[0], true, a);
    etc_abs_coefficients(&f->trains[1], true, b);
    const int64_t mass = etc_transfer(f, a, b).upper;
    etc_abs_coefficients(&f->trains[0], false, a);
    etc_abs_coefficients(&f->trains[1], false, b);
    const int64_t minimum = etc_transfer(f, a, b).lower;
    /* Sum the widths of individual signed path monomials using their
     * absolute endpoint products. This also allows dependency inflation
     * in the interval evaluator up to that pathwise width. */
    return (double)(mass - minimum) / denominator +
           (1 + (double)mass / denominator) * 1024 * DBL_EPSILON * (double)f->axes;
}

static int64_t etc_point(const EtcFixture *f, const EtcTrain *t, const EnclosedTileRange *cells, const uint64_t *x)
{
    int64_t row[ETC_RANK] = {1};
    size_t offset = 0;
    for (size_t a = 0; a < f->axes; ++a) {
        int64_t next[ETC_RANK] = {0};
        const size_t left = (size_t)t->ranks[a], right = (size_t)t->ranks[a + 1], width = (size_t)f->dims[a];
        const EnclosedTileRange *slice = cells + offset + x[a] * right;
        for (size_t i = 0; i < left; ++i)
            for (size_t j = 0; j < right; ++j)
                next[j] += row[i] * slice[i * width * right + j].lower;
        memcpy(row, next, sizeof row);
        offset += left * width * right;
    }
    return row[0];
}

/* Independent full-table algorithm: enumerate assignments, materialize both
 * exact tensors for one corner, then take their ordinary dense inner product. */
static MeshInterval etc_dense(const EtcFixture *f, EnclosedTileRange *a, EnclosedTileRange *b, double denominator)
{
    const size_t n = (size_t)f->logical_cells;
    int64_t *x = malloc(2 * n * sizeof *x);
    if (!x)
        exit(2);
    int64_t *y = x + n;
    EnclosedTileRange range = {0};
    for (size_t c = 0; c < ETC_CORNERS; ++c) {
        etc_corner(f, 0, c, a);
        etc_corner(f, 1, c, b);
        uint64_t coordinates[ETC_AXES] = {0};
        for (size_t i = 0; i < n; ++i) {
            x[i] = etc_point(f, &f->trains[0], a, coordinates);
            y[i] = etc_point(f, &f->trains[1], b, coordinates);
            for (size_t k = f->axes; k-- > 0;) {
                if (++coordinates[k] < f->dims[k])
                    break;
                coordinates[k] = 0;
            }
        }
        int64_t result = 0;
        for (size_t i = 0; i < n; ++i)
            result += x[i] * y[i];
        etc_update(&range, result, !c);
    }
    free(x);
    return enclosed_tile_encode(range, denominator);
}

static MeshApiStatus etc_make_plan(MeshContext *ctx, const MeshValue *const *in, const MeshPolicy *policy, PbPlan *plan)
{
    MeshNodeId x[2], output;
    const double t0 = now();
    const size_t before = mesh_context_usage(ctx).charged_work;
    MeshApiStatus s = mesh_graph_create(ctx, &plan->graph);
    if (s == MESH_OK)
        s = mesh_graph_input(plan->graph, 0, &x[0]);
    if (s == MESH_OK)
        s = mesh_graph_input(plan->graph, 1, &x[1]);
    if (s == MESH_OK)
        s = mesh_graph_add(plan->graph, &etc_operation.request, x, 2, &output);
    if (s == MESH_OK)
        s = mesh_graph_set_outputs(plan->graph, &output, 1);
    if (s == MESH_OK)
        s = mesh_plan_compile(ctx, plan->graph, in, 2, policy, &plan->plan);
    plan->elapsed = now() - t0;
    plan->work = mesh_context_usage(ctx).charged_work - before;
    return s;
}

static MeshApiStatus etc_run(MeshContext *ctx, const MeshValue *const *in, const MeshPolicy *policy, const PbPlan *plan,
                              size_t method, MeshValue **out)
{
    if (method == 2)
        return mesh_plan_run(ctx, plan->plan, in, 2, out, 1);
    if (method == 1)
        return mesh_call(ctx, &etc_operation.request, in, 2, policy, out);
    return mesh_call_specialist(ctx, etc_operation.pin, &etc_operation.request, in, 2, policy, out);
}

static MeshApiStatus etc_trial(const EtcFixture *f, const EtcInput *input, MeshConfig config,
                                const MeshPolicy *policy, size_t method, size_t *used, EtcTrialStage *stage)
{
    MeshContext *ctx = NULL;
    CHECK(mesh_context_create(&config, &ctx));
    *stage = ETC_IMPORT;
    MeshValue *pair[2] = {NULL, NULL};
    MeshApiStatus s = etc_import_one(ctx, f, &input[0], 0, &pair[0]);
    if (s == MESH_OK)
        s = etc_import_one(ctx, f, &input[1], 1, &pair[1]);
    const MeshValue *in[] = {pair[0], pair[1]};
    PbPlan plan = {0};
    if (s == MESH_OK && method == 2) {
        *stage = ETC_PLAN;
        s = etc_make_plan(ctx, in, policy, &plan);
    }
    if (s == MESH_OK) {
        *stage = ETC_RUN;
        MeshValue *out = pair[0];
        const MeshAccounting before = mesh_context_usage(ctx);
        s = etc_run(ctx, in, policy, &plan, method, &out);
        const MeshAccounting after = mesh_context_usage(ctx);
        if (s == MESH_OK) {
            if (out == pair[0] || after.live_bytes <= before.live_bytes)
                exit(2);
            mesh_value_release(out);
        } else if (out != pair[0] || after.live_bytes != before.live_bytes || after.emitted_bytes != before.emitted_bytes ||
                   (s == MESH_GUARANTEE && after.charged_work <= before.charged_work)) {
            exit(2);
        }
    }
    *used = mesh_context_usage(ctx).charged_work;
    mesh_plan_release(plan.plan);
    mesh_graph_release(plan.graph);
    mesh_value_release(pair[1]);
    mesh_value_release(pair[0]);
    CHECK(mesh_context_destroy(ctx));
    return s;
}

static void etc_caps(const EtcFixture *f, EtcInput *data, MeshConfig config, const MeshPolicy *wide, MeshInterval truth)
{
    MeshPolicy tight = *wide;
    tight.abs_tolerance = (truth.upper - truth.lower) / 2;
    size_t work_min[3];
    const char *refusal_stage[3];
    for (size_t method = 0; method < 3; ++method) {
        size_t hi, ignored;
        EtcTrialStage stage;
        CHECK(etc_trial(f, data, config, wide, method, &hi, &stage));
        if (stage != ETC_RUN || etc_trial(f, data, config, &tight, method, &ignored, &stage) != MESH_GUARANTEE ||
            stage != ETC_RUN) {
            fprintf(stderr, "TT contraction method %zu did not refuse insufficient tolerance during execution\n", method);
            exit(2);
        }
        MeshConfig cap = config;
        size_t lo = 0;
        while (hi - lo > 1) {
            cap.budget.work_units = lo + (hi - lo) / 2;
            const MeshApiStatus status = etc_trial(f, data, cap, wide, method, &ignored, &stage);
            if (status == MESH_OK)
                hi = cap.budget.work_units;
            else if (status == MESH_BUDGET)
                lo = cap.budget.work_units;
            else {
                fprintf(stderr, "TT contraction method %zu unexpected cap status %s at %zu\n",
                        method, mesh_status_string(status), cap.budget.work_units);
                exit(2);
            }
        }
        cap.budget.work_units = hi;
        CHECK(etc_trial(f, data, cap, wide, method, &ignored, &stage));
        cap.budget.work_units = hi - 1;
        const MeshApiStatus rejected = etc_trial(f, data, cap, wide, method, &ignored, &stage);
        if (rejected != MESH_BUDGET || stage == ETC_IMPORT) {
            fprintf(stderr, "TT contraction method %zu work cap %zu returned %s\n",
                    method, cap.budget.work_units, mesh_status_string(rejected));
            exit(2);
        }
        work_min[method] = hi;
        refusal_stage[method] = stage == ETC_PLAN ? "compile" : "call";
    }

    /* Swap two equal-arity labels on just one otherwise identical operand.
     * This isolates incompatible order from dimension count or arity. */
    const uint64_t saved = data[1].ids[1];
    data[1].ids[1] = data[1].ids[2];
    data[1].ids[2] = saved;
    for (size_t method = 0; method < 3; ++method) {
        size_t ignored;
        EtcTrialStage stage;
        const MeshApiStatus status = etc_trial(f, data, config, wide, method, &ignored, &stage);
        if (status != MESH_INVALID || stage == ETC_IMPORT) {
            fprintf(stderr, "TT contraction method %zu unmatched axis order returned %s\n",
                    method, mesh_status_string(status));
            exit(2);
        }
    }
    data[1].ids[2] = data[1].ids[1];
    data[1].ids[1] = saved;
    printf("tt_enclosed_contract_cap axes=%zu allow_work=%zu/%zu/%zu refuse_work=%zu/%zu/%zu "
           "refuse_stage=%s/%s/%s refused_width=%a exact_width=%a axis_order=refused methods=direct/routed/reuse\n", f->axes,
           work_min[0], work_min[1], work_min[2], work_min[0] - 1, work_min[1] - 1, work_min[2] - 1,
           refusal_stage[0], refusal_stage[1], refusal_stage[2],
           tight.abs_tolerance, truth.upper - truth.lower);
}

static void etc_case(size_t axes, size_t left_rank, size_t right_rank, unsigned width, uint32_t seed, bool reverse,
                      bool measure_caps)
{
    double start = now();
    const EtcFixture f = etc_fixture(axes, left_rank, right_rank, width, seed);
    const double construction = now() - start;
    const double denominator = (double)(f.scale * f.scale);
    const size_t slots = f.trains[0].slots + f.trains[1].slots;
    const size_t source_bytes = sizeof f + slots * sizeof(EnclosedTileRange);
    const size_t scratch_bytes = slots * sizeof(EnclosedTileRange);
    const uint64_t explicit_table_bytes = 2 * f.logical_cells * sizeof(int64_t);
    const uint64_t explicit_bytes = explicit_table_bytes + source_bytes + scratch_bytes + 2 * sizeof(MeshInterval);
    const bool dense = explicit_bytes <= PB_CASE_BYTES && f.logical_cells <= ETC_DENSE_CELLS;

    /* There is at most one branching internal core per train. The absolute
     * sum of all path products is at most N*(R1*R2*scale)^2. The sweep keeps
     * this below 2^53, so integer arithmetic and binary64 decoding are exact. */
    if ((long double)f.logical_cells * left_rank * right_rank * left_rank * right_rank * denominator >= 0x1p53L)
        exit(2);
    EnclosedTileRange *a = malloc(scratch_bytes);
    if (!a)
        exit(2);
    EnclosedTileRange *b = a + f.trains[0].slots;
    start = now();
    const MeshInterval truth = enclosed_tile_encode(etc_truth(&f, a, b), denominator);
    const double oracle = now() - start;
    if (truth.upper <= truth.lower)
        exit(2);
    MeshPolicy policy = pb_policy(MESH_DOMAIN_INTERVAL);
    policy.use_abs_tolerance = true;
    policy.abs_tolerance = etc_width_limit(&f, a, b, denominator);
    double conventional[REPS], dense_times[REPS];
    for (size_t i = 0; i < REPS; ++i) {
        start = now();
        const MeshInterval local = enclosed_tile_encode(etc_transfer(&f, f.trains[0].units, f.trains[1].units), denominator);
        conventional[i] = now() - start;
        enclosed_tile_verify(local, truth, policy.abs_tolerance, 0);
        if (dense) {
            start = now();
            const MeshInterval exact = etc_dense(&f, a, b, denominator);
            dense_times[i] = now() - start;
            if (exact.lower != truth.lower || exact.upper != truth.upper)
                exit(2);
        }
    }
    free(a);

    start = now();
    EtcInput data[] = {etc_encode(&f, 0, reverse, seed), etc_encode(&f, 1, reverse, seed)};
    const double encoding = now() - start;
    const size_t external_bytes = source_bytes + sizeof data + slots * sizeof(MeshNumberInput) + 2 * sizeof(MeshInterval);
    MeshConfig config = pb_config(external_bytes, 0);
    /* The accounting is per path, so seven samples of the largest case
     * fit the same work ceiling on both 32- and 64-bit targets. */
    config.budget.work_units = UINT32_C(2000000000);
    PbTimings timing = {0};
    PbPlan plan = {0};
    size_t peak = 0, stored = 0, import_work = 0, decode_work[3] = {0};
    double max_width = 0, imported = 0;
    for (size_t method = 0; method < 3; ++method) {
        MeshContext *ctx = NULL;
        CHECK(mesh_context_create(&config, &ctx));
        MeshValue *pair[2] = {NULL, NULL};
        start = now();
        CHECK(etc_import_one(ctx, &f, &data[0], 0, &pair[0]));
        CHECK(etc_import_one(ctx, &f, &data[1], 1, &pair[1]));
        if (!method) {
            imported = now() - start;
            import_work = mesh_context_usage(ctx).charged_work;
            for (size_t j = 0; j < 2; ++j) {
                MeshValueInfo info;
                CHECK(mesh_value_describe(pair[j], &info));
                stored += info.stored_bytes;
            }
        }
        const MeshValue *in[] = {pair[0], pair[1]};
        if (method == 2) {
            CHECK(etc_make_plan(ctx, in, &policy, &plan));
            MeshBlob explain = {0};
            CHECK(mesh_plan_explain(ctx, plan.plan, &explain));
            printf("route=%s\n", (const char *)explain.data);
            mesh_blob_release(ctx, &explain);
        }
        for (size_t i = 0; i < REPS; ++i) {
            const MeshAccounting before = mesh_context_usage(ctx);
            MeshValue *out = NULL;
            start = now();
            CHECK(etc_run(ctx, in, &policy, &plan, method, &out));
            timing.calls[method][i] = now() - start;
            const MeshAccounting operation = mesh_context_usage(ctx);
            MeshInterval result;
            start = now();
            CHECK(mesh_value_get_interval(ctx, out, &result));
            timing.decode[method][i] = now() - start;
            const MeshAccounting after = mesh_context_usage(ctx);
            max_width = fmax(max_width, enclosed_tile_verify(result, truth, policy.abs_tolerance, 0));
            if (after.emitted_bytes - operation.emitted_bytes != sizeof result)
                exit(2);
            if (!i) {
                timing.work[method] = operation.charged_work - before.charged_work;
                timing.emitted[method] = after.emitted_bytes - before.emitted_bytes;
                decode_work[method] = after.charged_work - operation.charged_work;
            }
            if (after.peak_bytes > peak)
                peak = after.peak_bytes;
            mesh_value_release(out);
        }
        if (method == 2) {
            mesh_plan_release(plan.plan);
            mesh_graph_release(plan.graph);
        }
        mesh_value_release(pair[1]);
        mesh_value_release(pair[0]);
        CHECK(mesh_context_destroy(ctx));
    }
    printf("tt_enclosed_contract axes=%zu rank=%zu/%zu width=%u seed=%u axis_order=%s bond_order=independently_permuted"
           " domain=INTERVAL logical_cells=%" PRIu64 " corners=%d left_slots=%zu right_slots=%zu"
           " exact_lower=%a exact_upper=%a exact_width=%a observed_width=%a tolerance=%a"
           " stored_bytes=%zu external_bytes=%zu peak_bytes=%zu"
           " explicit_bytes=%" PRIu64 " byte_cap=%d work_cap_per_method=%zu output_bytes=%zu"
           " input_us=%.3f encode_us=%.3f import_us=%.3f oracle_us=%.3f plan_us=%.3f"
           " import_work=%zu plan_work=%zu work=%zu/%zu/%zu decode_work=%zu/%zu/%zu",
           axes, left_rank, right_rank, width, seed, reverse ? "jointly_reversed" : "shared", f.logical_cells, ETC_CORNERS,
           f.trains[0].slots, f.trains[1].slots, truth.lower, truth.upper, truth.upper - truth.lower,
           max_width, policy.abs_tolerance, stored,
           external_bytes, peak + external_bytes, explicit_bytes, PB_CASE_BYTES, config.budget.work_units, timing.emitted[0],
           construction * 1e6, encoding * 1e6, imported * 1e6, oracle * 1e6, plan.elapsed * 1e6, import_work, plan.work,
           timing.work[0], timing.work[1], timing.work[2], decode_work[0], decode_work[1], decode_work[2]);
    report("conventional", conventional);
    if (dense)
        report("explicit", dense_times);
    else
        printf(" explicit=%s", explicit_bytes > PB_CASE_BYTES ? "refused_by_byte_cap" : "refused_by_cell_cap");
    pb_report_calls(&timing);
    if (measure_caps)
        etc_caps(&f, data, config, &policy, truth);
    for (size_t i = 0; i < 2; ++i) {
        free(data[i].typed);
        free(f.trains[i].units);
    }
}

static void benchmark_enclosed_tt_contraction(void)
{
    const size_t axes[] = {4, 8, 12, 20, 32};
    const size_t ranks[][2] = {{1, 1}, {1, 3}, {2, 3}, {3, 2}, {3, 4}, {4, 4}};
    const unsigned widths[] = {3, 6, 11, 16};
    for (uint32_t seed = 1; seed <= 3; ++seed) {
        for (size_t i = 0; i < sizeof axes / sizeof *axes; ++i)
            etc_case(axes[i], 2, 3, 6, seed, false, !i);
        for (size_t j = 0; j < sizeof ranks / sizeof *ranks; ++j)
            for (size_t i = 0; i < sizeof widths / sizeof *widths; ++i)
                if (ranks[j][0] != 2 || widths[i] != 6)
                    etc_case(8, ranks[j][0], ranks[j][1], widths[i], seed, false, false);
        etc_case(8, 3, 4, 11, seed, true, false);
    }
}

#endif
