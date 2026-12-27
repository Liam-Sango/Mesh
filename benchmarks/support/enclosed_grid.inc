#ifndef MESH_COMPARATIVE_ENCLOSED_GRID_INCLUDED
#define MESH_COMPARATIVE_ENCLOSED_GRID_INCLUDED

#include <mesh/formats/grid.h>

enum { EG_AXES = 3, EG_TAPS = 6, EG_POINTS = 3, EG_CELLS = 16384 };

typedef enum { EG_STENCIL_CP, EG_STENCIL_TT, EG_FILTER_CP, EG_FILTER_FIELD, EG_OPERATIONS } EnclosedGridOp;

static const char *const eg_names[] = {"stencil_cp", "stencil_tt", "filter_cp", "filter_field"};
static const char *const eg_pins[] = {
    "S47.grid.cp.v1", "S47.grid.tt.v1", "S48.filter.cp.v1", "S48.filter.field.v1",
};
static const char *const eg_observers[] = {
    "S15.cp.evaluate.v1", "S18.tt.evaluate.v1", "S48.field.eval.v1", "S48.field.eval.v1",
};

typedef struct {
    size_t axes, rank, cells, stride, offsets[EG_AXES], taps[EG_AXES], uncertain[2];
    uint64_t ids[EG_AXES], dims[EG_AXES], point[EG_POINTS][EG_AXES];
    int64_t scale[EG_AXES], shift[EG_AXES][EG_TAPS], denominator;
    MeshGridBoundary boundary;
    EnclosedGridOp op;
    EnclosedTileRange weights[EG_AXES][EG_TAPS], *factors;
} EnclosedGrid;

typedef struct {
    MeshNumberInput *factors;
    MeshNumberInput weights[EG_AXES][EG_TAPS];
    MeshGridKernelAxis axis[EG_AXES];
    uint64_t ranks[EG_AXES + 1];
    size_t count;
} EnclosedGridInput;

typedef struct {
    int64_t weight[EG_AXES][EG_TAPS];
    int64_t *factors;
} GridCorner;

typedef struct {
    MeshRequest apply, evaluate[EG_POINTS];
    MeshAttr at[EG_POINTS];
} GridRequest;

static bool eg_filter(const EnclosedGrid *f)
{
    return f->op >= EG_FILTER_CP;
}

static int64_t eg_coefficient(int64_t scale, uint32_t *seed)
{
    const uint32_t word = matrix_word(seed);
    const int64_t magnitude = scale / 4 + (word >> 8) % (uint32_t)(scale / 2);
    return word & 128u ? -magnitude : magnitude;
}

static EnclosedTileRange eg_interval(int64_t center, int64_t scale, bool nonpoint)
{
    return nonpoint ? (EnclosedTileRange){center - (1 + scale / 16), center + (1 + scale / 8)} :
                      (EnclosedTileRange){center, center};
}

static EnclosedGrid eg_fixture(EnclosedGridOp op, MeshGridBoundary boundary, size_t axes, size_t side, size_t rank,
                               size_t taps, unsigned width, uint32_t seed)
{
    EnclosedGrid f = {.axes = axes, .rank = rank, .cells = 1, .denominator = 1, .boundary = boundary, .op = op};
    const uint64_t arities[] = {side, side + 3, side / 2 + 2};
    const uint64_t labels[] = {310, 104, 907};
    for (size_t a = 0; a < axes; ++a) {
        f.dims[a] = arities[a];
        f.ids[a] = labels[a];
        f.taps[a] = taps - a % 2;
        f.scale[a] = a ? 8 : INT64_C(1) << width;
        f.offsets[a] = f.stride;
        f.stride += (size_t)f.dims[a];
        f.cells *= (size_t)f.dims[a];
        f.denominator *= f.scale[a];
        f.point[0][a] = a % 2 ? f.dims[a] - 1 : 0;
        f.point[1][a] = a % 2 ? 0 : f.dims[a] - 1;
        f.point[2][a] = a == 0 ? f.dims[a] - 1 : 1 + (matrix_word(&seed) >> 16) % (f.dims[a] - 2);
        const int64_t sign = a % 2 ? -1 : 1;
        const int64_t offsets[] = {0, sign, -2 * sign, (int64_t)f.dims[a] + sign, 0, -2 * (int64_t)f.dims[a] - 3};
        for (size_t t = 0; t < f.taps[a]; ++t) {
            f.shift[a][t] = offsets[t];
            f.weights[a][t] = eg_interval(eg_coefficient(f.scale[a], &seed), f.scale[a], !t);
        }
    }
    const size_t end = axes - 1;
    f.uncertain[0] = (size_t)f.point[0][0];
    f.uncertain[1] = (rank - 1) * f.stride + f.offsets[end] + (size_t)f.point[1][end];
    /* At widths <= 15, the largest stencil numerator is bounded by
     * 2^36 * 4*3*6. The filter bound is 2^42 * 4*6^3, below 2^53.
     * Every integer and the conversion back to binary64 are exact. */
    f.denominator *= eg_filter(&f) ? f.denominator : f.scale[0];
    f.factors = malloc(rank * f.stride * sizeof *f.factors);
    if (!f.factors)
        exit(2);
    for (size_t term = 0; term < rank; ++term)
        for (size_t a = 0; a < axes; ++a)
            for (size_t x = 0; x < f.dims[a]; ++x) {
                const size_t i = term * f.stride + f.offsets[a] + x;
                f.factors[i] = eg_interval(eg_coefficient(f.scale[a], &seed), f.scale[a],
                                           i == f.uncertain[0] || i == f.uncertain[1]);
            }
    return f;
}

