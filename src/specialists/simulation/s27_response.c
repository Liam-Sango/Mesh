/* S27 — rank one response families. */
/* Solve (A₀ + t uuᵀ)x = f for t = a₀ + Σ a_i z_i with z_i in {−1,+1}. Store the response as p +
 * q/D. Certify positive base pivots and a strictly positive denominator for all signs. Energy
 * maxima require a positive semidefinite form. */
/* Base factorization costs O(N³). A linear observation costs O(N) plus parameter storage. Energy
 * construction uses O(N²) arithmetic and may need an O(N³) definiteness check. */

#include "api/native.h"
#include "core/vector.h"

#include <mesh/formats/simulation.h>
#include <math.h>
#include <string.h>

enum {
    MESH_RESPONSE_DIMENSION = 0,
    MESH_RESPONSE_PARAMETERS = 1,
    MESH_RESPONSE_DEGREE = 2,
    MESH_RESPONSE_CELLS = 3
};

typedef struct {
    bool derivative, psd;
    size_t axis;
    MeshNum cells[];
} RankOne;

static bool sum_dimensions(size_t n, size_t k, MeshKind kind, size_t *count)
{
    if (kind == MESH_KIND_RANK1_FAMILY) {
        size_t next, triangle, vector;
        return mesh_api_add_size(n, 1, &next) && mesh_api_mul_size(n, next, &triangle) &&
               mesh_api_mul_size(n, 2, &vector) && mesh_api_add_size(triangle / 2, vector, count) &&
               mesh_api_add_size(*count, 1, count) && mesh_api_add_size(*count, k, count);
    }
    if (kind == MESH_KIND_RANK1_RESPONSE) {
        return mesh_api_mul_size(n, 2, count) && mesh_api_add_size(*count, k, count) &&
               mesh_api_add_size(*count, 2, count);
    }
    return mesh_api_add_size(k, 4, count);
}

static MeshApiStatus rank_meta(MeshKind kind, MeshDomain domain, size_t n, size_t k, size_t degree,
                               size_t bits, MeshMetadata *meta)
{
    size_t count, bytes, limbs;
    if (!sum_dimensions(n, k, kind, &count) || !mesh_api_mul_size(count, sizeof(MeshNum), &bytes) ||
        !mesh_api_add_size(bytes, sizeof(RankOne), &bytes) ||
        !mesh_num_heap_bound(domain, bits, count, &limbs))
        return MESH_BUDGET;
    *meta = mesh_api_metadata(kind, bytes, k, 0);
    meta->layout[MESH_RESPONSE_DIMENSION] = n;
    meta->layout[MESH_RESPONSE_PARAMETERS] = k;
    meta->layout[MESH_RESPONSE_DEGREE] = degree;
    meta->layout[MESH_RESPONSE_CELLS] = count;
    meta->info.domain = domain;
    meta->info.guarantee = domain == MESH_DOMAIN_INTERVAL ? MESH_PRECISION_ENCLOSED : MESH_PRECISION_EXACT;
    meta->info.coefficient_bits_upper = bits;
    return mesh_api_add_size(meta->retained_bytes, limbs, &meta->retained_bytes) ? MESH_OK : MESH_BUDGET;
}

static MeshApiStatus publish_rank(MeshValue *value)
{
    const RankOne *data = value->data.native.payload;
    size_t heap = 0, bits = 0;
    for (size_t i = 0; i < value->meta.layout[MESH_RESPONSE_CELLS]; ++i) {
        const size_t width = mesh_num_bits(value->meta.info.domain, &data->cells[i]);
        if (width > bits)
            bits = width;
        if (!mesh_api_add_size(heap, mesh_num_heap_bytes(&data->cells[i]), &heap))
            return MESH_BUDGET;
    }
    if (!mesh_api_add_size(sizeof *value, value->data.native.bytes, &value->meta.retained_bytes) ||
        !mesh_api_add_size(value->meta.retained_bytes, heap, &value->meta.retained_bytes))
        return MESH_BUDGET;
    value->meta.info.coefficient_bits_upper = bits;
    return MESH_OK;
}

static void rank_destroy(MeshValue *value)
{
    RankOne *rank = value->data.native.payload;
    for (size_t i = 0; i < value->meta.layout[MESH_RESPONSE_CELLS]; ++i)
        mesh_num_clear(value->context, &rank->cells[i]);
}

static MeshApiStatus import_rank(MeshContext *ctx, const MeshRankOneFamilyInput *input, MeshValue **out)
{
    const MeshDomain domain = input->domain;
    const size_t n = input->dimension, k = input->parameter_count;
    if (domain != MESH_DOMAIN_Q && domain != MESH_DOMAIN_INTERVAL)
        return MESH_UNSUPPORTED;
    if (!n || !input->base_lower || !input->direction || !input->forcing || (k && !input->weights))
        return MESH_INVALID;
    MeshMetadata meta;
    MeshApiStatus status = rank_meta(MESH_KIND_RANK1_FAMILY, domain, n, k, 0, 0, &meta);
    if (status != MESH_OK)
        return status;
    const size_t triangle = n * (n + 1) / 2;
    const size_t counts[] = {triangle, n, n, 1, k};
    const MeshNumberInput *parts[] = {input->base_lower, input->direction, input->forcing, &input->offset,
                                      input->weights};
    MeshValue *value = NULL;
    status = mesh_native_new(ctx, &meta, meta.info.stored_bytes, &value);
    if (status != MESH_OK)
        return status;
    RankOne *data = value->data.native.payload;
    size_t at = 0;
    for (size_t i = 0; status == MESH_OK && i < sizeof counts / sizeof counts[0]; ++i) {
        for (size_t j = 0; status == MESH_OK && j < counts[i]; ++j)
            status = mesh_num_import(ctx, domain, &parts[i][j], &data->cells[at++]);
    }
    if (status == MESH_OK)
        status = publish_rank(value);
    if (status == MESH_OK)
        *out = value;
    else
        mesh_value_release(value);
    return status;
}

