/* Exhaustive finite-domain references for Boolean maps, constraints and products. */
#include <mesh/formats/discrete.h>
#include <mesh/formats/legacy.h>
#include "dsc_grid.h"

typedef enum {
    UNARY_COMPOSE, UNARY_EVAL, UNARY_PREIMAGE, UNARY_IMAGE, UNARY_AFFINE,
    AFFINE_EVAL, AFFINE_COMPOSE, AFFINE_IMAGE, AFFINE_PREIMAGE,
    CONSTRAINT_INTERSECT, CONSTRAINT_COUNT, CONSTRAINT_WITNESS, CONSTRAINT_PROJECT,
    CONTROL_FUSED, CONTROL_CONSTRAINTS, CONTROL_BRIDGE, CONTROL_EVAL, CONTROL_COMPARE, CONTROL_COMPOSE,
    PRODUCT_INDICATOR, PRODUCT_INTERSECT, PRODUCT_CONTAINS, PRODUCT_COUNT, PRODUCT_MAP,
} MapOp;

#define ROUTE(pin, op, method, scope) {pin ".v1", op, method, scope}
static const DscRoute routes[] = {
    [UNARY_COMPOSE] = ROUTE("S09.unary.compose", "map.compose", "dense_table_composition", "all output points"),
    [UNARY_EVAL] = ROUTE("S09.unary.evaluate", "map.evaluate", "coordinate_table_lookup", "one output point"),
    [UNARY_PREIMAGE] = ROUTE("S09.unary.preimage_count", "map.preimage_count", "exhaustive_preimage_count", "target preimage size"),
    [UNARY_IMAGE] = ROUTE("S09.unary.image_count", "map.image_count", "bitmap_image_count", "distinct output count"),
    [UNARY_AFFINE] = ROUTE("B03.unary.affine", "convert.affine", "dense_coordinate_lookup", "all output points"),
    [AFFINE_EVAL] = ROUTE("S10.affine.evaluate", "map.evaluate", "parity_dot_rows", "one output point"),
    [AFFINE_COMPOSE] = ROUTE("S10.affine.compose", "map.compose", "enumerated_matrix_vector_composition", "all output points"),
    [AFFINE_IMAGE] = ROUTE("S10.affine.image_count", "map.image_count", "bitmap_image_count", "distinct output count"),
    [AFFINE_PREIMAGE] = ROUTE("S10.affine.preimage_count", "map.preimage_count", "exhaustive_preimage_count", "target preimage size"),
    [CONSTRAINT_INTERSECT] = ROUTE("S11.constraints.intersect", "constraints.intersect", "parity_system_enumeration", "all feasible points"),
    [CONSTRAINT_COUNT] = ROUTE("S11.constraints.count", "constraints.count", "parity_system_enumeration", "number of feasible points"),
    [CONSTRAINT_WITNESS] = ROUTE("S11.constraints.witness", "constraints.witness", "parity_system_search", "one feasible point"),
    [CONSTRAINT_PROJECT] = ROUTE("S11.constraints.project", "constraints.project", "existential_projection_bitmap", "all feasible retained coordinates"),
    [CONTROL_FUSED] = ROUTE("F04.control.compare_composed", "map.compare_composed", "enumerated_composition_agreement", "counts and witness"),
    [CONTROL_CONSTRAINTS] = ROUTE("S12.control.count_constraints", "map.count_constraints", "enumerated_constrained_image_count", "number of feasible input-output pairs"),
    [CONTROL_BRIDGE] = ROUTE("B02.legacy.control", "convert.control_xor", "enumerated_parity_class_xor", "all output points"),
    [CONTROL_EVAL] = ROUTE("S12.control.evaluate", "map.evaluate", "parity_class_xor", "one output point"),
    [CONTROL_COMPARE] = ROUTE("S12.control.compare", "map.compare", "enumerated_map_agreement", "counts and witness"),
    [CONTROL_COMPOSE] = ROUTE("S12.control.compose", "map.compose", "enumerated_control_map_composition", "all output points"),
    [PRODUCT_INDICATOR] = ROUTE("B04.product.indicator", "convert.indicator", "cartesian_word_enumeration", "indicator values on the complete domain"),
    [PRODUCT_INTERSECT] = ROUTE("S13.product.intersect", "set.intersect", "pointwise_intersection", "all common points"),
    [PRODUCT_CONTAINS] = ROUTE("S13.product.contains", "set.contains", "axis_membership_scan", "membership at one point"),
    [PRODUCT_COUNT] = ROUTE("S13.product.count", "set.count", "cartesian_word_enumeration", "number of member points"),
    [PRODUCT_MAP] = ROUTE("S13.product.map", "set.map_coordinatewise", "dense_image_marking", "all image points"),
};
#undef ROUTE

