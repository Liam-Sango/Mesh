/* Finite-domain reference computations for circuits, compilation and diagrams. */
#include <mesh/formats/circuit.h>
#include <mesh/formats/diagrams.h>
#include "dsc_grid.h"

typedef enum {
    CIRCUIT_TOTAL, CIRCUIT_WITNESS, FRONTIER_COMPILE, FRONTIER_BDD,
    ZDD_UNION, ZDD_INTERSECT, ZDD_COUNT, ZDD_CONTAINS, ZDD_WITNESS, ZDD_ENUMERATE,
    SAMPLER_PREPARE, SAMPLER_DRAW, ADD_ADD, ADD_MULTIPLY, ADD_EVAL, ADD_SUM, ADD_WEIGHTED_SUM,
} DiagramOp;

#define R(pin, request, method, scope) {pin ".v1", request, method, scope}
static const DscRoute routes[] = {
    [CIRCUIT_TOTAL] = R("S56.circuit.total", "circuit.total", "weighted_assignment_enumeration", "exact mass"),
    [CIRCUIT_WITNESS] = R("S56.circuit.witness", "circuit.witness", "positive_assignment_search", "one positive assignment"),
    [FRONTIER_COMPILE] = R("S57.frontier.compile", "frontier.compile", "dense_predicate_table", "predicate on all points decoded by weighted mass"),
    [FRONTIER_BDD] = R("S57.frontier.bdd", "frontier.bdd", "dense_predicate_table", "predicate on all points"),
    [ZDD_UNION] = R("S58.zdd.union", "set.union", "pointwise_subset_union", "all family members"),
    [ZDD_INTERSECT] = R("S58.zdd.intersection", "set.intersection", "pointwise_subset_intersection", "all common family members"),
    [ZDD_COUNT] = R("S58.zdd.count", "set.count", "exhaustive_subset_count", "number of family members"),
    [ZDD_CONTAINS] = R("S58.zdd.contains", "set.contains", "support_mask_membership", "membership of one subset"),
    [ZDD_WITNESS] = R("S58.zdd.witness", "set.witness", "lexicographic_subset_search", "first family member"),
    [ZDD_ENUMERATE] = R("S58.zdd.enumerate", "set.enumerate", "lexicographic_subset_scan", "truncated ordered family prefix"),
    [SAMPLER_PREPARE] = R("S59.circuit.prepare", "circuit.prepare", "enumerated_binary_marginal_ratios", "exact marginal probabilities for independent weighted axes"),
    [SAMPLER_DRAW] = R("S59.circuit.sample", "circuit.sample", "integer_rejection_on_prepared_marginals", "draw and bit accounting"),
    [ADD_ADD] = R("S60.add.add", "function.add", "pointwise_dense_sum", "exact value at every assignment"),
    [ADD_MULTIPLY] = R("S60.add.multiply", "function.multiply", "pointwise_dense_product", "exact value at every assignment"),
    [ADD_EVAL] = R("S60.add.evaluate", "function.evaluate", "first_set_position", "exact value at one assignment"),
    [ADD_SUM] = R("S60.add.sum", "function.sum", "dense_assignment_sum", "exact total"),
    [ADD_WEIGHTED_SUM] = R("S60.add.weighted_sum", "function.weighted_sum", "dense_assignment_dot", "exact weighted total"),
};
#undef R

enum { MAX_AXES = 8, MAX_TAPE = MAX_AXES * 6, BITS_PER_LIMB = 32, LIMBS = 1 << (MAX_AXES - 5) };

typedef struct {
    size_t n, points, depth, query, limit, bit_count;
    uint64_t ids[MAX_AXES], bits[MAX_TAPE], free_mask[2];
    size_t arity[MAX_AXES], forget[MAX_AXES], scopes[MAX_AXES][2];
    uint8_t allowed[MAX_AXES][4];
    MeshFrontierConstraint constraints[MAX_AXES];
    int64_t weights[2 * MAX_AXES], ratios[2 * MAX_AXES];
    int64_t leaves[2][MAX_AXES + 1];
} Fixture;

