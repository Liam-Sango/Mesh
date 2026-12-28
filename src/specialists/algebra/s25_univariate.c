/* S25 — univariate polynomials. */
/* Represent a univariate polynomial by strictly increasing unsigned 64-bit exponents and nonzero
 * coefficients. Exponent sums and integration increments must fit u64. Use exact rational
 * points or enclosing interval arithmetic as appropriate. */
/* Evaluation powers each term independently in O(1+log(j+1)) scalar operations for exponent j.
 * Multiplication inserts up to st candidates and may move quadratically many entries. */

#include "specialists/algebra/polynomial_module.h"

static size_t used_terms(const MeshValue *value)
{
    return value->meta.layout[MESH_POLYNOMIAL_TERMS];
}

MeshApiStatus mesh_polynomial_poly_meta(MeshDomain domain, size_t terms, size_t bits, uint64_t exponent,
                                        MeshMetadata *out)
{
    size_t bytes, limbs;
    if (!mesh_api_mul_size(terms, sizeof(PolyTerm), &bytes) ||
        !mesh_num_heap_bound(domain, bits, terms, &limbs))
        return MESH_BUDGET;
    *out = mesh_api_metadata(MESH_KIND_UNIVARIATE, bytes, 1, 1);
    out->layout[MESH_POLYNOMIAL_TERMS] = terms;
    out->info.terms_upper = terms;
    out->info.coefficient_bits_upper = bits;
    out->info.domain = domain;
    out->info.guarantee = mesh_polynomial_domain_precision(domain);
    out->exponent_upper = exponent;
    return mesh_api_add_size(out->retained_bytes, limbs, &out->retained_bytes) ? MESH_OK : MESH_BUDGET;
}

static MeshApiStatus poly_publish(MeshValue *value, size_t length)
{
    PolyTerm *terms = value->data.native.payload;
    const MeshDomain domain = value->meta.info.domain;
    size_t bits = 0, bytes;
    bool integral = domain == MESH_DOMAIN_Q;
    if (!mesh_api_add_size(sizeof *value, value->data.native.bytes, &bytes))
        return MESH_BUDGET;
    for (size_t i = 0; i < length; ++i) {
        const MeshNum *coefficient = &terms[i].coefficient;
        size_t b = mesh_num_bits(domain, coefficient);
        integral = integral && !coefficient->denominator.sign;
        if (b > bits)
            bits = b;
        if (!mesh_api_add_size(bytes, mesh_num_heap_bytes(&terms[i].coefficient), &bytes))
            return MESH_BUDGET;
    }
    value->meta.layout[MESH_POLYNOMIAL_TERMS] = length;
    value->meta.info.terms_upper = length;
    value->meta.info.coefficient_bits_upper = bits;
    value->meta.exponent_upper = length ? terms[length - 1].exponent : 0;
    value->meta.retained_bytes = bytes;
    value->meta.integer_entries = integral;
    return MESH_OK;
}

void mesh_polynomial_clear_poly(MeshValue *value)
{
    PolyTerm *terms = value->data.native.payload;
    const size_t capacity = value->data.native.bytes / sizeof *terms;
    for (size_t i = 0; i < capacity; ++i)
        mesh_num_clear(value->context, &terms[i].coefficient);
}

