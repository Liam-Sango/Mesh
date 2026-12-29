/* S29 — bounded depth interactions. */
/* Solve (I−N)x = f with Boolean edge variables. Strict layers imply that N^(d+1) vanishes at
 * depth d. Every edge must increase the layer. Rows and layers must be ordered. Repeated
 * variables collapse by x² = x. */
/* Each component has at most Σ binom(n,j) supports for j from 0 to min(n,d). The path count can
 * tighten this bound. Merging and coefficient growth also cost work. */

#include "api/native.h"
#include "specialists/algebra/symbolic.h"
#include "core/vector.h"

#include <mesh/formats/simulation.h>
#include <string.h>

enum { MESH_LAYER_ROWS = 0, MESH_LAYER_VARIABLES = 1, MESH_LAYER_DEPTH = 2, MESH_LAYER_CAPACITY = 3 };

typedef struct {
    size_t col, variable;
    MeshNum coefficient;
} Edge;

typedef struct {
    size_t *offsets;
    MeshNum *forcing;
    Edge *edges;
} Layered;

typedef struct {
    /* Each row occupies a fixed-capacity slice of both term arrays.
     * The count delimits the sorted support prefix. */
    size_t *counts;
    uint64_t *supports;
    MeshNum *coefficients;
} PolynomialVector;

extern const MeshNativeModule mesh_interaction_module;

static size_t mask_words(size_t variables)
{
    return variables / 64 + (variables % 64 != 0);
}

static void *allocate_array(MeshContext *ctx, size_t count, size_t width, MeshApiStatus *status)
{
    if (*status != MESH_OK || count == 0)
        return NULL;
    size_t bytes;
    if (!mesh_api_mul_size(count, width, &bytes)) {
        *status = MESH_BUDGET;
        return NULL;
    }
    void *out = NULL;
    const bool v2 = mesh_api_v2(ctx);
    if (!v2)
        *status = mesh_api_charge(ctx, bytes);
    if (*status == MESH_OK)
        *status = mesh_api_alloc(ctx, bytes, &out);
    if (*status == MESH_OK && v2) {
        *status = mesh_api_charge(ctx, mesh_api_byte_work(bytes));
        if (*status != MESH_OK) {
            mesh_api_free(ctx, out, bytes);
            return NULL;
        }
    }
    if (*status == MESH_OK)
        memset(out, 0, bytes);
    return out;
}

static void clear_family(MeshValue *value)
{
    MeshContext *ctx = value->context;
    Layered *family = value->data.native.payload;
    const size_t n = value->meta.layout[MESH_LAYER_ROWS], edges = value->meta.info.terms_upper;
    if (family->forcing) {
        for (size_t i = 0; i < n; ++i)
            mesh_num_clear(ctx, &family->forcing[i]);
        mesh_api_free(ctx, family->forcing, n * sizeof(MeshNum));
    }
    if (family->edges) {
        for (size_t i = 0; i < edges; ++i)
            mesh_num_clear(ctx, &family->edges[i].coefficient);
        mesh_api_free(ctx, family->edges, edges * sizeof(Edge));
    }
    mesh_api_free(ctx, family->offsets, (n + 1) * sizeof(size_t));
}

static void clear_response(MeshValue *value)
{
    PolynomialVector *response = value->data.native.payload;
    MeshContext *ctx = value->context;
    const size_t n = value->meta.layout[MESH_LAYER_ROWS], cells = n * value->meta.layout[MESH_LAYER_CAPACITY];
    const size_t words = mask_words(value->meta.layout[MESH_LAYER_VARIABLES]);
    if (response->coefficients) {
        for (size_t i = 0; i < cells; ++i)
            mesh_num_clear(ctx, &response->coefficients[i]);
        mesh_api_free(ctx, response->coefficients, cells * sizeof(MeshNum));
    }
    mesh_api_free(ctx, response->counts, n * sizeof(size_t));
    mesh_api_free(ctx, response->supports, cells * words * sizeof(uint64_t));
}

