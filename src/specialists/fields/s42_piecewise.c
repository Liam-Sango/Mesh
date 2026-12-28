/* S42 — piecewise polynomial fields. */
/* Evaluate or integrate global-coordinate polynomials on half-open cells with a closed final
 * endpoint. Breakpoints must increase strictly. Interval locations must be singletons. At an
 * interior join, derivative order k requires agreement through all orders 0 to k. */
/* Point lookup uses binary search plus local evaluation and any derivative checks. Integration
 * scans intersected cells after locating its start. */

#include "specialists/fields/piecewise.h"
#include "core/numeric.h"
#include "specialists/algebra/polynomial.h"
#include <mesh/formats/structured_fields.h>
#include <string.h>

typedef struct {
    size_t count;
    MeshValue *origin;
} Piecewise;

enum { PW_CELLS, PW_TERMS, PW_ORDER, PW_ORIGIN_BYTES };

static Piecewise *header(const MeshValue *v)
{
    return v->data.native.payload;
}
static MeshNum *breaks(const MeshValue *v)
{
    return (MeshNum *)(void *)(header(v) + 1);
}
static MeshValue **cells(const MeshValue *v)
{
    return (MeshValue **)(void *)(breaks(v) + header(v)->count + 1);
}
static MeshApiStatus pw_meta(MeshDomain d, size_t n, size_t bits, size_t terms, uint64_t degree,
                             MeshMetadata *out)
{
    size_t np, bytes, tmp, heap;
    if (!mesh_api_add_size(n, 1, &np) || !mesh_api_mul_size(np, sizeof(MeshNum), &bytes) ||
        !mesh_api_mul_size(n, sizeof(MeshValue *), &tmp) || !mesh_api_add_size(bytes, tmp, &bytes) ||
        !mesh_api_add_size(bytes, sizeof(Piecewise), &bytes) || !mesh_num_heap_bound(d, bits, np, &heap))
        return MESH_RANGE;
    *out = mesh_api_metadata(MESH_KIND_PIECEWISE, bytes, 1, 1);
    out->layout[PW_CELLS] = n;
    out->layout[PW_TERMS] = terms;
    if (!mesh_api_mul_size(n, terms, &out->info.terms_upper))
        return MESH_RANGE;
    out->info.domain = d;
    out->info.guarantee = d == MESH_DOMAIN_INTERVAL ? MESH_PRECISION_ENCLOSED : MESH_PRECISION_EXACT;
    out->info.coefficient_bits_upper = bits;
    out->exponent_upper = degree;
    return mesh_api_add_size(out->retained_bytes, heap, &out->retained_bytes) ? MESH_OK : MESH_RANGE;
}
void mesh_piecewise_destroy(MeshValue *v)
{
    if (!v->data.native.payload)
        return;
    for (size_t i = 0; i <= header(v)->count; ++i)
        mesh_num_clear(v->context, &breaks(v)[i]);
    for (size_t i = 0; i < header(v)->count; ++i)
        if (cells(v)[i])
            mesh_value_release(cells(v)[i]);
    if (header(v)->origin)
        mesh_value_release(header(v)->origin);
}
static MeshApiStatus compare(MeshContext *c, MeshDomain d, const MeshNum *a, const MeshNum *b, int *cmp)
{
    if (d == MESH_DOMAIN_INTERVAL) {
        if (a->interval.lower != a->interval.upper || b->interval.lower != b->interval.upper)
            return MESH_GUARANTEE;
        *cmp = (a->interval.lower > b->interval.lower) - (a->interval.lower < b->interval.lower);
        return MESH_OK;
    }
    return mesh_num_compare(c, d, a, b, cmp);
}