enum { MAX_AXES = 8, CONTROL_CLASSES = 4, ARITY = 3 };

typedef struct {
    size_t n, retained, states, query;
    uint64_t ids[MAX_AXES], equations[2][MAX_AXES], query_words[MAX_AXES];
    uint8_t unary[2][MAX_AXES];
    uint64_t matrix[2][MAX_AXES], bias[2], constraint[2][MAX_AXES], rhs[2];
    uint64_t control[2], masks[3][CONTROL_CLASSES];
    MeshNonlinearMap legacy;
    uint64_t arities[MAX_AXES], symbols[2][MAX_AXES * ARITY], images[MAX_AXES * ARITY];
    size_t offsets[2][MAX_AXES + 1];
} Fixture;

static uint64_t dot(uint64_t row, uint64_t point)
{
    uint64_t parity = 0;
    for (uint64_t both = row & point; both; both &= both - 1)
        parity ^= 1;
    return parity;
}

static uint64_t map_at(const Fixture *f, size_t op, size_t side, uint64_t x)
{
    uint64_t output = 0;
    if (op <= UNARY_AFFINE) {
        for (size_t i = 0; i < f->n; ++i)
            output |= (uint64_t)((f->unary[side][i] >> ((x >> i) & 1u)) & 1u) << i;
    } else if (op <= AFFINE_PREIMAGE) {
        for (size_t i = 0; i < f->n; ++i)
            output |= (dot(f->matrix[side][i], x) ^ ((f->bias[side] >> i) & 1u)) << i;
    } else if (op == CONTROL_BRIDGE) {
        size_t group = 0;
        for (size_t i = 0; i < f->n; ++i)
            group ^= ((x >> i) & 1u) << (i % 4);
        output = x ^ f->legacy.mask[group];
    } else {
        const uint64_t group = dot(f->control[0], x) | (dot(f->control[1], x) << 1);
        output = x ^ f->masks[side][group];
    }
    return output;
}

static bool feasible(const Fixture *f, size_t side, uint64_t x)
{
    for (size_t i = 0; i < f->retained; ++i)
        if (dot(f->constraint[side][i], x) != ((f->rhs[side] >> i) & 1u))
            return false;
    return true;
}

static size_t retained_axis(const Fixture *f, size_t i)
{
    /* Retain both coordinates from the first pair, in reverse order. */
    return i + 2 < f->retained ? f->n - 1 - 2 * i : f->retained - 1 - i;
}

static size_t retain_point(const Fixture *f, size_t x)
{
    size_t index = 0;
    for (size_t i = 0; i < f->retained; ++i)
        index |= ((x >> retained_axis(f, i)) & 1u) << i;
    return index;
}

static bool product_has(const Fixture *f, size_t side, size_t x)
{
    for (size_t i = 0; i < f->n; ++i, x /= ARITY) {
        size_t j = f->offsets[side][i], end = f->offsets[side][i + 1];
        for (; j < end && f->symbols[side][j] != x % ARITY; ++j) {}
        if (j == end)
            return false;
    }
    return true;
}

static size_t product_image(const Fixture *f, size_t x)
{
    size_t index = 0, stride = 1;
    for (size_t i = 0; i < f->n; ++i, x /= ARITY, stride *= ARITY) {
        size_t j = f->offsets[0][i];
        while (f->symbols[0][j] != x % ARITY)
            ++j;
        index += stride * (size_t)f->images[j];
    }
    return index;
}