static MeshApiStatus import_family(MeshContext *ctx, const MeshNilpotentFamilyInput *spec, MeshValue **out)
{
    const MeshDomain d = spec->domain;
    const size_t n = spec->dimension;
    if ((d != MESH_DOMAIN_Z && d != MESH_DOMAIN_Q) || (n && (!spec->forcing || !spec->layers)) ||
        (spec->edge_count && !spec->edges))
        return MESH_INVALID;
    size_t extra, edge_bytes, offsets;
    if (!mesh_api_mul_size(spec->edge_count, sizeof(Edge), &edge_bytes) ||
        !mesh_api_add_size(n, 1, &offsets) || !mesh_api_mul_size(offsets, sizeof(size_t), &offsets) ||
        !mesh_api_mul_size(n, sizeof(MeshNum), &extra) || !mesh_api_add_size(extra, edge_bytes, &extra) ||
        !mesh_api_add_size(extra, offsets, &extra))
        return MESH_BUDGET;
    MeshMetadata meta =
        mesh_api_metadata(MESH_KIND_NILPOTENT_FAMILY, sizeof(Layered), spec->variable_count, 0);
    meta.layout[MESH_LAYER_ROWS] = n;
    meta.layout[MESH_LAYER_VARIABLES] = spec->variable_count;
    meta.layout[MESH_LAYER_DEPTH] = n ? (n - 1 < spec->max_depth ? n - 1 : spec->max_depth) : 0;
    meta.info.domain = d;
    meta.info.coefficient_bits_upper = 0;
    meta.info.terms_upper = spec->edge_count;
    if (!mesh_api_add_size(meta.retained_bytes, extra, &meta.retained_bytes))
        return MESH_BUDGET;
    MeshValue *value = NULL;
    MeshApiStatus status = mesh_native_new(ctx, &meta, sizeof(Layered), &value);
    if (status != MESH_OK)
        return status;
    Layered *data = value->data.native.payload;
    data->offsets = allocate_array(ctx, n + 1, sizeof *data->offsets, &status);
    /* Acquire the cleanup visits before either array becomes reachable. */
    if (status == MESH_OK && mesh_api_v2(ctx))
        status = mesh_api_charge(ctx, n);
    data->forcing = allocate_array(ctx, n, sizeof *data->forcing, &status);
    if (status == MESH_OK && mesh_api_v2(ctx))
        status = mesh_api_charge(ctx, spec->edge_count);
    data->edges = allocate_array(ctx, spec->edge_count, sizeof *data->edges, &status);
    size_t e = 0, bits = 0, heap = 0;
    for (size_t i = 0; status == MESH_OK && i < n; ++i) {
        if (mesh_api_v2(ctx) && (status = mesh_api_charge(ctx, 1)) != MESH_OK)
            break;
        if (spec->layers[i] > spec->max_depth || (i && spec->layers[i - 1] > spec->layers[i])) {
            status = MESH_INVALID;
            break;
        }
        data->offsets[i] = e;
        status = mesh_num_import(ctx, d, &spec->forcing[i], &data->forcing[i]);
        if (status != MESH_OK)
            break;
        const size_t b = mesh_num_bits(d, &data->forcing[i]);
        if (b > bits)
            bits = b;
        if (!mesh_api_add_size(heap, mesh_num_heap_bytes(&data->forcing[i]), &heap))
            status = MESH_BUDGET;
        while (status == MESH_OK && e < spec->edge_count && spec->edges[e].row == i) {
            if (mesh_api_v2(ctx) && (status = mesh_api_charge(ctx, 1)) != MESH_OK)
                break;
            const MeshNilpotentEdgeInput *source = &spec->edges[e];
            if (source->col >= n || source->col <= i || source->variable >= spec->variable_count ||
                spec->layers[source->col] <= spec->layers[i]) {
                status = MESH_INVALID;
                break;
            }
            Edge *edge = &data->edges[e++];
            edge->col = source->col;
            edge->variable = source->variable;
            status = mesh_num_import(ctx, d, &source->coefficient, &edge->coefficient);
            const size_t width = mesh_num_bits(d, &edge->coefficient);
            if (width > bits)
                bits = width;
            if (!mesh_api_add_size(heap, mesh_num_heap_bytes(&edge->coefficient), &heap))
                status = MESH_BUDGET;
        }
    }
    if (status == MESH_OK && e != spec->edge_count)
        status = MESH_INVALID;
    if (status == MESH_OK) {
        data->offsets[n] = e;
        size_t *counts = allocate_array(ctx, n, sizeof *counts, &status);
        if (status == MESH_OK) {
            size_t max_paths = 0;
            for (size_t i = n; status == MESH_OK && i-- > 0;) {
                if (mesh_api_v2(ctx) && (status = mesh_api_charge(ctx, 1)) != MESH_OK)
                    break;
                counts[i] = !mesh_num_is_zero(d, &data->forcing[i]);
                for (size_t j = data->offsets[i]; j < data->offsets[i + 1]; ++j) {
                    if (mesh_api_v2(ctx) && (status = mesh_api_charge(ctx, 2)) != MESH_OK)
                        break;
                    const size_t paths = counts[data->edges[j].col];
                    if (!mesh_api_add_size(counts[i], paths, &counts[i]))
                        counts[i] = SIZE_MAX;
                }
                if (counts[i] > max_paths)
                    max_paths = counts[i];
            }
            value->meta.layout[MESH_LAYER_CAPACITY] = max_paths;
        }
        mesh_api_free(ctx, counts, n * sizeof(size_t));
    }
    if (status == MESH_OK &&
        !mesh_api_add_size(value->meta.retained_bytes, heap, &value->meta.retained_bytes))
        status = MESH_BUDGET;
    if (status == MESH_OK)
        value->meta.info.stored_bytes = value->meta.retained_bytes - sizeof *value;
    value->meta.info.coefficient_bits_upper = bits;
    if (status == MESH_OK)
        *out = value;
    else
        mesh_value_release(value);
    return status;
}