MeshApiStatus mesh_polynomial_import(MeshContext *ctx, const MeshUnivariateInput *input, MeshValue **out)
{
    if (!mesh_polynomial_polynomial_domain(input->domain))
        return MESH_UNSUPPORTED;
    if (input->term_count && !input->terms)
        return MESH_INVALID;
    MeshMetadata meta;
    MeshApiStatus status = mesh_polynomial_poly_meta(input->domain, input->term_count, 0, 0, &meta);
#ifdef MESH_BENCH_RECOUNT
    if (status == MESH_OK && mesh_api_v2(ctx))
        mesh_recount_expected(meta.info.stored_bytes / sizeof(PolyTerm));
#endif
    if (status == MESH_OK)
        status = mesh_api_charge(ctx, input->term_count);
    if (status != MESH_OK)
        return status;
    MeshValue *value = NULL;
    status = mesh_native_new(ctx, &meta, meta.info.stored_bytes, &value);
    if (status != MESH_OK)
        return status;
    PolyTerm *terms = value->data.native.payload;
    for (size_t i = 0; status == MESH_OK && i < input->term_count; ++i) {
        const MeshPolynomialTermInput *term = &input->terms[i];
        if (i && terms[i - 1].exponent >= term->exponent) {
            status = MESH_INVALID;
            break;
        }
        terms[i].exponent = term->exponent;
        status = mesh_num_import(ctx, input->domain, &term->coefficient, &terms[i].coefficient);
        if (status == MESH_OK && mesh_num_is_zero(input->domain, &terms[i].coefficient))
            status = MESH_INVALID;
    }
    if (status == MESH_OK)
        status = poly_publish(value, input->term_count);
    if (status == MESH_OK)
        *out = value;
    else
        mesh_value_release(value);
    return status;
}

size_t mesh_polynomial_ceil_log2(size_t n)
{
    size_t bits = 0;
    if (n)
        --n;
    while (n) {
        ++bits;
        n >>= 1;
    }
    return bits;
}

static size_t u64_bits(uint64_t value)
{
    size_t bits = 0;
    while (value) {
        ++bits;
        value >>= 1;
    }
    return bits;
}

MeshApiStatus mesh_polynomial_poly_operation_bound(PolyOperation operation, const MeshMetadata *a,
                                                   const MeshMetadata *b, MeshMetadata *out,
                                                   MeshApiBound *bound, bool v2)
{
    const MeshDomain domain = a->info.domain;
    const size_t terms_a = a->info.terms_upper;
    size_t terms = terms_a, bits = a->info.coefficient_bits_upper, steps = terms;
    uint64_t highest = a->exponent_upper;
    size_t insert_work = 0;
    if (operation != POLY_DERIVATIVE && (!b || domain != b->info.domain))
        return MESH_INVALID;
    switch (operation) {
    case POLY_ADD:
        if (!mesh_api_add_size(terms, b->info.terms_upper, &terms) ||
            !mesh_api_add_size(bits, b->info.coefficient_bits_upper, &bits) ||
            !mesh_api_add_size(bits, 1, &bits))
            return MESH_BUDGET;
        if (highest < b->exponent_upper)
            highest = b->exponent_upper;
        steps = terms;
        break;
    case POLY_MULTIPLY: {
        if (!mesh_api_mul_size(terms, b->info.terms_upper, &terms) ||
            !mesh_api_add_size(bits, b->info.coefficient_bits_upper, &bits))
            return MESH_BUDGET;
        if (highest > UINT64_MAX - b->exponent_upper)
            return MESH_RANGE;
        highest += b->exponent_upper;
        /* For a fixed exponent, each term can match at most once. Only
         * the matching products contribute to that common denominator. */
        size_t matches = terms;
        if (v2 && terms)
            matches = terms_a < b->info.terms_upper ? terms_a : b->info.terms_upper;
        if (domain == MESH_DOMAIN_Q && !mesh_api_mul_size(bits, matches, &bits))
            return MESH_BUDGET;
        if (!mesh_api_add_size(bits, mesh_polynomial_ceil_log2(terms), &bits))
            return MESH_BUDGET;
        if (v2) {
            /* Each candidate does one product and at most one addition.
             * A search and movement may each span the full term buffer. */
            if (!mesh_api_add_size(terms, 1, &insert_work) ||
                !mesh_api_mul_size(terms, insert_work, &insert_work) ||
                !mesh_api_mul_size(insert_work, sizeof(PolyTerm) + 16, &insert_work) ||
                !mesh_api_mul_size(terms, 2, &steps))
                return MESH_BUDGET;
        } else if (!mesh_api_add_size(terms, 1, &steps) || !mesh_api_mul_size(terms, steps, &steps)) {
            return MESH_BUDGET;
        }
        break;
    }
    case POLY_DERIVATIVE:
        if (highest)
            --highest;
        if (!mesh_api_add_size(bits, u64_bits(a->exponent_upper), &bits))
            return MESH_BUDGET;
        break;
    }
    if (domain == MESH_DOMAIN_INTERVAL)
        bits = 64;
    MeshApiStatus status = mesh_polynomial_poly_meta(domain, terms, bits, highest, out);
    if (status != MESH_OK)
        return status;
    size_t work, scratch;
    if (!mesh_num_bound(domain, bits, &work, &scratch) || !mesh_api_add_size(work, sizeof(PolyTerm), &work) ||
        !mesh_api_mul_size(work, steps, &work) || !mesh_api_add_size(work, insert_work, &work) ||
        !mesh_api_add_size(work, out->retained_bytes, &work) ||
        !mesh_api_add_size(work, 512, &work) || !mesh_api_mul_size(scratch, 4, &scratch) ||
        !mesh_api_add_size(scratch, out->retained_bytes, &scratch))
        return MESH_BUDGET;
    *bound = (MeshApiBound){work, scratch};
    return MESH_OK;
}

