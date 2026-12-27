#ifndef MESH_COMPARATIVE_ENCLOSED_EXTRACTION_INCLUDED
#define MESH_COMPARATIVE_ENCLOSED_EXTRACTION_INCLUDED

#include <float.h>

enum {
    ENC_TILE_AXES = 32,
    ENC_TILE_RANK = 4,
    ENC_TILE_POINTS = 8,
    ENC_TILE_UNCERTAIN = 4,
    ENC_TILE_CORNERS = 1 << ENC_TILE_UNCERTAIN,
    ENC_TILE_DENSE_LIMIT = 16384,
};

typedef struct { int64_t lower, upper; } EnclosedTileRange;

typedef struct {
    bool train;
    size_t axes, rank, slots, stride;
    uint64_t ids[ENC_TILE_AXES], dims[ENC_TILE_AXES], ranks[ENC_TILE_AXES + 1];
    uint64_t starts[ENC_TILE_AXES], sizes[ENC_TILE_AXES];
    size_t offsets[ENC_TILE_AXES], uncertain[ENC_TILE_UNCERTAIN];
    uint64_t cells;
    int64_t scale;
} EnclosedTileFixture;

typedef struct {
    EnclosedTileRange *units;
    MeshNumberInput *typed;
} EnclosedTileInput;

static size_t enclosed_tile_index(const EnclosedTileFixture *f, size_t axis, size_t point, size_t left,
                                  size_t right)
{
    return f->offsets[axis] + (left * (size_t)f->dims[axis] + point) * (size_t)f->ranks[axis + 1] + right;
}

static EnclosedTileFixture enclosed_tile_fixture(bool train, size_t axes, size_t rank, unsigned width, uint32_t seed)
{
    EnclosedTileFixture f = {.train = train, .axes = axes, .rank = rank, .cells = 1, .scale = INT64_C(1) << width};
    for (size_t i = 0; i <= axes; ++i)
        f.ranks[i] = i && i < axes ? rank : 1;
    for (size_t i = 0; i < axes; ++i) {
        f.ids[i] = 100 + (uint64_t)(i % 2 ? i : 2 * axes - i);
        f.dims[i] = i % 4 == 0 ? 3 : 2;
        f.sizes[i] = i == 0 || i == axes / 2 || i + 1 == axes ? 2 : 1;
        f.starts[i] = i == 0 ? f.dims[i] - f.sizes[i] :
                      (matrix_word(&seed) >> 16) % (f.dims[i] - f.sizes[i] + 1);
        f.cells *= f.dims[i];
        f.offsets[i] = f.stride;
        f.stride += (size_t)f.dims[i] * (train ? (size_t)(f.ranks[i] * f.ranks[i + 1]) : 1);
    }
    f.slots = train ? f.stride : rank * f.stride;
    for (size_t side = 0; side < 2; ++side) {
        const size_t axis = side ? axes - 1 : 0;
        for (size_t j = 0; j < 2; ++j) {
            const size_t term = j ? rank - 1 : 0;
            const size_t coordinate = (size_t)f.starts[axis] + j;
            f.uncertain[2 * side + j] = train ?
                enclosed_tile_index(&f, axis, coordinate, side ? term : 0, side ? 0 : term) :
                term * f.stride + f.offsets[axis] + coordinate;
        }
    }
    return f;
}

/* Boundary coefficients have denominator scale. All interior coefficients are
 * in {-1,0,1}, with one dense TT slice among signed permutations. Each point
 * therefore has at most rank^2 nonzero products and numerator <= rank^2*scale^2. */
