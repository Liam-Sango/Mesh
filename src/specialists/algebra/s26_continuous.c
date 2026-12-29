/* S26 — separable continuous polynomials. */
/* Represent a sum of products of univariate polynomials, one per axis per term. Use matching
 * ordered axes and domains. Points and integration boxes must respect any supplied bounds. */
/* Integration computes one univariate integral per factor. Multiplication pairs terms and charges
 * for sparse polynomial products. */

#include "specialists/algebra/polynomial_module.h"

static bool continuous_bytes(size_t axes, size_t factors, size_t *offset, size_t *bytes)
{
    size_t labels, handles, ranges, prefix, remainder;
    if (!mesh_api_mul_size(axes, sizeof(uint64_t), &labels) ||
        !mesh_api_mul_size(factors, sizeof(MeshValue *), &handles) ||
        !mesh_api_mul_size(axes, 2 * sizeof(MeshNum), &ranges) ||
        !mesh_api_add_size(sizeof(uint64_t), labels, &prefix) || !mesh_api_add_size(prefix, handles, &prefix))
        return false;
    remainder = prefix % _Alignof(MeshNum);
    if (remainder && !mesh_api_add_size(prefix, _Alignof(MeshNum) - remainder, &prefix))
        return false;
    *offset = prefix;
    return mesh_api_add_size(prefix, ranges, bytes);
}

ContinuousView mesh_polynomial_continuous_view(const MeshValue *value)
{
    unsigned char *payload = value->data.native.payload;
    const size_t n = value->meta.layout[MESH_CONTINUOUS_AXES],
                 factors = value->meta.layout[MESH_CONTINUOUS_FACTORS];
    size_t offset = 0, bytes;
    (void)continuous_bytes(n, factors, &offset, &bytes);
    uint64_t *axes = (uint64_t *)(void *)(payload + sizeof(uint64_t));
    MeshNum *lower = (MeshNum *)(void *)(payload + offset);
    return (ContinuousView){axes, (MeshValue **)(void *)(axes + n), lower, lower + n};
}

static MeshApiStatus continuous_meta(MeshDomain domain, size_t axes, size_t rank, size_t per, size_t bits,
                                     uint64_t degree, MeshMetadata *out)
{
    size_t factors, count, bytes, offset, child_bytes, range_heap;
    if (!mesh_api_mul_size(axes ? axes : 1, rank, &factors) || !mesh_api_mul_size(factors, per, &count) ||
        !continuous_bytes(axes, factors, &offset, &bytes))
        return MESH_BUDGET;
    MeshMetadata child;
    MeshApiStatus status = mesh_polynomial_poly_meta(domain, per, bits, degree, &child);
    if (status != MESH_OK)
        return status;
    *out = mesh_api_metadata(MESH_KIND_CONTINUOUS_CP, bytes, axes, axes);
    out->layout[MESH_CONTINUOUS_AXES] = axes;
    out->layout[MESH_CONTINUOUS_RANK] = rank;
    out->layout[MESH_CONTINUOUS_TERMS] = per;
    out->layout[MESH_CONTINUOUS_FACTORS] = factors;
    out->info.rank_upper = rank;
    out->info.terms_upper = count;
    out->info.coefficient_bits_upper = bits;
    out->info.guarantee = mesh_polynomial_domain_precision(domain);
    out->info.domain = domain;
    out->exponent_upper = degree;
    if (!mesh_api_mul_size(factors, child.retained_bytes, &child_bytes) ||
        !mesh_num_heap_bound(domain, bits, 2 * axes, &range_heap) ||
        !mesh_api_add_size(out->retained_bytes, child_bytes, &out->retained_bytes) ||
        !mesh_api_add_size(out->retained_bytes, range_heap, &out->retained_bytes))
        return MESH_BUDGET;
    return MESH_OK;
}

