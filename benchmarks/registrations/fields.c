/* Signed, rectangular CP and TT fields and labelled component lookup. */
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <mesh/mesh.h>
#include <mesh/formats/structured_fields.h>
#include <mesh/formats/tensor.h>
#include "harness/timing.h"

enum { D = 3, MAX_RANK = 4, MAX_POINTS = 192, MAX_COMPONENTS = 128 };
typedef enum { SAMPLE, TILE, SLICE, PROJECT, PROJECTED_TILE, WRAP, SELECT } Operation;
typedef enum { CP, TT } Form;

typedef struct {
    const char *pin;
    Operation operation;
    Form form;
    bool component;
} Route;

#define FIELD(name, op, form, component) {"S49.field." name ".v1", op, form, component}
static const Route routes[] = {
    FIELD("cp.sample_points", SAMPLE, CP, false),
    FIELD("cp.tile", TILE, CP, false),
    FIELD("cp.slice", SLICE, CP, false),
    FIELD("cp.project", PROJECT, CP, false),
    FIELD("cp.projected_tile", PROJECTED_TILE, CP, false),
    FIELD("tt.sample", SAMPLE, TT, false),
    FIELD("tt.tile", TILE, TT, false),
    FIELD("tt.slice", SLICE, TT, false),
    FIELD("tt.project", PROJECT, TT, false),
    FIELD("tt.projected_tile", PROJECTED_TILE, TT, false),
    FIELD("component.sample", SAMPLE, TT, true),
    FIELD("component.tile", TILE, CP, true),
    FIELD("component.slice.cp", SLICE, CP, true),
    FIELD("component.slice.tt", SLICE, TT, true),
    FIELD("component.project.cp", PROJECT, CP, true),
    FIELD("component.project.tt", PROJECT, TT, true),
    FIELD("component.projected_tile", PROJECTED_TILE, TT, true),
    FIELD("from_cp", WRAP, CP, false),
    FIELD("from_tt", WRAP, TT, false),
    FIELD("to_cp", SELECT, CP, true),
    FIELD("to_tt", SELECT, TT, true),
};
#undef FIELD

static const char *const operations[] = {
    "field.sample_points", "field.materialize_tile", "field.slice", "field.project",
    "field.materialize_projected_tile", "convert.field", "convert.function"
};
static const char *const formats[] = {"function.cp@1", "function.tt@1"};
static const uint64_t ids[D] = {71, 13, 42};

typedef struct {
    const char *name;
    size_t width, rank, points, components, removed;
} Scale;

static const Scale scales[] = {
    {"small", 5, 2, 12, 8, 1},
    {"medium", 10, 3, 48, 32, 0},
    {"large", 19, 4, 192, 128, 1},
};

typedef struct {
    uint64_t shape[D], ranks[D + 1];
    size_t cp_offsets[D + 1], tt_offsets[D + 1];
    int64_t *factors[2], *dense[2];
    size_t cells, rank;
    MeshValue *values[2], *wrapped[2];
    uint64_t labels[MAX_COMPONENTS];
    const MeshValue *components[2][MAX_COMPONENTS];
} Fixture;

typedef struct {
    size_t n, count, removed, fixed, point_count;
    size_t kept[D];
    uint64_t starts[D], sizes[D], points[MAX_POINTS * D];
} Query;

typedef struct {
    uint64_t label;
    const MeshValue *value;
} LabelledValue;

static void require(bool condition, const char *message)
{
    if (!condition) {
        fprintf(stderr, "fields: %s\n", message);
        exit(1);
    }
}

static void ok(MeshContext *ctx, MeshApiStatus status, const char *action)
{
    if (status != MESH_OK) {
        fprintf(stderr, "fields: %s: %s (%s)\n", action, mesh_status_string(status),
                mesh_context_diagnostic(ctx).message);
        exit(1);
    }
}

static void *allocate(size_t count, size_t size)
{
    void *value = calloc(count, size);
    require(value != NULL, "allocation failed");
    return value;
}