static void reference(const void *data, size_t op, int64_t *out)
{
    const Fixture *f = data;
    switch ((MapOp)op) {
    case UNARY_COMPOSE:
    case AFFINE_COMPOSE:
    case CONTROL_COMPOSE:
        for (size_t i = 0; i < f->states; ++i)
            out[i] = (int64_t)map_at(f, op, 0, map_at(f, op, 1, i));
        break;
    case UNARY_AFFINE:
    case CONTROL_BRIDGE:
        for (size_t i = 0; i < f->states; ++i)
            out[i] = (int64_t)map_at(f, op, 0, i);
        break;
    case UNARY_EVAL:
    case AFFINE_EVAL:
    case CONTROL_EVAL:
        out[0] = (int64_t)map_at(f, op, 0, f->query);
        break;
    case UNARY_PREIMAGE:
    case AFFINE_PREIMAGE:
        out[0] = 0;
        for (size_t i = 0; i < f->states; ++i)
            out[0] += map_at(f, op, 0, i) == f->query;
        break;
    case UNARY_IMAGE:
    case AFFINE_IMAGE: {
        dsc_require(f->states <= (1u << MAX_AXES), "oversized image table");
        uint8_t seen[1u << MAX_AXES];
        memset(seen, 0, f->states * sizeof *seen);
        for (size_t i = 0; i < f->states; ++i)
            seen[map_at(f, op, 0, i)] = 1;
        out[0] = 0;
        for (size_t i = 0; i < f->states; ++i)
            out[0] += seen[i];
        break;
    }
    case CONSTRAINT_INTERSECT:
        for (size_t i = 0; i < f->states; ++i)
            out[i] = feasible(f, 0, i) && feasible(f, 1, i);
        break;
    case CONSTRAINT_COUNT:
    case CONTROL_CONSTRAINTS:
        out[0] = 0;
        for (size_t i = 0; i < f->states; ++i)
            out[0] += feasible(f, 0, i) &&
                (op == CONSTRAINT_COUNT || feasible(f, 1, map_at(f, op, 0, i)));
        break;
    case CONSTRAINT_WITNESS:
        out[0] = -1;
        for (size_t i = 0; i < f->states; ++i)
            if (feasible(f, 0, i)) {
                out[0] = (int64_t)i;
                break;
            }
        break;
    case CONSTRAINT_PROJECT:
        memset(out, 0, ((size_t)1 << f->retained) * sizeof *out);
        for (size_t i = 0; i < f->states; ++i)
            if (feasible(f, 0, i))
                out[retain_point(f, i)] = 1;
        break;
    case CONTROL_FUSED:
    case CONTROL_COMPARE:
        out[0] = 0;
        out[2] = -1;
        for (size_t i = 0; i < f->states; ++i) {
            const bool same = op == CONTROL_FUSED ?
                map_at(f, op, 0, map_at(f, op, 1, i)) == map_at(f, op, 2, i) :
                map_at(f, op, 0, i) == map_at(f, op, 1, i);
            out[0] += same;
            if (!same && out[2] < 0)
                out[2] = (int64_t)i;
        }
        out[1] = (int64_t)f->states - out[0];
        break;
    case PRODUCT_INDICATOR:
    case PRODUCT_INTERSECT:
        for (size_t i = 0; i < f->states; ++i)
            out[i] = product_has(f, 0, i) && (op == PRODUCT_INDICATOR || product_has(f, 1, i));
        break;
    case PRODUCT_CONTAINS:
        out[0] = product_has(f, 0, f->query);
        break;
    case PRODUCT_COUNT:
        out[0] = 0;
        for (size_t i = 0; i < f->states; ++i)
            out[0] += product_has(f, 0, i);
        break;
    case PRODUCT_MAP:
        memset(out, 0, f->states * sizeof *out);
        for (size_t i = 0; i < f->states; ++i)
            if (product_has(f, 0, i))
                out[product_image(f, i)] = 1;
        break;
    }
}

static void coordinates(size_t x, size_t arity, size_t n, uint64_t *words)
{
    for (size_t i = 0; i < n; ++i, x /= arity)
        words[i] = x % arity;
}