/* This local direction implements the offset definition directly. The
 * dense reference below instead chooses a column and tests the row relation. */
static bool eg_neighbor(const EnclosedGrid *f, size_t axis, uint64_t x, size_t tap, uint64_t *out)
{
    const int64_t n = (int64_t)f->dims[axis], offset = f->shift[axis][tap];
    int64_t y = (int64_t)x + (eg_filter(f) ? -offset : offset);
    if (f->boundary == MESH_BOUNDARY_PERIODIC)
        y = (y % n + n) % n;
    if (y < 0 || y >= n)
        return false;
    *out = (uint64_t)y;
    return true;
}

static EnclosedTileRange eg_conventional(const EnclosedGrid *f, const uint64_t *at)
{
    EnclosedTileRange result = {0};
    for (size_t term = 0; term < f->rank; ++term) {
        EnclosedTileRange local[EG_AXES] = {{0}}, field[EG_AXES];
        for (size_t a = 0; a < f->axes; ++a) {
            const EnclosedTileRange *entries = f->factors + term * f->stride + f->offsets[a];
            field[a] = entries[at[a]];
            for (size_t t = 0; t < f->taps[a]; ++t) {
                uint64_t neighbor;
                if (eg_neighbor(f, a, at[a], t, &neighbor))
                    local[a] = enclosed_tile_add(local[a], enclosed_tile_multiply(f->weights[a][t], entries[neighbor]));
            }
        }
        if (eg_filter(f)) {
            EnclosedTileRange product = {1, 1};
            for (size_t a = 0; a < f->axes; ++a)
                product = enclosed_tile_multiply(product, local[a]);
            result = enclosed_tile_add(result, product);
        } else {
            for (size_t a = 0; a < f->axes; ++a) {
                const int64_t ratio = f->scale[0] / f->scale[a];
                EnclosedTileRange product = {ratio * local[a].lower, ratio * local[a].upper};
                for (size_t b = 0; b < f->axes; ++b)
                    if (b != a)
                        product = enclosed_tile_multiply(product, field[b]);
                result = enclosed_tile_add(result, product);
            }
        }
    }
    return result;
}

static void eg_realize(const EnclosedGrid *f, size_t bits, GridCorner *corner)
{
    for (size_t i = 0; i < f->rank * f->stride; ++i)
        corner->factors[i] = f->factors[i].lower;
    for (size_t i = 0; i < 2; ++i)
        if ((bits >> i) & 1u)
            corner->factors[f->uncertain[i]] = f->factors[f->uncertain[i]].upper;
    for (size_t a = 0; a < f->axes; ++a)
        for (size_t t = 0; t < f->taps[a]; ++t)
            corner->weight[a][t] = (bits >> (2 + a)) & 1u ? f->weights[a][t].upper : f->weights[a][t].lower;
}