static MeshApiStatus accum(MeshContext *ctx, MeshDomain domain, MeshNum *a, const MeshNum *b, bool subtract)
{
    MeshNum result = {0};
    MeshApiStatus status =
        subtract ? mesh_num_sub(ctx, domain, a, b, &result) : mesh_num_add(ctx, domain, a, b, &result);
    if (status == MESH_OK) {
        mesh_num_clear(ctx, a);
        *a = result;
    }
    return status;
}

static MeshApiStatus add_product(MeshContext *ctx, MeshDomain domain, MeshNum *total, const MeshNum *a,
                                 const MeshNum *b, bool subtract)
{
    MeshNum product = {0};
    MeshApiStatus status = mesh_num_mul(ctx, domain, a, b, &product);
    if (status == MESH_OK)
        status = accum(ctx, domain, total, &product, subtract);
    mesh_num_clear(ctx, &product);
    return status;
}

static MeshApiStatus dot(MeshContext *ctx, MeshDomain domain, const MeshNum *a, const MeshNum *b, size_t n,
                         MeshNum *out)
{
    for (size_t i = 0; i < n; ++i) {
        MeshApiStatus status = add_product(ctx, domain, out, &a[i], &b[i], false);
        if (status != MESH_OK)
            return status;
    }
    return MESH_OK;
}

static bool positive(MeshDomain domain, const MeshNum *value)
{
    return domain == MESH_DOMAIN_INTERVAL ? value->interval.lower > 0.0 : value->numerator.sign > 0;
}

static bool negative(MeshDomain domain, const MeshNum *value)
{
    return domain == MESH_DOMAIN_INTERVAL ? value->interval.upper < 0.0 : value->numerator.sign < 0;
}

static MeshApiStatus magnitude(MeshContext *ctx, MeshDomain domain, const MeshNum *value, MeshNum *out)
{
    if (domain == MESH_DOMAIN_INTERVAL && value->interval.lower < 0 && value->interval.upper > 0) {
        out->interval = (MeshInterval){0, fmax(-value->interval.lower, value->interval.upper)};
        return mesh_api_charge(ctx, 1);
    }
    return negative(domain, value) || (domain == MESH_DOMAIN_INTERVAL && value->interval.lower < 0)
               ? mesh_num_neg(ctx, domain, value, out)
               : mesh_num_copy(ctx, value, out);
}

static size_t lower_index(size_t row, size_t col)
{
    return row * (row + 1) / 2 + col;
}

/* Packed LDL^T. Diagonal cells hold D and the off-diagonals hold L. A
 * positive lower enclosure proves the same pivot sign for every base. */
static MeshApiStatus factor_base(MeshContext *ctx, MeshDomain domain, const MeshNum *base, size_t n,
                                 MeshNum *factor, bool full, bool strict)
{
    for (size_t i = 0; i < n; ++i) {
        for (size_t j = 0; j <= i; ++j) {
            MeshNum entry = {0};
            MeshApiStatus status = mesh_num_copy(ctx, &base[full ? i * n + j : lower_index(i, j)], &entry);
            for (size_t l = 0; status == MESH_OK && l < j; ++l) {
                MeshNum product = {0};
                status = mesh_num_mul(ctx, domain, &factor[lower_index(i, l)], &factor[lower_index(l, l)],
                                      &product);
                if (status == MESH_OK)
                    status = add_product(ctx, domain, &entry, &product, &factor[lower_index(j, l)], true);
                mesh_num_clear(ctx, &product);
            }
            if (status == MESH_OK && i == j && !positive(domain, &entry) &&
                (strict || !mesh_num_is_zero(domain, &entry)))
                status = MESH_GUARANTEE;
            if (status == MESH_OK && j < i) {
                const MeshNum *pivot = &factor[lower_index(j, j)];
                if (mesh_num_is_zero(domain, pivot)) {
                    if (!mesh_num_is_zero(domain, &entry))
                        status = MESH_GUARANTEE;
                } else {
                    status = mesh_num_div(ctx, domain, &entry, pivot, &factor[lower_index(i, j)]);
                }
            }
            if (status == MESH_OK && i == j) {
                factor[lower_index(i, j)] = entry;
                entry = (MeshNum){0};
            }
            mesh_num_clear(ctx, &entry);
            if (status != MESH_OK)
                return status;
        }
    }
    return MESH_OK;
}