static void fixture(Fixture *f, MapOp op, size_t scale)
{
    const bool product = op >= PRODUCT_INDICATOR;
    f->n = product ? 3 + scale : 4 + 2 * scale;
    f->retained = f->n / 2;
    f->states = 1;
    for (size_t i = 0; i < f->n; ++i) {
        f->states *= product ? ARITY : 2;
        f->ids[i] = 20 + i * 3;
        f->arities[i] = ARITY;
        for (size_t side = 0; side < 2; ++side) {
            f->equations[side][i] = 100 * (side + 1) + i;
            const size_t base = f->offsets[side][i];
            const uint64_t missing = (i + side + scale) % ARITY;
            size_t fill = base;
            for (uint64_t v = 0; v < ARITY; ++v) {
                if (v == missing)
                    continue;
                f->symbols[side][fill] = v;
                if (!side)
                    f->images[fill] = (i % 2 ? v + 1 : i + scale) % ARITY;
                ++fill;
            }
            f->offsets[side][i + 1] = fill;
            f->unary[side][i] = (uint8_t)((3 * i + side + scale) % 4);
            f->matrix[side][i] = (UINT64_C(1) << i) | (UINT64_C(1) << ((i + side + 1) % f->n));
            f->bias[side] ^= ((i + scale + side) % 2) << i;
        }
    }
    const size_t point = (f->states - 1) / 3;
    for (size_t i = 0; i < f->retained; ++i) {
        f->constraint[0][i] = ((uint64_t)3 << (2 * i));
        f->constraint[1][i] = (UINT64_C(1) << (2 * i)) | (UINT64_C(1) << ((2 * i + 3) % f->n));
        for (size_t side = 0; side < 2; ++side)
            f->rhs[side] |= dot(f->constraint[side][i], point) << i;
    }
    f->control[0] = 5;
    f->control[1] = 2 | (UINT64_C(1) << (f->n - 1));
    for (size_t i = 0; i < CONTROL_CLASSES; ++i) {
        f->masks[0][i] = i * 2 + (i == 2);
        f->masks[1][i] = i ^ 3;
        f->masks[2][i] = i ? i + 1 : 0;
    }
    for (size_t i = 0; i < 16; ++i)
        f->legacy.mask[i] = (uint8_t)((i * 3 + scale) & 15);

    f->query = point;
    if (op == UNARY_PREIMAGE || op == AFFINE_PREIMAGE)
        f->query = (size_t)map_at(f, op, 0, point);
    if (op == CONSTRAINT_PROJECT)
        for (size_t i = 0; i < f->retained; ++i)
            f->query_words[i] = f->ids[retained_axis(f, i)];
    else
        coordinates(f->query, product ? ARITY : 2, f->n, f->query_words);
}

static MeshValue *import_constraints(MeshContext *ctx, const Fixture *f, size_t side)
{
    const MeshConstraintsInput input = {
        f->retained, f->n, f->ids, f->equations[side], f->constraint[side], &f->rhs[side],
    };
    return dsc_import(ctx, "bool.constraints@1", &input, sizeof input);
}

static MeshValue *import_operand(MeshContext *ctx, const Fixture *f, MapOp op, size_t side)
{
    if (op <= UNARY_AFFINE) {
        const MeshUnaryInput input = {f->n, f->ids, f->unary[side]};
        return dsc_import(ctx, "bool.unary_product@1", &input, sizeof input);
    }
    if (op <= AFFINE_PREIMAGE) {
        const MeshAffineGF2Input input = {f->n, f->n, f->ids, f->ids, f->matrix[side], &f->bias[side]};
        return dsc_import(ctx, "bool.affine@1", &input, sizeof input);
    }
    if (op <= CONSTRAINT_PROJECT)
        return import_constraints(ctx, f, side);
    if (op == CONTROL_BRIDGE)
        return dsc_import(ctx, "legacy.nonlinear_map@1", &f->legacy, sizeof f->legacy);
    if (op <= CONTROL_COMPOSE) {
        const MeshControlXorInput input = {f->n, 2, f->ids, f->control, f->masks[side]};
        return dsc_import(ctx, "bool.control_xor@1", &input, sizeof input);
    }
    const MeshProductSetInput input = {f->n, f->ids, f->arities, f->offsets[side], f->symbols[side]};
    return dsc_import(ctx, "set.product@1", &input, sizeof input);
}