static size_t bit_count(size_t n)
{
    size_t bits = 0;
    while (n) {
        ++bits;
        n >>= 1;
    }
    return bits;
}

static size_t gcd(size_t a, size_t b)
{
    while (b) {
        const size_t next = a % b;
        a = b;
        b = next;
    }
    return a;
}

static size_t support_limit(size_t variables, size_t depth, size_t paths)
{
    if (!paths)
        return 0;
    size_t choose = 1, total = 1;
    if (depth > variables)
        depth = variables;
    for (size_t j = 1; j <= depth && total < paths; ++j) {
        size_t numerator = variables - j + 1, denominator = j;
        const size_t common = gcd(numerator, denominator);
        numerator /= common;
        denominator /= common;
        if (!mesh_api_mul_size(choose / denominator, numerator, &choose) ||
            !mesh_api_add_size(total, choose, &total))
            return paths;
    }
    return total < paths ? total : paths;
}

static MeshApiStatus response_meta(const MeshMetadata *in, MeshMetadata *out, MeshApiBound *bound)
{
    const size_t n = in->layout[MESH_LAYER_ROWS], v = in->layout[MESH_LAYER_VARIABLES],
                 depth = in->layout[MESH_LAYER_DEPTH], edges = in->info.terms_upper;
    const size_t upper = support_limit(v, depth, in->layout[MESH_LAYER_CAPACITY]), words = mask_words(v);
    size_t bits, path_bits, width = in->info.coefficient_bits_upper;
    if (!mesh_api_mul_size(width, depth + 1, &bits) ||
        !mesh_api_mul_size(bit_count(edges), depth, &path_bits) ||
        !mesh_api_add_size(path_bits, bit_count(depth) + 1, &path_bits) ||
        !mesh_api_add_size(bits, path_bits, &bits))
        return MESH_BUDGET;
    if (in->info.domain == MESH_DOMAIN_Q) {
        size_t denominators;
        if (!mesh_api_add_size(n, edges, &denominators) ||
            !mesh_api_mul_size(denominators, width, &denominators) ||
            !mesh_api_add_size(denominators, bits, &bits))
            return MESH_BUDGET;
    }
    size_t cells, heap, retained, mask_size, work, scratch, ops;
    if (!mesh_api_mul_size(n, upper, &cells) || !mesh_api_mul_size(words, sizeof(uint64_t), &mask_size) ||
        !mesh_api_add_size(mask_size, sizeof(MeshNum), &retained) ||
        !mesh_api_mul_size(cells, retained, &retained) || !mesh_api_mul_size(n, sizeof(size_t), &scratch) ||
        !mesh_api_add_size(retained, scratch, &retained) ||
        !mesh_num_heap_bound(in->info.domain, bits, cells, &heap) ||
        !mesh_api_add_size(retained, heap, &retained))
        return MESH_BUDGET;
    *out = mesh_api_metadata(MESH_KIND_POLYNOMIAL_VECTOR, sizeof(PolynomialVector), v, 0);
    out->info.domain = in->info.domain;
    out->info.terms_upper = cells;
    out->info.coefficient_bits_upper = bits;
    out->layout[MESH_LAYER_ROWS] = n;
    out->layout[MESH_LAYER_VARIABLES] = v;
    out->layout[MESH_LAYER_DEPTH] = depth;
    out->layout[MESH_LAYER_CAPACITY] = upper;
    if (!mesh_api_add_size(out->retained_bytes, retained, &out->retained_bytes) ||
        !mesh_num_bound(in->info.domain, bits, &work, &scratch) || !mesh_api_add_size(upper, 1, &ops) ||
        !mesh_api_mul_size(ops, edges, &ops) || !mesh_api_add_size(ops, n, &ops) ||
        !mesh_api_mul_size(mask_size + sizeof(MeshNum), upper, &retained) ||
        !mesh_api_add_size(work, retained, &work) || !mesh_api_mul_size(work, ops, &work) ||
        !mesh_api_add_size(work, out->retained_bytes, &work) || !mesh_api_add_size(work, 1024, &work) ||
        !mesh_api_mul_size(scratch, 8, &scratch) ||
        !mesh_api_add_size(scratch, out->retained_bytes, &scratch) ||
        !mesh_api_add_size(scratch, mask_size, &scratch))
        return MESH_BUDGET;
    /* The published polynomial includes its owned arrays in stored_bytes. */
    out->info.stored_bytes = out->retained_bytes - sizeof(MeshValue);
    *bound = (MeshApiBound){work, scratch};
    return MESH_OK;
}