static MeshApiStatus publish_continuous(MeshValue *value)
{
    const ContinuousView view = mesh_polynomial_continuous_view(value);
    size_t retained, max_terms = 0, bits = 0, total_terms = 0;
    uint64_t degree = 0;
    bool integrality = value->meta.info.domain == MESH_DOMAIN_Q;
    if (!mesh_api_add_size(sizeof *value, value->data.native.bytes, &retained))
        return MESH_BUDGET;
    for (size_t i = 0; i < value->meta.layout[MESH_CONTINUOUS_FACTORS]; ++i) {
        const MeshMetadata *child = &view.factors[i]->meta;
        integrality = integrality && child->integer_entries;
        if (child->exponent_upper > degree)
            degree = child->exponent_upper;
        if (child->info.terms_upper > max_terms)
            max_terms = child->info.terms_upper;
        if (child->info.coefficient_bits_upper > bits)
            bits = child->info.coefficient_bits_upper;
        if (!mesh_api_add_size(retained, child->retained_bytes, &retained) ||
            !mesh_api_add_size(total_terms, child->info.terms_upper, &total_terms))
            return MESH_BUDGET;
    }
    for (size_t i = 0; i < value->meta.layout[MESH_CONTINUOUS_AXES]; ++i) {
        const MeshNum *ends[] = {&view.lower[i], &view.upper[i]};
        for (size_t j = 0; j < 2; ++j) {
            const size_t width = mesh_num_bits(value->meta.info.domain, ends[j]);
            if (width > bits)
                bits = width;
            if (!mesh_api_add_size(retained, mesh_num_heap_bytes(ends[j]), &retained))
                return MESH_BUDGET;
        }
    }
    value->meta.layout[MESH_CONTINUOUS_TERMS] = max_terms;
    value->meta.info.terms_upper = total_terms;
    value->meta.exponent_upper = degree;
    value->meta.info.coefficient_bits_upper = bits;
    value->meta.retained_bytes = retained;
    value->meta.integer_entries = integrality;
    return MESH_OK;
}

void mesh_polynomial_clear_continuous(MeshValue *value)
{
    const ContinuousView view = mesh_polynomial_continuous_view(value);
    for (size_t i = 0; i < value->meta.layout[MESH_CONTINUOUS_FACTORS]; ++i)
        mesh_value_release(view.factors[i]);
    for (size_t i = 0; i < value->meta.layout[MESH_CONTINUOUS_AXES]; ++i) {
        mesh_num_clear(value->context, &view.lower[i]);
        mesh_num_clear(value->context, &view.upper[i]);
    }
}

static MeshApiStatus ordered(MeshContext *ctx, MeshDomain domain, const MeshNum *a, const MeshNum *b)
{
    if (domain == MESH_DOMAIN_INTERVAL && a->interval.upper <= b->interval.lower)
        return MESH_OK;
    int order;
    MeshApiStatus status = mesh_num_compare(ctx, domain, a, b, &order);
    return status != MESH_OK ? status : order <= 0 ? MESH_OK : MESH_INVALID;
}

