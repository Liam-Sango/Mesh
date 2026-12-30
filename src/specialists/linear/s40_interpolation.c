/* S40 — polynomial interpolation. */
/* Interpolate data by Newton divided differences, then evaluate by nested multiplication or
 * convert to monomials. Use matching nonempty node and value vectors. Nodes must be distinct
 * rationals or pairwise disjoint intervals. */
/* For n nodes, construction and conversion take O(n²) operations. Storage and evaluation are
 * O(n). */

#include "specialists/linear/structured_numeric_module.h"

/* The node vector and its Newton interpolant store the point count in the same slot. */
enum { MESH_INTERPOLATION_POINTS = 0 };

/* Newton codes store nodes followed by divided differences. */
static MeshApiStatus interp_meta(MeshDomain d, size_t n, size_t bits, MeshMetadata *m)
{
    size_t count, bytes, heap;
    if (!mesh_api_mul_size(n, 2, &count) || !mesh_api_mul_size(count, sizeof(MeshNum), &bytes) ||
        !mesh_num_heap_bound(d, bits, count, &heap))
        return MESH_BUDGET;
    *m = mesh_api_metadata(MESH_KIND_INTERPOLANT, bytes, 1, 1);
    m->layout[MESH_INTERPOLATION_POINTS] = n;
    m->info.domain = d;
    m->info.guarantee = d == MESH_DOMAIN_Q ? MESH_PRECISION_EXACT : MESH_PRECISION_ENCLOSED;
    m->info.coefficient_bits_upper = bits;
    m->info.terms_upper = n;
    return mesh_api_add_size(m->retained_bytes, heap, &m->retained_bytes) ? MESH_OK : MESH_BUDGET;
}

static bool divided_difference_width(size_t n, size_t node_bits, size_t value_bits, size_t *bits)
{
    const size_t pair_factor = n % 2 ? n : n - 1;
    size_t pairs, difference_bits, growth;
    /* Lift divided-difference sums to the product of the value denominators
     * and the unordered difference numerators. Each pair contributes one
     * numerator or denominator, both at most 2b+1 bits. A temporary
     * subtraction of adjacent sums needs one extra carry bit. */
    return mesh_api_mul_size(n / 2, pair_factor, &pairs) &&
           mesh_api_mul_size(node_bits, 2, &difference_bits) &&
           mesh_api_add_size(difference_bits, 1, &difference_bits) &&
           mesh_api_mul_size(pairs, difference_bits, &growth) && mesh_api_mul_size(n, value_bits, bits) &&
           mesh_api_add_size(*bits, growth, bits) &&
           mesh_api_add_size(*bits, mesh_api_ceil_log2(n) + 1, bits);
}

static bool monomial_width(size_t n, size_t width, size_t *bits)
{
    size_t factors;
    /* Lift each term to the product of the n coefficient and n-1 node
     * denominators. The one-norm of an expanded node factor adds one bit. */
    return mesh_api_add_size(n, n - 1, &factors) && mesh_api_mul_size(factors, width, bits) &&
           mesh_api_add_size(*bits, n - 1, bits) && mesh_api_add_size(*bits, mesh_api_ceil_log2(n), bits);
}