static const uint64_t *support_at(const PolynomialVector *vector, size_t i, size_t words)
{
    return words ? vector->supports + i * words : NULL;
}

static int compare_support(MeshContext *ctx, const uint64_t *a, const uint64_t *b, size_t words,
                           MeshApiStatus *status)
{
    while (words) {
        if (mesh_api_v2(ctx) && (*status = mesh_api_charge(ctx, 2)) != MESH_OK)
            return 0;
        --words;
        if (a[words] != b[words])
            return a[words] < b[words] ? -1 : 1;
    }
    return 0;
}

/* A new support takes ownership of the coefficient. A merge leaves the
 * argument owned by the caller and replaces the existing cell with its sum. */
static MeshApiStatus insert(MeshContext *ctx, MeshDomain domain, PolynomialVector *vector, size_t row,
                            size_t cap, size_t words, const uint64_t *support, MeshNum *coefficient)
{
    if (mesh_num_is_zero(domain, coefficient))
        return MESH_OK;
    const size_t base = row * cap;
    const size_t count = vector->counts[row];
    size_t index = 0;
    int order = -1;
    for (; index < count; ++index) {
        MeshApiStatus status = mesh_api_v2(ctx) ? mesh_api_charge(ctx, 1) : MESH_OK;
        if (status != MESH_OK)
            return status;
        order = compare_support(ctx, support_at(vector, base + index, words), support, words, &status);
        if (status != MESH_OK)
            return status;
        if (order >= 0)
            break;
    }
    MeshNum *cells = vector->coefficients + base;
    uint64_t *masks = words ? vector->supports + base * words : NULL;
    if (index < count && order == 0) {
        MeshNum merged = {0};
        MeshApiStatus status = mesh_num_add(ctx, domain, &cells[index], coefficient, &merged);
        if (status != MESH_OK)
            return status;
        mesh_num_clear(ctx, &cells[index]);
        if (mesh_num_is_zero(domain, &merged)) {
            mesh_num_clear(ctx, &merged);
            const size_t rest = count - index - 1;
            if (mesh_api_v2(ctx)) {
                status = mesh_api_charge(ctx, mesh_api_byte_work(rest * words * sizeof(uint64_t)) +
                                               mesh_api_byte_work(rest * sizeof(MeshNum)));
                if (status != MESH_OK)
                    return status;
            }
            if (words)
                memmove(masks + index * words, masks + (index + 1) * words, rest * words * sizeof(uint64_t));
            memmove(cells + index, cells + index + 1, rest * sizeof(MeshNum));
            cells[count - 1] = (MeshNum){0};
            --vector->counts[row];
        } else {
            cells[index] = merged;
        }
        return MESH_OK;
    }
    if (count == cap)
        return MESH_BUDGET;
    if (mesh_api_v2(ctx)) {
        const size_t moved = count - index;
        MeshApiStatus status = mesh_api_charge(ctx, mesh_api_byte_work((moved + 1) * words * sizeof(uint64_t)) +
                                                    mesh_api_byte_work(moved * sizeof(MeshNum)));
        if (status != MESH_OK)
            return status;
    }
    if (words) {
        memmove(masks + (index + 1) * words, masks + index * words,
                (count - index) * words * sizeof(uint64_t));
        memcpy(masks + index * words, support, words * sizeof(uint64_t));
    }
    memmove(cells + index + 1, cells + index, (count - index) * sizeof(MeshNum));
    cells[index] = *coefficient;
    *coefficient = (MeshNum){0};
    ++vector->counts[row];
    return MESH_OK;
}