MeshApiStatus mesh_polynomial_import_continuous(MeshContext *ctx, const MeshContinuousCpInput *input,
                                                MeshValue **out)
{
    const MeshDomain domain = input->domain;
    const size_t n = input->axis_count;
    if (domain != MESH_DOMAIN_Q && domain != MESH_DOMAIN_INTERVAL)
        return MESH_UNSUPPORTED;
    if ((n && !input->axis_ids) || (input->factor_count && !input->factors) ||
        (!!input->lower_bounds != !!input->upper_bounds))
        return MESH_INVALID;
    MeshMetadata meta;
    MeshApiStatus status = continuous_meta(domain, n, input->term_count, 0, 0, 0, &meta);
    if (status != MESH_OK)
        return status;
    if (meta.layout[MESH_CONTINUOUS_FACTORS] != input->factor_count)
        return MESH_INVALID;
    size_t scan;
    if (!mesh_api_mul_size(n, n, &scan) || !mesh_api_add_size(scan, input->factor_count, &scan))
        return MESH_BUDGET;
    status = mesh_api_charge(ctx, scan);
    if (status != MESH_OK)
        return status;
    MeshValue *value = NULL;
    status = mesh_native_new(ctx, &meta, meta.info.stored_bytes, &value);
    if (status != MESH_OK)
        return status;
    Continuous *header = value->data.native.payload;
    const ContinuousView view = mesh_polynomial_continuous_view(value);
    header->bounded = input->lower_bounds != NULL;
    for (size_t i = 0; status == MESH_OK && i < n; ++i) {
        view.axis_ids[i] = input->axis_ids[i];
        for (size_t j = 0; j < i; ++j)
            if (view.axis_ids[i] == view.axis_ids[j])
                status = MESH_INVALID;
        if (status == MESH_OK && header->bounded) {
            status = mesh_num_import(ctx, domain, &input->lower_bounds[i], &view.lower[i]);
            if (status == MESH_OK)
                status = mesh_num_import(ctx, domain, &input->upper_bounds[i], &view.upper[i]);
            if (status == MESH_OK)
                status = ordered(ctx, domain, &view.lower[i], &view.upper[i]);
        }
    }
    for (size_t i = 0; status == MESH_OK && i < input->factor_count; ++i) {
        const MeshUnivariateInput *factor = &input->factors[i];
        if (factor->domain != domain)
            status = MESH_INVALID;
        else
            status = mesh_polynomial_import(ctx, factor, &view.factors[i]);
        if (status == MESH_OK && !n && view.factors[i]->meta.exponent_upper)
            status = MESH_INVALID;
    }
    if (status == MESH_OK)
        status = publish_continuous(value);
    if (status == MESH_OK)
        status = mesh_api_check_metadata(ctx, &value->meta);
    if (status == MESH_OK)
        *out = value;
    else
        mesh_value_release(value);
    return status;
}

static MeshApiStatus same_axis_boxes(MeshContext *ctx, const MeshValue *a, const MeshValue *b)
{
    const ContinuousView av = mesh_polynomial_continuous_view(a), bv = mesh_polynomial_continuous_view(b);
    const bool bounded = ((const Continuous *)a->data.native.payload)->bounded;
    const MeshDomain d = a->meta.info.domain;
    if (bounded != ((const Continuous *)b->data.native.payload)->bounded)
        return MESH_INVALID;
    for (size_t i = 0; i < a->meta.layout[MESH_CONTINUOUS_AXES]; ++i) {
        if (av.axis_ids[i] != bv.axis_ids[i])
            return MESH_INVALID;
        if (!bounded)
            continue;
        const MeshNum *left[] = {&av.lower[i], &av.upper[i]};
        const MeshNum *right[] = {&bv.lower[i], &bv.upper[i]};
        for (size_t j = 0; j < 2; ++j) {
            if (d == MESH_DOMAIN_INTERVAL) {
                if (left[j]->interval.lower != right[j]->interval.lower ||
                    left[j]->interval.upper != right[j]->interval.upper)
                    return MESH_INVALID;
            } else {
                int relation;
                MeshApiStatus status = mesh_num_compare(ctx, d, left[j], right[j], &relation);
                if (status != MESH_OK)
                    return status;
                if (relation)
                    return MESH_INVALID;
            }
        }
    }
    return MESH_OK;
}

static MeshApiStatus copy_continuous_axes(MeshContext *ctx, MeshValue *dst, const MeshValue *src)
{
    const ContinuousView to = mesh_polynomial_continuous_view(dst),
                         from = mesh_polynomial_continuous_view(src);
    Continuous *header = dst->data.native.payload;
    *header = *(const Continuous *)src->data.native.payload;
    const size_t n = src->meta.layout[MESH_CONTINUOUS_AXES];
    if (n)
        memcpy(to.axis_ids, from.axis_ids, n * sizeof *to.axis_ids);
    for (size_t i = 0; header->bounded && i < n; ++i) {
        MeshApiStatus status = mesh_num_copy(ctx, &from.lower[i], &to.lower[i]);
        if (status == MESH_OK)
            status = mesh_num_copy(ctx, &from.upper[i], &to.upper[i]);
        if (status != MESH_OK)
            return status;
    }
    return MESH_OK;
}

static bool continuous_domain(MeshDomain model, MeshDomain vector)
{
    return model == vector ||
           (model == MESH_DOMAIN_Q && (vector == MESH_DOMAIN_Z || vector == MESH_DOMAIN_NAT));
}