static int64_t eg_value(const EnclosedGrid *f, const int64_t *coefficients, const uint64_t *where)
{
    int64_t value = 0;
    for (size_t term = f->rank; term-- > 0;) {
        const int64_t *row = coefficients + term * f->stride;
        int64_t product = 1;
        for (size_t a = f->axes; a-- > 0;)
            product *= row[f->offsets[a] + where[a]];
        value += product;
    }
    return value;
}

static int64_t eg_local_corner(const EnclosedGrid *f, const GridCorner *c, const uint64_t *at)
{
    uint64_t where[EG_AXES];
    int64_t total = 0;
    if (!eg_filter(f)) {
        memcpy(where, at, f->axes * sizeof *where);
        for (size_t a = 0; a < f->axes; ++a) {
            for (size_t tap = 0; tap < f->taps[a]; ++tap)
                if (eg_neighbor(f, a, at[a], tap, &where[a]))
                    total += c->weight[a][tap] * eg_value(f, c->factors, where) * (f->scale[0] / f->scale[a]);
            where[a] = at[a];
        }
        return total;
    }

    size_t combinations = 1;
    for (size_t a = 0; a < f->axes; ++a)
        combinations *= f->taps[a];
    for (size_t i = 0; i < combinations; ++i) {
        size_t residual = i;
        int64_t weight = 1;
        for (size_t a = 0; a < f->axes; ++a) {
            const size_t t = residual % f->taps[a];
            residual /= f->taps[a];
            if (!eg_neighbor(f, a, at[a], t, &where[a])) {
                weight = 0;
                break;
            }
            weight *= c->weight[a][t];
        }
        if (weight)
            total += weight * eg_value(f, c->factors, where);
    }
    return total;
}

static void eg_update(EnclosedTileRange *a, int64_t x, bool first)
{
    if (first || x < a->lower)
        a->lower = x;
    if (first || x > a->upper)
        a->upper = x;
}

/* Field coefficients and weights each occur at most linearly in any one
 * monomial. Fixing all except one scalar makes a linear function, so
 * repeated endpoint selection attains the minimum and maximum. */
static void eg_local_oracle(const EnclosedGrid *f, size_t corners, MeshInterval result[EG_POINTS])
{
    GridCorner sample = {.factors = malloc(f->rank * f->stride * sizeof(int64_t))};
    if (!sample.factors)
        exit(2);
    EnclosedTileRange ranges[EG_POINTS] = {{0}};
    for (size_t i = 0; i < corners; ++i) {
        eg_realize(f, i, &sample);
        for (size_t j = 0; j < EG_POINTS; ++j)
            eg_update(&ranges[j], eg_local_corner(f, &sample, f->point[j]), !i);
    }
    free(sample.factors);
    for (size_t j = 0; j < EG_POINTS; ++j)
        result[j] = enclosed_tile_encode(ranges[j], (double)f->denominator);
}

static void eg_next(const EnclosedGrid *f, uint64_t *point)
{
    for (size_t i = f->axes; i-- > 0;) {
        if (++point[i] != f->dims[i])
            return;
        point[i] = 0;
    }
}

static int64_t eg_row_entry(const EnclosedGrid *f, const GridCorner *c, size_t a, uint64_t to, uint64_t from)
{
    const int64_t delta = eg_filter(f) ? (int64_t)to - (int64_t)from : (int64_t)from - (int64_t)to;
    int64_t weight = 0;
    for (size_t t = 0; t < f->taps[a]; ++t) {
        const int64_t mismatch = delta - f->shift[a][t];
        if (!mismatch || (f->boundary == MESH_BOUNDARY_PERIODIC && mismatch % (int64_t)f->dims[a] == 0))
            weight += c->weight[a][t];
    }
    return eg_filter(f) ? weight : weight * (f->scale[0] / f->scale[a]);
}

static int64_t eg_dense_weight(const EnclosedGrid *f, const int64_t *rows, size_t j, const uint64_t *coordinate)
{
    int64_t weight = eg_filter(f) ? 1 : 0;
    for (size_t a = 0; a < f->axes; ++a) {
        const int64_t entry = rows[f->offsets[a] + coordinate[a]];
        if (eg_filter(f)) {
            weight *= entry;
        } else {
            bool same = true;
            for (size_t b = 0; b < f->axes; ++b)
                if (b != a && f->point[j][b] != coordinate[b])
                    same = false;
            if (same)
                weight += entry;
        }
    }
    return weight;
}

/* Each corner materializes the whole input and scans dense operator rows
 * for just the requested outputs. Scratch for corners is reused. */