static size_t bit(const Fixture *f, size_t point, size_t axis)
{
    return (point >> (f->n - 1 - axis)) & 1u;
}

static void point_words(const Fixture *f, size_t point, uint64_t *out)
{
    for (size_t i = 0; i < f->n; ++i)
        out[i] = bit(f, point, i);
}

static int64_t weight_at(const Fixture *f, size_t point)
{
    int64_t weight = 1;
    for (size_t i = 0; i < f->n; ++i)
        weight *= f->weights[2 * i + bit(f, point, i)];
    return weight;
}

static bool circuit_at(const Fixture *f, size_t point)
{
    return (point >> (f->n - f->depth)) != 0;
}

static bool frontier_at(const Fixture *f, size_t point)
{
    for (size_t i = 0; i + 1 < f->n; ++i)
        if (!f->allowed[i][2 * bit(f, point, i) + bit(f, point, i + 1)])
            return false;
    return true;
}

static bool zdd_has(const Fixture *f, size_t side, size_t point)
{
    return (point & 1u) && !(point & ~(f->free_mask[side] | 1u));
}

static int64_t add_at(const Fixture *f, size_t side, size_t point)
{
    for (size_t i = side; i < side + f->depth; ++i)
        if (bit(f, point, i))
            return f->leaves[side][i - side + 1];
    return f->leaves[side][0];
}

static void coordinates(const Fixture *f, size_t point, int64_t *out)
{
    for (size_t i = 0; i < f->n; ++i)
        out[i] = (int64_t)bit(f, point, i);
}

static size_t gcd(size_t a, size_t b)
{
    while (b) {
        const size_t r = a % b;
        a = b;
        b = r;
    }
    return a;
}

static void ratios_reference(const Fixture *f, int64_t *out)
{
    int64_t total = 0;
    memset(out, 0, 2 * f->n * sizeof *out);
    for (size_t point = 0; point < f->points; ++point) {
        const int64_t weight = weight_at(f, point);
        total += weight;
        for (size_t i = 0; i < f->n; ++i)
            if (!bit(f, point, i))
                out[2 * i] += weight;
    }
    for (size_t i = 0; i < f->n; ++i) {
        const int64_t factor = (int64_t)gcd((size_t)out[2 * i], (size_t)total);
        out[2 * i] /= factor;
        out[2 * i + 1] = total / factor;
    }
}

static size_t width(size_t denominator)
{
    size_t bits = 0;
    for (size_t end = denominator - 1; end; end >>= 1)
        ++bits;
    return bits;
}

static void draw_reference(const Fixture *f, const int64_t *ratios, int64_t *out)
{
    size_t cursor = 0, bound = 0;
    for (size_t i = 0; i < f->n; ++i) {
        const size_t numerator = (size_t)ratios[2 * i], denominator = (size_t)ratios[2 * i + 1];
        const size_t digits = width(denominator);
        bound += 2 * digits;
        size_t candidate;
        do {
            dsc_require(cursor + digits <= f->bit_count, "reference bit tape exhausted");
            candidate = 0;
            for (size_t j = 0; j < digits; ++j)
                candidate = 2 * candidate + (size_t)f->bits[cursor++];
        } while (candidate >= denominator);
        out[2 + i] = candidate >= numerator;
    }
    out[0] = (int64_t)cursor;
    out[1] = (int64_t)bound;
}