static size_t flatten(const Fixture *f, const uint64_t point[D])
{
    return (point[0] * f->shape[1] + point[1]) * f->shape[2] + point[2];
}

static void unflatten(const uint64_t shape[D], size_t index, uint64_t point[D])
{
    for (size_t axis = D; axis-- > 0;) {
        point[axis] = index % shape[axis];
        index /= shape[axis];
    }
}

/* Build the oracle by expanding a CP outer product or enumerating every TT
 * bond path over the complete field. Neither path uses Mesh operations. */
static void build_dense(Fixture *f)
{
    const size_t r = f->rank, stride = f->cp_offsets[D];
    const int64_t *cp = f->factors[CP], *tt = f->factors[TT];
    for (size_t a = 0; a < r; ++a) {
        const int64_t *term = cp + a * stride;
        for (size_t x = 0; x < f->shape[0]; ++x)
            for (size_t y = 0; y < f->shape[1]; ++y) {
                const int64_t xy = term[x] * term[f->cp_offsets[1] + y];
                for (size_t z = 0; z < f->shape[2]; ++z) {
                    const uint64_t point[] = {x, y, z};
                    f->dense[CP][flatten(f, point)] += xy * term[f->cp_offsets[2] + z];
                }
            }
    }
    for (size_t cell = 0; cell < f->cells; ++cell) {
        uint64_t point[D];
        unflatten(f->shape, cell, point);
        for (size_t a = 0; a < r; ++a)
            for (size_t b = 0; b < r; ++b)
                f->dense[TT][cell] += tt[point[0] * r + a] *
                    tt[f->tt_offsets[1] + (a * f->shape[1] + point[1]) * r + b] *
                    tt[f->tt_offsets[2] + b * f->shape[2] + point[2]];
    }
}

static void fixture_init(MeshContext *ctx, Fixture *f, const Scale *scale)
{
    const size_t w = scale->width, r = scale->rank;
    *f = (Fixture){.shape = {w + 2, w + 3, w}, .ranks = {1, r, r, 1},
                   .cells = (w + 2) * (w + 3) * w, .rank = r};
    for (size_t i = 0; i < D; ++i) {
        f->cp_offsets[i + 1] = f->cp_offsets[i] + f->shape[i];
        f->tt_offsets[i + 1] = f->tt_offsets[i] + f->ranks[i] * f->shape[i] * f->ranks[i + 1];
    }
    const size_t counts[] = {r * f->cp_offsets[D], f->tt_offsets[D]};
    uint32_t state = 231347u;
    for (size_t k = 0; k < 2; ++k) {
        f->factors[k] = allocate(counts[k], sizeof(int64_t));
        f->dense[k] = allocate(f->cells, sizeof(int64_t));
        for (size_t i = 0; i < counts[k]; ++i) {
            state = 1664525u * state + 1013904223u;
            f->factors[k][i] = (int64_t)((state >> 16) % 11) - 5;
        }
    }
    build_dense(f);
    for (size_t i = 0; i < scale->components; ++i) f->labels[i] = 9917 - 13 * i;
    /* Decoys share storage. Changing a boundary core for the selected component
     * makes a wrong selection observable even when both handles have equal shape. */
    for (size_t k = 0; k < 2; ++k) {
        const MeshCpI64Input cp = {ids, f->shape, D, r, f->factors[k], counts[k]};
        const MeshTtI64Input tt = {ids, f->shape, f->ranks, D, f->factors[k], counts[k]};
        const void *data = k == CP ? (const void *)&cp : (const void *)&tt;
        const size_t bytes = k == CP ? sizeof cp : sizeof tt;
        MeshValue *decoy = NULL;
        ok(ctx, mesh_value_import(ctx, formats[k], data, bytes, &f->values[k]), "import selected field");
        for (size_t i = 0; i < f->shape[0] * (k == TT ? r : 1); ++i) f->factors[k][i] += 3;
        ok(ctx, mesh_value_import(ctx, formats[k], data, bytes, &decoy), "import decoy field");
        for (size_t i = 0; i < f->shape[0] * (k == TT ? r : 1); ++i) f->factors[k][i] -= 3;
        for (size_t i = 0; i + 1 < scale->components; ++i) f->components[k][i] = decoy;
        f->components[k][scale->components - 1] = f->values[k];
        const MeshStructuredVectorFieldInput vector = {scale->components, f->labels, f->components[k]};
        ok(ctx, mesh_value_import(ctx, "field.cp_or_tt@1/vector-input", &vector, sizeof vector, &f->wrapped[k]),
           "import labelled components");
        mesh_value_release(decoy);
    }
}