static void eg_dense(const EnclosedGrid *f, size_t corners, MeshInterval result[EG_POINTS])
{
    int64_t *field = malloc(f->cells * sizeof *field);
    int64_t *rows = malloc(EG_POINTS * f->stride * sizeof *rows);
    GridCorner c = {.factors = malloc(f->rank * f->stride * sizeof(int64_t))};
    if (!field || !rows || !c.factors)
        exit(2);
    EnclosedTileRange ranges[EG_POINTS] = {{0}};
    for (size_t i = 0; i < corners; ++i) {
        eg_realize(f, i, &c);
        uint64_t x[EG_AXES] = {0};
        for (size_t k = 0; k < f->cells; ++k) {
            field[k] = eg_value(f, c.factors, x);
            eg_next(f, x);
        }
        for (size_t j = 0; j < EG_POINTS; ++j) {
            int64_t *row = rows + j * f->stride;
            for (size_t a = 0; a < f->axes; ++a)
                for (size_t k = 0; k < f->dims[a]; ++k)
                    row[f->offsets[a] + k] = eg_row_entry(f, &c, a, f->point[j][a], k);
            int64_t value = 0;
            for (size_t k = 0; k < f->cells; ++k) {
                value += field[k] * eg_dense_weight(f, row, j, x);
                eg_next(f, x);
            }
            eg_update(&ranges[j], value, !i);
        }
    }
    free(c.factors);
    free(rows);
    free(field);
    for (size_t j = 0; j < EG_POINTS; ++j)
        result[j] = enclosed_tile_encode(ranges[j], (double)f->denominator);
}

static void eg_encode(const EnclosedGrid *f, EnclosedGridInput *input)
{
    const bool tt = f->op == EG_STENCIL_TT;
    input->ranks[0] = input->ranks[f->axes] = 1;
    for (size_t a = 1; a < f->axes; ++a)
        input->ranks[a] = f->rank;
    for (size_t a = 0; a < f->axes; ++a) {
        for (size_t t = 0; t < f->taps[a]; ++t)
            input->weights[a][t].interval = enclosed_tile_encode(f->weights[a][t], (double)f->scale[a]);
        input->axis[a] = (MeshGridKernelAxis){f->ids[a], f->dims[a], f->taps[a], f->shift[a], input->weights[a],
                                             {.interval = {0.5 + (double)a / 4, 0.5 + (double)a / 4}}};
        input->count += (size_t)f->dims[a] * (tt ? (size_t)(input->ranks[a] * input->ranks[a + 1]) : f->rank);
    }
    input->factors = calloc(input->count, sizeof *input->factors);
    if (!input->factors)
        exit(2);
    size_t offset = 0;
    for (size_t a = 0; a < f->axes; ++a) {
        const size_t dim = (size_t)f->dims[a], prev = (size_t)input->ranks[a], next = (size_t)input->ranks[a + 1];
        for (size_t term = 0; term < f->rank; ++term) {
            /* Permute the internal term indices on each bond. For three
             * axes the middle core maps between distinct permutations. */
            const size_t from = a ? (term + a) % f->rank : 0;
            const size_t to = a + 1 < f->axes ? (term + a + 1) % f->rank : 0;
            for (size_t x = 0; x < dim; ++x) {
                const size_t i = term * f->stride + f->offsets[a] + x;
                const size_t j = tt ? offset + (from * dim + x) * next + to : i;
                input->factors[j].interval = enclosed_tile_encode(f->factors[i], (double)f->scale[a]);
            }
        }
        offset += prev * dim * next;
    }
}