static EnclosedTileInput enclosed_tile_input(const EnclosedTileFixture *f, uint32_t seed)
{
    EnclosedTileInput result = {calloc(2 * f->slots, sizeof *result.units),
                                 calloc(2 * f->slots, sizeof *result.typed)};
    if (!result.units || !result.typed)
        exit(2);
    for (size_t component = 0; component < 2; ++component) {
        const size_t base = component * f->slots;
        for (size_t axis = 0; axis < f->axes; ++axis) {
            const bool boundary = axis == 0 || axis + 1 == f->axes;
            const int64_t scale = boundary ? f->scale : 1;
            const size_t lefts = f->train ? (size_t)f->ranks[axis] : f->rank;
            const size_t rights = f->train ? (size_t)f->ranks[axis + 1] : 1;
            for (size_t point = 0; point < f->dims[axis]; ++point) {
                const size_t rotation = (matrix_word(&seed) >> 16) % f->rank;
                for (size_t l = 0; l < lefts; ++l)
                    for (size_t r = 0; r < rights; ++r) {
                        const size_t index = f->train ? enclosed_tile_index(f, axis, point, l, r) :
                                             l * f->stride + f->offsets[axis] + point;
                        const uint32_t word = matrix_word(&seed);
                        int64_t value = word & 128u ? -1 : 1;
                        if (boundary)
                            value *= scale / 4 + (int64_t)((word >> 9) % (uint32_t)(scale / 2));
                        if (f->train && !boundary && axis != f->axes / 2 && r != (l + rotation) % f->rank)
                            value = 0;
                        result.units[base + index] = (EnclosedTileRange){value, value};
                        if (component == 1)
                            for (size_t j = 0; j < ENC_TILE_UNCERTAIN; ++j)
                                if (index == f->uncertain[j])
                                    result.units[base + index].upper += 1 + scale / 16;
                        result.typed[base + index].interval = (MeshInterval){
                            (double)result.units[base + index].lower / (double)scale,
                            (double)result.units[base + index].upper / (double)scale,
                        };
                    }
            }
        }
    }
    return result;
}

static MeshValue *enclosed_tile_import(MeshContext *ctx, const EnclosedTileFixture *f, const MeshNumberInput *typed,
                                      size_t *component_bytes)
{
    MeshValue *components[2] = {NULL, NULL};
    const uint64_t labels[] = {27, UINT64_MAX};
    *component_bytes = 0;
    for (size_t i = 0; i < 2; ++i) {
        const MeshNumberInput *coefficients = typed + i * f->slots;
        const MeshCpInput cp = {MESH_DOMAIN_INTERVAL, f->ids, f->dims, f->axes, f->rank, coefficients, f->slots};
        const MeshTtInput tt = {MESH_DOMAIN_INTERVAL, f->ids, f->dims, f->ranks, f->axes, coefficients, f->slots};
        if (f->train)
            CHECK(mesh_value_import(ctx, "function.tt@1", &tt, sizeof tt, &components[i]));
        else
            CHECK(mesh_value_import(ctx, "function.cp@1", &cp, sizeof cp, &components[i]));
        MeshValueInfo info;
        CHECK(mesh_value_describe(components[i], &info));
        *component_bytes += info.stored_bytes;
    }
    const MeshValue *values[] = {components[0], components[1]};
    const MeshStructuredVectorFieldInput wrapper = {2, labels, values};
    MeshValue *result = NULL;
    CHECK(mesh_value_import(ctx, "field.cp_or_tt@1/vector-input", &wrapper, sizeof wrapper, &result));
    mesh_value_release(components[1]);
    mesh_value_release(components[0]);
    return result;
}

static EnclosedTileRange enclosed_tile_add(EnclosedTileRange a, EnclosedTileRange b)
{
    return (EnclosedTileRange){a.lower + b.lower, a.upper + b.upper};
}

static EnclosedTileRange enclosed_tile_multiply(EnclosedTileRange a, EnclosedTileRange b)
{
    const int64_t products[] = {a.lower * b.lower, a.lower * b.upper, a.upper * b.lower, a.upper * b.upper};
    EnclosedTileRange result = {products[0], products[0]};
    for (size_t i = 1; i < 4; ++i) {
        if (products[i] < result.lower)
            result.lower = products[i];
        if (products[i] > result.upper)
            result.upper = products[i];
    }
    return result;
}