static MeshApiStatus locate_cell(MeshContext *c, const MeshValue *field, const MeshNum *point, size_t *cell)
{
    const size_t n = header(field)->count;
    size_t lo = 0, hi = n;
    while (lo < hi) {
        const size_t mid = lo + (hi - lo) / 2;
        int cmp;
        MeshApiStatus s = compare(c, field->meta.info.domain, point, &breaks(field)[mid + 1], &cmp);
        if (s != MESH_OK)
            return s;
        if (cmp >= 0)
            lo = mid + 1;
        else
            hi = mid;
    }
    *cell = lo == n ? n - 1 : lo;
    return MESH_OK;
}
MeshApiStatus mesh_piecewise_import(MeshContext *c, const void *data, size_t size, MeshValue **out)
{
    if (!data || size != sizeof(MeshPiecewisePolynomialInput))
        return MESH_INVALID;
    const MeshPiecewisePolynomialInput *x = data;
    if (x->domain != MESH_DOMAIN_Q && x->domain != MESH_DOMAIN_INTERVAL)
        return MESH_UNSUPPORTED;
    if (!x->cell_count || !x->breakpoints || !x->cells)
        return MESH_INVALID;
    MeshMetadata m;
    MeshApiStatus s = pw_meta(x->domain, x->cell_count, 0, 0, 0, &m);
    if (s != MESH_OK)
        return s;
#ifdef MESH_BENCH_RECOUNT
    mesh_recount_expected(1 + m.layout[PW_CELLS]);
#endif
    s = mesh_api_charge(c, x->cell_count + 1);
    MeshValue *v = NULL;
    if (s == MESH_OK)
        s = mesh_native_new(c, &m, m.info.stored_bytes, &v);
    if (s != MESH_OK)
        return s;
    header(v)->count = x->cell_count;
    size_t bits = 0, terms = 0, total_terms = 0, retained = v->meta.retained_bytes;
    uint64_t degree = 0;
    bool integral = x->domain == MESH_DOMAIN_Q;
    for (size_t i = 0; s == MESH_OK && i <= x->cell_count; ++i) {
        s = mesh_num_import(c, x->domain, &x->breakpoints[i], &breaks(v)[i]);
        if (s != MESH_OK)
            break;
        if (x->domain == MESH_DOMAIN_INTERVAL && breaks(v)[i].interval.lower != breaks(v)[i].interval.upper) {
            s = MESH_INVALID;
            break;
        }
        int cmp = 0;
        if (i)
            s = compare(c, x->domain, &breaks(v)[i - 1], &breaks(v)[i], &cmp);
        if (s == MESH_OK && i && cmp >= 0)
            s = MESH_INVALID;
        integral = integral && !breaks(v)[i].denominator.sign;
        size_t b = mesh_num_bits(x->domain, &breaks(v)[i]);
        if (b > bits)
            bits = b;
        if (!mesh_api_add_size(retained, mesh_num_heap_bytes(&breaks(v)[i]), &retained))
            s = MESH_RANGE;
    }
    for (size_t i = 0; s == MESH_OK && i < x->cell_count; ++i) {
        if (x->cells[i].domain != x->domain) {
            s = MESH_INVALID;
            break;
        }
        s = mesh_polynomial_import(c, &x->cells[i], &cells(v)[i]);
        if (s != MESH_OK)
            break;
        MeshMetadata *p = &cells(v)[i]->meta;
        integral = integral && p->integer_entries;
        if (p->info.coefficient_bits_upper > bits)
            bits = p->info.coefficient_bits_upper;
        if (p->info.terms_upper > terms)
            terms = p->info.terms_upper;
        if (!mesh_api_add_size(total_terms, p->info.terms_upper, &total_terms))
            s = MESH_RANGE;
        if (p->exponent_upper > degree)
            degree = p->exponent_upper;
        if (!mesh_api_add_size(retained, p->retained_bytes, &retained))
            s = MESH_RANGE;
    }
    v->meta.info.coefficient_bits_upper = bits;
    v->meta.info.terms_upper = total_terms;
    v->meta.layout[PW_TERMS] = terms;
    v->meta.exponent_upper = degree;
    v->meta.retained_bytes = retained;
    v->meta.integer_entries = integral;
    if (s == MESH_OK)
        s = mesh_api_check_metadata(c, &v->meta);
    if (s == MESH_OK)
        *out = v;
    else
        mesh_value_release(v);
    return s;
}
MeshApiStatus mesh_piecewise_probe(const MeshBuiltinRoute *r, const MeshMetadata *const *in,
                                   const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound, bool v2)
{
    if (req->attr_count)
        return MESH_INVALID;
    const MeshMetadata *field = in[0];
    const MeshDomain d = field->info.domain;
    const size_t n = field->layout[PW_CELLS], terms = field->layout[PW_TERMS];
    const MeshMetadata cell = {.exponent_upper = field->exponent_upper,
                               .info = {.domain = d,
                                        .coefficient_bits_upper = field->info.coefficient_bits_upper,
                                        .terms_upper = terms}};
    size_t bits = field->info.coefficient_bits_upper;
    const bool derivative = !strcmp(r->operation_id, "calculus.partial");
    const bool integral = !strcmp(r->operation_id, "calculus.definite_integral");
    size_t ops = 0, comparison_bits = 0, extra_work = 0, extra_live = 0;
    if (derivative) {
        MeshMetadata derived_cell;
        MeshApiBound cell_bound;
        MeshApiStatus s = mesh_polynomial_derivative_bound(&cell, &derived_cell, &cell_bound);
        if (s != MESH_OK)
            return s;
        bits = derived_cell.info.coefficient_bits_upper;
        s = pw_meta(d, n, bits, terms, derived_cell.exponent_upper, out);
        if (s != MESH_OK)
            return s;
        out->integer_entries = field->integer_entries;
        const size_t order = field->layout[PW_ORDER];
        out->layout[PW_ORIGIN_BYTES] = order ? field->layout[PW_ORIGIN_BYTES] : field->retained_bytes;
        size_t cells_bytes;
        if (!mesh_api_add_size(order, 1, &out->layout[PW_ORDER]) ||
            !mesh_api_mul_size(n, derived_cell.retained_bytes, &cells_bytes) ||
            !mesh_api_add_size(out->retained_bytes, cells_bytes, &out->retained_bytes) ||
            !mesh_api_add_size(out->retained_bytes, out->layout[PW_ORIGIN_BYTES], &out->retained_bytes) ||
            !mesh_api_add_size(n, 1, &ops) || !mesh_api_mul_size(n, cell_bound.work, &extra_work))
            return MESH_RANGE;
        extra_live = cell_bound.live_bytes - derived_cell.retained_bytes;
    } else {
        if (in[1]->info.domain != d || (integral && in[2]->info.domain != d))
            return MESH_INVALID;
        size_t pointbits = in[1]->info.coefficient_bits_upper;
        if (integral && in[2]->info.coefficient_bits_upper > pointbits)
            pointbits = in[2]->info.coefficient_bits_upper;
        if (field->info.coefficient_bits_upper > pointbits)
            pointbits = field->info.coefficient_bits_upper;
        comparison_bits = pointbits;
        const size_t order = integral ? 0 : field->layout[PW_ORDER];
        if (order > UINT64_MAX - field->exponent_upper)
            return MESH_RANGE;
        const uint64_t degree = field->exponent_upper + (uint64_t)order;
        MeshApiStatus s = mesh_polynomial_sample_bound(d, terms, field->info.coefficient_bits_upper, degree,
                                                       pointbits, integral, &bits, &ops);
        if (s != MESH_OK)
            return s;
        if (integral) {
            size_t cells_plus;
            if (!mesh_api_add_size(n, 2, &cells_plus) || !mesh_api_add_size(ops, 8, &ops) ||
                !mesh_api_mul_size(ops, cells_plus, &ops))
                return MESH_RANGE;
            if (d == MESH_DOMAIN_Q) {
                size_t np, generic_bits, integral_bits;
                const bool generic = mesh_api_add_size(n, 1, &np) &&
                                     mesh_api_mul_size(bits, np, &generic_bits);
                bool integral_bound = false;
                if (v2 && field->integer_entries && degree < SIZE_MAX) {
                    /* The clipping endpoints supply the only rational bases.
                     * The antiderivative divisors 1..k all divide k!. */
                    const size_t k = (size_t)degree + 1;
                    size_t power_bits, divisor_bits, count;
                    integral_bound = mesh_api_mul_size(k, pointbits, &power_bits) &&
                                     mesh_api_mul_size(k, mesh_api_ceil_log2(k), &divisor_bits) &&
                                     mesh_api_mul_size(n, terms, &count) &&
                                     mesh_api_mul_size(power_bits, 3, &integral_bits) &&
                                     mesh_api_add_size(integral_bits, divisor_bits, &integral_bits) &&
                                     mesh_api_add_size(integral_bits, field->info.coefficient_bits_upper,
                                                       &integral_bits) &&
                                     mesh_api_add_size(integral_bits, mesh_api_ceil_log2(count) + 4,
                                                       &integral_bits);
                }
                if (integral_bound && (!generic || integral_bits < generic_bits))
                    bits = integral_bits;
                else if (generic)
                    bits = generic_bits;
                else
                    return MESH_RANGE;
            }
        } else {
            if (order) {
                size_t pairs, samples;
                if (!mesh_api_add_size(order, 1, &pairs) || !mesh_api_mul_size(pairs, 2, &samples) ||
                    !mesh_api_mul_size(ops, samples, &ops) || !mesh_api_add_size(ops, pairs, &ops))
                    return MESH_RANGE;
                if (order > 1) {
                    MeshMetadata ancestor = cell, derived_cell;
                    MeshApiBound cell_bound;
                    ancestor.exponent_upper = degree;
                    s = mesh_polynomial_derivative_bound(&ancestor, &derived_cell, &cell_bound);
                    if (s != MESH_OK)
                        return s;
                    /* At most two previous and two new cell derivatives are live. */
                    if (!mesh_api_mul_size(order - 1, 2, &extra_work) ||
                        !mesh_api_mul_size(extra_work, cell_bound.work, &extra_work) ||
                        !mesh_api_mul_size(derived_cell.retained_bytes, 3, &extra_live) ||
                        !mesh_api_add_size(extra_live, cell_bound.live_bytes, &extra_live))
                        return MESH_RANGE;
                }
            }
            if (!mesh_api_add_size(ops, mesh_api_ceil_log2(n) + 9, &ops))
                return MESH_RANGE;
        }
        *out = mesh_native_scalar_metadata(d, bits);
    }
    size_t sw, ss, heap;
    const size_t scratch_bits = comparison_bits > bits ? comparison_bits : bits;
    if (!mesh_num_bound(d, scratch_bits, &sw, &ss) || !mesh_api_add_size(ops, 16, &ops) ||
        !mesh_api_mul_size(ops, sw, &bound->work) || !mesh_api_mul_size(bound->work, 16, &bound->work) ||
        !mesh_api_add_size(bound->work, 4096, &bound->work) ||
        !mesh_api_add_size(bound->work, extra_work, &bound->work) ||
        !mesh_num_heap_bound(d, scratch_bits, 16, &heap) ||
        !mesh_api_add_size(out->retained_bytes, ss, &bound->live_bytes) ||
        !mesh_api_add_size(bound->live_bytes, heap, &bound->live_bytes) ||
        !mesh_api_add_size(bound->live_bytes, 4096, &bound->live_bytes) ||
        !mesh_api_add_size(bound->live_bytes, extra_live, &bound->live_bytes))
        return MESH_RANGE;
    return MESH_OK;
}