static size_t eg_import(MeshContext *ctx, const EnclosedGrid *f, const EnclosedGridInput *input, MeshValue **pair)
{
    const MeshGridKernelInput kernel = {MESH_DOMAIN_INTERVAL, f->boundary, f->axes, input->axis};
    CHECK(mesh_value_import(ctx, eg_filter(f) ? "signal.separable_kernel@1" : "linear.grid_stencil@1", &kernel,
                            sizeof kernel, &pair[0]));
    if (f->op == EG_STENCIL_TT) {
        const MeshTtInput data = {MESH_DOMAIN_INTERVAL, f->ids, f->dims, input->ranks, f->axes, input->factors,
                                  input->count};
        CHECK(mesh_value_import(ctx, "function.tt@1", &data, sizeof data, &pair[1]));
    } else {
        const MeshCpInput data = {MESH_DOMAIN_INTERVAL, f->ids, f->dims, f->axes, f->rank, input->factors, input->count};
        CHECK(mesh_value_import(ctx, "function.cp@1", &data, sizeof data, &pair[1]));
    }
    size_t stored = 0;
    for (size_t j = 0; j < 2; ++j) {
        MeshValueInfo info;
        CHECK(mesh_value_describe(pair[j], &info));
        stored += info.stored_bytes;
    }
    if (f->op == EG_FILTER_FIELD) {
        MeshValue *wrapped = NULL;
        const MeshSeparableFieldInput field = {pair[1]};
        CHECK(mesh_value_import(ctx, "field.separable_discrete@1", &field, sizeof field, &wrapped));
        MeshValueInfo info;
        CHECK(mesh_value_describe(wrapped, &info));
        stored += info.stored_bytes;
        mesh_value_release(pair[1]);
        pair[1] = wrapped;
    }
    return stored;
}

static void eg_request(const EnclosedGrid *f, GridRequest *request)
{
    request->apply = (MeshRequest){eg_filter(f) ? "signal.filter" : "linear.apply", NULL, 0};
    for (size_t i = 0; i < EG_POINTS; ++i) {
        request->at[i] = (MeshAttr){.key = "indices", .kind = MESH_ATTR_U64_LIST,
                                    .as.u64_list = {f->point[i], f->axes}};
        request->evaluate[i] = (MeshRequest){"function.evaluate", &request->at[i], 1};
    }
}

static PbPlan eg_compile(MeshContext *ctx, const GridRequest *requests, const MeshValue *const *in,
                          const MeshPolicy *policy)
{
    PbPlan work = {0};
    const size_t before = mesh_context_usage(ctx).charged_work;
    const double t0 = now();
    CHECK(mesh_graph_create(ctx, &work.graph));
    MeshNodeId args[2], field, results[EG_POINTS];
    for (size_t j = 0; j < 2; ++j)
        CHECK(mesh_graph_input(work.graph, j, &args[j]));
    CHECK(mesh_graph_add(work.graph, &requests->apply, args, 2, &field));
    for (size_t j = 0; j < EG_POINTS; ++j)
        CHECK(mesh_graph_add(work.graph, &requests->evaluate[j], &field, 1, &results[j]));
    CHECK(mesh_graph_set_outputs(work.graph, results, EG_POINTS));
    CHECK(mesh_plan_compile(ctx, work.graph, in, 2, policy, &work.plan));
    work.elapsed = now() - t0;
    work.work = mesh_context_usage(ctx).charged_work - before;
    return work;
}

static MeshApiStatus eg_call(MeshContext *ctx, size_t method, const char *pin, const MeshRequest *request,
                              const MeshValue *const *in, size_t count, const MeshPolicy *policy, MeshValue **out)
{
    return method ? mesh_call(ctx, request, in, count, policy, out) :
                    mesh_call_specialist(ctx, pin, request, in, count, policy, out);
}

static void eg_run(MeshContext *ctx, EnclosedGridOp op, const GridRequest *requests, const MeshValue *const *in,
                   const MeshPolicy *policy, const PbPlan *plan, size_t method, MeshValue **out)
{
    if (method == 2) {
        CHECK(mesh_plan_run(ctx, plan->plan, in, 2, out, EG_POINTS));
    } else {
        MeshValue *field = NULL;
        MeshPolicy intermediate = *policy;
        intermediate.use_abs_tolerance = false;
        intermediate.use_rel_tolerance = false;
        CHECK(eg_call(ctx, method, eg_pins[op], &requests->apply, in, 2, &intermediate, &field));
        const MeshValue *args[] = {field};
        for (size_t j = 0; j < EG_POINTS; ++j)
            CHECK(eg_call(ctx, method, eg_observers[op], &requests->evaluate[j], args, 1, policy, &out[j]));
        mesh_value_release(field);
    }
}