/* Conventional reference propagates exact dyadic intervals forward. */
static EnclosedTileRange enclosed_tile_conventional(const EnclosedTileFixture *f, const EnclosedTileRange *input,
                                                    const uint64_t *point)
{
    if (!f->train) {
        EnclosedTileRange total = {0};
        for (size_t term = 0; term < f->rank; ++term) {
            EnclosedTileRange product = {1, 1};
            for (size_t axis = 0; axis < f->axes; ++axis)
                product = enclosed_tile_multiply(product, input[term * f->stride + f->offsets[axis] + point[axis]]);
            total = enclosed_tile_add(total, product);
        }
        return total;
    }
    EnclosedTileRange row[ENC_TILE_RANK] = {{1, 1}};
    for (size_t axis = 0; axis < f->axes; ++axis) {
        EnclosedTileRange next[ENC_TILE_RANK] = {{0}};
        for (size_t l = 0; l < f->ranks[axis]; ++l)
            for (size_t r = 0; r < f->ranks[axis + 1]; ++r) {
                const EnclosedTileRange coefficient = input[enclosed_tile_index(f, axis, point[axis], l, r)];
                next[r] = enclosed_tile_add(next[r], enclosed_tile_multiply(row[l], coefficient));
            }
        memcpy(row, next, sizeof row);
    }
    return row[0];
}

/* Each entry is a multiaffine polynomial in the independent coefficient
 * intervals. Every extreme is attained at one of the complete corner tables.
 * Use reverse products and reverse matrix-vector contraction on point values. */
static int64_t enclosed_tile_corner(const EnclosedTileFixture *f, const int64_t *coefficients, const uint64_t *point)
{
    if (!f->train) {
        int64_t sum = 0;
        for (size_t t = f->rank; t-- > 0;) {
            int64_t product = 1;
            for (size_t axis = f->axes; axis-- > 0;)
                product *= coefficients[t * f->stride + f->offsets[axis] + point[axis]];
            sum += product;
        }
        return sum;
    }
    int64_t column[ENC_TILE_RANK] = {1};
    for (size_t i = f->axes; i-- > 0;) {
        int64_t previous[ENC_TILE_RANK] = {0};
        const size_t cols = (size_t)f->ranks[i + 1];
        const size_t plane = (size_t)f->dims[i] * cols;
        const int64_t *slice = coefficients + f->offsets[i] + point[i] * cols;
        for (size_t row = 0; row < f->ranks[i]; ++row)
            for (size_t col = 0; col < cols; ++col)
                previous[row] += slice[row * plane + col] * column[col];
        memcpy(column, previous, sizeof column);
    }
    return column[0];
}

static EnclosedTileRange enclosed_tile_hull(const EnclosedTileFixture *f, const int64_t *scenarios,
                                            const uint64_t *point)
{
    const int64_t first = enclosed_tile_corner(f, scenarios, point);
    EnclosedTileRange hull = {first, first};
    for (size_t i = 1; i < ENC_TILE_CORNERS; ++i) {
        const int64_t value = enclosed_tile_corner(f, scenarios + i * f->slots, point);
        if (value < hull.lower)
            hull.lower = value;
        if (value > hull.upper)
            hull.upper = value;
    }
    return hull;
}

static void enclosed_tile_point(const EnclosedTileFixture *f, uint64_t x, bool selected, uint64_t *point)
{
    for (size_t i = f->axes; i-- > 0;) {
        const uint64_t extent = selected ? f->sizes[i] : f->dims[i];
        point[i] = x % extent + (selected ? f->starts[i] : 0);
        x /= extent;
    }
}

static MeshInterval enclosed_tile_encode(EnclosedTileRange range, double denominator)
{
    return (MeshInterval){(double)range.lower / denominator, (double)range.upper / denominator};
}