static MeshApiStatus continuous_sample_bound(const MeshMetadata *model, size_t point_bits, bool integral,
                                             bool integer_values, MeshMetadata *out, MeshApiBound *bound)
{
    const MeshDomain domain = model->info.domain;
    const size_t coefficient_bits = model->info.coefficient_bits_upper;
    const size_t axes = model->layout[MESH_CONTINUOUS_AXES], rank = model->layout[MESH_CONTINUOUS_RANK],
                 factors = model->layout[MESH_CONTINUOUS_FACTORS];
    size_t factor_bits, sample_ops;
    MeshApiStatus status =
        mesh_polynomial_sample_bound(integer_values ? MESH_DOMAIN_Z : domain, model->layout[MESH_CONTINUOUS_TERMS], coefficient_bits,
                                     model->exponent_upper, point_bits, integral, &factor_bits, &sample_ops);
    if (status != MESH_OK)
        return status;
    /* Integer sums need only the width of one rank product plus the
     * logarithm of the rank. Rational rank sums can combine denominators. */
    const size_t width_factors = integer_values ? (axes ? axes : 1) : factors;
    size_t bits = 64;
    if (domain != MESH_DOMAIN_INTERVAL &&
        (!mesh_api_mul_size(factor_bits, width_factors, &bits) ||
         !mesh_api_add_size(bits, mesh_polynomial_ceil_log2(rank) + 4, &bits)))
        return MESH_BUDGET;
    if (bits < coefficient_bits)
        bits = coefficient_bits;
    *out = mesh_native_scalar_metadata(domain, bits);

    /* Only the products and rank sum grow to the full result width. */
    size_t combine_ops, factor_ops;
    if (!mesh_api_mul_size(rank, 4, &combine_ops) || !mesh_api_mul_size(factors, 2, &factor_ops) ||
        !mesh_api_add_size(combine_ops, factor_ops, &combine_ops) ||
        !mesh_api_add_size(combine_ops, 4, &combine_ops))
        return MESH_BUDGET;
    status = mesh_polynomial_scalar_bound(out, combine_ops, bound);
    if (status != MESH_OK)
        return status;

    size_t sample_work, sample_scratch, check_work, check_scratch, check_ops;
    const size_t check_bits = point_bits > coefficient_bits ? point_bits : coefficient_bits;
    if (!mesh_num_bound(domain, factor_bits, &sample_work, &sample_scratch) ||
        !mesh_num_bound(domain, check_bits, &check_work, &check_scratch) ||
        !mesh_api_add_size(sample_ops, 4, &sample_ops) ||
        !mesh_api_mul_size(sample_ops, factors, &sample_ops) ||
        !mesh_api_mul_size(sample_work, sample_ops, &sample_work) ||
        !mesh_api_mul_size(axes, 4, &check_ops) || !mesh_api_mul_size(check_work, check_ops, &check_work) ||
        !mesh_api_add_size(bound->work, sample_work, &bound->work) ||
        !mesh_api_add_size(bound->work, check_work, &bound->work))
        return MESH_BUDGET;
    size_t scratch = sample_scratch > check_scratch ? sample_scratch : check_scratch;
    if (!mesh_api_mul_size(scratch, 16, &scratch) ||
        !mesh_api_add_size(bound->live_bytes, scratch, &bound->live_bytes))
        return MESH_BUDGET;
    return MESH_OK;
}