/* The sparse product sorts as it inserts and merges collisions. Its probe
 * covers every candidate pair and worst-case movement of the term buffer. */
static MeshApiStatus insert_term(MeshContext *ctx, MeshDomain domain, PolyTerm *terms, size_t *count,
                                 uint64_t exponent, MeshNum *coefficient)
{
    if (mesh_num_is_zero(domain, coefficient))
        return MESH_OK;
    size_t at = 0;
    while (at < *count && terms[at].exponent < exponent)
        ++at;
    if (at < *count && terms[at].exponent == exponent) {
        MeshNum sum = {0};
        MeshApiStatus status = mesh_num_add(ctx, domain, &terms[at].coefficient, coefficient, &sum);
        if (status != MESH_OK)
            return status;
        mesh_num_clear(ctx, &terms[at].coefficient);
        if (mesh_num_is_zero(domain, &sum)) {
            mesh_num_clear(ctx, &sum);
            --*count;
            memmove(terms + at, terms + at + 1, (*count - at) * sizeof *terms);
            terms[*count] = (PolyTerm){0};
        } else {
            terms[at].coefficient = sum;
        }
    } else {
        memmove(terms + at + 1, terms + at, (*count - at) * sizeof *terms);
        terms[at] = (PolyTerm){exponent, *coefficient};
        *coefficient = (MeshNum){0};
        ++*count;
    }
    return MESH_OK;
}

MeshApiStatus mesh_polynomial_poly_transform(MeshContext *ctx, PolyOperation operation, const MeshValue *a,
                                             const MeshValue *b, const MeshMetadata *meta, MeshValue **out)
{
    MeshValue *value = NULL;
    MeshApiStatus status = mesh_native_new(ctx, meta, meta->info.stored_bytes, &value);
    if (status != MESH_OK)
        return status;
    const MeshDomain domain = meta->info.domain;
    const PolyTerm *left = a->data.native.payload, *right = b ? b->data.native.payload : NULL;
    PolyTerm *terms = value->data.native.payload;
    const size_t n = used_terms(a), m = b ? used_terms(b) : 0;
    size_t used = 0;
    if (operation == POLY_ADD) {
        size_t i = 0, j = 0;
        while (status == MESH_OK && (i < n || j < m)) {
            PolyTerm *cell = &terms[used];
            if (i < n && j < m && left[i].exponent == right[j].exponent) {
                cell->exponent = left[i].exponent;
                status = mesh_num_add(ctx, domain, &left[i++].coefficient, &right[j++].coefficient,
                                      &cell->coefficient);
            } else {
                const PolyTerm *source =
                    i < n && (j == m || left[i].exponent < right[j].exponent) ? &left[i++] : &right[j++];
                cell->exponent = source->exponent;
                status = mesh_num_copy(ctx, &source->coefficient, &cell->coefficient);
            }
            if (status == MESH_OK && !mesh_num_is_zero(domain, &cell->coefficient))
                ++used;
        }
    } else if (operation == POLY_MULTIPLY) {
        for (size_t i = 0; status == MESH_OK && i < n; ++i) {
            for (size_t j = 0; status == MESH_OK && j < m; ++j) {
                MeshNum product = {0};
                status = mesh_num_mul(ctx, domain, &left[i].coefficient, &right[j].coefficient, &product);
                if (status == MESH_OK)
                    status = insert_term(ctx, domain, terms, &used, left[i].exponent + right[j].exponent,
                                         &product);
                mesh_num_clear(ctx, &product);
            }
        }
    } else {
        for (size_t i = 0; status == MESH_OK && i < n; ++i) {
            if (!left[i].exponent)
                continue;
            MeshNum factor = {0};
            status = mesh_num_u64(ctx, domain, left[i].exponent, &factor);
            if (status == MESH_OK)
                status = mesh_num_mul(ctx, domain, &left[i].coefficient, &factor, &terms[used].coefficient);
            if (status == MESH_OK)
                terms[used++].exponent = left[i].exponent - 1;
            mesh_num_clear(ctx, &factor);
        }
    }
    if (status == MESH_OK)
        status = poly_publish(value, used);
    if (status == MESH_OK)
        *out = value;
    else
        mesh_value_release(value);
    return status;
}