static void reference(const void *data, size_t op, int64_t *out)
{
    const Fixture *f = data;
    switch ((DiagramOp)op) {
    case CIRCUIT_TOTAL:
        out[0] = 0;
        for (size_t x = 0; x < f->points; ++x)
            if (circuit_at(f, x))
                out[0] += weight_at(f, x);
        break;
    case CIRCUIT_WITNESS:
    case ZDD_WITNESS:
        for (size_t x = 0; x < f->points; ++x)
            if (op == CIRCUIT_WITNESS ? circuit_at(f, x) && weight_at(f, x) > 0 : zdd_has(f, 0, x)) {
                coordinates(f, x, out);
                return;
            }
        dsc_require(false, "expected a witness");
        break;
    case FRONTIER_COMPILE:
    case FRONTIER_BDD:
        for (size_t x = 0; x < f->points; ++x)
            out[x] = frontier_at(f, x);
        break;
    case ZDD_UNION:
    case ZDD_INTERSECT:
        for (size_t x = 0; x < f->points; ++x)
            out[x] = op == ZDD_UNION ? zdd_has(f, 0, x) || zdd_has(f, 1, x) :
                zdd_has(f, 0, x) && zdd_has(f, 1, x);
        break;
    case ZDD_COUNT:
        out[0] = 0;
        for (size_t x = 0; x < f->points; ++x)
            out[0] += zdd_has(f, 0, x);
        break;
    case ZDD_CONTAINS:
        out[0] = zdd_has(f, 0, f->query);
        break;
    case ZDD_ENUMERATE: {
        size_t count = 0;
        for (size_t x = 0; x < f->points && count < f->limit; ++x)
            if (zdd_has(f, 0, x))
                coordinates(f, x, out + 1 + f->n * count++);
        dsc_require(count == f->limit, "incomplete subset prefix");
        out[0] = (int64_t)count;
        break;
    }
    case SAMPLER_PREPARE:
        ratios_reference(f, out);
        break;
    case SAMPLER_DRAW:
        draw_reference(f, f->ratios, out);
        break;
    case ADD_ADD:
    case ADD_MULTIPLY:
        for (size_t x = 0; x < f->points; ++x) {
            const int64_t a = add_at(f, 0, x), b = add_at(f, 1, x);
            out[x] = op == ADD_ADD ? a + b : a * b;
        }
        break;
    case ADD_EVAL:
        out[0] = add_at(f, 0, f->query);
        break;
    case ADD_SUM:
    case ADD_WEIGHTED_SUM:
        out[0] = 0;
        for (size_t x = 0; x < f->points; ++x)
            out[0] += add_at(f, 0, x) * (op == ADD_SUM ? 1 : add_at(f, 1, x));
        break;
    }
}

static void set_tape(Fixture *f, size_t settings, const int64_t *ratios)
{
    f->bit_count = 0;
    for (size_t i = 0; i < f->n; ++i) {
        const size_t num = (size_t)ratios[2 * i], den = (size_t)ratios[2 * i + 1];
        const size_t bits = width(den);
        if ((settings & 2u) && den < ((size_t)1 << bits))
            for (size_t j = bits; j; --j)
                f->bits[f->bit_count++] = (den >> (j - 1)) & 1u;
        const size_t accepted = num - ((settings + i) & 1u);
        for (size_t j = bits; j; --j)
            f->bits[f->bit_count++] = (accepted >> (j - 1)) & 1u;
    }
}

static void fixture(Fixture *f, DiagramOp op, size_t scale)
{
    f->n = 4 + 2 * scale;
    f->depth = f->n - 2;
    f->points = (size_t)1 << f->n;
    f->limit = 2 + scale;
    for (size_t i = 0; i < f->n; ++i) {
        f->ids[i] = 50 + 3 * i;
        f->arity[i] = 2;
        f->weights[2 * i] = 1 + (int64_t)(i % 2);
        f->weights[2 * i + 1] = 2 + (int64_t)((i + scale) % 2);
        if (op == CIRCUIT_WITNESS && i == f->n - 1)
            f->weights[2 * i] = 0;
        if (i > 0) {
            for (size_t side = 0; side < 2; ++side)
                if ((i + side) % 3 != 0)
                    f->free_mask[side] |= UINT64_C(1) << i;
        }
        if (i + 1 >= f->n)
            continue;
        f->forget[i] = i + 1;
        f->scopes[i][0] = i;
        f->scopes[i][1] = i + 1;
        for (size_t cell = 0; cell < 4; ++cell)
            f->allowed[i][cell] = cell != (i + scale) % 4;
        f->constraints[i] = (MeshFrontierConstraint){2, f->scopes[i], 4, f->allowed[i]};
    }
    f->forget[f->n - 1] = f->n - 1;
    for (size_t i = 0; i <= f->depth; ++i) {
        f->leaves[0][i] = (int64_t)(3 * i + scale) - 3;
        f->leaves[1][i] = (int64_t)(4 * i + 2 * scale) - 5;
    }
    f->query = op == ZDD_CONTAINS ? (size_t)f->free_mask[0] | 1u : f->points / (3 + scale);
    if (op == SAMPLER_DRAW) {
        ratios_reference(f, f->ratios);
        set_tape(f, scale, f->ratios);
    }
}