static void query_init(const Fixture *f, const Scale *scale, Operation op, Query *q)
{
    const bool cropped = op == TILE || op == PROJECTED_TILE;
    const bool remove = op == SLICE || op == PROJECT || op == PROJECTED_TILE;
    *q = (Query){.count = 1, .removed = scale->removed,
                 .fixed = f->shape[scale->removed] / 2, .point_count = scale->points};
    for (size_t axis = 0; axis < D; ++axis) {
        if (remove && axis == q->removed) continue;
        q->kept[q->n] = axis;
        q->starts[q->n] = cropped ? 1 + (axis & 1) : 0;
        q->sizes[q->n] = cropped ? 1 + f->shape[axis] / 3 : f->shape[axis];
        q->count *= q->sizes[q->n++];
    }
    if (op == SAMPLE) {
        q->count = q->point_count;
        for (size_t i = 0; i < q->count; ++i)
            unflatten(f->shape, (i * 73 + 17) % f->cells, q->points + i * D);
    }
}

static void query_point(const Query *q, Operation op, size_t row, uint64_t point[D])
{
    if (op == SAMPLE) {
        memcpy(point, q->points + row * D, D * sizeof *point);
        return;
    }
    point[q->removed] = q->fixed;
    for (size_t i = q->n; i-- > 0;) {
        point[q->kept[i]] = q->starts[i] + row % q->sizes[i];
        row /= q->sizes[i];
    }
}

/* Conventional selected-point loops. Absorb the middle TT core with a
 * matrix-vector contraction before taking the final dot product. */
static int64_t point_value(const Fixture *f, Form form, const uint64_t point[D])
{
    const int64_t *data = f->factors[form];
    const size_t r = f->rank;
    int64_t result = 0;
    if (form == CP) {
        for (size_t term = 0; term < r; ++term) {
            int64_t product = 1;
            for (size_t axis = 0; axis < D; ++axis)
                product *= data[term * f->cp_offsets[D] + f->cp_offsets[axis] + point[axis]];
            result += product;
        }
    } else {
        int64_t partial[MAX_RANK] = {0};
        const int64_t *first = data + point[0] * r;
        const int64_t *middle = data + f->tt_offsets[1];
        const int64_t *last = data + f->tt_offsets[2];
        for (size_t a = 0; a < r; ++a)
            for (size_t b = 0; b < r; ++b)
                partial[b] += first[a] * middle[(a * f->shape[1] + point[1]) * r + b];
        for (size_t b = 0; b < r; ++b) result += partial[b] * last[b * f->shape[2] + point[2]];
    }
    return result;
}

static bool sums_axis(Operation operation)
{
    return operation == PROJECT || operation == PROJECTED_TILE;
}

static void values(const Fixture *f, const Query *q, const Route *route, int64_t *out, bool oracle)
{
    for (size_t row = 0; row < q->count; ++row) {
        uint64_t point[D];
        query_point(q, route->operation, row, point);
        const size_t length = sums_axis(route->operation) ? f->shape[q->removed] : 1;
        out[row] = 0;
        for (size_t i = 0; i < length; ++i) {
            if (sums_axis(route->operation)) point[q->removed] = i;
            out[row] += oracle ? f->dense[route->form][flatten(f, point)] : point_value(f, route->form, point);
        }
    }
}