MeshApiStatus mesh_polynomial_derivative_bound(const MeshMetadata *input, MeshMetadata *output,
                                               MeshApiBound *bound)
{
    return mesh_polynomial_poly_operation_bound(POLY_DERIVATIVE, input, NULL, output, bound, false);
}

MeshApiStatus mesh_polynomial_derivative(MeshContext *ctx, const MeshValue *value, MeshValue **out)
{
    if (value->meta.kind != MESH_KIND_UNIVARIATE)
        return MESH_INVALID;
    MeshMetadata meta;
    MeshApiBound bound;
    MeshApiStatus status = mesh_polynomial_derivative_bound(&value->meta, &meta, &bound);
    return status == MESH_OK ? mesh_polynomial_poly_transform(ctx, POLY_DERIVATIVE, value, NULL, &meta, out)
                             : status;
}

MeshApiStatus mesh_polynomial_match_interval_coefficients(MeshContext *ctx, const MeshValue *left,
                                                          const MeshValue *right, uint64_t through_exponent)
{
    const PolyTerm *a = left->data.native.payload, *b = right->data.native.payload;
    const size_t a_count = used_terms(left), b_count = used_terms(right);
    size_t scans;
    if (!mesh_api_add_size(a_count, b_count, &scans))
        return MESH_BUDGET;
    const MeshApiStatus status = mesh_api_charge(ctx, scans);
    if (status != MESH_OK)
        return status;
    for (size_t i = 0;; ++i) {
        const bool has_a = i < a_count && a[i].exponent <= through_exponent;
        const bool has_b = i < b_count && b[i].exponent <= through_exponent;
        if (!has_a && !has_b)
            return MESH_OK;
        if (has_a != has_b || a[i].exponent != b[i].exponent)
            return MESH_GUARANTEE;
        const MeshInterval x = a[i].coefficient.interval, y = b[i].coefficient.interval;
        if (x.lower != x.upper || y.lower != y.upper || x.lower != y.lower)
            return MESH_GUARANTEE;
    }
}

MeshApiStatus mesh_polynomial_add_to(MeshContext *ctx, MeshDomain domain, MeshNum *a, const MeshNum *b)
{
    MeshNum sum = {0};
    MeshApiStatus status = mesh_num_add(ctx, domain, a, b, &sum);
    if (status == MESH_OK) {
        mesh_num_clear(ctx, a);
        *a = sum;
    }
    return status;
}