static MeshValue *import_circuit(MeshContext *ctx, const Fixture *f, DiagramOp op)
{
    MeshNumberInput weights[2 * MAX_AXES];
    uint32_t words[2 * MAX_AXES];
    dsc_numbers(f->weights, 2 * f->n, weights, words);
    MeshCircuitNode nodes[MAX_AXES + 2] = {{.op = MESH_CIRCUIT_FALSE}, {.op = MESH_CIRCUIT_TRUE}};
    size_t children[MAX_AXES][2], count = 1;
    if (op == SAMPLER_PREPARE || op == SAMPLER_DRAW) {
        nodes[0] = nodes[1];
    } else {
        for (size_t i = 0; i < f->depth; ++i) {
            children[i][0] = i ? i + 1 : 0;
            children[i][1] = 1;
            nodes[2 + i] = (MeshCircuitNode){MESH_CIRCUIT_DECISION, f->depth - 1 - i, 2, children[i]};
        }
        count = f->depth + 2;
    }
    const MeshCircuitInput input = {f->n, f->ids, f->arity, weights, count, nodes};
    return dsc_import(ctx, "circuit@1", &input, sizeof input);
}

static MeshValue *import_frontier(MeshContext *ctx, const Fixture *f, DiagramOp op)
{
    MeshNumberInput weights[2 * MAX_AXES] = {0};
    uint32_t words[MAX_AXES][LIMBS] = {{0}};
    const uint32_t one = 1;
    for (size_t i = 0; i < f->n; ++i) {
        /* The weight of assignment x is 2^x, making the total injective
         * over the Boolean truth table. */
        const size_t shift = (size_t)1 << (f->n - 1 - i);
        const size_t limb = shift / BITS_PER_LIMB;
        words[i][limb] = UINT32_C(1) << (shift % BITS_PER_LIMB);
        weights[2 * i].numerator = (MeshIntegerInput){1, 1, &one};
        weights[2 * i + 1].numerator = (MeshIntegerInput){1, limb + 1, words[i]};
    }
    const MeshFrontierInput input = {f->n, f->ids, f->arity, op == FRONTIER_COMPILE ? weights : NULL,
                                     f->forget, f->n - 1, f->constraints};
    return dsc_import(ctx, "frontier@1", &input, sizeof input);
}

static MeshValue *import_zdd(MeshContext *ctx, const Fixture *f, size_t side)
{
    MeshBddNode nodes[MAX_AXES] = {{f->n - 1, 0, 1}};
    size_t count = 1;
    for (size_t i = f->n - 1; i-- > 0;) {
        if ((f->free_mask[side] >> (f->n - 1 - i)) & 1u) {
            nodes[count] = (MeshBddNode){i, count + 1, count + 1};
            ++count;
        }
    }
    const MeshZddInput input = {f->n, count, count + 1, f->ids, nodes};
    return dsc_import(ctx, "set.zdd@1", &input, sizeof input);
}

static MeshValue *import_add(MeshContext *ctx, const Fixture *f, size_t side)
{
    MeshNumberInput numbers[MAX_AXES + 1];
    uint32_t words[MAX_AXES + 1];
    const uint32_t two = 2;
    dsc_numbers(f->leaves[side], f->depth + 1, numbers, words);
    for (size_t i = 0; i <= f->depth; ++i)
        numbers[i].denominator = (MeshIntegerInput){1, 1, &two};
    MeshBddNode nodes[MAX_AXES];
    for (size_t i = 0; i < f->depth; ++i)
        nodes[i] = (MeshBddNode){side + f->depth - 1 - i, i ? f->depth + i : 0, f->depth - i};
    const MeshAddInput input = {MESH_DOMAIN_Q, f->n, f->depth + 1, f->depth, 2 * f->depth, f->ids, numbers, nodes};
    return dsc_import(ctx, "function.add@1", &input, sizeof input);
}