MeshApiStatus mesh_polynomial_probe_continuous(const MeshBuiltinRoute *route, const MeshMetadata *const *in,
                                               const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound, bool v2)
{
    const MeshMetadata *a = in[0], *b = route->input_count > 1 ? in[1] : NULL;
    const size_t n = a->layout[MESH_CONTINUOUS_AXES], r = a->layout[MESH_CONTINUOUS_RANK],
                 per = a->layout[MESH_CONTINUOUS_TERMS];
    const MeshDomain domain = a->info.domain;
    if (route->output != MESH_KIND_CONTINUOUS_CP) {
        const bool integral = route->input_count == 3;
        if (req->attr_count || !b || (!integral && route->input_count != 2) || (integral && !in[2]))
            return MESH_INVALID;
        if (!continuous_domain(domain, b->info.domain) || b->layout[MESH_VECTOR_LENGTH] != n ||
            (integral &&
             (!continuous_domain(domain, in[2]->info.domain) || in[2]->layout[MESH_VECTOR_LENGTH] != n)))
            return MESH_INVALID;
        size_t point_bits = b->info.coefficient_bits_upper;
        if (integral && in[2]->info.coefficient_bits_upper > point_bits)
            point_bits = in[2]->info.coefficient_bits_upper;
        const bool integer_values = v2 && !integral && domain == MESH_DOMAIN_Q &&
                                    a->integer_entries && b->integer_entries;
        return continuous_sample_bound(a, point_bits, integral, integer_values, out, bound);
    }
    const bool derivative = mesh_polynomial_is_op(req, "calculus.partial");
    const bool product = !derivative && mesh_polynomial_is_op(req, "function.multiply");
    if (derivative) {
        if (route->input_count != 1 || req->attr_count != 1 || !n ||
            !mesh_native_attr(req, "axis", MESH_ATTR_U64))
            return MESH_INVALID;
    } else if (route->input_count != 2 || !b || req->attr_count || b->layout[MESH_CONTINUOUS_AXES] != n ||
               b->info.domain != domain)
        return MESH_INVALID;
    size_t rank = r, local_terms = per, bits = a->info.coefficient_bits_upper;
    uint64_t degree = a->exponent_upper;
    MeshApiBound local = {0};
    if (product || derivative) {
        MeshMetadata left, right, transformed = {0};
        MeshApiStatus status = mesh_polynomial_poly_meta(domain, per, bits, degree, &left);
        if (status == MESH_OK && product)
            status = mesh_polynomial_poly_meta(domain, b->layout[MESH_CONTINUOUS_TERMS],
                                               b->info.coefficient_bits_upper, b->exponent_upper, &right);
        if (status == MESH_OK)
            status = mesh_polynomial_poly_operation_bound(product ? POLY_MULTIPLY : POLY_DERIVATIVE, &left,
                                                          product ? &right : NULL, &transformed, &local, v2);
        if (status != MESH_OK)
            return status;
        if (product && !mesh_api_mul_size(rank, b->layout[MESH_CONTINUOUS_RANK], &rank))
            return MESH_BUDGET;
        local_terms = transformed.info.terms_upper;
        bits = transformed.info.coefficient_bits_upper;
        if (product)
            degree = transformed.exponent_upper;
    } else {
        if (!mesh_api_add_size(rank, b->layout[MESH_CONTINUOUS_RANK], &rank))
            return MESH_BUDGET;
        if (local_terms < b->layout[MESH_CONTINUOUS_TERMS])
            local_terms = b->layout[MESH_CONTINUOUS_TERMS];
        if (bits < b->info.coefficient_bits_upper)
            bits = b->info.coefficient_bits_upper;
        if (degree < b->exponent_upper)
            degree = b->exponent_upper;
    }
    if (v2) {
        if (bits < a->info.coefficient_bits_upper)
            bits = a->info.coefficient_bits_upper;
        if (b && bits < b->info.coefficient_bits_upper)
            bits = b->info.coefficient_bits_upper;
    }
    MeshApiStatus status = continuous_meta(domain, n, rank, local_terms, bits, degree, out);
    if (status != MESH_OK)
        return status;
    out->integer_entries = a->integer_entries && (!b || b->integer_entries);
    size_t work, scratch, axis_work, axis_ops;
    if (!mesh_num_bound(domain, bits, &axis_work, &scratch) || !mesh_api_mul_size(n, 4, &axis_ops) ||
        !mesh_api_mul_size(axis_work, axis_ops, &axis_work) ||
        !mesh_api_mul_size(local.work, product ? out->layout[MESH_CONTINUOUS_FACTORS] : r, &work) ||
        !mesh_api_add_size(work, axis_work, &work) || !mesh_api_add_size(work, out->retained_bytes, &work) ||
        !mesh_api_add_size(work, 1024, &work) ||
        !mesh_api_add_size(out->retained_bytes, local.live_bytes, &scratch) ||
        !mesh_api_add_size(scratch, 4096, &scratch))
        return MESH_BUDGET;
    *bound = (MeshApiBound){work, scratch};
    return MESH_OK;
}