static void eg_refusals(const EnclosedGrid *f, const GridRequest *requests, const EnclosedGridInput *encoded,
                         MeshConfig config, const MeshPolicy *wide, const MeshInterval *truth, size_t nonpoint)
{
    MeshContext *ctx = NULL;
    CHECK(mesh_context_create(&config, &ctx));
    MeshValue *pair[2] = {NULL, NULL};
    (void)eg_import(ctx, f, encoded, pair);
    const MeshValue *in[] = {pair[0], pair[1]};
    MeshPolicy tight = *wide;
    tight.abs_tolerance = 0;
    MeshPolicy intermediate = *wide;
    intermediate.use_abs_tolerance = false;
    intermediate.use_rel_tolerance = false;
    const PbPlan plan = eg_compile(ctx, requests, in, &tight);
    for (size_t method = 0; method < 3; ++method) {
        MeshValue *field = NULL;
        if (method < 2)
            CHECK(eg_call(ctx, method, eg_pins[f->op], &requests->apply, in, 2, &intermediate, &field));
        const MeshAccounting before = mesh_context_usage(ctx);
        MeshValue *out[EG_POINTS] = {pair[1], pair[1], pair[1]};
        const MeshValue *args[] = {field};
        const MeshApiStatus status = method == 2 ? mesh_plan_run(ctx, plan.plan, in, 2, out, EG_POINTS) :
            eg_call(ctx, method, eg_observers[f->op], &requests->evaluate[nonpoint], args, 1, &tight, out);
        const MeshAccounting after = mesh_context_usage(ctx);
        if (status != MESH_GUARANTEE || after.emitted_bytes != before.emitted_bytes ||
            after.live_bytes != before.live_bytes || after.charged_work <= before.charged_work)
            exit(2);
        for (size_t j = 0; j < EG_POINTS; ++j)
            if (out[j] != pair[1])
                exit(2);
        mesh_value_release(field);
    }
    mesh_plan_release(plan.plan);
    mesh_graph_release(plan.graph);
    mesh_value_release(pair[1]);
    mesh_value_release(pair[0]);
    CHECK(mesh_context_destroy(ctx));

    const size_t output_bytes = EG_POINTS * sizeof(MeshInterval);
    for (size_t method = 0; method < 3; ++method) {
        for (size_t below = 0; below < 2; ++below) {
            config.budget.output_bytes = output_bytes - below;
            CHECK(mesh_context_create(&config, &ctx));
            (void)eg_import(ctx, f, encoded, pair);
            const MeshValue *inputs[] = {pair[0], pair[1]};
            const PbPlan scan = method == 2 ? eg_compile(ctx, requests, inputs, wide) : (PbPlan){0};
            MeshValue *outputs[EG_POINTS] = {0};
            eg_run(ctx, f->op, requests, inputs, wide, &scan, method, outputs);
            for (size_t j = 0; j < EG_POINTS; ++j) {
                MeshInterval result = {100, 200};
                const MeshAccounting before = mesh_context_usage(ctx);
                const MeshApiStatus status = mesh_value_get_interval(ctx, outputs[j], &result);
                const MeshAccounting after = mesh_context_usage(ctx);
                if (below && j + 1 == EG_POINTS) {
                    if (status != MESH_BUDGET || result.lower != 100 || result.upper != 200 ||
                        before.emitted_bytes != after.emitted_bytes || before.live_bytes != after.live_bytes)
                        exit(2);
                } else {
                    CHECK(status);
                    enclosed_tile_verify(result, truth[j], wide->abs_tolerance, j);
                    if (after.emitted_bytes - before.emitted_bytes != sizeof result)
                        exit(2);
                }
                mesh_value_release(outputs[j]);
            }
            mesh_plan_release(scan.plan);
            mesh_graph_release(scan.graph);
            mesh_value_release(pair[1]);
            mesh_value_release(pair[0]);
            CHECK(mesh_context_destroy(ctx));
        }
    }
    printf("field_enclosed_grid_cap operation=%s zero_width_refusal=direct/routed/reuse "
           "decode_allow_bytes=%zu decode_refuse_bytes=%zu decode_methods=direct/routed/reuse\n",
           eg_names[f->op], output_bytes, output_bytes - 1);
}

