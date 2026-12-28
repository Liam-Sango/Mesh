/* Explicit word, orbit, subset and independent-set comparisons. */
#include <mesh/formats/symmetry.h>
#include "dsc_grid.h"

typedef enum {
    HIST_SUM, HIST_MIN, HIST_MAX, HIST_ARGMIN, HIST_ARGMAX, ORBITS, ZETA, MOBIUS,
    GRAPH_INDEPENDENT, GRAPH_BASIS, LINEAR_INDEPENDENT, LINEAR_BASIS,
} CombOp;

#define R(pin, req, method, scope) {pin ".v1", req, method, scope}
static const DscRoute routes[] = {
    [HIST_SUM] = R("S61.histogram.sum", "histogram.sum", "labelled_ternary_word_enumeration", "sum over labelled words"),
    [HIST_MIN] = R("S61.histogram.min", "histogram.min", "lexical_histogram_scan", "minimum table entry"),
    [HIST_MAX] = R("S61.histogram.max", "histogram.max", "lexical_histogram_scan", "maximum table entry"),
    [HIST_ARGMIN] = R("S61.histogram.argmin", "histogram.argmin", "lexical_histogram_scan_with_unpack", "first minimizing sorted word"),
    [HIST_ARGMAX] = R("S61.histogram.argmax", "histogram.argmax", "lexical_histogram_scan_with_unpack", "first maximizing sorted word"),
    [ORBITS] = R("S63.group.orbits", "group.orbits", "orbit_marking_over_colorings", "number of distinct coloring orbits"),
    [ZETA] = R("S94.subset.zeta", "subset.zeta", "explicit_submask_sum", "complete zeta vector"),
    [MOBIUS] = R("S94.subset.mobius", "subset.mobius", "signed_explicit_submask_sum", "complete Mobius vector"),
    [GRAPH_INDEPENDENT] = R("S95.matroid.graphic_independent", "matroid.graphic_independent", "exhaustive_forest_weight_search", "maximum weight forest incidence vector"),
    [GRAPH_BASIS] = R("S95.matroid.graphic_basis", "matroid.graphic_basis", "exhaustive_spanning_forest_search", "maximum weight spanning forest incidence vector"),
    [LINEAR_INDEPENDENT] = R("S95.matroid.linear_independent", "matroid.linear_independent", "exhaustive_gram_minor_search", "maximum weight independent columns incidence vector"),
    [LINEAR_BASIS] = R("S95.matroid.linear_basis", "matroid.linear_basis", "exhaustive_gram_basis_search", "maximum weight basis incidence vector"),
};
#undef R

enum { MAX_SIZE = 9, MAX_RANK = 4, MAX_HIST = 36, MAX_SUBSETS = 128 };

typedef struct {
    size_t size, rank, vertices, count;
    size_t permutations[MAX_SIZE * MAX_SIZE];
    int64_t weights[MAX_SIZE], graph[1 + 2 * MAX_SIZE], matrix[MAX_SIZE * MAX_RANK];
    int64_t table[MAX_SUBSETS];
} Fixture;

static size_t hist_index(size_t n, size_t h0, size_t h1)
{
    return h0 * (2 * n + 3 - h0) / 2 + h1;
}

static void histogram_reference(const Fixture *f, CombOp op, int64_t *out)
{
    if (op == HIST_SUM) {
        out[0] = 0;
        for (size_t x = 0; x < f->count; ++x) {
            size_t h0 = 0, h1 = 0, word = x;
            for (size_t i = 0; i < f->size; ++i, word /= 3) {
                h0 += word % 3 == 0;
                h1 += word % 3 == 1;
            }
            out[0] += f->table[hist_index(f->size, h0, h1)];
        }
        return;
    }
    const bool maximize = op == HIST_MAX || op == HIST_ARGMAX;
    int64_t best = maximize ? INT64_MIN : INT64_MAX;
    size_t zeros = 0, ones = 0;
    for (size_t h0 = 0; h0 <= f->size; ++h0)
        for (size_t h1 = 0; h1 <= f->size - h0; ++h1) {
            const int64_t value = f->table[hist_index(f->size, h0, h1)];
            if (maximize ? value > best : value < best) {
                best = value;
                zeros = h0;
                ones = h1;
            }
        }
    if (op == HIST_ARGMIN || op == HIST_ARGMAX)
        for (size_t i = 0; i < f->size; ++i)
            out[i] = i < zeros ? 0 : i < zeros + ones ? 1 : 2;
    else
        out[0] = best;
}

static void orbit_reference(const Fixture *f, int64_t *out)
{
    dsc_require(f->count <= (1u << MAX_SIZE), "oversized orbit table");
    uint8_t marked[1u << MAX_SIZE];
    memset(marked, 0, f->count * sizeof *marked);
    out[0] = 0;
    for (size_t word = 0; word < f->count; ++word) {
        if (marked[word])
            continue;
        ++out[0];
        for (size_t g = 0; g < f->size; ++g) {
            size_t member = 0;
            for (size_t i = 0; i < f->size; ++i)
                member |= ((word >> i) & 1u) << f->permutations[g * f->size + i];
            marked[member] = 1;
        }
    }
}