/* Process rows backwards so each dependency is ready. Set the edge variable’s bit
 * even if already present. Insertion merges equal supports before earlier rows use them. */
static MeshApiStatus layer_solve(MeshContext *ctx, const MeshValue *input, const MeshMetadata *meta,
                                 MeshValue **out)
{
    const Layered *family = input->data.native.payload;
    const MeshDomain d = meta->info.domain;
    const size_t n = meta->layout[MESH_LAYER_ROWS], cap = meta->layout[MESH_LAYER_CAPACITY],
                 words = mask_words(meta->layout[MESH_LAYER_VARIABLES]);
    const size_t cells = n * cap;
    MeshValue *value = NULL;
    MeshApiStatus status = mesh_native_new(ctx, meta, sizeof(PolynomialVector), &value);
    if (status != MESH_OK)
        return status;
    PolynomialVector *vector = value->data.native.payload;
    vector->counts = allocate_array(ctx, n, sizeof *vector->counts, &status);
    if (status == MESH_OK && mesh_api_v2(ctx))
        status = mesh_api_charge(ctx, cells);
    vector->coefficients = allocate_array(ctx, cells, sizeof *vector->coefficients, &status);
    vector->supports = allocate_array(ctx, cells * words, sizeof *vector->supports, &status);
    uint64_t *support = allocate_array(ctx, words, sizeof *support, &status);
    for (size_t i = n; status == MESH_OK && i-- > 0;) {
        if (mesh_api_v2(ctx) && (status = mesh_api_charge(ctx, 1 + mesh_api_byte_work(words * sizeof(uint64_t)))) != MESH_OK)
            break;
        MeshNum constant = {0};
        if (words)
            memset(support, 0, words * sizeof(uint64_t));
        status = mesh_num_copy(ctx, &family->forcing[i], &constant);
        if (status == MESH_OK)
            status = insert(ctx, d, vector, i, cap, words, support, &constant);
        mesh_num_clear(ctx, &constant);
        for (size_t j = family->offsets[i]; status == MESH_OK && j < family->offsets[i + 1]; ++j) {
            if (mesh_api_v2(ctx) && (status = mesh_api_charge(ctx, 1)) != MESH_OK)
                break;
            const Edge *edge = &family->edges[j];
            const size_t offset = edge->col * cap;
            for (size_t r = 0; status == MESH_OK && r < vector->counts[edge->col]; ++r) {
                if (mesh_api_v2(ctx) && (status = mesh_api_charge(ctx, 5 + mesh_api_byte_work(words * sizeof(uint64_t)))) != MESH_OK)
                    break;
                MeshNum product = {0};
                memcpy(support, support_at(vector, offset + r, words), words * sizeof(uint64_t));
                support[edge->variable / 64] |= UINT64_C(1) << (edge->variable % 64);
                status =
                    mesh_num_mul(ctx, d, &edge->coefficient, &vector->coefficients[offset + r], &product);
                if (status == MESH_OK)
                    status = insert(ctx, d, vector, i, cap, words, support, &product);
                mesh_num_clear(ctx, &product);
            }
        }
    }
    if (status == MESH_OK) {
        size_t bits = 0, terms = 0;
        for (size_t i = 0; i < n; ++i) {
            if (mesh_api_v2(ctx) && (status = mesh_api_charge(ctx, 2 + 2 * vector->counts[i])) != MESH_OK)
                break;
            terms += vector->counts[i];
            for (size_t j = 0; j < vector->counts[i]; ++j) {
                const size_t b = mesh_num_bits(d, &vector->coefficients[i * cap + j]);
                if (b > bits)
                    bits = b;
            }
        }
        if (status == MESH_OK) {
            value->meta.info.coefficient_bits_upper = bits;
            value->meta.info.terms_upper = terms;
            value->meta.info.stored_bytes = value->meta.retained_bytes - sizeof *value;
            *out = value;
        }
    }
    if (status != MESH_OK)
        mesh_value_release(value);
    mesh_api_free(ctx, support, words * sizeof(uint64_t));
    return status;
}