static MeshApiStatus solve_factored(MeshContext *ctx, MeshDomain domain, const MeshNum *factor,
                                    const MeshNum *rhs, size_t n, MeshNum *out)
{
    MeshApiStatus status = MESH_OK;
    for (size_t i = 0; status == MESH_OK && i < n; ++i) {
        status = mesh_num_copy(ctx, &rhs[i], &out[i]);
        for (size_t j = 0; status == MESH_OK && j < i; ++j)
            status = add_product(ctx, domain, &out[i], &factor[lower_index(i, j)], &out[j], true);
    }
    for (size_t i = 0; status == MESH_OK && i < n; ++i) {
        MeshNum quotient = {0};
        status = mesh_num_div(ctx, domain, &out[i], &factor[lower_index(i, i)], &quotient);
        if (status == MESH_OK) {
            mesh_num_clear(ctx, &out[i]);
            out[i] = quotient;
        }
    }
    for (size_t i = n; status == MESH_OK && i-- > 0;) {
        for (size_t j = i + 1; status == MESH_OK && j < n; ++j)
            status = add_product(ctx, domain, &out[i], &factor[lower_index(j, i)], &out[j], true);
    }
    return status;
}

static MeshApiStatus solve_family(MeshContext *ctx, const MeshValue *value, const MeshMetadata *meta,
                                  MeshValue **out)
{
    const size_t n = value->meta.layout[MESH_RESPONSE_DIMENSION],
                 k = value->meta.layout[MESH_RESPONSE_PARAMETERS], triangle = n * (n + 1) / 2;
    const MeshDomain d = meta->info.domain;
    const RankOne *input = value->data.native.payload;
    const MeshNum *u = input->cells + triangle, *f = u + n, *offset = f + n, *weights = offset + 1;
    size_t count, bytes;
    if (!mesh_api_add_size(triangle, 2 * n, &count) || !mesh_api_mul_size(count, sizeof(MeshNum), &bytes))
        return MESH_BUDGET;
    void *scratch = NULL;
    MeshApiStatus status = mesh_api_alloc(ctx, bytes, &scratch);
    if (status != MESH_OK)
        return status;
    memset(scratch, 0, bytes);
    MeshNum *factor = scratch, *direction = factor + triangle, *base = direction + n;
    status = factor_base(ctx, d, input->cells, n, factor, false, true);
    if (status == MESH_OK)
        status = solve_factored(ctx, d, factor, u, n, direction);
    if (status == MESH_OK)
        status = solve_factored(ctx, d, factor, f, n, base);
    MeshValue *response = NULL;
    if (status == MESH_OK)
        status = mesh_native_new(ctx, meta, meta->info.stored_bytes, &response);
    if (status != MESH_OK)
        goto done;
    RankOne *result = response->data.native.payload;
    MeshNum *p = result->cells, *q = p + n, *c = q + n, *v = c + 1, *b = v + 1;
    MeshNum g = {0}, ratio = {0}, min_d = {0}, delta = {0};
    status = dot(ctx, d, u, direction, n, v);
    bool zero_direction = true;
    for (size_t i = 0; i < n; ++i)
        zero_direction &= mesh_num_is_zero(d, &u[i]);
    if (status == MESH_OK && !zero_direction && !positive(d, v))
        status = MESH_GUARANTEE;
    if (status == MESH_OK && !zero_direction) {
        status = dot(ctx, d, u, base, n, &g);
        if (status == MESH_OK)
            status = mesh_num_div(ctx, d, &g, v, &ratio);
    }
    if (status == MESH_OK)
        status = mesh_num_i64(ctx, d, 1, c);
    if (status == MESH_OK)
        status = add_product(ctx, d, c, offset, v, false);
    if (status == MESH_OK)
        status = mesh_num_copy(ctx, c, &min_d);
    for (size_t i = 0; status == MESH_OK && i < k; ++i) {
        status = mesh_num_mul(ctx, d, &weights[i], v, &b[i]);
        if (status == MESH_OK)
            status = magnitude(ctx, d, &b[i], &delta);
        if (status == MESH_OK)
            status = accum(ctx, d, &min_d, &delta, true);
        mesh_num_clear(ctx, &delta);
    }
    if (status == MESH_OK && !positive(d, &min_d))
        status = MESH_GUARANTEE;
    for (size_t i = 0; status == MESH_OK && i < n; ++i) {
        status = mesh_num_mul(ctx, d, &ratio, &direction[i], &q[i]);
        if (status == MESH_OK)
            status = mesh_num_sub(ctx, d, &base[i], &q[i], &p[i]);
    }
    if (status == MESH_OK)
        status = publish_rank(response);
    mesh_num_clear(ctx, &g);
    mesh_num_clear(ctx, &ratio);
    mesh_num_clear(ctx, &min_d);
done:
    for (size_t i = 0; i < count; ++i)
        mesh_num_clear(ctx, &factor[i]);
    mesh_api_free(ctx, scratch, bytes);
    if (status == MESH_OK)
        *out = response;
    else
        mesh_value_release(response);
    return status;
}

static const MeshNum *denominator_base(const MeshValue *value)
{
    const RankOne *data = value->data.native.payload;
    return data->cells + (value->meta.kind == MESH_KIND_RANK1_OBSERVABLE
                              ? 3
                              : 2 * value->meta.layout[MESH_RESPONSE_DIMENSION]);
}

static const MeshNum *parameter_weights(const MeshValue *value)
{
    return denominator_base(value) + (value->meta.kind == MESH_KIND_RANK1_OBSERVABLE ? 1 : 2);
}