static LabelledValue conventional_label(const LabelledValue *components, size_t count,
                                        const MeshValue *value, uint64_t label, Operation op)
{
    if (op == WRAP) {
        LabelledValue *wrapper = allocate(1, sizeof *wrapper);
        *wrapper = (LabelledValue){label, value};
        BENCH_KEEP(*wrapper);
        const LabelledValue result = *wrapper;
        free(wrapper);
        return result;
    }
    for (size_t i = 0; i < count; ++i)
        if (components[i].label == label) return components[i];
    return (LabelledValue){0};
}

static void reference(const Route *route, const Fixture *f, const Scale *s, const Query *q,
                      int64_t *expected)
{
    const bool conversion = route->operation == WRAP || route->operation == SELECT;
    const bool compact = route->operation == SLICE || route->operation == PROJECT;
    const char *axis = "tile_extents";
    const char *method = route->form == CP ? "cp_point_products_i64" : "tt_matvec_i64";
    const char *scope = "explicit_query_entries";
    if (route->operation == SAMPLE) axis = "sample_points";
    if (sums_axis(route->operation)) axis = "summed_axis_extent";
    if (route->operation == SLICE) axis = "retained_grid_cells";
    if (compact) scope = "dense_equivalent_grid";
    if (route->operation == WRAP) {
        axis = "source_coefficients";
        method = "owned_label_descriptor";
        scope = "constant_size_wrapper";
    }
    if (route->operation == SELECT) {
        axis = "component_count";
        method = "linear_label_lookup";
        scope = "select_existing_component";
    }

    LabelledValue labels[MAX_COMPONENTS], selected = {0};
    for (size_t i = 0; i < s->components; ++i)
        labels[i] = (LabelledValue){f->labels[i], f->components[route->form][i]};
    const uint64_t target = f->labels[s->components - 1];
    int64_t *actual = conversion ? NULL : allocate(q->count, sizeof *actual);
    if (!conversion) values(f, q, route, expected, true);
    size_t batch = 1;
    uint64_t elapsed[BENCH_TIMING_REPS];
    BenchWindow windows[BENCH_TIMING_REPS];
    for (int rep = -1; rep < BENCH_TIMING_REPS;) {
        const uint64_t start = bench_time_ns();
        for (size_t i = 0; i < batch; ++i) {
            if (conversion) {
                selected = conventional_label(labels, s->components, f->values[route->form], target, route->operation);
                BENCH_KEEP(selected);
            } else {
                values(f, q, route, actual, false);
                BENCH_KEEP(*actual);
            }
        }
        const uint64_t end = bench_time_ns();
        const uint64_t duration = end - start;
        if (conversion)
            require(selected.label == target && selected.value == f->values[route->form],
                    "reference selected the wrong label");
        else
            require(!memcmp(expected, actual, q->count * sizeof *actual), "reference disagrees with dense oracle");
        if (rep < 0) {
            const size_t next = bench_timing_batch(batch, duration);
            if (next != batch) {
                batch = next;
                continue;
            }
        } else {
            elapsed[rep] = duration;
            windows[rep] = (BenchWindow){start, end};
        }
        ++rep;
    }
    const size_t coefficients = route->form == CP ? f->rank * f->cp_offsets[D] : f->tt_offsets[D];
    const size_t extent = route->operation == SELECT ? s->components : route->operation == WRAP ?
        coefficients : sums_axis(route->operation) ? f->shape[q->removed] : q->count;
    grid_timing_windows(route->pin, windows);
    const size_t bytes = conversion ? sizeof selected : q->count * sizeof *actual +
        D * sizeof(uint64_t) + (route->form == CP ? 0 : f->rank * sizeof(int64_t));
    GRID_CAPACITY(route->pin, s->name, bytes, {
        if (conversion) {
            selected = conventional_label(labels, s->components, f->values[route->form], target, route->operation);
            BENCH_KEEP(selected);
        } else {
            values(f, q, route, actual, false);
            BENCH_KEEP(*actual);
        }
    });
    free(actual);
    printf("mesh_reference {\"pin\":\"%s\",\"scale\":\"%s\",\"axis\":\"%s\",\"method\":\"%s\",\"scope\":\"%s\""
           ",\"shape\":[%" PRIu64 ",%" PRIu64 ",%" PRIu64 "],\"rank\":%zu,\"axis_label\":%" PRIu64
           ",\"axis_extent\":%" PRIu64 ",\"component_count\":%zu,\"tile_starts\":[%" PRIu64 ",%" PRIu64 ",%" PRIu64
           "],\"tile_extents\":[%" PRIu64 ",%" PRIu64 ",%" PRIu64 "],\"query_entries\":%zu"
           ",\"coefficients\":%zu,\"size\":%zu,\"reference_bytes\":%zu,\"elapsed_ns\":[",
           route->pin, s->name, axis, method, scope, f->shape[0], f->shape[1], f->shape[2], f->rank,
           ids[q->removed], f->shape[q->removed], route->operation == WRAP ? 1 : s->components,
           q->starts[0], q->starts[1], q->starts[2], q->sizes[0], q->sizes[1], q->sizes[2],
           conversion ? 1 : q->count,
           coefficients, extent, bytes);
    for (size_t i = 0; i < BENCH_TIMING_REPS; ++i) printf("%s%" PRIu64, i ? "," : "", elapsed[i]);
    printf("],\"iterations\":[");
    for (size_t i = 0; i < BENCH_TIMING_REPS; ++i) printf("%s%zu", i ? "," : "", batch);
    puts("]}");
}