MeshApiStatus mesh_structured_numeric_interp_probe(const MeshBuiltinRoute *route,
                                                   const MeshMetadata *const *in, const MeshRequest *req,
                                                   MeshMetadata *out, MeshApiBound *bound)
{
    if (req->attr_count)
        return MESH_INVALID;
    bool make = !strcmp(route->operation_id, "polynomial.interpolate");
    bool eval = !strcmp(route->operation_id, "polynomial.evaluate");
    MeshDomain d = in[0]->info.domain;
    size_t n = in[0]->layout[MESH_INTERPOLATION_POINTS];
    if (d != MESH_DOMAIN_Q && d != MESH_DOMAIN_INTERVAL)
        return MESH_UNSUPPORTED;
    if (!n)
        return MESH_INVALID;
    if (make && (in[1]->info.domain != d || in[1]->layout[MESH_VECTOR_LENGTH] != n))
        return MESH_INVALID;
    if (eval && in[1]->info.domain != d)
        return MESH_INVALID;
    size_t bits = in[0]->info.coefficient_bits_upper, ops, temp, heap;
    if ((make || eval) && in[1]->info.coefficient_bits_upper > bits)
        bits = in[1]->info.coefficient_bits_upper;
    if (d == MESH_DOMAIN_INTERVAL)
        bits = 64;
    else if (eval) {
        /* A rational node difference adds at most twice the input width
         * plus one bit. Multiplying the accumulator by it and adding the
         * next Newton coefficient adds at most one further input width
         * and one carry bit per Horner step. */
        size_t step_bits, growth;
        if (!mesh_api_mul_size(bits, 3, &step_bits) || !mesh_api_add_size(step_bits, 2, &step_bits) ||
            !mesh_api_mul_size(n - 1, step_bits, &growth) || !mesh_api_add_size(bits, growth, &bits))
            return MESH_BUDGET;
    } else if (!make) {
        if (!monomial_width(n, bits, &bits))
            return MESH_BUDGET;
    } else if (n > 1) {
        size_t width;
        if (!divided_difference_width(n, in[0]->info.coefficient_bits_upper,
                                      in[1]->info.coefficient_bits_upper, &width))
            return MESH_BUDGET;
        if (width > bits)
            bits = width;
    }
    if (make) {
        MeshApiStatus s = interp_meta(d, n, bits, out);
        if (s != MESH_OK)
            return s;
    } else if (eval)
        *out = mesh_native_scalar_metadata(d, bits);
    else {
        size_t payload;
        typedef struct {
            uint64_t exponent;
            MeshNum coefficient;
        } ExportTerm;
        if (!mesh_api_mul_size(n, sizeof(ExportTerm), &payload) || !mesh_num_heap_bound(d, bits, n, &heap))
            return MESH_BUDGET;
        *out = mesh_api_metadata(MESH_KIND_UNIVARIATE, payload, 1, 1);
        out->layout[MESH_POLYNOMIAL_TERMS] = n;
        out->info.terms_upper = n;
        out->exponent_upper = n - 1;
        out->info.domain = d;
        out->info.guarantee = d == MESH_DOMAIN_Q ? MESH_PRECISION_EXACT : MESH_PRECISION_ENCLOSED;
        out->info.coefficient_bits_upper = bits;
        if (!mesh_api_add_size(out->retained_bytes, heap, &out->retained_bytes))
            return MESH_BUDGET;
    }
    size_t one_work, one_mem, live_numbers = 16, array_bytes = 0;
    ops = n;
    /* Evaluation streams the stored code with scalar temporaries. The two
     * other routes allocate or retain arrays of intermediate coefficients. */
    if (!eval &&
        (!mesh_api_mul_size(n, 8, &live_numbers) || !mesh_api_add_size(live_numbers, 16, &live_numbers) ||
         !mesh_api_mul_size(n, 16 * sizeof(MeshNum) + sizeof(MeshPolynomialTermInput), &array_bytes)))
        return MESH_BUDGET;
    if (!mesh_num_bound(d, bits, &one_work, &one_mem) || (!eval && !mesh_api_mul_size(n, n, &ops)) ||
        !mesh_api_mul_size(ops, 32, &ops) || !mesh_api_add_size(ops, 128, &ops) ||
        !mesh_api_mul_size(ops, one_work, &bound->work) ||
        !mesh_num_heap_bound(d, bits, live_numbers, &heap) || !mesh_api_mul_size(one_mem, 32, &temp) ||
        !mesh_api_add_size(temp, heap, &temp) || !mesh_api_add_size(temp, array_bytes, &temp) ||
        !mesh_api_add_size(temp, out->retained_bytes, &bound->live_bytes))
        return MESH_BUDGET;
    return MESH_OK;
}