static MeshApiStatus attach_factor(MeshValue *factor, MeshValue **slot)
{
    MeshApiStatus status = mesh_value_retain(factor);
    if (status == MESH_OK)
        *slot = factor;
    return status;
}

static MeshApiStatus transform_factor(MeshContext *ctx, PolyOperation operation, const MeshValue *a,
                                      const MeshValue *b, MeshValue **out)
{
    MeshMetadata meta;
    MeshApiBound bound;
    MeshApiStatus status =
        mesh_polynomial_poly_operation_bound(operation, &a->meta, b ? &b->meta : NULL, &meta, &bound, mesh_api_v2(ctx));
    if (status != MESH_OK)
        return status;
    return mesh_polynomial_poly_transform(ctx, operation, a, b, &meta, out);
}

static MeshApiStatus transform_continuous(MeshContext *ctx, const MeshValue *a, const MeshValue *b,
                                          const MeshRequest *req, const MeshMetadata *meta, MeshValue **out)
{
    const ContinuousView x = mesh_polynomial_continuous_view(a);
    const size_t axes = a->meta.layout[MESH_CONTINUOUS_AXES], local = axes ? axes : 1;
    const size_t ranks = a->meta.layout[MESH_CONTINUOUS_RANK],
                 other_ranks = b ? b->meta.layout[MESH_CONTINUOUS_RANK] : 0;
    const bool derivative = mesh_polynomial_is_op(req, "calculus.partial");
    const bool product = mesh_polynomial_is_op(req, "function.multiply");
    MeshApiStatus status = b ? same_axis_boxes(ctx, a, b) : MESH_OK;
    if (status != MESH_OK)
        return status;
    size_t active = 0;
    if (derivative) {
        const uint64_t axis = mesh_native_attr(req, "axis", MESH_ATTR_U64)->as.u64;
        while (active < axes && x.axis_ids[active] != axis)
            ++active;
        if (active == axes)
            return MESH_INVALID;
    }
    MeshValue *value = NULL;
    status = mesh_native_new(ctx, meta, meta->info.stored_bytes, &value);
    if (status != MESH_OK)
        return status;
    const ContinuousView y = b ? mesh_polynomial_continuous_view(b) : (ContinuousView){0};
    const ContinuousView z = mesh_polynomial_continuous_view(value);
    status = copy_continuous_axes(ctx, value, a);
    if (product) {
        for (size_t i = 0; status == MESH_OK && i < ranks; ++i) {
            for (size_t j = 0; status == MESH_OK && j < other_ranks; ++j) {
                for (size_t k = 0; status == MESH_OK && k < local; ++k) {
                    status = transform_factor(ctx, POLY_MULTIPLY, x.factors[i * local + k],
                                              y.factors[j * local + k],
                                              &z.factors[(i * other_ranks + j) * local + k]);
                }
            }
        }
    } else {
        for (size_t i = 0; status == MESH_OK && i < a->meta.layout[MESH_CONTINUOUS_FACTORS]; ++i) {
            if (derivative && i % local == active)
                status = transform_factor(ctx, POLY_DERIVATIVE, x.factors[i], NULL, &z.factors[i]);
            else
                status = attach_factor(x.factors[i], &z.factors[i]);
        }
        for (size_t i = 0; status == MESH_OK && b && i < b->meta.layout[MESH_CONTINUOUS_FACTORS]; ++i) {
            status = attach_factor(y.factors[i], &z.factors[a->meta.layout[MESH_CONTINUOUS_FACTORS] + i]);
        }
    }
    if (status == MESH_OK)
        status = publish_continuous(value);
    if (status == MESH_OK)
        *out = value;
    else
        mesh_value_release(value);
    return status;
}