static size_t popcount(size_t mask)
{
    size_t n = 0;
    for (; mask; mask &= mask - 1)
        ++n;
    return n;
}

static void transform_reference(const Fixture *f, CombOp op, int64_t *out)
{
    for (size_t mask = 0; mask < f->count; ++mask) {
        int64_t sum = 0;
        size_t sub = mask;
        for (;;) {
            const bool negate = op == MOBIUS && (popcount(mask ^ sub) % 2 != 0);
            sum += negate ? -f->table[sub] : f->table[sub];
            if (!sub)
                break;
            sub = (sub - 1) & mask;
        }
        out[mask] = sum;
    }
}

static bool acyclic(const Fixture *f, size_t mask, size_t edges)
{
    size_t unseen = ((size_t)1 << f->vertices) - 1, components = 0;
    while (unseen) {
        size_t connected = unseen & (~unseen + 1), old;
        do {
            old = connected;
            for (size_t i = 0; i < f->size; ++i) {
                if (!((mask >> i) & 1u))
                    continue;
                const size_t endpoints = ((size_t)1 << f->graph[2 * i + 1]) |
                    ((size_t)1 << f->graph[2 * i + 2]);
                if (connected & endpoints)
                    connected |= endpoints;
            }
        } while (old != connected);
        unseen &= ~connected;
        ++components;
    }
    return f->vertices - components == edges;
}

static int64_t determinant(const int64_t *matrix, size_t n, size_t available)
{
    if (!available)
        return 1;
    int64_t value = 0;
    const size_t row = n - popcount(available);
    int sign = 1;
    for (size_t col = 0; col < n; ++col) {
        const size_t bit = (size_t)1 << col;
        if (!(available & bit))
            continue;
        value += sign * matrix[row * n + col] * determinant(matrix, n, available ^ bit);
        sign = -sign;
    }
    return value;
}

static bool independent(const Fixture *f, size_t mask, size_t size)
{
    dsc_require(f->rank <= MAX_RANK && size <= f->rank, "oversized Gram matrix");
    int64_t gram[MAX_RANK * MAX_RANK];
    size_t columns[MAX_RANK], n = 0;
    for (size_t col = 0; col < f->size; ++col)
        if ((mask >> col) & 1u)
            columns[n++] = col;
    for (size_t i = 0; i < size; ++i)
        for (size_t j = 0; j < size; ++j) {
            int64_t cell = 0;
            for (size_t k = 0; k < f->rank; ++k)
                cell += f->matrix[columns[i] * f->rank + k] * f->matrix[columns[j] * f->rank + k];
            gram[i * size + j] = cell;
        }
    return determinant(gram, size, ((size_t)1 << size) - 1) != 0;
}

static void matroid_reference(const Fixture *f, CombOp op, int64_t *out)
{
    const bool basis = op == GRAPH_BASIS || op == LINEAR_BASIS;
    const bool graphic = op <= GRAPH_BASIS;
    int64_t optimum = INT64_MIN;
    size_t selected = 0, rank = 0;
    for (size_t mask = 0; mask < ((size_t)1 << f->size); ++mask) {
        const size_t count = popcount(mask);
        if (count > f->rank || (basis && count < f->rank) ||
            !(graphic ? acyclic(f, mask, count) : independent(f, mask, count)))
            continue;
        if (count > rank)
            rank = count;
        int64_t weight = 0;
        for (size_t i = 0; i < f->size; ++i)
            if ((mask >> i) & 1u)
                weight += f->weights[i];
        if (weight > optimum) {
            selected = mask;
            optimum = weight;
        }
    }
    dsc_require(rank == f->rank && optimum != INT64_MIN, "wrong fixture rank");
    for (size_t i = 0; i < f->size; ++i)
        out[i] = (int64_t)((selected >> i) & 1u);
}

static void reference(const void *data, size_t op, int64_t *out)
{
    const Fixture *f = data;
    if (op <= HIST_ARGMAX)
        histogram_reference(f, (CombOp)op, out);
    else if (op == ORBITS)
        orbit_reference(f, out);
    else if (op <= MOBIUS)
        transform_reference(f, (CombOp)op, out);
    else
        matroid_reference(f, (CombOp)op, out);
}

