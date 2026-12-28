/* Reference comparisons for certificate validation, inference and ranked traceback. */
#include <mesh/formats/inference.h>
#include "dsc_grid.h"

typedef enum { VALIDATE, BAG, PREPARE, TOTAL, MARGINAL, CONDITION, WITNESS, STATISTICS, NORMALIZE, TOPK } InfOp;
#define R(number, name, method, scope) {"S" #number ".inference." #name ".v1", "inference." #name, method, scope}
static const DscRoute routes[] = {
    [VALIDATE] = R(51, validate, "induced_bag_graph_reachability", "coverage, factor owners and running intersection"),
    [BAG] = R(51, bag, "linear_scope_intersection", "tree and requested bag metadata"),
    [PREPARE] = R(52, prepare, "enumerated_all_bag_marginals", "total and every unnormalized bag marginal"),
    [TOTAL] = R(52, total, "prepared_mass_array_read", "cached total mass"),
    [MARGINAL] = R(52, marginal, "prepared_marginal_array_copy", "cached bag marginal"),
    [CONDITION] = R(53, condition, "complete_assignment_sum", "total mass with streamed cutset eliminated"),
    [WITNESS] = R(53, witness, "complete_assignment_minimum", "one minimum cost assignment"),
    [STATISTICS] = R(54, statistics, "prepared_moment_array_copy", "mass and weighted additive sums"),
    [NORMALIZE] = R(54, normalize, "prepared_moment_rational_division", "normalized additive means"),
    [TOPK] = R(55, topk, "complete_assignment_ranked_insertion", "all requested costs and assignments in order"),
};
#undef R

enum { AXES = 9, LIM = 5, PAIRS = 4, MOMENTS = 2 };

typedef struct {
    MeshInferenceInput model;
    uint64_t ids[AXES];
    size_t arities[AXES], scopes[AXES][2], bag_index, k;
    MeshInferenceBag bags[AXES];
    MeshInferenceFactor factors[AXES];
    MeshNumberInput numbers[AXES * PAIRS];
    uint32_t words[AXES * PAIRS];
    int64_t weights[AXES * PAIRS], observation[AXES * PAIRS * MOMENTS];
    int64_t prepared[1 + AXES * PAIRS], statistics[1 + MOMENTS];
} Fixture;

typedef struct { size_t point; int64_t cost; } Ranked;

static bool has_axis(const MeshInferenceBag *bag, size_t axis)
{
    for (size_t i = 0; i < bag->axis_count; ++i)
        if (bag->axes[i] == axis)
            return true;
    return false;
}

static bool validate_reference(const MeshInferenceInput *model)
{
    dsc_require(model->bag_count <= AXES, "too many bags");
    bool connected[AXES];
    for (size_t i = 0; i < model->bag_count; ++i) {
        const size_t parent = model->bags[i].parent;
        if ((i == 0 && parent != 0) || (i != 0 && parent >= i))
            return false;
    }
    for (size_t axis = 0; axis < model->axis_count; ++axis) {
        size_t first = 0, bags_with_axis = 0;
        memset(connected, 0, model->bag_count * sizeof *connected);
        for (size_t i = 0; i < model->bag_count; ++i)
            if (has_axis(&model->bags[i], axis)) {
                if (!bags_with_axis)
                    first = i;
                ++bags_with_axis;
            }
        if (!bags_with_axis)
            return false;
        connected[first] = true;
        size_t visited = 1;
        for (size_t pass = 0; pass < model->bag_count; ++pass) {
            for (size_t i = 1; i < model->bag_count; ++i) {
                const size_t parent = model->bags[i].parent;
                if (connected[parent] && !connected[i] && has_axis(&model->bags[i], axis)) {
                    connected[i] = true;
                    ++visited;
                } else if (connected[i] && !connected[parent] && has_axis(&model->bags[parent], axis)) {
                    connected[parent] = true;
                    ++visited;
                }
            }
        }
        if (visited != bags_with_axis)
            return false;
    }
    for (size_t f = 0; f < model->factor_count; ++f) {
        const MeshInferenceFactor *factor = &model->factors[f];
        if (factor->owner >= model->bag_count)
            return false;
        size_t cells = 1;
        for (size_t j = 0; j < factor->axis_count; ++j) {
            const size_t axis = factor->axes[j];
            if (axis >= model->axis_count || !has_axis(&model->bags[factor->owner], axis))
                return false;
            cells *= model->arities[axis];
        }
        if (cells != factor->entry_count)
            return false;
    }
    return true;
}