static MeshApiStatus interaction_probe(const MeshBuiltinRoute *route, const MeshMetadata *const *inputs,
                                       const MeshRequest *request, MeshMetadata *out, MeshApiBound *bound)
{
    const MeshMetadata *a = inputs[0];
    if (route->output == MESH_KIND_POLYNOMIAL_VECTOR) {
        return request->attr_count ? MESH_INVALID : response_meta(a, out, bound);
    }
    const size_t n = a->layout[MESH_LAYER_ROWS], variables = a->layout[MESH_LAYER_VARIABLES],
                 cap = a->layout[MESH_LAYER_CAPACITY];
    const bool expectation = !strcmp(request->operation_id, "distribution.expectation");
    const MeshDomain domain = expectation ? MESH_DOMAIN_Q : a->info.domain;
    const MeshAttr *first =
        mesh_native_attr(request, expectation ? "numerators" : "indices", MESH_ATTR_U64_LIST);
    if (!first || first->as.u64_list.length != variables || request->attr_count != (expectation ? 2u : 1u))
        return MESH_INVALID;
    size_t bits = a->info.coefficient_bits_upper, growth = 0;
    if (expectation) {
        const MeshAttr *second = mesh_native_attr(request, "denominators", MESH_ATTR_U64_LIST);
        if (!second || second->as.u64_list.length != variables)
            return MESH_INVALID;
        for (size_t i = 0; i < variables; ++i) {
            if (!mesh_api_add_size(growth, bit_count(second->as.u64_list.data[i]), &growth))
                return MESH_BUDGET;
        }
    }
    if (domain == MESH_DOMAIN_Q && !mesh_api_mul_size(bits, cap ? cap : 1, &bits))
        return MESH_BUDGET;
    if (!mesh_api_add_size(bits, growth, &bits) || !mesh_api_add_size(bits, bit_count(cap) + 1, &bits))
        return MESH_BUDGET;
    MeshApiStatus status = mesh_vector_metadata(domain, n, bits, out);
    if (status != MESH_OK)
        return status;
    size_t work, live, instructions, masks;
    if (!mesh_num_bound(domain, bits, &work, &live) ||
        !mesh_api_mul_size(mask_words(variables), sizeof(uint64_t), &masks) ||
        !mesh_api_mul_size(variables, expectation ? 6u : 1u, &instructions) ||
        !mesh_api_add_size(instructions, 2, &instructions) ||
        !mesh_api_mul_size(instructions, a->info.terms_upper, &instructions) ||
        !mesh_api_add_size(instructions, n, &instructions) || !mesh_api_mul_size(work, instructions, &work) ||
        !mesh_api_add_size(work, out->retained_bytes, &work) || !mesh_api_add_size(work, 2048, &work) ||
        !mesh_api_mul_size(live, 10, &live) || !mesh_api_add_size(live, out->retained_bytes, &live) ||
        !mesh_api_add_size(live, masks, &live))
        return MESH_BUDGET;
    *bound = (MeshApiBound){work, live};
    return MESH_OK;
}