static void check_map(MeshContext *ctx, const MeshValue *value, const Fixture *f, MapOp op, const int64_t *expected)
{
    const char *eval = op == UNARY_COMPOSE ? "S09.unary.evaluate.v1" :
        (op <= AFFINE_COMPOSE ? "S10.affine.evaluate.v1" : "S12.control.evaluate.v1");
    for (size_t i = 0; i < f->states; ++i) {
        uint64_t point[MAX_AXES];
        dsc_bits(i, f->n, point);
        const MeshAttr query = dsc_list("input", point, f->n);
        MeshValue *actual = dsc_support(ctx, eval, "map.evaluate", &query, 1, &value, 1);
        dsc_require((int64_t)dsc_read_bits(ctx, actual, f->n) == expected[i], "wrong map result");
        mesh_value_release(actual);
    }
}

static void check_constraints(MeshContext *ctx, const MeshValue *value, const Fixture *f, MapOp op,
                              const int64_t *expected, size_t states)
{
    const size_t n = op == CONSTRAINT_PROJECT ? f->retained : f->n;
    const uint64_t *ids = op == CONSTRAINT_PROJECT ? f->query_words : f->ids;
    uint64_t rows[MAX_AXES], equations[MAX_AXES];
    int64_t total = 0;
    for (size_t i = 0; i < n; ++i) {
        rows[i] = UINT64_C(1) << i;
        equations[i] = 300 + i;
    }
    for (size_t x = 0; x < states; ++x) {
        if (!expected[x])
            continue;
        ++total;
        const uint64_t bias = x;
        const MeshConstraintsInput input = {n, n, ids, equations, rows, &bias};
        MeshValue *point = dsc_import(ctx, "bool.constraints@1", &input, sizeof input);
        const MeshValue *pair[] = {value, point};
        MeshValue *intersection = dsc_support(ctx, "S11.constraints.intersect.v1", "constraints.intersect", NULL, 0, pair, 2);
        const MeshValue *operand = intersection;
        MeshValue *count = dsc_support(ctx, "S11.constraints.count.v1", "constraints.count", NULL, 0, &operand, 1);
        dsc_integer(ctx, count, 1);
        mesh_value_release(count);
        mesh_value_release(intersection);
        mesh_value_release(point);
    }
    MeshValue *count = dsc_support(ctx, "S11.constraints.count.v1", "constraints.count", NULL, 0, &value, 1);
    dsc_integer(ctx, count, total);
    mesh_value_release(count);
}

static void check_product(MeshContext *ctx, const MeshValue *value, const Fixture *f, MapOp op, const int64_t *expected)
{
    const bool indicator = op == PRODUCT_INDICATOR;
    for (size_t i = 0; i < f->states; ++i) {
        uint64_t point[MAX_AXES];
        coordinates(i, ARITY, f->n, point);
        const MeshAttr query = dsc_list(indicator ? "indices" : "point", point, f->n);
        MeshValue *actual = dsc_support(ctx, indicator ? "S15.cp.evaluate.v1" : "S13.product.contains.v1",
                                        indicator ? "function.evaluate" : "set.contains", &query, 1, &value, 1);
        dsc_integer(ctx, actual, expected[i]);
        mesh_value_release(actual);
    }
}

static void verify(MeshContext *ctx, const MeshValue *value, const Fixture *f, MapOp op,
                   const int64_t *expected, size_t count)
{
    switch (op) {
    case UNARY_COMPOSE: case UNARY_AFFINE: case AFFINE_COMPOSE: case CONTROL_COMPOSE: case CONTROL_BRIDGE:
        check_map(ctx, value, f, op, expected);
        break;
    case UNARY_EVAL: case AFFINE_EVAL: case CONTROL_EVAL:
        dsc_require((int64_t)dsc_read_bits(ctx, value, f->n) == expected[0], "wrong point evaluation");
        break;
    case CONSTRAINT_INTERSECT: case CONSTRAINT_PROJECT:
        check_constraints(ctx, value, f, op, expected, count);
        break;
    case CONSTRAINT_WITNESS:
        dsc_require(expected[0] >= 0 && feasible(f, 0, dsc_read_bits(ctx, value, f->n)), "wrong constraint witness");
        break;
    case CONTROL_COMPARE: case CONTROL_FUSED:
        dsc_arity(value, expected[1] ? 3 : 2);
        for (size_t i = 0; i < 2; ++i)
            dsc_require(dsc_child_integer(ctx, value, i) == expected[i], "wrong control agreement count");
        if (expected[1]) {
            MeshValue *child = dsc_child(ctx, value, 2);
            const uint64_t x = dsc_read_bits(ctx, child, f->n);
            const bool equal = op == CONTROL_FUSED ?
                map_at(f, op, 0, map_at(f, op, 1, x)) == map_at(f, op, 2, x) :
                map_at(f, op, 0, x) == map_at(f, op, 1, x);
            dsc_require(!equal, "wrong control disagreement witness");
            mesh_value_release(child);
        }
        break;
    case PRODUCT_INDICATOR: case PRODUCT_INTERSECT: case PRODUCT_MAP:
        check_product(ctx, value, f, op, expected);
        break;
    default:
        dsc_integer(ctx, value, expected[0]);
        break;
    }
}