static void eg_case(EnclosedGridOp operation, MeshGridBoundary boundary, size_t axes, size_t side, size_t rank,
                    size_t taps, unsigned width, uint32_t seed, bool refusals)
{
    double start = now();
    const EnclosedGrid f = eg_fixture(operation, boundary, axes, side, rank, taps, width, seed);
    const double construction = now() - start;
    const size_t corners = (size_t)1 << (2 + f.axes);
    const size_t source_bytes = sizeof f + f.rank * f.stride * sizeof *f.factors;
    const size_t explicit_bytes = source_bytes + sizeof(GridCorner) +
        (f.cells + (EG_POINTS + f.rank) * f.stride) * sizeof(int64_t) + 2 * EG_POINTS * sizeof(MeshInterval);
    const bool dense = explicit_bytes <= PB_CASE_BYTES && f.cells <= EG_CELLS;
    MeshInterval truth[EG_POINTS];
    start = now();
    eg_local_oracle(&f, corners, truth);
    const double oracle = now() - start;
    double conventional[REPS], explicit_times[REPS], max_width = 0, max_value = 0, exact_width = 0;
    size_t nonpoint = EG_POINTS;
    for (size_t i = 0; i < EG_POINTS; ++i) {
        const MeshInterval box = enclosed_tile_encode(eg_conventional(&f, f.point[i]), (double)f.denominator);
        max_width = fmax(max_width, box.upper - box.lower);
        max_value = fmax(max_value, fmax(fabs(box.lower), fabs(box.upper)));
        exact_width = fmax(exact_width, truth[i].upper - truth[i].lower);
        if (truth[i].lower < truth[i].upper)
            nonpoint = i;
    }
    if (nonpoint == EG_POINTS)
        exit(2);
    MeshPolicy policy = pb_policy(MESH_DOMAIN_INTERVAL);
    policy.use_abs_tolerance = true;
    policy.abs_tolerance = max_width + (1 + max_value) * 4096 * DBL_EPSILON;

    for (size_t i = 0; i < REPS; ++i) {
        MeshInterval result[EG_POINTS];
        start = now();
        for (size_t j = 0; j < EG_POINTS; ++j)
            result[j] = enclosed_tile_encode(eg_conventional(&f, f.point[j]), (double)f.denominator);
        conventional[i] = now() - start;
        for (size_t j = 0; j < EG_POINTS; ++j)
            enclosed_tile_verify(result[j], truth[j], policy.abs_tolerance, j);
        if (dense) {
            start = now();
            eg_dense(&f, corners, result);
            explicit_times[i] = now() - start;
            for (size_t j = 0; j < EG_POINTS; ++j)
                if (result[j].lower != truth[j].lower || result[j].upper != truth[j].upper)
                    exit(2);
        }
    }

    EnclosedGridInput encoded = {0};
    start = now();
    eg_encode(&f, &encoded);
    const double encoding = now() - start;
    const size_t encoding_bytes = sizeof encoded + encoded.count * sizeof *encoded.factors;
    const size_t external = source_bytes + encoding_bytes + sizeof(GridRequest) + 2 * EG_POINTS * sizeof(MeshInterval);
    MeshConfig config = pb_config(external, 0);
    config.budget.work_units = UINT32_C(2000000000);
    config.budget.output_bytes = 512 * 1024;
    MeshContext *ctx = NULL;
    CHECK(mesh_context_create(&config, &ctx));
    MeshValue *pair[2] = {NULL, NULL};
    start = now();
    const size_t stored = eg_import(ctx, &f, &encoded, pair);
    const double imported = now() - start;
    const size_t import_work = mesh_context_usage(ctx).charged_work;
    const MeshValue *in[] = {pair[0], pair[1]};
    GridRequest requests;
    eg_request(&f, &requests);
    const PbPlan plan = eg_compile(ctx, &requests, in, &policy);
    MeshBlob explanation = {0};
    CHECK(mesh_plan_explain(ctx, plan.plan, &explanation));
    printf("route=%s\n", (const char *)explanation.data);
    mesh_blob_release(ctx, &explanation);
    PbTimings timings = {0};
    size_t decode_work[3] = {0};
    double observed_width = 0;
    for (size_t method = 0; method < 3; ++method) {
        for (size_t i = 0; i < REPS; ++i) {
            MeshValue *out[EG_POINTS] = {0};
            const MeshAccounting before = mesh_context_usage(ctx);
            start = now();
            eg_run(ctx, operation, &requests, in, &policy, &plan, method, out);
            timings.calls[method][i] = now() - start;
            const MeshAccounting action = mesh_context_usage(ctx);
            MeshInterval decoded[EG_POINTS];
            start = now();
            for (size_t j = 0; j < EG_POINTS; ++j)
                CHECK(mesh_value_get_interval(ctx, out[j], &decoded[j]));
            timings.decode[method][i] = now() - start;
            const MeshAccounting usage = mesh_context_usage(ctx);
            for (size_t j = 0; j < EG_POINTS; ++j) {
                observed_width = fmax(observed_width, enclosed_tile_verify(decoded[j], truth[j], policy.abs_tolerance, j));
                mesh_value_release(out[j]);
            }
            if (usage.emitted_bytes - action.emitted_bytes != sizeof decoded)
                exit(2);
            if (!i) {
                timings.work[method] = action.charged_work - before.charged_work;
                decode_work[method] = usage.charged_work - action.charged_work;
                timings.emitted[method] = usage.emitted_bytes - before.emitted_bytes;
            }
        }
    }
    printf("field_enclosed_grid operation=%s boundary=%s domain=INTERVAL axes=%zu shape=%" PRIu64 "x%" PRIu64
           "x%" PRIu64 " logical_cells=%zu rank=%zu support=%zu/%zu/%zu width=%u seed=%u selected=%d corner_count=%zu"
           " exact_width=%a measured_width=%a tolerance=%a stored_bytes=%zu external_bytes=%zu peak_bytes=%zu"
           " cap_bytes=%d work_cap=%zu explicit_bytes=%zu output_bytes=%zu input_us=%.3f encode_us=%.3f"
           " import_us=%.3f oracle_us=%.3f plan_us=%.3f import_work=%zu plan_work=%zu work=%zu/%zu/%zu decode_work=%zu/%zu/%zu",
           eg_names[operation], boundary == MESH_BOUNDARY_ZERO ? "zero" : "periodic", axes,
           f.dims[0], f.dims[1], axes > 2 ? f.dims[2] : 1, f.cells, f.rank, f.taps[0], f.taps[1], f.taps[2], width,
           seed, EG_POINTS, corners, exact_width, observed_width, policy.abs_tolerance, stored, external,
           mesh_context_usage(ctx).peak_bytes + external, PB_CASE_BYTES, config.budget.work_units, explicit_bytes,
           timings.emitted[0], construction * 1e6, encoding * 1e6, imported * 1e6, oracle * 1e6, plan.elapsed * 1e6,
           import_work, plan.work, timings.work[0], timings.work[1], timings.work[2],
           decode_work[0], decode_work[1], decode_work[2]);
    report("conventional", conventional);
    if (dense)
        report("explicit", explicit_times);
    else
        printf(" explicit=%s", explicit_bytes > PB_CASE_BYTES ? "refused_by_byte_cap" : "refused_by_cell_cap");
    pb_report_calls(&timings);
    mesh_plan_release(plan.plan);
    mesh_graph_release(plan.graph);
    mesh_value_release(pair[1]);
    mesh_value_release(pair[0]);
    CHECK(mesh_context_destroy(ctx));
    if (refusals)
        eg_refusals(&f, &requests, &encoded, config, &policy, truth, nonpoint);
    free(encoded.factors);
    free(f.factors);
}

static void benchmark_enclosed_grid(void)
{
    const size_t sides[] = {4, 8, 24, 48, 128};
    const unsigned widths[] = {3, 8, 15};
    for (uint32_t seed = 1; seed <= 3; ++seed)
        for (EnclosedGridOp op = EG_STENCIL_CP; op < EG_OPERATIONS; ++op) {
            for (size_t i = 0; i < sizeof sides / sizeof *sides; ++i)
                eg_case(op, MESH_BOUNDARY_ZERO, 3, sides[i], 2, 4, 8, seed, !i && seed == 1);
            eg_case(op, MESH_BOUNDARY_PERIODIC, 2, 8, 2, 4, 8, seed, false);
            for (size_t rank = 1; rank <= 4; rank *= 2)
                for (size_t i = 0; i < sizeof widths / sizeof *widths; ++i)
                    eg_case(op, MESH_BOUNDARY_PERIODIC, 3, 8, rank, 4, widths[i], seed, false);
            eg_case(op, MESH_BOUNDARY_PERIODIC, 3, 8, 2, 2, 8, seed, false);
            eg_case(op, MESH_BOUNDARY_PERIODIC, 3, 8, 2, 6, 8, seed, false);
        }
}

#endif