static MeshApiStatus sample_term(MeshContext *ctx, MeshDomain domain, const PolyTerm *term,
                                 const MeshNum *low, const MeshNum *high, MeshNum *out)
{
    MeshNum power = {0}, other = {0}, gap = {0}, divisor = {0}, scaled = {0};
    const uint64_t exponent = term->exponent + (high != NULL);
    MeshApiStatus status = mesh_num_pow(ctx, domain, low, exponent, &power);
    if (status == MESH_OK && high) {
        status = mesh_num_pow(ctx, domain, high, exponent, &other);
        if (status == MESH_OK)
            status = mesh_num_sub(ctx, domain, &other, &power, &gap);
        if (status == MESH_OK)
            status = mesh_num_u64(ctx, domain, exponent, &divisor);
        if (status == MESH_OK)
            status = mesh_num_div(ctx, domain, &gap, &divisor, &scaled);
    }
    if (status == MESH_OK)
        status = mesh_num_mul(ctx, domain, &term->coefficient, high ? &scaled : &power, out);
    mesh_num_clear(ctx, &power);
    mesh_num_clear(ctx, &other);
    mesh_num_clear(ctx, &gap);
    mesh_num_clear(ctx, &divisor);
    mesh_num_clear(ctx, &scaled);
    return status;
}

MeshApiStatus mesh_polynomial_sample(MeshContext *ctx, MeshDomain domain, const MeshValue *poly,
                                     const MeshNum *low, const MeshNum *high, MeshNum *out)
{
    const PolyTerm *terms = poly->data.native.payload;
    MeshNum total = {0};
    MeshApiStatus status = mesh_num_i64(ctx, domain, 0, &total);
    for (size_t i = 0; status == MESH_OK && i < used_terms(poly); ++i) {
        MeshNum term = {0};
        status = sample_term(ctx, domain, &terms[i], low, high, &term);
        if (status == MESH_OK)
            status = mesh_polynomial_add_to(ctx, domain, &total, &term);
        mesh_num_clear(ctx, &term);
    }
    if (status == MESH_OK)
        *out = total;
    else
        mesh_num_clear(ctx, &total);
    return status;
}

MeshApiStatus mesh_polynomial_sample_bound(MeshDomain domain, size_t terms, size_t coefficient_bits,
                                           uint64_t degree, size_t point_bits, bool integral, size_t *bits,
                                           size_t *operations)
{
    if (integral && degree == UINT64_MAX)
        return MESH_RANGE;
    degree += integral;
    const bool unit = domain != MESH_DOMAIN_INTERVAL && point_bits <= 1;
    size_t growth = 0, per_term = unit ? 2 : 2 * u64_bits(degree) + 3;
    if (integral)
        per_term = 2 * per_term + 8;
    if (!mesh_api_mul_size(terms, per_term + 2, operations) || !mesh_api_add_size(*operations, 1, operations))
        return MESH_BUDGET;
    if (domain == MESH_DOMAIN_INTERVAL) {
        *bits = 64;
        return MESH_OK;
    }
    if (!unit && (degree > SIZE_MAX || !mesh_api_mul_size((size_t)degree, point_bits, &growth)))
        return MESH_BUDGET;
    if (integral &&
        (!mesh_api_mul_size(growth, 2, &growth) || !mesh_api_add_size(growth, u64_bits(degree) + 1, &growth)))
        return MESH_BUDGET;
    if (!mesh_api_add_size(growth, coefficient_bits, &growth) ||
        !mesh_api_add_size(growth, mesh_polynomial_ceil_log2(terms) + 2, &growth))
        return MESH_BUDGET;
    if (domain == MESH_DOMAIN_Q && !mesh_api_mul_size(growth, terms ? terms : 1, &growth))
        return MESH_BUDGET;
    *bits = growth;
    return MESH_OK;
}

MeshApiStatus mesh_polynomial_scalar_bound(const MeshMetadata *meta, size_t operations, MeshApiBound *out)
{
    size_t work, live;
    if (!mesh_num_bound(meta->info.domain, meta->info.coefficient_bits_upper, &work, &live) ||
        !mesh_api_mul_size(operations, work, &work) || !mesh_api_add_size(work, 1024, &work) ||
        !mesh_api_mul_size(live, 16, &live) || !mesh_api_add_size(live, meta->retained_bytes, &live))
        return MESH_BUDGET;
    *out = (MeshApiBound){work, live};
    return MESH_OK;
}