static double enclosed_tile_dense(const EnclosedTileFixture *f, const int64_t *scenarios, double denominator,
                                  MeshInterval *result)
{
    const double t0 = now();
    EnclosedTileRange *table = malloc((size_t)f->cells * sizeof *table);
    if (!table)
        exit(2);
    uint64_t point[ENC_TILE_AXES];
    for (size_t i = 0; i < (size_t)f->cells; ++i) {
        enclosed_tile_point(f, i, false, point);
        table[i] = enclosed_tile_hull(f, scenarios, point);
    }
    for (size_t i = 0; i < ENC_TILE_POINTS; ++i) {
        enclosed_tile_point(f, i, true, point);
        size_t offset = 0;
        for (size_t j = 0; j < f->axes; ++j)
            offset = offset * (size_t)f->dims[j] + (size_t)point[j];
        result[i] = enclosed_tile_encode(table[offset], denominator);
    }
    free(table);
    return now() - t0;
}

static double enclosed_tile_verify(MeshInterval output, MeshInterval exact, double tolerance, size_t index)
{
    const double width = output.upper - output.lower;
    if (!isfinite(width) || width < 0 || output.lower > exact.lower || output.upper < exact.upper ||
        width > tolerance) {
        fprintf(stderr, "tile[%zu] enclosure [%a,%a], exact [%a,%a], tolerance %a\n",
                index, output.lower, output.upper, exact.lower, exact.upper, tolerance);
        exit(2);
    }
    return width;
}

static void enclosed_tile_decode(MeshContext *ctx, const MeshValue *out, const MeshPolicy *policy,
                                 MeshInterval decoded[ENC_TILE_POINTS])
{
    MeshValueInfo info;
    CHECK(mesh_value_describe(out, &info));
    if (info.domain != MESH_DOMAIN_INTERVAL || info.guarantee != MESH_PRECISION_ENCLOSED ||
        info.logical_axis_count != ENC_TILE_POINTS || strcmp(info.format_id, "vector.number@1"))
        exit(2);
    const MeshValue *input[] = {out};
    for (size_t i = 0; i < ENC_TILE_POINTS; ++i) {
        MeshAxisGroup axis;
        CHECK(mesh_value_axis_group(out, "domain", i, &axis));
        if (axis.id_base != i || axis.count != 1 || axis.arity != 1)
            exit(2);
        const MeshAttr index = {.key = "index", .kind = MESH_ATTR_U64, .as.u64 = i};
        const MeshRequest entry = {"vector.entry", &index, 1};
        MeshValue *scalar = NULL;
        CHECK(mesh_call_specialist(ctx, "mesh.vector.entry.v1", &entry, input, 1, policy, &scalar));
        CHECK(mesh_value_get_interval(ctx, scalar, &decoded[i]));
        mesh_value_release(scalar);
    }
}

static void enclosed_tile_cap(const EnclosedTileFixture *f, const EnclosedTileInput *input, MeshConfig config,
                              const PbOperation *op, MeshPolicy policy, size_t output_bytes)
{
    for (size_t method = 0; method < 3; ++method)
        for (size_t below = 0; below < 2; ++below) {
            config.budget.output_bytes = output_bytes - below;
            MeshContext *ctx = NULL;
            CHECK(mesh_context_create(&config, &ctx));
            size_t ignored;
            MeshValue *field = enclosed_tile_import(ctx, f, input->typed, &ignored);
            const MeshValue *args[] = {field};
            MeshGraph *graph = NULL;
            MeshPlan *plan = NULL;
            MeshApiStatus status = MESH_OK;
            if (method == 2) {
                MeshNodeId source, target;
                CHECK(mesh_graph_create(ctx, &graph));
                CHECK(mesh_graph_input(graph, 0, &source));
                CHECK(mesh_graph_add(graph, &op->request, &source, 1, &target));
                CHECK(mesh_graph_set_outputs(graph, &target, 1));
            }
            const MeshAccounting before = mesh_context_usage(ctx);
            MeshValue *out = field;
            if (method == 2) {
                status = mesh_plan_compile(ctx, graph, args, 1, &policy, &plan);
                if (status == MESH_OK)
                    status = mesh_plan_run(ctx, plan, args, 1, &out, 1);
                mesh_plan_release(plan);
            } else if (method == 1) {
                status = mesh_call(ctx, &op->request, args, 1, &policy, &out);
            } else {
                status = mesh_call_specialist(ctx, op->pin, &op->request, args, 1, &policy, &out);
            }
            const MeshAccounting after = mesh_context_usage(ctx);
            if (below) {
                if (status != MESH_BUDGET || out != field || after.emitted_bytes != before.emitted_bytes ||
                    after.live_bytes != before.live_bytes)
                    exit(2);
            } else {
                if (status != MESH_OK || out == field || after.emitted_bytes - before.emitted_bytes != output_bytes)
                    exit(2);
                mesh_value_release(out);
            }
            mesh_graph_release(graph);
            mesh_value_release(field);
            CHECK(mesh_context_destroy(ctx));
        }
    printf("field_enclosed_cap format=%s passing_bytes=%zu refused_bytes=%zu methods=direct,routed,reuse\n",
           f->train ? "TT" : "CP", output_bytes, output_bytes - 1);
}