static MeshApiStatus denominator_at(MeshContext *ctx, const MeshValue *value, const uint64_t *bits,
                                    MeshNum *out)
{
    const MeshDomain domain = value->meta.info.domain;
    const MeshNum *b = parameter_weights(value);
    MeshApiStatus status = mesh_num_copy(ctx, denominator_base(value), out);
    for (size_t i = 0; status == MESH_OK && i < value->meta.layout[MESH_RESPONSE_PARAMETERS]; ++i)
        status = bits[i] > 1 ? MESH_INVALID : accum(ctx, domain, out, &b[i], bits[i] == 0);
    if (status == MESH_OK && !positive(domain, out))
        status = MESH_GUARANTEE;
    return status;
}

static MeshApiStatus observation_at(MeshContext *ctx, const MeshValue *value, const MeshNum *den,
                                    MeshNum *out)
{
    const MeshDomain d = value->meta.info.domain;
    const RankOne *data = value->data.native.payload;
    MeshNum term = {0}, square = {0};
    MeshApiStatus status = mesh_num_copy(ctx, &data->cells[0], out);
    if (status == MESH_OK)
        status = mesh_num_div(ctx, d, &data->cells[1], den, &term);
    if (status == MESH_OK)
        status = accum(ctx, d, out, &term, false);
    mesh_num_clear(ctx, &term);
    if (status == MESH_OK && value->meta.layout[MESH_RESPONSE_DEGREE] == 2) {
        status = mesh_num_mul(ctx, d, den, den, &square);
        if (status == MESH_OK)
            status = mesh_num_div(ctx, d, &data->cells[2], &square, &term);
        if (status == MESH_OK)
            status = accum(ctx, d, out, &term, false);
    }
    mesh_num_clear(ctx, &term);
    mesh_num_clear(ctx, &square);
    return status;
}

static MeshApiStatus evaluate_rank(MeshContext *ctx, const MeshValue *value, const MeshRequest *request,
                                   const MeshMetadata *meta, MeshValue **out)
{
    const RankOne *model = value->data.native.payload;
    const MeshDomain d = value->meta.info.domain;
    const uint64_t *bits = mesh_native_attr(request, "configuration", MESH_ATTR_U64_LIST)->as.u64_list.data;
    MeshNum denominator = {0};
    MeshApiStatus status = denominator_at(ctx, value, bits, &denominator);
    if (status == MESH_OK && value->meta.kind == MESH_KIND_RANK1_OBSERVABLE) {
        MeshNum result = {0};
        status = observation_at(ctx, value, &denominator, &result);
        if (status == MESH_OK)
            status = mesh_native_number(ctx, d, &result, out);
        mesh_num_clear(ctx, &result);
    } else if (status == MESH_OK) {
        const size_t n = value->meta.layout[MESH_RESPONSE_DIMENSION];
        MeshValue *result = NULL;
        MeshNum *entries;
        uint64_t *ids;
        MeshNum square = {0};
        if (model->derivative)
            status = mesh_num_mul(ctx, d, &denominator, &denominator, &square);
        if (status == MESH_OK)
            status = mesh_vector_new(ctx, meta, &result, &ids, &entries);
        for (size_t i = 0; status == MESH_OK && i < n; ++i) {
            ids[i] = i;
            const MeshNum *divisor = model->derivative ? &square : &denominator;
            MeshNum term = {0};
            status = mesh_num_div(ctx, d, &model->cells[n + i], divisor, &term);
            if (status == MESH_OK)
                status = mesh_num_copy(ctx, &model->cells[i], &entries[i]);
            if (status == MESH_OK)
                status = accum(ctx, d, &entries[i], &term, model->derivative && !bits[model->axis]);
            mesh_num_clear(ctx, &term);
        }
        mesh_num_clear(ctx, &square);
        if (status == MESH_OK)
            *out = result;
        else
            mesh_value_release(result);
    }
    mesh_num_clear(ctx, &denominator);
    return status;
}

static MeshApiStatus sensitivity(MeshContext *ctx, const MeshValue *value, const MeshRequest *request,
                                 const MeshMetadata *meta, MeshValue **out)
{
    MeshValue *result;
    MeshApiStatus status = mesh_native_new(ctx, meta, meta->info.stored_bytes, &result);
    if (status != MESH_OK)
        return status;
    RankOne *target = result->data.native.payload;
    const RankOne *source = value->data.native.payload;
    target->derivative = true;
    target->axis = (size_t)mesh_native_attr(request, "axis", MESH_ATTR_U64)->as.u64;
    const MeshDomain d = value->meta.info.domain;
    const size_t n = value->meta.layout[MESH_RESPONSE_DIMENSION];
    const MeshNum *v = denominator_base(value) + 1;
    for (size_t i = 0; status == MESH_OK && i < n; ++i) {
        MeshNum scaled = {0};
        status = mesh_num_mul(ctx, d, v, &source->cells[n + i], &scaled);
        if (status == MESH_OK)
            status = mesh_num_neg(ctx, d, &scaled, &target->cells[n + i]);
        mesh_num_clear(ctx, &scaled);
    }
    for (size_t i = 2 * n; status == MESH_OK && i < meta->layout[MESH_RESPONSE_CELLS]; ++i)
        status = mesh_num_copy(ctx, &source->cells[i], &target->cells[i]);
    if (status == MESH_OK)
        status = publish_rank(result);
    if (status == MESH_OK)
        *out = result;
    else
        mesh_value_release(result);
    return status;
}