static MeshApiStatus sample_response(MeshContext *ctx, const MeshValue *input, const MeshMetadata *meta,
                                     const MeshRequest *request, MeshValue **out)
{
    const bool expectation = !strcmp(request->operation_id, "distribution.expectation");
    const MeshDomain domain = meta->info.domain;
    const size_t n = input->meta.layout[MESH_LAYER_ROWS],
                 variables = input->meta.layout[MESH_LAYER_VARIABLES],
                 cap = input->meta.layout[MESH_LAYER_CAPACITY];
    const size_t words = mask_words(variables);
    const PolynomialVector *response = input->data.native.payload;
    const uint64_t *first =
        mesh_native_attr(request, expectation ? "numerators" : "indices", MESH_ATTR_U64_LIST)
            ->as.u64_list.data;
    const uint64_t *denominators =
        expectation ? mesh_native_attr(request, "denominators", MESH_ATTR_U64_LIST)->as.u64_list.data : NULL;
    MeshApiStatus status = MESH_OK;
    uint64_t *point = expectation ? NULL : allocate_array(ctx, words, sizeof *point, &status);
    for (size_t i = 0; status == MESH_OK && i < variables; ++i) {
        if (mesh_api_v2(ctx) && (status = mesh_api_charge(ctx, 1)) != MESH_OK)
            break;
        if (expectation) {
            if (!denominators[i] || first[i] > denominators[i])
                status = MESH_INVALID;
        } else if (first[i] > 1) {
            status = MESH_INVALID;
        } else {
            point[i / 64] |= first[i] << (i % 64);
        }
    }
    MeshValue *value = NULL;
    MeshNum *entries = NULL;
    uint64_t *ids = NULL;
    if (status == MESH_OK)
        status = mesh_vector_new(ctx, meta, &value, &ids, &entries);
    for (size_t i = 0; status == MESH_OK && i < n; ++i) {
        if (mesh_api_v2(ctx) && (status = mesh_api_charge(ctx, 1)) != MESH_OK)
            break;
        ids[i] = i;
        for (size_t j = 0; status == MESH_OK && j < response->counts[i]; ++j) {
            if (mesh_api_v2(ctx) && (status = mesh_api_charge(ctx, 1)) != MESH_OK)
                break;
            const size_t index = i * cap + j;
            const uint64_t *support = support_at(response, index, words);
            const MeshNum *coefficient = &response->coefficients[index];
            MeshNum term = {0}, sum = {0};
            if (expectation) {
                status = mesh_symbolic_bernoulli_term(ctx, variables, support, coefficient, first,
                                                      denominators, &term);
                coefficient = &term;
            } else {
                bool selected = true;
                if (mesh_api_v2(ctx) && (status = mesh_api_charge(ctx, 4 * words)) != MESH_OK)
                    break;
                for (size_t w = 0; w < words; ++w)
                    selected &= (support[w] & point[w]) == support[w];
                if (!selected)
                    continue;
            }
            if (status == MESH_OK)
                status = mesh_num_add(ctx, domain, &entries[i], coefficient, &sum);
            mesh_num_clear(ctx, &term);
            if (status == MESH_OK) {
                mesh_num_clear(ctx, &entries[i]);
                entries[i] = sum;
            }
        }
    }
    if (status == MESH_OK)
        *out = value;
    else
        mesh_value_release(value);
    mesh_api_free(ctx, point, words * sizeof(uint64_t));
    return status;
}