static void enclosed_tile_case(bool train, size_t axes, size_t rank, unsigned width, uint32_t seed, bool cap)
{
    double start = now();
    const EnclosedTileFixture f = enclosed_tile_fixture(train, axes, rank, width, seed);
    const EnclosedTileInput input = enclosed_tile_input(&f, seed + UINT32_C(83021));
    const double construction = now() - start;
    const size_t source_bytes = sizeof f + 2 * f.slots * sizeof *input.units;
    const size_t typed_bytes = 2 * f.slots * sizeof *input.typed;
    const size_t corner_bytes = ENC_TILE_CORNERS * f.slots * sizeof(int64_t);
    const size_t selected_bytes = ENC_TILE_POINTS * sizeof(MeshInterval);
    const uint64_t explicit_table_bytes = f.cells * sizeof(EnclosedTileRange);
    const uint64_t explicit_bytes = explicit_table_bytes + source_bytes + typed_bytes + corner_bytes +
                                    2 * selected_bytes + sizeof f.dims;
    const bool dense = explicit_bytes <= PB_CASE_BYTES && f.cells <= ENC_TILE_DENSE_LIMIT;
    const EnclosedTileRange *selected = input.units + f.slots;
    start = now();
    int64_t *scenarios = malloc(corner_bytes);
    if (!scenarios)
        exit(2);
    for (size_t c = 0; c < ENC_TILE_CORNERS; ++c) {
        int64_t *point_coefficients = scenarios + c * f.slots;
        for (size_t i = 0; i < f.slots; ++i)
            point_coefficients[i] = selected[i].lower;
        for (size_t i = 0; i < ENC_TILE_UNCERTAIN; ++i)
            if (c & ((size_t)1 << i))
                point_coefficients[f.uncertain[i]] = selected[f.uncertain[i]].upper;
    }
    const double corner_setup = now() - start;
    const double denominator = (double)(f.scale * f.scale);
    MeshInterval truth[ENC_TILE_POINTS];
    double widest = 0, true_width = 0, largest = 0;
    start = now();
    for (size_t i = 0; i < ENC_TILE_POINTS; ++i) {
        uint64_t point[ENC_TILE_AXES];
        enclosed_tile_point(&f, i, true, point);
        truth[i] = enclosed_tile_encode(enclosed_tile_hull(&f, scenarios, point), denominator);
    }
    const double oracle = now() - start;
    for (size_t i = 0; i < ENC_TILE_POINTS; ++i) {
        uint64_t point[ENC_TILE_AXES];
        enclosed_tile_point(&f, i, true, point);
        const MeshInterval reference = enclosed_tile_encode(enclosed_tile_conventional(&f, selected, point), denominator);
        widest = fmax(widest, reference.upper - reference.lower);
        true_width = fmax(true_width, truth[i].upper - truth[i].lower);
        largest = fmax(largest, fmax(fabs(reference.lower), fabs(reference.upper)));
    }
    if (true_width <= 0)
        exit(2);
    MeshPolicy policy = pb_policy(MESH_DOMAIN_INTERVAL);
    policy.allow_dense = true;
    policy.compact_only = false;
    policy.use_abs_tolerance = true;
    /* Reserve an arithmetic rounding margin for the same enclosure requirement
     * on the conventional exact-dyadic and production binary64 paths. */
    policy.abs_tolerance = widest + 512 * DBL_EPSILON * (1 + largest) * (double)(axes + rank);
    double conventional[REPS], explicit_times[REPS];
    for (size_t rep = 0; rep < REPS; ++rep) {
        MeshInterval result[ENC_TILE_POINTS];
        start = now();
        for (size_t i = 0; i < ENC_TILE_POINTS; ++i) {
            uint64_t point[ENC_TILE_AXES];
            enclosed_tile_point(&f, i, true, point);
            result[i] = enclosed_tile_encode(enclosed_tile_conventional(&f, selected, point), denominator);
        }
        conventional[rep] = now() - start;
        for (size_t i = 0; i < ENC_TILE_POINTS; ++i)
            enclosed_tile_verify(result[i], truth[i], policy.abs_tolerance, i);
        if (dense) {
            MeshInterval reference[ENC_TILE_POINTS];
            explicit_times[rep] = enclosed_tile_dense(&f, scenarios, denominator, reference);
            for (size_t i = 0; i < ENC_TILE_POINTS; ++i) {
                if (reference[i].lower != truth[i].lower || reference[i].upper != truth[i].upper)
                    exit(2);
                enclosed_tile_verify(reference[i], truth[i], policy.abs_tolerance, i);
            }
        }
    }
    free(scenarios);

    MeshConfig config = pb_config(source_bytes, typed_bytes + 2 * selected_bytes);
    config.budget.work_units = UINT32_C(2000000000);
    config.budget.output_bytes = 512 * 1024;
    const MeshAttr attributes[] = {
        {.key = "component", .kind = MESH_ATTR_U64, .as.u64 = UINT64_MAX},
        {.key = "starts", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {f.starts, axes}},
        {.key = "sizes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {f.sizes, axes}},
    };
    const PbOperation operation = {
        .request = {"field.materialize_tile", attributes, 3},
        .pin = "S49.field.component.tile.v1", .inputs = 1, .leading_inputs = 1,
    };
    MeshContext *ctx = NULL;
    CHECK(mesh_context_create(&config, &ctx));
    start = now();
    size_t component_bytes;
    MeshValue *field = enclosed_tile_import(ctx, &f, input.typed, &component_bytes);
    const double imported = now() - start;
    const MeshValue *args[] = {field};
    PbPlan plan = pb_compile(ctx, &operation, args, &policy);
    PbTimings timings = {0};
    size_t tile_bytes = 0;
    size_t decode_work[3] = {0};
    double actual_width = 0;
    size_t peak = 0;
    for (size_t method = 0; method < 3; ++method) {
        for (size_t i = 0; i < REPS; ++i) {
            const MeshAccounting before = mesh_context_usage(ctx);
            start = now();
            MeshValue *out = pb_run(ctx, &operation, args, &policy, &plan, method);
            timings.calls[method][i] = now() - start;
            const MeshAccounting operation_usage = mesh_context_usage(ctx);
            if (!method && !i)
                tile_bytes = operation_usage.emitted_bytes - before.emitted_bytes;
            if (!tile_bytes || operation_usage.emitted_bytes - before.emitted_bytes != tile_bytes)
                exit(2);
            MeshInterval decoded[ENC_TILE_POINTS];
            start = now();
            enclosed_tile_decode(ctx, out, &policy, decoded);
            timings.decode[method][i] = now() - start;
            const MeshAccounting after = mesh_context_usage(ctx);
            for (size_t j = 0; j < ENC_TILE_POINTS; ++j)
                actual_width = fmax(actual_width, enclosed_tile_verify(decoded[j], truth[j], policy.abs_tolerance, j));
            if (after.emitted_bytes - operation_usage.emitted_bytes != selected_bytes)
                exit(2);
            if (!i) {
                timings.work[method] = operation_usage.charged_work - before.charged_work;
                timings.emitted[method] = after.emitted_bytes - before.emitted_bytes;
                decode_work[method] = after.charged_work - operation_usage.charged_work;
            }
            if (after.peak_bytes > peak)
                peak = after.peak_bytes;
            mesh_value_release(out);
        }
    }
    printf("field_enclosed_tile format=%s domain=INTERVAL operation=labelled_tile axes=%zu rank=%zu width=%u seed=%u"
           " logical_cells=%" PRIu64 " selected_cells=%d uncertain_coefficients=%d corner_count=%d component=%" PRIu64
           " tolerance=%a oracle_max_width=%a observed_max_width=%a cap_bytes=%d work_cap=%zu input_bytes=%zu"
           " mesh_peak_bytes=%zu explicit_table_bytes=%" PRIu64 " explicit_peak_bytes=%" PRIu64
           " component_stored_bytes=%zu wrapper_stored_bytes=%zu decoded_kind=vector.number interval_pairs=%d"
           " output_bytes=%zu decode_bytes=%zu construction_us=%.3f import_us=%.3f"
           " oracle_setup_us=%.3f selected_oracle_us=%.3f plan_us=%.3f plan_work=%zu"
           " work=%zu/%zu/%zu decode_work=%zu/%zu/%zu",
           train ? "TT" : "CP", axes, rank, width, seed, f.cells, ENC_TILE_POINTS, ENC_TILE_UNCERTAIN, ENC_TILE_CORNERS,
           UINT64_MAX, policy.abs_tolerance, true_width, actual_width, PB_CASE_BYTES, config.budget.work_units,
           source_bytes + typed_bytes,
           peak + source_bytes + typed_bytes + 2 * selected_bytes, explicit_table_bytes, explicit_bytes,
           component_bytes, plan.stored, ENC_TILE_POINTS, tile_bytes, selected_bytes, construction * 1e6,
           imported * 1e6, corner_setup * 1e6, oracle * 1e6,
           plan.elapsed * 1e6, plan.work, timings.work[0], timings.work[1], timings.work[2],
           decode_work[0], decode_work[1], decode_work[2]);
    report("conventional", conventional);
    if (dense)
        report("explicit", explicit_times);
    else
        printf(" explicit=%s", explicit_bytes > PB_CASE_BYTES ? "refused_by_byte_cap" : "refused_by_cell_cap");
    pb_report_calls(&timings);
    mesh_plan_release(plan.plan);
    mesh_graph_release(plan.graph);
    mesh_value_release(field);
    CHECK(mesh_context_destroy(ctx));
    if (cap)
        enclosed_tile_cap(&f, &input, config, &operation, policy, tile_bytes);
    free(input.typed);
    free(input.units);
}

static void benchmark_enclosed_extraction(void)
{
    const size_t axes[] = {4, 8, 12, 20, 32};
    const unsigned widths[] = {3, 8, 13, 17};
    for (uint32_t seed = 1; seed <= 3; ++seed)
        for (unsigned train = 0; train < 2; ++train) {
            for (size_t i = 0; i < sizeof axes / sizeof *axes; ++i)
                enclosed_tile_case(train != 0, axes[i], 2, 8, seed, seed == 1 && axes[i] == 4);
            for (size_t rank = 1; rank <= ENC_TILE_RANK; rank *= 2)
                for (size_t i = 0; i < sizeof widths / sizeof *widths; ++i)
                    if (rank != 2 || widths[i] != 8)
                        enclosed_tile_case(train != 0, 8, rank, widths[i], seed, false);
        }
}

#endif