static MeshApiStatus check_symmetric(MeshContext *ctx, MeshDomain domain, const MeshNum *matrix, size_t n,
                                     bool *psd)
{
    /* A symmetric diagonally dominant matrix with nonnegative diagonal
     * has nonnegative eigenvalues. Entry enclosures can certify this
     * condition for a whole interval family. */
    *psd = true;
    for (size_t i = 0; i < n; ++i) {
        MeshNum remainder = {0};
        MeshApiStatus status = mesh_num_copy(ctx, &matrix[i * n + i], &remainder);
        for (size_t j = 0; status == MESH_OK && j < n; ++j) {
            if (i == j)
                continue;
            const MeshNum *a = &matrix[i * n + j], *b = &matrix[j * n + i];
            if (j < i) {
                if (domain == MESH_DOMAIN_INTERVAL) {
                    if (a->interval.lower != b->interval.lower || a->interval.upper != b->interval.upper)
                        status = MESH_INVALID;
                } else {
                    int order;
                    status = mesh_num_compare(ctx, domain, a, b, &order);
                    if (status == MESH_OK && order)
                        status = MESH_INVALID;
                }
            }
            MeshNum absolute = {0};
            if (status == MESH_OK)
                status = magnitude(ctx, domain, a, &absolute);
            if (status == MESH_OK)
                status = accum(ctx, domain, &remainder, &absolute, true);
            mesh_num_clear(ctx, &absolute);
        }
        if (domain == MESH_DOMAIN_INTERVAL)
            *psd &= remainder.interval.lower >= 0;
        else
            *psd &= remainder.numerator.sign >= 0;
        mesh_num_clear(ctx, &remainder);
        if (status != MESH_OK)
            return status;
    }
    if (!*psd) {
        const size_t triangle = n * (n + 1) / 2;
        size_t bytes;
        if (!mesh_api_mul_size(triangle, sizeof(MeshNum), &bytes))
            return MESH_BUDGET;
        void *storage = NULL;
        MeshApiStatus status = mesh_api_alloc(ctx, bytes, &storage);
        if (status != MESH_OK)
            return status;
        memset(storage, 0, bytes);
        MeshNum *factor = storage;
        status = factor_base(ctx, domain, matrix, n, factor, true, false);
        for (size_t i = 0; i < triangle; ++i)
            mesh_num_clear(ctx, &factor[i]);
        mesh_api_free(ctx, storage, bytes);
        if (status != MESH_OK && status != MESH_GUARANTEE)
            return status;
        *psd = status == MESH_OK;
    }
    return MESH_OK;
}

static MeshApiStatus bilinear(MeshContext *ctx, MeshDomain d, const MeshNum *matrix, const MeshNum *left,
                              const MeshNum *right, size_t n, MeshNum *out)
{
    for (size_t i = 0; i < n; ++i) {
        MeshNum row = {0};
        MeshApiStatus status = dot(ctx, d, matrix + i * n, right, n, &row);
        if (status == MESH_OK)
            status = add_product(ctx, d, out, &left[i], &row, false);
        mesh_num_clear(ctx, &row);
        if (status != MESH_OK)
            return status;
    }
    return MESH_OK;
}

static MeshApiStatus make_observation(MeshContext *ctx, const MeshValue *value, const MeshValue *operand,
                                      const MeshMetadata *meta, bool energy, MeshValue **out)
{
    const MeshDomain d = value->meta.info.domain;
    const size_t n = value->meta.layout[MESH_RESPONSE_DIMENSION],
                 k = value->meta.layout[MESH_RESPONSE_PARAMETERS];
    size_t length;
    const uint64_t *ids;
    const MeshNum *data;
    MeshApiStatus status = mesh_vector_view(operand, &length, &ids, &data);
    if (status != MESH_OK)
        return status;
    for (size_t i = 0; i < length; ++i)
        if (ids[i] != i)
            return MESH_INVALID;
    MeshValue *result = NULL;
    status = mesh_native_new(ctx, meta, meta->info.stored_bytes, &result);
    if (status != MESH_OK)
        return status;
    RankOne *observation = result->data.native.payload;
    const RankOne *response = value->data.native.payload;
    const MeshNum *p = response->cells, *q = p + n;
    MeshNum *coeff = observation->cells;
    if (energy) {
        status = check_symmetric(ctx, d, data, n, &observation->psd);
        if (status == MESH_OK)
            status = bilinear(ctx, d, data, p, p, n, &coeff[0]);
        if (status == MESH_OK)
            status = bilinear(ctx, d, data, p, q, n, &coeff[1]);
        if (status == MESH_OK)
            status = accum(ctx, d, &coeff[1], &coeff[1], false);
        if (status == MESH_OK)
            status = bilinear(ctx, d, data, q, q, n, &coeff[2]);
    } else {
        status = dot(ctx, d, data, p, n, &coeff[0]);
        if (status == MESH_OK)
            status = dot(ctx, d, data, q, n, &coeff[1]);
    }
    if (status == MESH_OK)
        status = mesh_num_copy(ctx, denominator_base(value), &coeff[3]);
    const MeshNum *weights = parameter_weights(value);
    for (size_t i = 0; status == MESH_OK && i < k; ++i)
        status = mesh_num_copy(ctx, &weights[i], &coeff[4 + i]);
    if (status == MESH_OK)
        status = publish_rank(result);
    if (status == MESH_OK)
        *out = result;
    else
        mesh_value_release(result);
    return status;
}