static MeshValue *support(MeshContext *ctx, DiagramOp op, const MeshValue *value, const MeshAttr *attr)
{
    return dsc_support(ctx, routes[op].pin, routes[op].operation, attr, attr != NULL, &value, 1);
}

static void check_frontier_circuit(MeshContext *ctx, const MeshValue *value, const Fixture *f, const int64_t *expected)
{
    uint32_t words[LIMBS] = {0};
    for (size_t x = 0; x < f->points; ++x)
        if (expected[x])
            words[x / BITS_PER_LIMB] |= UINT32_C(1) << (x % BITS_PER_LIMB);
    size_t n = LIMBS;
    while (n && !words[n - 1])
        --n;
    const MeshNumberInput number = {.numerator = {n != 0, n, n ? words : NULL}};
    MeshValue *target = dsc_import(ctx, "scalar.rational@1", &number, sizeof number);
    MeshBlob text = dsc_export(ctx, target, "text/canonical");
    MeshValue *total = support(ctx, CIRCUIT_TOTAL, value, NULL);
    dsc_data(ctx, total, "text/canonical", text.data, text.size);
    mesh_value_release(total);
    mesh_blob_release(ctx, &text);
    mesh_value_release(target);
}

static void check_table(MeshContext *ctx, const MeshValue *value, const Fixture *f,
                        DiagramOp op, const int64_t *expected)
{
    for (size_t x = 0; x < f->points; ++x) {
        uint64_t point[MAX_AXES];
        point_words(f, x, point);
        const MeshAttr attr = dsc_list("input", point, f->n);
        MeshValue *actual = NULL;
        if (op == FRONTIER_BDD)
            actual = dsc_support(ctx, "S32.robdd.evaluate.v1", "function.evaluate", &attr, 1, &value, 1);
        else
            actual = support(ctx, op == ADD_ADD || op == ADD_MULTIPLY ? ADD_EVAL : ZDD_CONTAINS, value, &attr);
        if (op == ADD_ADD || op == ADD_MULTIPLY)
            dsc_fraction(ctx, actual, expected[x], op == ADD_MULTIPLY ? 4 : 2);
        else
            dsc_integer(ctx, actual, expected[x]);
        mesh_value_release(actual);
    }
}

static void verify(MeshContext *ctx, const MeshValue *value, Fixture *f, DiagramOp op,
                   const int64_t *expected, size_t count)
{
    switch (op) {
    case FRONTIER_COMPILE:
        check_frontier_circuit(ctx, value, f, expected);
        break;
    case FRONTIER_BDD: case ZDD_UNION: case ZDD_INTERSECT: case ADD_ADD: case ADD_MULTIPLY:
        check_table(ctx, value, f, op, expected);
        break;
    case SAMPLER_PREPARE:
        for (size_t i = 2; i < 4; ++i) {
            set_tape(f, i, expected);
            int64_t words[MAX_AXES + 2];
            draw_reference(f, expected, words);
            const MeshAttr bits = dsc_list("bits", f->bits, f->bit_count);
            MeshValue *draw = support(ctx, SAMPLER_DRAW, value, &bits);
            dsc_data(ctx, draw, "array/row-major-u64", words, (f->n + 2) * sizeof *words);
            mesh_value_release(draw);
        }
        break;
    case CIRCUIT_WITNESS: {
        MeshBlob blob = dsc_export(ctx, value, "array/row-major-u64");
        const uint64_t *words = blob.data;
        dsc_require(blob.size == count * sizeof *words, "wrong circuit witness length");
        size_t point = 0;
        for (size_t i = 0; i < f->n; ++i) {
            dsc_require(words[i] < 2, "nonbinary circuit witness");
            point = 2 * point + (size_t)words[i];
        }
        dsc_require(circuit_at(f, point) && weight_at(f, point) > 0, "nonpositive circuit witness");
        mesh_blob_release(ctx, &blob);
        break;
    }
    case ZDD_WITNESS: case ZDD_ENUMERATE: case SAMPLER_DRAW:
        dsc_data(ctx, value, "array/row-major-u64", expected, count * sizeof *expected);
        break;
    case ADD_EVAL: case ADD_SUM: case ADD_WEIGHTED_SUM:
        dsc_fraction(ctx, value, expected[0], op == ADD_WEIGHTED_SUM ? 4 : 2);
        break;
    default:
        dsc_integer(ctx, value, expected[0]);
        break;
    }
}