static void check_format(MeshContext *ctx, const MeshValue *value, const char *format)
{
    MeshValueInfo info;
    ok(ctx, mesh_value_describe(value, &info), "describe result");
    require(info.domain == MESH_DOMAIN_Z && info.guarantee == MESH_PRECISION_EXACT &&
            !strcmp(info.format_id, format), "unexpected result format or precision");
}

static MeshApiStatus check_call(MeshContext *ctx, const char *pin, const MeshRequest *request,
                                const MeshValue *const *inputs, MeshValue **out)
{
    return grid_support_value(ctx, pin, request, inputs, 1, NULL, out);
}

static void check_function(MeshContext *ctx, const MeshValue *value, const Fixture *f,
                           const Query *q, Form form, const int64_t *expected)
{
    const MeshValue *inputs[] = {value};
    uint64_t coordinates[D];
    const MeshAttr at = {"indices", MESH_ATTR_U64_LIST, {.u64_list = {coordinates, q->n}}};
    const MeshRequest evaluate = {"function.evaluate", &at, 1};
    check_format(ctx, value, formats[form]);
    for (size_t i = 0; i < q->n; ++i) {
        MeshAxisGroup group = {0};
        ok(ctx, mesh_value_axis_group(value, "domain", i, &group), "inspect result axis");
        require(group.id_base == ids[q->kept[i]] && group.arity == f->shape[q->kept[i]] &&
                group.count == 1, "incorrect result axis");
    }
    const size_t checks = expected ? q->count : 7;
    for (size_t i = 0; i < checks; ++i) {
        int64_t want;
        if (expected) {
            uint64_t point[D];
            query_point(q, SLICE, i, point);
            for (size_t axis = 0; axis < q->n; ++axis) coordinates[axis] = point[q->kept[axis]];
            want = expected[i];
        } else {
            const size_t cell = i * (f->cells - 1) / (checks - 1);
            unflatten(f->shape, cell, coordinates);
            want = f->dense[form][cell];
        }
        MeshValue *scalar = NULL;
        int64_t actual;
        const char *pin = form == CP ? "S15.cp.evaluate.v1" : "S18.tt.evaluate.v1";
        ok(ctx, check_call(ctx, pin, &evaluate, inputs, &scalar), "evaluate checked function");
        ok(ctx, mesh_value_get_i64(ctx, scalar, &actual), "read evaluated scalar");
        require(actual == want, "checked function disagrees with dense oracle");
        mesh_value_release(scalar);
    }
}