static const char *extrema_mode(const MeshRequest *request)
{
    const MeshAttr *mode = mesh_native_attr(request, "mode", MESH_ATTR_STRING);
    if (request->attr_count != 1 || !mode)
        return NULL;
    const char *const allowed[] = {"min", "max", "both", "min_with_witness", "max_with_witness"};
    for (size_t i = 0; i < sizeof allowed / sizeof allowed[0]; ++i)
        if (!strcmp(mode->as.string, allowed[i]))
            return allowed[i];
    return NULL;
}

static MeshApiStatus rank_extrema(MeshContext *ctx, const MeshValue *value, const MeshRequest *request,
                                  MeshValue **out)
{
    const char *mode = extrema_mode(request);
    const bool both = !strcmp(mode, "both"), maximum = !strncmp(mode, "max", 3);
    const bool witness = strstr(mode, "_with_witness") != NULL;
    const size_t k = value->meta.layout[MESH_RESPONSE_PARAMETERS];
    const MeshDomain d = value->meta.info.domain;
    const MeshNum *weights = parameter_weights(value);
    if (value->meta.layout[MESH_RESPONSE_DEGREE] == 2 && !((const RankOne *)value->data.native.payload)->psd)
        return MESH_GUARANTEE;
    size_t bytes;
    if (!mesh_api_mul_size(k, 2 * sizeof(uint64_t), &bytes))
        return MESH_BUDGET;
    void *storage = NULL;
    MeshApiStatus status = bytes ? mesh_api_alloc(ctx, bytes, &storage) : MESH_OK;
    if (status != MESH_OK)
        return status;
    uint64_t *low = storage, *high = k ? low + k : NULL;
    bool distinct = false;
    for (size_t i = 0; status == MESH_OK && i < k; ++i) {
        if (positive(d, &weights[i])) {
            low[i] = 0;
            high[i] = 1;
            distinct = true;
        } else if (negative(d, &weights[i])) {
            low[i] = 1;
            high[i] = 0;
            distinct = true;
        } else if (mesh_num_is_zero(d, &weights[i])) {
            low[i] = 0;
            high[i] = 0;
        } else
            status = MESH_GUARANTEE;
    }
    MeshNum low_d = {0}, high_d = {0}, y_low = {0}, y_high = {0};
    if (status == MESH_OK)
        status = denominator_at(ctx, value, low, &low_d);
    if (status == MESH_OK)
        status = denominator_at(ctx, value, high, &high_d);
    if (status == MESH_OK)
        status = observation_at(ctx, value, &low_d, &y_low);
    if (status == MESH_OK)
        status = observation_at(ctx, value, &high_d, &y_high);
    int order = 0;
    /* Identical configurations give identical values even when their
     * shared interval is not a singleton. No ordering proof is needed. */
    if (status == MESH_OK && distinct)
        status = mesh_num_compare(ctx, d, &y_low, &y_high, &order);
    const bool choose_low = maximum ? order >= 0 : order <= 0;
    MeshValue *items[2] = {0};
    if (status == MESH_OK)
        status = mesh_native_number(ctx, d, choose_low ? &y_low : &y_high, &items[0]);
    if (status == MESH_OK && both)
        status = mesh_native_number(ctx, d, choose_low ? &y_high : &y_low, &items[1]);
    if (status == MESH_OK && witness)
        status = mesh_native_u64_vector(ctx, choose_low ? low : high, k, &items[1]);
    if (status == MESH_OK && (both || witness)) {
        status = mesh_native_tuple(ctx, items, 2, out);
        if (status == MESH_OK) {
            (*out)->meta.info.domain = d;
            (*out)->meta.info.guarantee = value->meta.info.guarantee;
        }
    } else if (status == MESH_OK) {
        *out = items[0];
        items[0] = NULL;
    }
    mesh_value_release(items[0]);
    mesh_value_release(items[1]);
    mesh_num_clear(ctx, &low_d);
    mesh_num_clear(ctx, &high_d);
    mesh_num_clear(ctx, &y_low);
    mesh_num_clear(ctx, &y_high);
    mesh_api_free(ctx, storage, bytes);
    return status;
}

static bool operation(const MeshRequest *request, const char *id)
{
    return !strcmp(request->operation_id, id);
}

static bool same_domain(MeshDomain model, MeshDomain operand)
{
    return model == operand ||
           (model == MESH_DOMAIN_Q && (operand == MESH_DOMAIN_Z || operand == MESH_DOMAIN_NAT));
}