static MeshApiStatus sample_matching_pair(MeshContext *ctx, MeshDomain domain, const MeshValue *left,
                                          const MeshValue *right, const MeshNum *point, MeshNum *out)
{
    MeshNum a = {0}, b = {0};
    MeshApiStatus status = mesh_polynomial_sample(ctx, domain, left, point, NULL, &a);
    if (status == MESH_OK)
        status = mesh_polynomial_sample(ctx, domain, right, point, NULL, &b);
    int cmp = 0;
    if (status == MESH_OK)
        status = compare(ctx, domain, &a, &b, &cmp);
    if (status == MESH_OK && cmp)
        status = MESH_GUARANTEE;
    mesh_num_clear(ctx, &a);
    if (status == MESH_OK && out)
        *out = b;
    else
        mesh_num_clear(ctx, &b);
    return status;
}

static MeshApiStatus sample_derivative_join(MeshContext *ctx, const MeshValue *field, size_t cell,
                                            const MeshNum *point, MeshNum *out)
{
    const MeshValue *origin = header(field)->origin;
    const size_t order = field->meta.layout[PW_ORDER];
    const MeshDomain domain = field->meta.info.domain;
    const MeshValue *sides[] = {cells(origin)[cell - 1], cells(origin)[cell]};
    if (domain == MESH_DOMAIN_INTERVAL && point->interval.lower == 0 && point->interval.upper == 0) {
        /* At zero the k-th derivative is k! times the k-th coefficient. The
         * original singleton coefficients certify agreement before rounding. */
        const MeshApiStatus status =
            mesh_polynomial_match_interval_coefficients(ctx, sides[0], sides[1], order);
        return status == MESH_OK ? mesh_polynomial_sample(ctx, domain, cells(field)[cell], point, NULL, out)
                                 : status;
    }
    MeshValue *owned[2] = {0};
    MeshApiStatus status = MESH_OK;
    /* Verify every lower-order limit before reading the requested derivative. */
    for (size_t k = 0; status == MESH_OK && k < order; ++k) {
        status = sample_matching_pair(ctx, domain, sides[0], sides[1], point, NULL);
        if (k + 1 == order)
            break;
        for (size_t i = 0; status == MESH_OK && i < 2; ++i) {
            MeshValue *next = NULL;
            status = mesh_polynomial_derivative(ctx, sides[i], &next);
            mesh_value_release(owned[i]);
            owned[i] = next;
            sides[i] = next;
        }
    }
    mesh_value_release(owned[0]);
    mesh_value_release(owned[1]);
    return status == MESH_OK
               ? sample_matching_pair(ctx, domain, cells(field)[cell - 1], cells(field)[cell], point, out)
               : status;
}