static void run(DiagramOp op, size_t scale)
{
    Fixture f = {0};
    fixture(&f, op, scale);
    MeshContext *ctx = dsc_context();
    MeshValue *left, *right = NULL, *sampler = NULL;
    const bool pair = op == ZDD_UNION || op == ZDD_INTERSECT || op == ADD_ADD ||
        op == ADD_MULTIPLY || op == ADD_WEIGHTED_SUM;
    if (op == FRONTIER_COMPILE || op == FRONTIER_BDD)
        left = import_frontier(ctx, &f, op);
    else if (op >= ADD_ADD) {
        left = import_add(ctx, &f, 0);
        if (pair)
            right = import_add(ctx, &f, 1);
    } else if (op >= ZDD_UNION && op <= ZDD_ENUMERATE) {
        left = import_zdd(ctx, &f, 0);
        if (pair)
            right = import_zdd(ctx, &f, 1);
    } else {
        left = import_circuit(ctx, &f, op);
        if (op == SAMPLER_DRAW)
            sampler = support(ctx, SAMPLER_PREPARE, left, NULL);
    }

    uint64_t point[MAX_AXES];
    point_words(&f, f.query, point);
    MeshAttr attr;
    size_t count = 1, attrs = 0;
    switch (op) {
    case FRONTIER_COMPILE: case FRONTIER_BDD: case ZDD_UNION: case ZDD_INTERSECT: case ADD_ADD: case ADD_MULTIPLY:
        count = f.points;
        break;
    case ZDD_CONTAINS: case ADD_EVAL:
        attr = dsc_list("input", point, f.n);
        attrs = 1;
        break;
    case CIRCUIT_WITNESS: case ZDD_WITNESS:
        count = f.n;
        break;
    case ZDD_ENUMERATE:
        count = 1 + f.n * f.limit;
        attr = dsc_u64("limit", f.limit);
        attrs = 1;
        break;
    case SAMPLER_PREPARE:
        count = 2 * f.n;
        break;
    case SAMPLER_DRAW:
        count = f.n + 2;
        attr = dsc_list("bits", f.bits, f.bit_count);
        attrs = 1;
        break;
    default:
        break;
    }
    dsc_require(count <= DSC_MAX_ANSWER, "oversized reference result");
    int64_t expected[DSC_MAX_ANSWER];
    reference(&f, op, expected);
    const MeshValue *args[] = {sampler ? sampler : left, right};
    MeshValue *out = dsc_measure(ctx, &routes[op], scale, attrs ? &attr : NULL, attrs, args, pair ? 2 : 1);
    verify(ctx, out, &f, op, expected, count);
    dsc_report(&routes[op], scale, "axes", f.n, reference, &f, op, expected, count, 0);
    mesh_value_release(out);
    mesh_value_release(sampler);
    mesh_value_release(right);
    mesh_value_release(left);
    dsc_ok(ctx, mesh_context_destroy(ctx), "destroy context");
}

int main(void)
{
    for (size_t op = 0; op < sizeof routes / sizeof *routes; ++op)
        if (dsc_selected(&routes[op]))
            for (size_t scale = 0; scale < sizeof dsc_scales / sizeof *dsc_scales; ++scale)
                run((DiagramOp)op, scale);
    return 0;
}