static MeshApiStatus rank_probe(const MeshBuiltinRoute *route, const MeshMetadata *const *in,
                                const MeshRequest *request, MeshMetadata *out, MeshApiBound *bound)
{
    const MeshMetadata *a = in[0];
    const MeshDomain d = a->info.domain;
    const size_t n = a->layout[MESH_RESPONSE_DIMENSION], k = a->layout[MESH_RESPONSE_PARAMETERS];
    size_t bits = a->info.coefficient_bits_upper, ops = 0, cells = 0, square = 0;
    const bool solve = operation(request, "system.solve_family");
    const bool observe = operation(request, "system.observe");
    const bool energy = operation(request, "system.energy");
    const bool evaluate = operation(request, "function.evaluate");
    const bool derivative = operation(request, "calculus.sensitivity");
    size_t width, multiplier;
    MeshApiStatus status;
    if ((solve || observe || energy) && request->attr_count)
        return MESH_INVALID;
    if (!mesh_api_add_size(bits, 2, &width))
        return MESH_BUDGET;
    if (solve || energy) {
        if (!mesh_api_mul_size(n, n, &square) || !mesh_api_mul_size(square, n, &ops) ||
            !mesh_api_mul_size(ops, 8, &ops) || !mesh_api_add_size(ops, 64, &ops) ||
            !mesh_api_add_size(square, 2 * n, &cells))
            return MESH_BUDGET;
        if (!mesh_api_add_size(ops, 12 * n + 8 * k, &ops))
            return MESH_BUDGET;
        if (energy) {
            if (!same_domain(d, in[1]->info.domain) || in[1]->layout[MESH_VECTOR_LENGTH] != square ||
                a->layout[MESH_RESPONSE_DEGREE] != 1)
                return MESH_INVALID;
            if (!mesh_api_mul_size(square, 16, &multiplier) || !mesh_api_add_size(ops, multiplier, &ops))
                return MESH_BUDGET;
            size_t energy_bits = 64;
            if (d != MESH_DOMAIN_INTERVAL) {
                size_t axis_bits = 0, matrix_bits, response_bits, factor_bits;
                for (size_t length = n - 1; length; length >>= 1)
                    ++axis_bits;
                /* Each bilinear term uses one matrix entry and two response
                 * entries. Lift it with all matrix denominators and either
                 * both response vectors' denominators or one vector's twice. */
                if (!mesh_api_mul_size(square, in[1]->info.coefficient_bits_upper, &matrix_bits) ||
                    !mesh_api_mul_size(2 * n, bits, &response_bits) ||
                    !mesh_api_add_size(matrix_bits, response_bits, &energy_bits) ||
                    !mesh_api_add_size(energy_bits, 2 * axis_bits + 1, &energy_bits))
                    return MESH_BUDGET;
                /* For the PSD fallback, a Schur entry and the LDL factors
                 * are ratios of minors of the lifted integer matrix, with
                 * one extra common denominator for a Schur entry or pivot.
                 * Allow four such widths for products and comparisons. */
                if (!mesh_api_add_size(matrix_bits, axis_bits, &factor_bits) ||
                    !mesh_api_mul_size(factor_bits, n + 1, &factor_bits) ||
                    !mesh_api_mul_size(factor_bits, 4, &factor_bits))
                    return MESH_BUDGET;
                bits = factor_bits > energy_bits ? factor_bits : energy_bits;
            } else {
                bits = 64;
            }
            status = rank_meta(MESH_KIND_RANK1_OBSERVABLE, d, n, k, 2, energy_bits, out);
        } else {
            /* The common-denominator determinant bound controls the LDL
             * minors. Allow forward/back substitution cross-products. */
            if (!mesh_api_add_size(square, 3 * n + 4, &multiplier) ||
                !mesh_api_mul_size(width, multiplier, &bits) || !mesh_api_mul_size(bits, 4 * n, &bits))
                return MESH_BUDGET;
            if (d == MESH_DOMAIN_INTERVAL)
                bits = 64;
            status = rank_meta(MESH_KIND_RANK1_RESPONSE, d, n, k, 1, bits, out);
        }
    } else if (observe) {
        if (!same_domain(d, in[1]->info.domain) || in[1]->layout[MESH_VECTOR_LENGTH] != n ||
            a->layout[MESH_RESPONSE_DEGREE] != 1)
            return MESH_INVALID;
        if (!mesh_api_add_size(width, in[1]->info.coefficient_bits_upper, &width) ||
            !mesh_api_mul_size(width, n, &bits) || !mesh_api_add_size(bits, n + 1, &bits))
            return MESH_BUDGET;
        if (d == MESH_DOMAIN_INTERVAL)
            bits = 64;
        ops = 4 * n + k + 16;
        status = rank_meta(MESH_KIND_RANK1_OBSERVABLE, d, n, k, 1, bits, out);
    } else if (derivative) {
        const MeshAttr *axis = mesh_native_attr(request, "axis", MESH_ATTR_U64);
        if (request->attr_count != 1 || !axis || axis->as.u64 >= k || a->layout[MESH_RESPONSE_DEGREE] != 1)
            return MESH_INVALID;
        if (!mesh_api_mul_size(width, 2, &bits))
            return MESH_BUDGET;
        if (d == MESH_DOMAIN_INTERVAL)
            bits = 64;
        ops = 3 * n + k + 16;
        status = rank_meta(MESH_KIND_RANK1_RESPONSE, d, n, k, 2, bits, out);
    } else {
        if (!mesh_api_add_size(k, 8, &multiplier) || !mesh_api_mul_size(width, multiplier, &bits) ||
            !mesh_api_mul_size(bits, 4, &bits))
            return MESH_BUDGET;
        if (d == MESH_DOMAIN_INTERVAL)
            bits = 64;
        ops = 4 * n + 8 * k + 32;
        if (evaluate) {
            const MeshAttr *point = mesh_native_attr(request, "configuration", MESH_ATTR_U64_LIST);
            if (request->attr_count != 1 || !point || point->as.u64_list.length != k)
                return MESH_INVALID;
        } else {
            const char *mode = extrema_mode(request);
            if (!mode || (a->layout[MESH_RESPONSE_DEGREE] == 2 && strncmp(mode, "max", 3)))
                return MESH_INVALID;
            if (strstr(mode, "_with_witness") || !strcmp(mode, "both")) {
                const MeshMetadata scalar = mesh_native_scalar_metadata(d, bits);
                size_t bytes;
                *out = mesh_api_metadata(MESH_KIND_TUPLE, 0, 0, 0);
                out->info.guarantee = a->info.guarantee;
                out->info.domain = d;
                out->info.coefficient_bits_upper = bits;
                if (!mesh_api_mul_size(2, scalar.retained_bytes, &bytes) ||
                    !mesh_api_add_size(bytes, k * 2 * sizeof(uint64_t), &bytes) ||
                    !mesh_api_add_size(out->retained_bytes, bytes, &out->retained_bytes))
                    return MESH_BUDGET;
                status = MESH_OK;
                goto estimate;
            }
        }
        if (a->kind == MESH_KIND_RANK1_RESPONSE)
            status = mesh_vector_metadata(d, n, bits, out);
        else {
            *out = mesh_native_scalar_metadata(d, bits);
            status = MESH_OK;
        }
    }
estimate:
    if (status != MESH_OK)
        return status;
    size_t work, scratch, extra, heap;
    if (!mesh_num_bound(d, bits, &work, &scratch) || !mesh_api_mul_size(ops, work, &work) ||
        !mesh_api_add_size(work, out->retained_bytes, &work) || !mesh_api_add_size(work, 2048, &work) ||
        !mesh_api_mul_size(cells, sizeof(MeshNum), &extra) || !mesh_num_heap_bound(d, bits, cells, &heap) ||
        !mesh_api_add_size(extra, heap, &extra) || !mesh_api_mul_size(scratch, 20, &scratch) ||
        !mesh_api_add_size(scratch, extra, &scratch) ||
        !mesh_api_add_size(scratch, out->retained_bytes, &scratch))
        return MESH_BUDGET;
    *bound = (MeshApiBound){work, scratch};
    (void)route;
    return MESH_OK;
}