static void bag_reference(const MeshInferenceInput *model, size_t index, int64_t *out)
{
    const MeshInferenceBag *bag = &model->bags[index], *parent = &model->bags[bag->parent];
    size_t largest = 0, widest = 0;
    for (size_t i = 0; i < model->bag_count; ++i) {
        const MeshInferenceBag *item = &model->bags[i];
        size_t volume = 1;
        for (size_t j = 0; j < item->axis_count; ++j)
            volume *= model->arities[item->axes[j]];
        if (volume > largest)
            largest = volume;
        if (item->axis_count > widest)
            widest = item->axis_count;
    }
    size_t cells = 1, separator = 1, shared = 0;
    for (size_t j = 0; j < bag->axis_count; ++j) {
        const size_t axis = bag->axes[j];
        cells *= model->arities[axis];
        if (index && has_axis(parent, axis)) {
            separator *= model->arities[axis];
            out[5 + shared++] = (int64_t)axis;
        }
    }
    out[0] = (int64_t)widest - 1;
    out[1] = (int64_t)largest;
    out[2] = (int64_t)cells;
    out[3] = (int64_t)separator;
    out[4] = (int64_t)shared;
}

static size_t coordinate(const Fixture *f, size_t point, size_t axis)
{
    return (point >> (f->model.axis_count - 1 - axis)) & 1u;
}

static size_t factor_cell(const Fixture *f, size_t point, size_t factor)
{
    return PAIRS * factor + 2 * coordinate(f, point, f->scopes[factor][0]) +
        coordinate(f, point, f->scopes[factor][1]);
}

static int64_t cost_at(const Fixture *f, size_t point)
{
    int64_t cost = 0;
    for (size_t i = 0; i < f->model.factor_count; ++i)
        cost += f->weights[factor_cell(f, point, i)];
    return cost;
}

static void enumerate_mass(const Fixture *f, int64_t *out, bool all_marginals, bool moments)
{
    const size_t count = 1 + (all_marginals ? PAIRS * f->model.bag_count : moments ? MOMENTS : 0);
    memset(out, 0, count * sizeof *out);
    for (size_t point = 0; point < ((size_t)1 << f->model.axis_count); ++point) {
        int64_t weight = 1;
        for (size_t i = 0; i < f->model.factor_count; ++i) {
            const size_t cell = factor_cell(f, point, i);
            weight *= f->weights[cell];
        }
        out[0] += weight;
        if (all_marginals)
            for (size_t i = 0; i < f->model.factor_count; ++i)
                out[1 + factor_cell(f, point, i)] += weight;
        if (moments) {
            for (size_t i = 0; i < f->model.factor_count; ++i) {
                const size_t cell = factor_cell(f, point, i);
                for (size_t m = 0; m < MOMENTS; ++m)
                    out[1 + m] += weight * f->observation[cell * MOMENTS + m];
            }
        }
    }
}

static void rank_reference(const Fixture *f, size_t limit, int64_t *out)
{
    dsc_require(limit && limit <= LIM, "invalid rank limit");
    Ranked best[LIM];
    size_t chosen = 0;
    for (size_t point = 0; point < ((size_t)1 << f->model.axis_count); ++point) {
        const int64_t cost = cost_at(f, point);
        size_t pos = 0;
        while (pos < chosen && best[pos].cost <= cost)
            ++pos;
        if (pos == limit)
            continue;
        if (chosen < limit)
            ++chosen;
        for (size_t i = chosen - 1; i > pos; --i)
            best[i] = best[i - 1];
        best[pos] = (Ranked){point, cost};
    }
    out[0] = (int64_t)chosen;
    size_t cursor = 1;
    for (size_t i = 0; i < chosen; ++i) {
        out[cursor++] = best[i].cost;
        for (size_t axis = 0; axis < f->model.axis_count; ++axis)
            out[cursor++] = (int64_t)coordinate(f, best[i].point, axis);
    }
}