void mesh_structured_numeric_interp_clear(MeshValue *v)
{
    MeshNum *x = v->data.native.payload;
    for (size_t i = 0; i < 2 * v->meta.layout[MESH_INTERPOLATION_POINTS]; ++i)
        mesh_num_clear(v->context, &x[i]);
}

MeshApiStatus mesh_structured_numeric_interp_import(MeshContext *ctx, const void *input, size_t size,
                                                    MeshValue **out)
{
    if (size != sizeof(MeshNewtonPolynomialInput))
        return MESH_INVALID;
    const MeshNewtonPolynomialInput *p = input;
    if (p->domain != MESH_DOMAIN_Q && p->domain != MESH_DOMAIN_INTERVAL)
        return MESH_UNSUPPORTED;
    if (!p->length || !p->nodes || !p->coefficients)
        return MESH_INVALID;
    size_t n = p->length, comparisons;
    if (!mesh_api_mul_size(n, n, &comparisons))
        return MESH_BUDGET;
    MeshApiStatus s = mesh_api_charge(ctx, comparisons);
    MeshMetadata meta = {0};
    if (s == MESH_OK)
        s = interp_meta(p->domain, n, 0, &meta);
    MeshValue *v = NULL;
    if (s == MESH_OK)
        s = mesh_native_new(ctx, &meta, meta.info.stored_bytes, &v);
    if (s != MESH_OK)
        return s;
    MeshNum *a = v->data.native.payload;
    size_t bits = 0, heap = 0;
    for (size_t i = 0; s == MESH_OK && i < n; i++) {
        s = mesh_num_import(ctx, p->domain, &p->nodes[i], &a[i]);
        if (s == MESH_OK)
            s = mesh_num_import(ctx, p->domain, &p->coefficients[i], &a[n + i]);
        for (size_t j = 0; s == MESH_OK && j < i; j++) {
            int cmp;
            s = mesh_num_compare(ctx, p->domain, &a[i], &a[j], &cmp);
            if (s == MESH_OK && !cmp)
                s = MESH_INVALID;
        }
    }
    for (size_t i = 0; s == MESH_OK && i < 2 * n; i++) {
        size_t b = mesh_num_bits(p->domain, &a[i]);
        if (b > bits)
            bits = b;
        if (!mesh_api_add_size(heap, mesh_num_heap_bytes(&a[i]), &heap))
            s = MESH_BUDGET;
    }
    if (s == MESH_OK && (!mesh_api_add_size(sizeof *v, v->data.native.bytes, &v->meta.retained_bytes) ||
                         !mesh_api_add_size(v->meta.retained_bytes, heap, &v->meta.retained_bytes)))
        s = MESH_BUDGET;
    v->meta.info.coefficient_bits_upper = bits;
    if (s == MESH_OK)
        s = mesh_api_check_metadata(ctx, &v->meta);
    if (s == MESH_OK)
        *out = v;
    else
        mesh_value_release(v);
    return s;
}