static MeshApiStatus run_rank(MeshContext *ctx, const MeshBuiltinRoute *route, const MeshValue *const *in,
                              const MeshRequest *request, MeshValue **out)
{
    const MeshMetadata *inputs[] = {&in[0]->meta, route->input_count == 2 ? &in[1]->meta : NULL};
    MeshMetadata meta;
    MeshApiBound bound;
    MeshApiStatus status = rank_probe(route, inputs, request, &meta, &bound);
    if (status == MESH_OK)
        status = mesh_api_admit(ctx, bound.work, bound.live_bytes);
    if (status == MESH_OK)
        status = mesh_api_begin_kernel(ctx, bound.work);
    if (status != MESH_OK)
        return status;
    if (operation(request, "system.solve_family"))
        status = solve_family(ctx, in[0], &meta, out);
    else if (operation(request, "function.evaluate"))
        status = evaluate_rank(ctx, in[0], request, &meta, out);
    else if (operation(request, "calculus.sensitivity"))
        status = sensitivity(ctx, in[0], request, &meta, out);
    else if (operation(request, "function.extrema"))
        status = rank_extrema(ctx, in[0], request, out);
    else
        status = make_observation(ctx, in[0], in[1], &meta, operation(request, "system.energy"), out);
    mesh_api_end_kernel(ctx);
    return status;
}

static MeshApiStatus response_import(MeshContext *ctx, const char *id, const void *input, size_t size,
                                     MeshValue **out)
{
    if (strcmp(id, "system.rank1_family@1"))
        return MESH_UNSUPPORTED;
    return size == sizeof(MeshRankOneFamilyInput) ? import_rank(ctx, input, out) : MESH_INVALID;
}

#define R(IMPL, OP, N, A, B, O)                                                                              \
    {"S27",                                                                                                  \
     "S27." IMPL ".v1",                                                                                      \
     OP,                                                                                                     \
     N,                                                                                                      \
     {MESH_KIND_##A, MESH_KIND_##B},                                                                         \
     MESH_KIND_##O,                                                                                          \
     MESH_PRECISION_EXACT,                                                                                   \
     &mesh_simulation_module,                                                                                \
     false}

static const MeshBuiltinRoute routes[] = {
    R("solve", "system.solve_family", 1, RANK1_FAMILY, I64, RANK1_RESPONSE),
    R("response.evaluate", "function.evaluate", 1, RANK1_RESPONSE, I64, NUM_VECTOR),
    R("observation.evaluate", "function.evaluate", 1, RANK1_OBSERVABLE, I64, NUM_Q),
    R("observe", "system.observe", 2, RANK1_RESPONSE, NUM_VECTOR, RANK1_OBSERVABLE),
    R("energy", "system.energy", 2, RANK1_RESPONSE, NUM_VECTOR, RANK1_OBSERVABLE),
    R("extrema", "function.extrema", 1, RANK1_OBSERVABLE, I64, NUM_Q),
    R("sensitivity", "calculus.sensitivity", 1, RANK1_RESPONSE, I64, RANK1_RESPONSE),
};
#undef R

const MeshNativeModule mesh_simulation_module = {
    .routes = routes,
    .route_count = sizeof routes / sizeof routes[0],
    .import = response_import,
    .probe = rank_probe,
    .run = run_rank,
    .destroy = rank_destroy,
};