static void reference(const void *input, size_t op, int64_t *out)
{
    const Fixture *f = input;
    switch ((InfOp)op) {
    case VALIDATE:
        out[0] = validate_reference(&f->model);
        break;
    case BAG:
        bag_reference(&f->model, f->bag_index, out);
        break;
    case PREPARE:
    case CONDITION:
        enumerate_mass(f, out, op == PREPARE, false);
        break;
    case TOTAL:
        out[0] = f->prepared[0];
        break;
    case MARGINAL:
        memcpy(out, f->prepared + 1 + PAIRS * f->bag_index, PAIRS * sizeof *out);
        break;
    case WITNESS:
    case TOPK:
        rank_reference(f, op == WITNESS ? 1 : f->k, out);
        break;
    case STATISTICS:
        memcpy(out, f->statistics, sizeof f->statistics);
        break;
    case NORMALIZE:
        for (size_t i = 0; i < MOMENTS; ++i) {
            const int64_t weight = f->statistics[i + 1];
            int64_t a = f->statistics[0], b = weight < 0 ? -weight : weight;
            while (b) {
                const int64_t remainder = a % b;
                a = b;
                b = remainder;
            }
            out[2 * i] = weight / a;
            out[2 * i + 1] = f->statistics[0] / a;
        }
        break;
    }
}

static void fixture(Fixture *f, InfOp op, size_t scale)
{
    const size_t n = 3 + 2 * scale;
    const bool conditioned = op == CONDITION || op == WITNESS;
    const MeshDomain domain = op == WITNESS || op == TOPK ? MESH_DOMAIN_MINPLUS :
        op == STATISTICS || op == NORMALIZE ? MESH_DOMAIN_Q : MESH_DOMAIN_NAT;
    for (size_t i = 0; i < n; ++i) {
        f->ids[i] = 31 + 4 * i;
        f->arities[i] = 2;
    }
    for (size_t i = 0; i + 1 < n; ++i) {
        f->scopes[i][0] = scale == 1 ? 0 : i;
        f->scopes[i][1] = i + 1;
        const size_t parent = !i || scale == 1 ? 0 : i - 1;
        const size_t skip = conditioned && f->scopes[i][0] == 0;
        f->bags[i] = (MeshInferenceBag){parent, 2 - skip, f->scopes[i] + skip};
        const size_t base = i * PAIRS;
        for (size_t j = 0; j < PAIRS; ++j) {
            f->weights[base + j] = (int64_t)((2 * i + j * j + 2 * j + scale) % 5) +
                (domain == MESH_DOMAIN_MINPLUS ? -2 : 1);
            for (size_t m = 0; m < MOMENTS; ++m)
                f->observation[(base + j) * MOMENTS + m] =
                    (int64_t)((j * (m + 1) + i + m) % 7) - 3;
        }
        f->factors[i] = (MeshInferenceFactor){i, 2, f->scopes[i], PAIRS, f->numbers + base,
            domain == MESH_DOMAIN_Q ? f->observation + base * MOMENTS : NULL};
    }
    dsc_numbers(f->weights, (n - 1) * PAIRS, f->numbers, f->words);
    f->model = (MeshInferenceInput){domain, n, f->ids, f->arities, n - 1, f->bags, n - 1, f->factors,
                                   conditioned, conditioned ? f->scopes[0] : NULL,
                                   domain == MESH_DOMAIN_Q ? MOMENTS : 0};
    f->bag_index = n - 2;
    f->k = 1 + 2 * scale;
    if (op == TOTAL || op == MARGINAL)
        enumerate_mass(f, f->prepared, true, false);
    if (op == STATISTICS || op == NORMALIZE)
        enumerate_mass(f, f->statistics, false, true);
}

static MeshValue *support(MeshContext *ctx, InfOp op, const MeshValue *operand, const MeshAttr *attrs, size_t count)
{
    return dsc_support(ctx, routes[op].pin, routes[op].operation, attrs, count, &operand, 1);
}

static void check_vector(MeshContext *ctx, const MeshValue *value, size_t count,
                         const int64_t *expected, bool fractions)
{
    MeshValueInfo info;
    dsc_ok(ctx, mesh_value_describe(value, &info), "describe inference vector");
    dsc_require(info.logical_axis_count == count, "incorrect inference vector length");
    for (size_t i = 0; i < count; ++i) {
        const MeshAttr index = dsc_u64("index", i);
        MeshValue *entry = dsc_support(ctx, "mesh.vector.entry.v1", "vector.entry", &index, 1, &value, 1);
        if (fractions)
            dsc_fraction(ctx, entry, expected[2 * i], expected[2 * i + 1]);
        else
            dsc_integer(ctx, entry, expected[i]);
        mesh_value_release(entry);
    }
}