static MeshApiStatus interaction_run(MeshContext *ctx, const MeshBuiltinRoute *route,
                                     const MeshValue *const *inputs, const MeshRequest *request,
                                     MeshValue **out)
{
    const MeshMetadata *metadata[] = {&inputs[0]->meta};
    MeshMetadata meta;
    MeshApiBound bound;
    MeshApiStatus status = interaction_probe(route, metadata, request, &meta, &bound);
    if (status == MESH_OK)
        status = mesh_api_admit_phase(ctx, bound.work, bound.live_bytes);
    if (status == MESH_OK && !mesh_api_v2(ctx))
        status = mesh_api_begin_kernel(ctx, bound.work);
    if (status != MESH_OK)
        return status;
    status = route->output == MESH_KIND_POLYNOMIAL_VECTOR
                 ? layer_solve(ctx, inputs[0], &meta, out)
                 : sample_response(ctx, inputs[0], &meta, request, out);
    if (!mesh_api_v2(ctx))
        mesh_api_end_kernel(ctx);
    return status;
}

static MeshApiStatus interaction_import(MeshContext *ctx, const char *id, const void *input, size_t size,
                                        MeshValue **out)
{
    if (strcmp(id, "system.nilpotent_family@1"))
        return MESH_UNSUPPORTED;
    return size == sizeof(MeshNilpotentFamilyInput) ? import_family(ctx, input, out) : MESH_INVALID;
}

static void interaction_destroy(MeshValue *value)
{
    if (value->meta.kind == MESH_KIND_NILPOTENT_FAMILY)
        clear_family(value);
    else
        clear_response(value);
}

#define R(IMPL, OP, A, O)                                                                                    \
    {"S29",                                                                                                  \
     "S29." IMPL ".v1",                                                                                      \
     OP,                                                                                                     \
     1,                                                                                                      \
     {MESH_KIND_##A},                                                                                        \
     MESH_KIND_##O,                                                                                          \
     MESH_PRECISION_EXACT,                                                                                   \
     &mesh_interaction_module,                                                                               \
     false}

static const MeshBuiltinRoute routes[] = {
    R("layered.solve", "system.solve_family", NILPOTENT_FAMILY, POLYNOMIAL_VECTOR),
    R("layered.evaluate", "function.evaluate", POLYNOMIAL_VECTOR, NUM_VECTOR),
    R("layered.expectation", "distribution.expectation", POLYNOMIAL_VECTOR, NUM_VECTOR),
};
#undef R

const MeshNativeModule mesh_interaction_module = {
    .routes = routes,
    .route_count = sizeof routes / sizeof routes[0],
    .import = interaction_import,
    .probe = interaction_probe,
    .run = interaction_run,
    .destroy = interaction_destroy,
};