static MeshApiStatus sample_continuous(MeshContext *ctx, const MeshValue *model, const MeshValue *point,
                                       const MeshValue *upper_point, MeshValue **out)
{
    const ContinuousView view = mesh_polynomial_continuous_view(model);
    const MeshDomain domain = model->meta.info.domain;
    const bool bounded = ((const Continuous *)model->data.native.payload)->bounded;
    const size_t n = model->meta.layout[MESH_CONTINUOUS_AXES],
                 rank = model->meta.layout[MESH_CONTINUOUS_RANK];
    size_t length;
    const uint64_t *lo_ids, *hi_ids = NULL;
    const MeshNum *lo, *hi = NULL;
    MeshApiStatus status = mesh_vector_view(point, &length, &lo_ids, &lo);
    if (status == MESH_OK && upper_point)
        status = mesh_vector_view(upper_point, &length, &hi_ids, &hi);
    for (size_t i = 0; status == MESH_OK && i < n; ++i) {
        if (lo_ids[i] != view.axis_ids[i] || (hi_ids && hi_ids[i] != view.axis_ids[i]))
            return MESH_INVALID;
        if (hi)
            status = ordered(ctx, domain, &lo[i], &hi[i]);
        if (status == MESH_OK && bounded) {
            status = ordered(ctx, domain, &view.lower[i], &lo[i]);
            if (status == MESH_OK)
                status = ordered(ctx, domain, hi ? &hi[i] : &lo[i], &view.upper[i]);
        }
    }
    MeshNum total = {0};
    if (status == MESH_OK)
        status = mesh_num_i64(ctx, domain, 0, &total);
    for (size_t r = 0; status == MESH_OK && r < rank; ++r) {
        MeshNum term = {0};
        status = mesh_num_i64(ctx, domain, 1, &term);
        if (status == MESH_OK && !n) {
            const MeshNum point_zero = {0};
            mesh_num_clear(ctx, &term);
            status = mesh_polynomial_sample(ctx, domain, view.factors[r], &point_zero, NULL, &term);
        }
        for (size_t i = 0; status == MESH_OK && i < n; ++i) {
            MeshNum part = {0}, product = {0};
            status = mesh_polynomial_sample(ctx, domain, view.factors[r * n + i], &lo[i], hi ? &hi[i] : NULL,
                                            &part);
            if (status == MESH_OK)
                status = mesh_num_mul(ctx, domain, &term, &part, &product);
            mesh_num_clear(ctx, &part);
            mesh_num_clear(ctx, &term);
            term = product;
        }
        if (status == MESH_OK)
            status = mesh_polynomial_add_to(ctx, domain, &total, &term);
        mesh_num_clear(ctx, &term);
    }
    if (status == MESH_OK)
        status = mesh_native_number(ctx, domain, &total, out);
    mesh_num_clear(ctx, &total);
    return status;
}

MeshApiStatus mesh_polynomial_run_continuous(MeshContext *ctx, const MeshBuiltinRoute *route,
                                             const MeshValue *const *in, const MeshRequest *request,
                                             MeshValue **out)
{
    const MeshMetadata *inputs[MESH_API_INPUTS] = {0};
    for (size_t i = 0; i < route->input_count; ++i)
        inputs[i] = &in[i]->meta;
    MeshMetadata meta;
    MeshApiBound bound;
    MeshApiStatus status = mesh_polynomial_probe_continuous(route, inputs, request, &meta, &bound, mesh_api_v2(ctx));
    if (status == MESH_OK)
        status = mesh_api_admit(ctx, bound.work, bound.live_bytes);
    if (status == MESH_OK)
        status = mesh_api_begin_kernel(ctx, bound.work);
    if (status != MESH_OK)
        return status;
    if (route->output == MESH_KIND_CONTINUOUS_CP)
        status =
            transform_continuous(ctx, in[0], route->input_count == 2 ? in[1] : NULL, request, &meta, out);
    else
        status = sample_continuous(ctx, in[0], in[1], route->input_count == 3 ? in[2] : NULL, out);
    mesh_api_end_kernel(ctx);
    return status;
}