static void run_case(MeshContext *ctx, const Fixture *f, const Scale *s, const Route *route)
{
    Query q;
    Operation op = route->operation;
    query_init(f, s, op, &q);
    int64_t *expected = allocate(q.count, sizeof *expected);
    const MeshAttr component = {"component", MESH_ATTR_U64, {.u64 = f->labels[s->components - 1]}};
    const uint64_t fixed = q.fixed;
    MeshAttr attrs[4];
    size_t n = 0;
    if (op == SAMPLE) {
        attrs[n++] = (MeshAttr){"points", MESH_ATTR_U64_LIST, {.u64_list = {q.points, q.count * D}}};
        attrs[n++] = (MeshAttr){"count", MESH_ATTR_U64, {.u64 = q.count}};
    }
    if (op == SLICE || sums_axis(op))
        attrs[n++] = (MeshAttr){"axes", MESH_ATTR_U64_LIST, {.u64_list = {ids + q.removed, 1}}};
    if (op == SLICE)
        attrs[n++] = (MeshAttr){"indices", MESH_ATTR_U64_LIST, {.u64_list = {&fixed, 1}}};
    if (op == TILE || op == PROJECTED_TILE) {
        attrs[n++] = (MeshAttr){"starts", MESH_ATTR_U64_LIST, {.u64_list = {q.starts, q.n}}};
        attrs[n++] = (MeshAttr){"sizes", MESH_ATTR_U64_LIST, {.u64_list = {q.sizes, q.n}}};
    }
    if (route->component || op == WRAP) attrs[n++] = component;
    const MeshRequest request = {operations[op], attrs, n};
    const MeshValue *in[] = {route->component ? f->wrapped[route->form] : f->values[route->form]};
    MeshValue *out = NULL;
    reference(route, f, s, &q, expected);
#ifdef MESH_BENCH_PROBE
    mesh_bench_variant(s->name);
#endif
    ok(ctx, mesh_call_specialist(ctx, route->pin, &request, in, 1, NULL, &out), route->pin);

    if (op == WRAP || op == SELECT) {
        MeshValue *selected = out;
        if (op == WRAP) {
            check_format(ctx, out, "field.cp_or_tt@1");
            const MeshRequest unwrap = {"convert.function", &component, 1};
            const MeshValue *wrapper[] = {out};
            const char *pin = route->form == CP ? "S49.field.to_cp.v1" : "S49.field.to_tt.v1";
            ok(ctx, check_call(ctx, pin, &unwrap, wrapper, &selected), "unwrap checked component");
        }
        require(selected == f->values[route->form], "conversion did not retain the selected function");
        check_function(ctx, selected, f, &q, route->form, NULL);
        if (op == WRAP) mesh_value_release(selected);
    } else if (op == PROJECT || op == SLICE) {
        check_function(ctx, out, f, &q, route->form, expected);
    } else {
        MeshBlob blob = {0};
        check_format(ctx, out, "vector.number@1");
        ok(ctx, mesh_value_export(ctx, out, "array/row-major-i64", NULL, 0, &blob), "export result vector");
        require(blob.size == q.count * sizeof *expected &&
                !memcmp(blob.data, expected, blob.size), "result vector disagrees with dense oracle");
        mesh_blob_release(ctx, &blob);
    }
    mesh_value_release(out);
    free(expected);
}

int main(void)
{
    for (size_t i = 0; i < sizeof scales / sizeof *scales; ++i) {
        if (!grid_selected_scale(scales[i].name)) continue;
        grid_variant(scales[i].name);
        Fixture fixture;
        MeshContext *ctx = NULL;
        MeshConfig config = mesh_config_default();
        config.budget.work_units = SIZE_MAX;
        require(mesh_context_create(&config, &ctx) == MESH_OK, "create Mesh context");
        fixture_init(ctx, &fixture, scales + i);
        for (size_t j = 0; j < sizeof routes / sizeof *routes; ++j)
            if (grid_selected_pin(routes[j].pin))
                run_case(ctx, &fixture, scales + i, routes + j);
        for (size_t k = 0; k < 2; ++k) {
            mesh_value_release(fixture.wrapped[k]);
            mesh_value_release(fixture.values[k]);
            free(fixture.dense[k]);
            free(fixture.factors[k]);
        }
        ok(ctx, mesh_context_destroy(ctx), "destroy Mesh context");
    }
    return 0;
}