static void verify(MeshContext *ctx, const Fixture *f, InfOp op, const MeshValue *value,
                   const int64_t *expected, size_t count)
{
    switch (op) {
    case VALIDATE:
        dsc_require(expected[0] == 1, "reference rejects certificate");
        for (size_t i = 0; i < f->model.bag_count; ++i) {
            int64_t words[7];
            bag_reference(&f->model, i, words);
            const MeshAttr bag = dsc_u64("bag", i);
            MeshValue *actual = support(ctx, BAG, value, &bag, 1);
            dsc_data(ctx, actual, "array/row-major-u64", words, (5 + (size_t)words[4]) * sizeof *words);
            mesh_value_release(actual);
        }
        break;
    case PREPARE: {
        MeshValue *total = support(ctx, TOTAL, value, NULL, 0);
        dsc_integer(ctx, total, expected[0]);
        mesh_value_release(total);
        for (size_t i = 0; i < f->model.bag_count; ++i) {
            const MeshAttr attrs[] = {dsc_u64("bag", i), dsc_u64("length", PAIRS)};
            MeshValue *marginal = support(ctx, MARGINAL, value, attrs, 2);
            check_vector(ctx, marginal, PAIRS, expected + 1 + PAIRS * i, false);
            mesh_value_release(marginal);
        }
        break;
    }
    case TOTAL: case CONDITION:
        dsc_integer(ctx, value, expected[0]);
        break;
    case MARGINAL: case STATISTICS:
        check_vector(ctx, value, count, expected, false);
        break;
    case NORMALIZE:
        check_vector(ctx, value, MOMENTS, expected, true);
        break;
    case WITNESS: {
        MeshBlob blob = dsc_export(ctx, value, "array/row-major-u64");
        const uint64_t *words = blob.data;
        dsc_require(blob.size == count * sizeof *words && words[0] == 1 &&
                    words[1] == (uint64_t)expected[1], "wrong witness size or cost");
        size_t point = 0;
        for (size_t i = 0; i < f->model.axis_count; ++i) {
            dsc_require(words[i + 2] <= 1, "nonbinary witness");
            point = 2 * point + (size_t)words[i + 2];
        }
        dsc_require(cost_at(f, point) == expected[1], "nonoptimal witness");
        mesh_blob_release(ctx, &blob);
        break;
    }
    case BAG: case TOPK:
        dsc_data(ctx, value, "array/row-major-u64", expected, count * sizeof *expected);
        break;
    }
}

static void run(InfOp op, size_t scale)
{
    Fixture f = {0};
    fixture(&f, op, scale);
    MeshContext *ctx = dsc_context();
    const char *format = op == VALIDATE ? "inference.input@1" :
        (op == TOTAL || op == MARGINAL || op == STATISTICS || op == NORMALIZE) ?
        "inference.messages@1" : "inference.tree@1";
    MeshValue *input = dsc_import(ctx, format, &f.model, sizeof f.model);
    const MeshValue *operand = input;
    const MeshAttr attrs[] = {op == TOPK ? dsc_u64("k", f.k) : dsc_u64("bag", f.bag_index),
                              dsc_u64("length", PAIRS)};
    size_t attr_count = 0, count = 1, scratch = 0;
    switch (op) {
    case VALIDATE: scratch = f.model.bag_count * sizeof(bool); break;
    case BAG: count = 6; attr_count = 1; break;
    case PREPARE: count = 1 + PAIRS * f.model.bag_count; break;
    case MARGINAL: count = PAIRS; attr_count = 2; break;
    case CONDITION: break;
    case WITNESS: count = 2 + f.model.axis_count; scratch = sizeof(Ranked); break;
    case STATISTICS: count = 1 + MOMENTS; break;
    case NORMALIZE: count = 2 * MOMENTS; break;
    case TOPK: count = 1 + f.k * (1 + f.model.axis_count); scratch = f.k * sizeof(Ranked); attr_count = 1; break;
    case TOTAL: break;
    }
    dsc_require(count <= DSC_MAX_ANSWER, "oversized reference result");
    int64_t expected[DSC_MAX_ANSWER];
    reference(&f, op, expected);
    MeshValue *out = dsc_measure(ctx, &routes[op], scale, attr_count ? attrs : NULL, attr_count, &operand, 1);
    verify(ctx, &f, op, out, expected, count);
    dsc_report(&routes[op], scale, "axes", f.model.axis_count, reference, &f, op, expected, count, scratch);
    mesh_value_release(out);
    mesh_value_release(input);
    dsc_ok(ctx, mesh_context_destroy(ctx), "destroy context");
}

int main(void)
{
    for (size_t op = 0; op < sizeof routes / sizeof *routes; ++op)
        if (dsc_selected(&routes[op]))
            for (size_t scale = 0; scale < sizeof dsc_scales / sizeof *dsc_scales; ++scale)
                run((InfOp)op, scale);
    return 0;
}