MeshApiStatus mesh_piecewise_run(MeshContext *c, const MeshBuiltinRoute *r, const MeshValue *const *in,
                                 const MeshRequest *req, MeshValue **out)
{
    const bool derivative = !strcmp(r->operation_id, "calculus.partial");
    const bool integral = !strcmp(r->operation_id, "calculus.definite_integral");
    if (r->input_count != (derivative ? 1u : integral ? 3u : 2u))
        return MESH_INVALID;
    const MeshMetadata *im[] = {&in[0]->meta, derivative ? NULL : &in[1]->meta,
                                integral ? &in[2]->meta : NULL};
    MeshMetadata m;
    MeshApiBound b;
    MeshApiStatus s = mesh_piecewise_probe(r, im, req, &m, &b, mesh_api_v2(c));
    if (s != MESH_OK)
        return s;
    s = mesh_api_admit(c, b.work, b.live_bytes);
    if (s == MESH_OK)
        s = mesh_api_begin_kernel(c, b.work);
    if (s != MESH_OK)
        return s;
    MeshValue *v = NULL;
    MeshNum x = {0}, y = {0}, sum = {0}, value = {0}, tmp = {0};
    const MeshValue *field = in[0];
    const size_t n = header(field)->count;
    MeshDomain d = im[0]->info.domain;
    if (derivative) {
        s = mesh_native_new(c, &m, m.info.stored_bytes, &v);
        if (s == MESH_OK) {
            header(v)->count = n;
            MeshValue *origin = header(field)->origin;
            if (!origin)
                origin = (MeshValue *)field;
            s = mesh_value_retain(origin);
            if (s == MESH_OK)
                header(v)->origin = origin;
        }
        for (size_t i = 0; s == MESH_OK && i <= n; ++i)
            s = mesh_num_copy(c, &breaks(field)[i], &breaks(v)[i]);
        for (size_t i = 0; s == MESH_OK && i < n; ++i)
            s = mesh_polynomial_derivative(c, cells(field)[i], &cells(v)[i]);
        goto done;
    }
    s = mesh_native_read_number(in[1], &x);
    if (s == MESH_OK && integral)
        s = mesh_native_read_number(in[2], &y);
    int cmp = 0;
    bool reverse = false, empty = false;
    if (s == MESH_OK && integral) {
        s = compare(c, d, &x, &y, &cmp);
        empty = s == MESH_OK && cmp == 0;
        if (s == MESH_OK && cmp > 0) {
            MeshNum swap = x;
            x = y;
            y = swap;
            reverse = true;
        }
    }
    if (s == MESH_OK) {
        s = compare(c, d, &x, &breaks(field)[0], &cmp);
        if (s == MESH_OK && cmp < 0)
            s = MESH_RANGE;
    }
    if (s == MESH_OK) {
        s = compare(c, d, integral ? &y : &x, &breaks(field)[n], &cmp);
        if (s == MESH_OK && cmp > 0)
            s = MESH_RANGE;
    }
    if (s != MESH_OK)
        goto done;
    size_t cell = 0;
    if (!empty)
        s = locate_cell(c, field, &x, &cell);
    if (s != MESH_OK)
        goto done;
    if (!integral) {
        if (header(field)->origin && cell > 0) {
            s = compare(c, d, &x, &breaks(field)[cell], &cmp);
            if (s == MESH_OK && cmp == 0) {
                s = sample_derivative_join(c, field, cell, &x, &value);
                if (s == MESH_OK)
                    s = mesh_native_number(c, d, &value, &v);
                goto done;
            }
        }
        if (s == MESH_OK)
            s = mesh_polynomial_sample(c, d, cells(field)[cell], &x, NULL, &value);
        if (s == MESH_OK)
            s = mesh_native_number(c, d, &value, &v);
        goto done;
    }
    s = mesh_num_i64(c, d, 0, &sum);
    for (size_t i = cell; s == MESH_OK && !empty && i < n; ++i) {
        int a, bv;
        s = compare(c, d, &y, &breaks(field)[i], &bv);
        if (s != MESH_OK || bv <= 0)
            break;
        const MeshNum *lower = &x, *upper = &y;
        s = compare(c, d, &x, &breaks(field)[i], &a);
        if (s != MESH_OK)
            break;
        if (a < 0)
            lower = &breaks(field)[i];
        s = compare(c, d, &y, &breaks(field)[i + 1], &bv);
        if (s != MESH_OK)
            break;
        if (bv > 0)
            upper = &breaks(field)[i + 1];
        s = mesh_polynomial_sample(c, d, cells(field)[i], lower, upper, &value);
        if (s == MESH_OK)
            s = mesh_num_add(c, d, &sum, &value, &tmp);
        mesh_num_clear(c, &value);
        if (s == MESH_OK) {
            mesh_num_clear(c, &sum);
            sum = tmp;
            memset(&tmp, 0, sizeof tmp);
        }
    }
    if (s == MESH_OK && reverse) {
        s = mesh_num_neg(c, d, &sum, &tmp);
        if (s == MESH_OK) {
            mesh_num_clear(c, &sum);
            sum = tmp;
            memset(&tmp, 0, sizeof tmp);
        }
    }
    if (s == MESH_OK)
        s = mesh_native_number(c, d, &sum, &v);
done:
    mesh_num_clear(c, &sum);
    mesh_num_clear(c, &value);
    mesh_num_clear(c, &tmp);
    mesh_api_end_kernel(c);
    if (s == MESH_OK)
        *out = v;
    else if (v)
        mesh_value_release(v);
    return s;
}