static void run(MapOp op, size_t scale)
{
    Fixture f = {0};
    fixture(&f, op, scale);
    MeshContext *ctx = dsc_context();
    MeshValue *left = import_operand(ctx, &f, op, 0), *right = NULL, *third = NULL;
    MeshAttr attr;
    size_t attrs = 0, count = 1, scratch = 0;
    switch (op) {
    case UNARY_COMPOSE: case AFFINE_COMPOSE: case CONTROL_COMPOSE:
    case CONSTRAINT_INTERSECT: case PRODUCT_INTERSECT:
        right = import_operand(ctx, &f, op, 1);
        count = f.states;
        break;
    case UNARY_AFFINE: case PRODUCT_INDICATOR:
        count = f.states;
        break;
    case CONTROL_COMPARE: case CONTROL_FUSED:
        right = import_operand(ctx, &f, op, 1);
        if (op == CONTROL_FUSED)
            third = import_operand(ctx, &f, op, 2);
        count = 3;
        break;
    case CONTROL_CONSTRAINTS:
        right = import_constraints(ctx, &f, 0);
        third = import_constraints(ctx, &f, 1);
        break;
    case UNARY_IMAGE: case AFFINE_IMAGE:
        scratch = f.states * sizeof(uint8_t);
        break;
    case UNARY_EVAL: case AFFINE_EVAL: case CONTROL_EVAL:
    case UNARY_PREIMAGE: case AFFINE_PREIMAGE: case PRODUCT_CONTAINS:
        attr = dsc_list(op == PRODUCT_CONTAINS ? "point" :
                        (op == UNARY_PREIMAGE || op == AFFINE_PREIMAGE ? "target" : "input"),
                        f.query_words, f.n);
        attrs = 1;
        break;
    case CONSTRAINT_PROJECT:
        attr = dsc_list("retain", f.query_words, f.retained);
        count = (size_t)1 << f.retained;
        attrs = 1;
        break;
    case CONTROL_BRIDGE:
        attr = dsc_u64("bits", f.n);
        attrs = 1;
        count = f.states;
        break;
    case PRODUCT_MAP:
        attr = dsc_list("images", f.images, f.offsets[0][f.n]);
        attrs = 1;
        count = f.states;
        break;
    default:
        break;
    }
    dsc_require(count <= DSC_MAX_ANSWER, "oversized reference result");
    int64_t expected[DSC_MAX_ANSWER];
    reference(&f, op, expected);
    const MeshValue *args[] = {left, right, third};
    MeshValue *result = dsc_measure(ctx, &routes[op], scale, attrs ? &attr : NULL, attrs, args, 1 + !!right + !!third);
    verify(ctx, result, &f, op, expected, count);
    dsc_report(&routes[op], scale, "axes", f.n, reference, &f, op, expected, count, scratch);
    mesh_value_release(result);
    mesh_value_release(third);
    mesh_value_release(right);
    mesh_value_release(left);
    dsc_ok(ctx, mesh_context_destroy(ctx), "destroy context");
}

int main(void)
{
    for (size_t op = 0; op < sizeof routes / sizeof *routes; ++op)
        if (dsc_selected(&routes[op]))
            for (size_t scale = 0; scale < sizeof dsc_scales / sizeof *dsc_scales; ++scale)
                run((MapOp)op, scale);
    return 0;
}