static MeshApiStatus interp_make(MeshContext *ctx, const MeshValue *const *in, const MeshMetadata *meta,
                                 MeshValue **out)
{
    size_t n, ny;
    const uint64_t *ids, *id2 = NULL;
    const MeshNum *nodes, *values = NULL;
    MeshApiStatus s = mesh_vector_view(in[0], &n, &ids, &nodes);
    if (s == MESH_OK)
        s = mesh_vector_view(in[1], &ny, &id2, &values);
    if (s != MESH_OK)
        return s;
    for (size_t i = 0; i < n; i++) {
        if (ids[i] != id2[i])
            return MESH_INVALID;
        for (size_t j = 0; j < i; j++) {
            int cmp;
            s = mesh_num_compare(ctx, meta->info.domain, &nodes[i], &nodes[j], &cmp);
            if (s != MESH_OK)
                return s;
            if (!cmp)
                return MESH_INVALID;
        }
    }
    MeshValue *v = NULL;
    s = mesh_native_new(ctx, meta, meta->info.stored_bytes, &v);
    if (s != MESH_OK)
        return s;
    MeshNum *a = v->data.native.payload;
    MeshDomain d = meta->info.domain;
    for (size_t i = 0; s == MESH_OK && i < n; i++) {
        s = mesh_num_copy(ctx, &nodes[i], &a[i]);
        if (s == MESH_OK)
            s = mesh_num_copy(ctx, &values[i], &a[n + i]);
    }
    for (size_t k = 1; s == MESH_OK && k < n; k++)
        for (size_t i = n; s == MESH_OK && i-- > k;) {
            MeshNum num = {0}, den = {0}, quot = {0};
            s = mesh_num_sub(ctx, d, &a[n + i], &a[n + i - 1], &num);
            if (s == MESH_OK)
                s = mesh_num_sub(ctx, d, &a[i], &a[i - k], &den);
            if (s == MESH_OK)
                s = mesh_num_div(ctx, d, &num, &den, &quot);
            mesh_num_clear(ctx, &num);
            mesh_num_clear(ctx, &den);
            if (s == MESH_OK) {
                mesh_num_clear(ctx, &a[n + i]);
                a[n + i] = quot;
            } else
                mesh_num_clear(ctx, &quot);
        }
    if (s == MESH_OK) {
        size_t b = 0, heap = 0;
        for (size_t i = 0; i < 2 * n; i++) {
            size_t k = mesh_num_bits(d, &a[i]);
            if (k > b)
                b = k;
            if (!mesh_api_add_size(heap, mesh_num_heap_bytes(&a[i]), &heap)) {
                s = MESH_BUDGET;
                break;
            }
        }
        if (s == MESH_OK && (!mesh_api_add_size(sizeof *v, v->data.native.bytes, &v->meta.retained_bytes) ||
                             !mesh_api_add_size(v->meta.retained_bytes, heap, &v->meta.retained_bytes)))
            s = MESH_BUDGET;
        v->meta.info.coefficient_bits_upper = b;
    }
    if (s == MESH_OK)
        *out = v;
    else
        mesh_value_release(v);
    return s;
}

static MeshApiStatus interp_eval(MeshContext *ctx, const MeshValue *v, const MeshValue *point,
                                 MeshValue **out)
{
    size_t n = v->meta.layout[MESH_INTERPOLATION_POINTS];
    MeshDomain d = v->meta.info.domain;
    const MeshNum *a = v->data.native.payload;
    MeshNum x = {0}, acc = {0};
    MeshApiStatus s = mesh_native_read_number(point, &x);
    if (s == MESH_OK)
        s = mesh_num_copy(ctx, &a[2 * n - 1], &acc);
    for (size_t i = n - 1; s == MESH_OK && i-- > 0;) {
        MeshNum delta = {0}, product = {0}, next = {0};
        s = mesh_num_sub(ctx, d, &x, &a[i], &delta);
        if (s == MESH_OK)
            s = mesh_num_mul(ctx, d, &acc, &delta, &product);
        if (s == MESH_OK)
            s = mesh_num_add(ctx, d, &product, &a[n + i], &next);
        mesh_num_clear(ctx, &delta);
        mesh_num_clear(ctx, &product);
        if (s == MESH_OK) {
            mesh_num_clear(ctx, &acc);
            acc = next;
        } else
            mesh_num_clear(ctx, &next);
    }
    if (s == MESH_OK)
        s = mesh_native_number(ctx, d, &acc, out);
    mesh_num_clear(ctx, &acc);
    return s;
}

static MeshIntegerInput number_part(const MeshInteger *v)
{
    MeshIntegerInput x = {v->sign, v->size, v->heap ? v->heap : v->small};
    return x;
}