static void fixture(Fixture *f, CombOp op, size_t scale)
{
    if (op <= HIST_ARGMAX) {
        f->size = 3 + 2 * scale;
        f->count = 1;
        for (size_t i = 0; i < f->size; ++i)
            f->count *= 3;
        for (size_t h0 = 0; h0 <= f->size; ++h0)
            for (size_t h1 = 0; h1 <= f->size - h0; ++h1)
                f->table[hist_index(f->size, h0, h1)] = (int64_t)((3 * h0 + 5 * h1 + scale) % 11) - 5;
    } else if (op == ORBITS) {
        f->size = 5 + 2 * scale;
        f->count = (size_t)1 << f->size;
        for (size_t g = 0; g < f->size; ++g)
            for (size_t i = 0; i < f->size; ++i)
                f->permutations[g * f->size + i] = (i + g) % f->size;
    } else if (op <= MOBIUS) {
        f->size = 3 + 2 * scale;
        f->count = (size_t)1 << f->size;
        for (size_t i = 0; i < f->count; ++i)
            f->table[i] = (int64_t)((i * 11 + i / 3 + scale) % 17) - 8;
    } else {
        f->size = 5 + 2 * scale;
        f->rank = op <= GRAPH_BASIS ? 3 + scale : 2 + scale;
        f->vertices = f->rank + 1;
        f->graph[0] = (int64_t)f->vertices;
        for (size_t i = 0; i < f->size; ++i) {
            const int64_t cost = (int64_t)(UINT64_C(1) << i);
            f->weights[i] = (i + scale) % 3 == 0 ? -cost : cost;
            f->graph[2 * i + 1] = (int64_t)(i < f->rank ? i : (2 * i) % f->vertices);
            f->graph[2 * i + 2] = (int64_t)(i < f->rank ? i + 1 : (3 * i + 1) % f->vertices);
            for (size_t r = 0; op >= LINEAR_INDEPENDENT && r < f->rank; ++r)
                f->matrix[i * f->rank + r] = i < f->rank ? (int64_t)(r == i) :
                    (int64_t)((i + r * r + r * i + scale) % 3) - 1;
        }
    }
}

static void run(CombOp op, size_t scale)
{
    Fixture f = {0};
    fixture(&f, op, scale);
    MeshContext *ctx = dsc_context();
    MeshValue *left = NULL, *right = NULL;
    size_t answers = 1, scratch = 0;
    const char *axis;
    const bool argument = op == HIST_ARGMIN || op == HIST_ARGMAX;
    if (op <= HIST_ARGMAX) {
        const size_t cells = (f.size + 1) * (f.size + 2) / 2;
        MeshNumberInput numbers[MAX_HIST];
        uint32_t words[MAX_HIST];
        dsc_numbers(f.table, cells, numbers, words);
        const MeshHistogramInput input = {f.size, 3, cells, numbers};
        left = dsc_import(ctx, "histogram@1", &input, sizeof input);
        axis = "word_length";
        if (argument)
            answers = f.size;
    } else if (op == ORBITS) {
        const MeshActionInput input = {MESH_ACTION_COLORINGS, f.size, f.size, f.permutations, 2};
        left = dsc_import(ctx, "group.action@1", &input, sizeof input);
        axis = "positions";
        scratch = f.count * sizeof(uint8_t);
    } else if (op <= MOBIUS) {
        left = dsc_import_q_vector(ctx, f.table, f.count);
        axis = "set_elements";
        answers = f.count;
    } else {
        const bool graphic = op <= GRAPH_BASIS;
        left = dsc_import_q_vector(ctx, graphic ? f.graph : f.matrix, graphic ? 1 + 2 * f.size : f.rank * f.size);
        right = dsc_import_q_vector(ctx, f.weights, f.size);
        axis = "ground_set_size";
        answers = f.size;
        if (!graphic)
            scratch = f.rank * f.rank * sizeof(int64_t) + f.rank * sizeof(size_t);
    }
    const MeshAttr rank = dsc_u64("rank", f.rank);
    dsc_require(answers <= DSC_MAX_ANSWER, "oversized reference result");
    int64_t expected[DSC_MAX_ANSWER];
    reference(&f, op, expected);
    const MeshValue *args[] = {left, right};
    MeshValue *out = dsc_measure(ctx, &routes[op], scale, right ? &rank : NULL, right != NULL, args, right ? 2 : 1);
    if (argument) {
        dsc_data(ctx, out, "array/row-major-u64", expected, answers * sizeof *expected);
    } else if (op >= ZETA) {
        int64_t actual[DSC_MAX_ANSWER];
        dsc_read_vector(ctx, out, actual, answers);
        dsc_require(!memcmp(expected, actual, answers * sizeof *expected), "wrong combinatorial vector");
    } else {
        dsc_integer(ctx, out, expected[0]);
    }
    dsc_report(&routes[op], scale, axis, f.size, reference, &f, op, expected, answers, scratch);
    mesh_value_release(out);
    mesh_value_release(right);
    mesh_value_release(left);
    dsc_ok(ctx, mesh_context_destroy(ctx), "destroy context");
}

int main(void)
{
    for (size_t op = 0; op < sizeof routes / sizeof *routes; ++op)
        if (dsc_selected(&routes[op]))
            for (size_t scale = 0; scale < sizeof dsc_scales / sizeof *dsc_scales; ++scale)
                run((CombOp)op, scale);
    return 0;
}