static PolyOperation poly_operation(const MeshRequest *request)
{
    if (mesh_polynomial_is_op(request, "math.add"))
        return POLY_ADD;
    if (mesh_polynomial_is_op(request, "math.multiply"))
        return POLY_MULTIPLY;
    return POLY_DERIVATIVE;
}

MeshApiStatus mesh_polynomial_probe_univariate(const MeshBuiltinRoute *route, const MeshMetadata *const *in,
                                               const MeshRequest *request, MeshMetadata *out,
                                               MeshApiBound *bound)
{
    if (request->attr_count)
        return MESH_INVALID;
    if (route->output == MESH_KIND_UNIVARIATE) {
        const PolyOperation operation = poly_operation(request);
        const bool derivative = operation == POLY_DERIVATIVE;
        if (route->input_count != (derivative ? 1u : 2u))
            return MESH_INVALID;
        return mesh_polynomial_poly_operation_bound(operation, in[0], derivative ? NULL : in[1], out, bound, false);
    }
    const bool integral = route->input_count == 3;
    if ((!integral && route->input_count != 2) || !in[1] || (integral && !in[2]))
        return MESH_INVALID;
    const MeshDomain domain =
        in[1]->info.domain == MESH_DOMAIN_INTERVAL ? MESH_DOMAIN_INTERVAL : MESH_DOMAIN_Q;
    if ((in[0]->info.domain == MESH_DOMAIN_INTERVAL) != (domain == MESH_DOMAIN_INTERVAL))
        return MESH_NO_ROUTE;
    size_t point_bits = in[1]->info.coefficient_bits_upper;
    if (integral && in[2]->info.coefficient_bits_upper > point_bits)
        point_bits = in[2]->info.coefficient_bits_upper;
    size_t bits, ops;
    MeshApiStatus status =
        mesh_polynomial_sample_bound(domain, in[0]->info.terms_upper, in[0]->info.coefficient_bits_upper,
                                     in[0]->exponent_upper, point_bits, integral, &bits, &ops);
    if (status != MESH_OK)
        return status;
    *out = mesh_native_scalar_metadata(domain, bits);
    return mesh_polynomial_scalar_bound(out, ops, bound);
}

MeshApiStatus mesh_polynomial_run_univariate(MeshContext *ctx, const MeshBuiltinRoute *route,
                                             const MeshValue *const *in, const MeshRequest *request,
                                             MeshValue **out)
{
    const MeshMetadata *inputs[MESH_API_INPUTS] = {0};
    for (size_t i = 0; i < route->input_count; ++i)
        inputs[i] = &in[i]->meta;
    MeshMetadata meta;
    MeshApiBound bound;
    MeshApiStatus status = mesh_polynomial_probe_univariate(route, inputs, request, &meta, &bound);
    if (status == MESH_OK)
        status = mesh_api_admit(ctx, bound.work, bound.live_bytes);
    if (status == MESH_OK)
        status = mesh_api_begin_kernel(ctx, bound.work);
    if (status != MESH_OK)
        return status;
    if (route->output == MESH_KIND_UNIVARIATE) {
        status = mesh_polynomial_poly_transform(ctx, poly_operation(request), in[0],
                                                route->input_count == 2 ? in[1] : NULL, &meta, out);
    } else {
        MeshNum point, upper, result = {0};
        status = mesh_native_read_number(in[1], &point);
        if (status == MESH_OK && route->input_count == 3)
            status = mesh_native_read_number(in[2], &upper);
        if (status == MESH_OK)
            status = mesh_polynomial_sample(ctx, meta.info.domain, in[0], &point,
                                            route->input_count == 3 ? &upper : NULL, &result);
        if (status == MESH_OK)
            status = mesh_native_number(ctx, meta.info.domain, &result, out);
        mesh_num_clear(ctx, &result);
    }
    mesh_api_end_kernel(ctx);
    return status;
}