static MeshApiStatus interp_monomial(MeshContext *ctx, const MeshValue *v, MeshValue **out)
{
    size_t n = v->meta.layout[MESH_INTERPOLATION_POINTS], bytes = n * sizeof(MeshNum),
           termbytes = n * sizeof(MeshPolynomialTermInput);
    const MeshNum *a = v->data.native.payload;
    MeshDomain d = v->meta.info.domain;
    MeshNum *p = NULL;
    MeshPolynomialTermInput *terms = NULL;
    MeshApiStatus s;
    p = mesh_api_alloc_storage(ctx, bytes, &s);
    if (s != MESH_OK)
        return s;
    memset(p, 0, bytes);
    s = mesh_num_copy(ctx, &a[2 * n - 1], &p[0]);
    size_t degree = 0;
    for (size_t i = n - 1; s == MESH_OK && i-- > 0;) {
        s = mesh_num_copy(ctx, &p[degree], &p[degree + 1]);
        for (size_t j = degree; s == MESH_OK && j > 0; j--) {
            MeshNum prod = {0}, next = {0};
            s = mesh_num_mul(ctx, d, &a[i], &p[j], &prod);
            if (s == MESH_OK)
                s = mesh_num_sub(ctx, d, &p[j - 1], &prod, &next);
            mesh_num_clear(ctx, &prod);
            if (s == MESH_OK) {
                mesh_num_clear(ctx, &p[j]);
                p[j] = next;
            } else
                mesh_num_clear(ctx, &next);
        }
        if (s == MESH_OK) {
            MeshNum prod = {0}, next = {0};
            s = mesh_num_mul(ctx, d, &a[i], &p[0], &prod);
            if (s == MESH_OK)
                s = mesh_num_sub(ctx, d, &a[n + i], &prod, &next);
            mesh_num_clear(ctx, &prod);
            if (s == MESH_OK) {
                mesh_num_clear(ctx, &p[0]);
                p[0] = next;
            } else
                mesh_num_clear(ctx, &next);
        }
        degree++;
    }
    if (s == MESH_OK)
        terms = mesh_api_alloc_storage(ctx, termbytes, &s);
    if (s == MESH_OK) {
        size_t used = 0;
        memset(terms, 0, termbytes);
        for (size_t i = 0; i < n; i++)
            if (!mesh_num_is_zero(d, &p[i])) {
                terms[used].exponent = i;
                terms[used].coefficient.numerator = number_part(&p[i].numerator);
                terms[used].coefficient.denominator = number_part(&p[i].denominator);
                terms[used].coefficient.interval = p[i].interval;
                used++;
            }
        MeshUnivariateInput input = {d, used, terms};
        s = mesh_native_import(ctx, "polynomial.univariate@1", &input, sizeof input, out);
    }
    if (terms)
        mesh_api_free(ctx, terms, termbytes);
    for (size_t i = 0; i < n; i++)
        mesh_num_clear(ctx, &p[i]);
    mesh_api_free(ctx, p, bytes);
    return s;
}

MeshApiStatus mesh_structured_numeric_interp_run(MeshContext *ctx, const MeshBuiltinRoute *route,
                                                 const MeshValue *const *in, const MeshRequest *req,
                                                 MeshValue **out)
{
    const MeshMetadata *inputs[] = {&in[0]->meta, route->input_count > 1 ? &in[1]->meta : NULL};
    MeshMetadata meta;
    MeshApiBound bound;
    MeshApiStatus s = mesh_structured_numeric_interp_probe(route, inputs, req, &meta, &bound);
    if (s == MESH_OK)
        s = mesh_api_admit(ctx, bound.work, bound.live_bytes);
    if (s == MESH_OK)
        s = mesh_api_begin_kernel(ctx, bound.work);
    if (s != MESH_OK)
        return s;
    if (!strcmp(route->operation_id, "polynomial.interpolate"))
        s = interp_make(ctx, in, &meta, out);
    else if (!strcmp(route->operation_id, "polynomial.evaluate"))
        s = interp_eval(ctx, in[0], in[1], out);
    else
        s = interp_monomial(ctx, in[0], out);
    mesh_api_end_kernel(ctx);
    return s;
}
