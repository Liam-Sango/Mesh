/* S15 — separated functions. */
/* Represent a function as a sum of products of local tables, one table per axis in each term.
 * Align ordered axes, arities and arithmetic domains. Boolean sum uses OR. Min-plus sum takes
 * a minimum. */
/* For at least one axis, rank R uses R Σ d_i entries. Multiplication pairs terms. Contraction
 * takes O(R S Σ d_i) scalar work for ranks R and S. */

#include "specialists/algebra/separated_module.h"

MeshApiStatus mesh_separated_cp_metadata(MeshDomain d, size_t n, size_t r, size_t sum, size_t bits,
                                         MeshMetadata *m, size_t *bytes)
{
    size_t ab, cb;
    if (!m || !bytes || !sum || !mesh_api_mul_size(n, 2 * sizeof(uint64_t), &ab) ||
        !mesh_api_mul_size(r, sum, &cb) || !mesh_api_mul_size(cb, sizeof(MeshNum), &cb) ||
        !mesh_api_add_size(ab, cb, bytes))
        return MESH_RANGE;
    *m = mesh_api_metadata(MESH_KIND_CP, *bytes, n, n);
    m->layout[MESH_PRODUCT_AXES] = n;
    m->layout[MESH_PRODUCT_TERMS] = r;
    m->layout[MESH_PRODUCT_CAPACITY] = r;
    m->layout[MESH_PRODUCT_STRIDE] = sum;
    m->info.domain = d;
    m->info.guarantee = d == MESH_DOMAIN_INTERVAL ? MESH_PRECISION_ENCLOSED : MESH_PRECISION_EXACT;
    m->info.rank_upper = r;
    m->info.terms_upper = r;
    m->info.coefficient_bits_upper = bits;
    size_t heap, count;
    if (!mesh_api_mul_size(r, sum, &count) || !mesh_separated_bound_retained(m, d, bits, count, &heap))
        return MESH_RANGE;
    return MESH_OK;
}

MeshApiStatus mesh_separated_cp_new(MeshContext *ctx, const MeshMetadata *m, const uint64_t *a,
                                    const uint64_t *d, const MeshNum *f, MeshValue **out)
{
    if (!ctx || !m || !out || m->kind != MESH_KIND_CP)
        return MESH_INVALID;
    size_t n = m->layout[MESH_PRODUCT_AXES], count;
    if (!mesh_api_mul_size(m->layout[MESH_PRODUCT_TERMS], m->layout[MESH_PRODUCT_STRIDE], &count) ||
        (n && (!a || !d)) || (count && !f))
        return MESH_INVALID;
    MeshValue *v = NULL;
    MeshApiStatus s = mesh_native_new(ctx, m, m->info.stored_bytes, &v);
    if (s != MESH_OK)
        return s;
    if (n) {
        memcpy(mesh_separated_ids(v), a, n * sizeof(uint64_t));
        memcpy(mesh_separated_arities(v), d, n * sizeof(uint64_t));
    }
    for (size_t i = 0; i < count; i++) {
        s = mesh_num_copy(ctx, &f[i], &mesh_separated_factors(v)[i]);
        if (s != MESH_OK) {
            mesh_value_release(v);
            return s;
        }
    }
    *out = v;
    return MESH_OK;
}

MeshApiStatus mesh_separated_import_constant(MeshContext *ctx, const void *p, size_t sz, MeshValue **out)
{
    if (sz != sizeof(MeshCertifiedConstantI64Input))
        return MESH_INVALID;
    const MeshCertifiedConstantI64Input *x = p;
    size_t n = x->axis_count, count = 1, sum = n ? 0 : 1, scan, work, bytes;
    if ((n && (!x->axis_ids || !x->arities)) || (x->value_count && !x->values))
        return MESH_INVALID;
    if (!mesh_api_mul_size(n, n, &scan) || !mesh_api_add_size(scan, x->value_count, &scan) ||
        !mesh_api_add_size(scan, 1, &scan) || !mesh_api_add_size(n, x->value_count, &work) ||
        !mesh_api_mul_size(work, 128, &work) || !mesh_api_add_size(work, scan, &work) ||
        !mesh_api_add_size(work, 4096, &work))
        return MESH_RANGE;
    MeshApiStatus s = mesh_api_begin_kernel(ctx, work);
    if (s != MESH_OK)
        return s;
    MeshValue *v = NULL;
    s = mesh_api_charge(ctx, scan);
    if (s != MESH_OK)
        goto done;
    for (size_t i = 0; i < n; i++) {
        uint64_t ar = x->arities[i];
        if (!ar || ar > SIZE_MAX || !mesh_api_mul_size(count, (size_t)ar, &count) ||
            !mesh_api_add_size(sum, (size_t)ar, &sum)) {
            s = MESH_INVALID;
            goto done;
        }
        for (size_t j = 0; j < i; j++)
            if (x->axis_ids[i] == x->axis_ids[j]) {
                s = MESH_INVALID;
                goto done;
            }
    }
    if (count != x->value_count) {
        s = MESH_INVALID;
        goto done;
    }
    int64_t value = x->values[0];
    for (size_t i = 1; i < count; i++)
        if (x->values[i] != value) {
            s = MESH_INVALID;
            goto done;
        }
    MeshMetadata m;
    s = mesh_separated_cp_metadata(MESH_DOMAIN_Z, n, 1, sum, 64, &m, &bytes);
    if (s != MESH_OK)
        goto done;
    s = mesh_api_check_metadata(ctx, &m);
    if (s != MESH_OK)
        goto done;
    s = mesh_native_new(ctx, &m, bytes, &v);
    if (s != MESH_OK)
        goto done;
    if (n) {
        memcpy(mesh_separated_ids(v), x->axis_ids, n * sizeof(uint64_t));
        memcpy(mesh_separated_arities(v), x->arities, n * sizeof(uint64_t));
    }
    size_t first = n ? (size_t)x->arities[0] : 1;
    for (size_t i = 0; i < sum; i++) {
        s = mesh_num_i64(ctx, MESH_DOMAIN_Z, i < first ? value : 1, &mesh_separated_factors(v)[i]);
        if (s != MESH_OK)
            goto done;
    }
    *out = v;
    v = NULL;
done:
    if (v)
        mesh_value_release(v);
    mesh_api_end_kernel(ctx);
    return s;
}

static uint64_t i64_magnitude(int64_t value)
{
    return value < 0 ? UINT64_C(0) - (uint64_t)value : (uint64_t)value;
}

static MeshApiStatus verify_product_entry(const MeshCpI64Input *factors_in, size_t index, int64_t expected)
{
    const uint64_t limit = (uint64_t)INT64_MAX + UINT64_C(1);
    uint64_t magnitude = 1;
    size_t offset = factors_in->coefficient_count;
    bool negative = false, too_large = false;
    for (size_t axis = factors_in->axis_count; axis-- > 0;) {
        const size_t arity = (size_t)factors_in->arities[axis];
        offset -= arity;
        const int64_t factor = factors_in->coefficients[offset + index % arity];
        index /= arity;
        if (!factor)
            return expected == 0 ? MESH_OK : MESH_INVALID;
        negative ^= factor < 0;
        const uint64_t part = i64_magnitude(factor);
        if (magnitude > limit / part)
            too_large = true;
        else
            magnitude *= part;
    }
    /* Later factors may flip the sign or make the result zero. Apply the
     * signed bound only after all contributing factors are known. */
    if (too_large || (!negative && magnitude == limit))
        return MESH_RANGE;
    return magnitude == i64_magnitude(expected) && negative == (expected < 0) ? MESH_OK : MESH_INVALID;
}

MeshApiStatus mesh_separated_verify_certified_product(MeshContext *ctx,
                                                      const MeshCertifiedProductI64Input *input)
{
    const MeshCpI64Input *proposed = &input->factors;
    const size_t n = proposed->axis_count;
    if (proposed->term_count != 1 || !proposed->coefficients || !input->values ||
        (n && (!proposed->axis_ids || !proposed->arities)))
        return MESH_INVALID;
    size_t shape_work, sum = n ? 0 : 1, count = 1, work;
    if (!mesh_api_mul_size(n, n, &shape_work) || !mesh_api_mul_size(shape_work, 4, &shape_work) ||
        !mesh_api_mul_size(n, 16, &work) || !mesh_api_add_size(shape_work, work, &shape_work) ||
        !mesh_api_add_size(shape_work, 4, &shape_work))
        return MESH_RANGE;
    MeshApiStatus status = mesh_api_charge(ctx, shape_work);
    if (status != MESH_OK)
        return status;
    for (size_t axis = 0; axis < n; ++axis) {
        const uint64_t arity = proposed->arities[axis];
        if (!arity)
            return MESH_INVALID;
        if (arity > SIZE_MAX || !mesh_api_mul_size(count, (size_t)arity, &count) ||
            !mesh_api_add_size(sum, (size_t)arity, &sum))
            return MESH_RANGE;
        for (size_t previous = 0; previous < axis; ++previous)
            if (proposed->axis_ids[axis] == proposed->axis_ids[previous])
                return MESH_INVALID;
    }
    if (sum != proposed->coefficient_count || count != input->value_count)
        return MESH_INVALID;
    size_t coefficient_work;
    if (count > SIZE_MAX / sizeof *input->values || sum > SIZE_MAX / sizeof *proposed->coefficients ||
        !mesh_api_mul_size(n, 20, &work) || !mesh_api_add_size(work, 4, &work) ||
        !mesh_api_mul_size(count, work, &work) || !mesh_api_mul_size(sum, 256, &coefficient_work) ||
        !mesh_api_add_size(work, coefficient_work, &work))
        return MESH_RANGE;
    status = mesh_api_charge(ctx, work);
    if (status != MESH_OK)
        return status;
    if (!n)
        return proposed->coefficients[0] == input->values[0] ? MESH_OK : MESH_INVALID;
    for (size_t entry = 0; entry < count; ++entry) {
        status = verify_product_entry(proposed, entry, input->values[entry]);
        if (status != MESH_OK)
            return status;
    }
    return MESH_OK;
}

MeshApiStatus mesh_separated_cp_view(const MeshValue *v, size_t *n, size_t *r, size_t *sum,
                                     const uint64_t **a, const uint64_t **d, const MeshNum **f)
{
    if (!v || v->meta.kind != MESH_KIND_CP || !n || !r || !sum || !a || !d || !f)
        return MESH_INVALID;
    *n = v->meta.layout[MESH_PRODUCT_AXES];
    *r = v->meta.layout[MESH_PRODUCT_TERMS];
    *sum = v->meta.layout[MESH_PRODUCT_STRIDE];
    *a = mesh_separated_ids(v);
    *d = mesh_separated_arities(v);
    *f = mesh_separated_factors(v);
    return MESH_OK;
}

bool mesh_separated_transform(const MeshBuiltinRoute *r)
{
    return !strcmp(r->operation_id, "function.add") || !strcmp(r->operation_id, "function.multiply");
}

size_t mesh_separated_fixed_cp_width(MeshDomain domain)
{
    if (domain == MESH_DOMAIN_BOOL)
        return 1;
    return domain == MESH_DOMAIN_INTERVAL ? 64 : 0;
}

MeshApiStatus mesh_separated_probe_transform(const MeshBuiltinRoute *r, const MeshMetadata *const *in,
                                             const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    size_t n = in[0]->layout[MESH_PRODUCT_AXES], sum = in[0]->layout[MESH_PRODUCT_STRIDE], rank, ab, cb,
           bytes, bits, work, sw, ss;
    if (r->input_count != 2 || !in[1] || req->attr_count || in[0]->info.domain != in[1]->info.domain ||
        n != in[1]->layout[MESH_PRODUCT_AXES] || sum != in[1]->layout[MESH_PRODUCT_STRIDE])
        return MESH_INVALID;
    bool product = !strcmp(r->operation_id, "function.multiply");
    if (product
            ? !mesh_api_mul_size(in[0]->layout[MESH_PRODUCT_TERMS], in[1]->layout[MESH_PRODUCT_TERMS], &rank)
            : !mesh_api_add_size(in[0]->layout[MESH_PRODUCT_TERMS], in[1]->layout[MESH_PRODUCT_TERMS], &rank))
        return MESH_RANGE;
    if (!mesh_api_mul_size(n, 2 * sizeof(uint64_t), &ab) || !mesh_api_mul_size(rank, sum, &cb) ||
        !mesh_api_mul_size(cb, sizeof(MeshNum), &cb) || !mesh_api_add_size(ab, cb, &bytes))
        return MESH_RANGE;
    bits = mesh_separated_fixed_cp_width(in[0]->info.domain);
    if (!bits) {
        bits = in[0]->info.coefficient_bits_upper;
        if (product) {
            if (!mesh_api_add_size(bits, in[1]->info.coefficient_bits_upper, &bits) ||
                !mesh_api_add_size(bits, 1, &bits))
                return MESH_RANGE;
        } else if (in[1]->info.coefficient_bits_upper > bits)
            bits = in[1]->info.coefficient_bits_upper;
    }
    if (!mesh_num_bound(in[0]->info.domain, bits + 1, &sw, &ss) || !mesh_api_mul_size(rank, sum, &work) ||
        !mesh_api_mul_size(work, sw, &work) || !mesh_api_add_size(work, 4096, &work) ||
        !mesh_api_add_size(bytes, ss, &ss) || !mesh_api_add_size(ss, 4096, &ss))
        return MESH_RANGE;
    *out = mesh_api_metadata(MESH_KIND_CP, bytes, n, n);
    out->layout[MESH_PRODUCT_AXES] = n;
    out->layout[MESH_PRODUCT_TERMS] = rank;
    out->layout[MESH_PRODUCT_CAPACITY] = rank;
    out->layout[MESH_PRODUCT_STRIDE] = sum;
    out->info.domain = in[0]->info.domain;
    out->info.guarantee = in[0]->info.guarantee;
    out->info.rank_upper = rank;
    out->info.terms_upper = rank;
    out->info.coefficient_bits_upper = bits;
    if (in[0]->factor_table_bits_upper && in[1]->factor_table_bits_upper) {
        /* Both operands carry coefficients in their first factor only.
         * A product uses the two common denominators once, even though it
         * pairs every term. Concatenation can use the same lift. */
        if (out->info.domain == MESH_DOMAIN_Q)
            mesh_api_add_size(in[0]->factor_table_bits_upper, in[1]->factor_table_bits_upper,
                              &out->factor_table_bits_upper);
        else if (out->info.domain == MESH_DOMAIN_Z)
            out->factor_table_bits_upper = bits;
    }
    size_t heap, count;
    if (!mesh_api_mul_size(rank, sum, &count) ||
        !mesh_separated_bound_retained(out, in[0]->info.domain, bits, count, &heap) ||
        !mesh_api_add_size(ss, heap, &ss))
        return MESH_RANGE;
    bound->work = work;
    bound->live_bytes = ss;
    return MESH_OK;
}

MeshApiStatus mesh_separated_probe_condition(const MeshMetadata *in, const MeshRequest *req,
                                             MeshMetadata *out, MeshApiBound *b)
{
    const MeshAttr *a = mesh_native_attr(req, "axes", MESH_ATTR_U64_LIST),
                   *x = mesh_native_attr(req, "indices", MESH_ATTR_U64_LIST);
    size_t n = in->layout[MESH_PRODUCT_AXES], rank = in->layout[MESH_PRODUCT_TERMS],
           sum = in->layout[MESH_PRODUCT_STRIDE], bytes, ab, cb, bits, sw, ss, work;
    if (!a || !x || req->attr_count != 2 || a->as.u64_list.length != x->as.u64_list.length ||
        a->as.u64_list.length > n ||
        (a->as.u64_list.length && (!a->as.u64_list.data || !x->as.u64_list.data)))
        return MESH_INVALID;
    if (!a->as.u64_list.length) {
        *out = *in;
        *b = (MeshApiBound){.work = 1};
        return MESH_OK;
    }
    n -= a->as.u64_list.length;
    bits = mesh_separated_fixed_cp_width(in->info.domain);
    if (!bits && (!mesh_api_mul_size(in->info.coefficient_bits_upper, a->as.u64_list.length + 1, &bits) ||
                  !mesh_api_add_size(bits, 1, &bits)))
        return MESH_RANGE;
    if (!mesh_api_mul_size(n, 2 * sizeof(uint64_t), &ab) || !mesh_api_mul_size(rank, sum, &cb) ||
        !mesh_api_mul_size(cb, sizeof(MeshNum), &cb) || !mesh_api_add_size(ab, cb, &bytes))
        return MESH_RANGE;
    if (!mesh_num_bound(in->info.domain, bits, &sw, &ss) || !mesh_api_mul_size(rank, sum, &work) ||
        !mesh_api_mul_size(in->layout[MESH_PRODUCT_AXES], a->as.u64_list.length, &cb) ||
        !mesh_api_add_size(work, cb, &work) || !mesh_api_add_size(work, 1, &work) ||
        !mesh_api_mul_size(work, sw, &work) || !mesh_api_add_size(work, 4096, &work) ||
        !mesh_api_add_size(bytes, ss, &ss) || !mesh_api_add_size(ss, 4096, &ss))
        return MESH_RANGE;
    *out = mesh_api_metadata(in->kind, bytes, n, n);
    out->layout[MESH_PRODUCT_AXES] = n;
    out->layout[MESH_PRODUCT_TERMS] = rank;
    out->layout[MESH_PRODUCT_CAPACITY] = rank;
    out->layout[MESH_PRODUCT_STRIDE] = sum;
    out->info.domain = in->info.domain;
    out->info.guarantee = in->info.guarantee;
    out->info.rank_upper = rank;
    out->info.terms_upper = rank;
    out->info.coefficient_bits_upper = bits;
    size_t heap, count;
    if (!mesh_api_mul_size(rank, sum, &count) ||
        !mesh_separated_bound_retained(out, in->info.domain, bits, count, &heap) ||
        !mesh_api_add_size(ss, heap, &ss))
        return MESH_RANGE;
    b->work = work;
    b->live_bytes = ss;
    return MESH_OK;
}

bool mesh_separated_distribution(const MeshBuiltinRoute *r)
{
    return !strcmp(r->operation_id, "distribution.expectation") ||
           !strcmp(r->operation_id, "distribution.normalize") ||
           !strcmp(r->operation_id, MESH_UNIT_MASS_EXPECTATION);
}

static bool cp_lifted_factor_bits(const MeshMetadata *meta, bool point, size_t *bits)
{
    if (meta->factor_table_bits_upper) {
        *bits = meta->factor_table_bits_upper;
        return true;
    }
    size_t entries = meta->layout[MESH_PRODUCT_AXES] ? meta->layout[MESH_PRODUCT_AXES] : 1;
    if (meta->info.domain == MESH_DOMAIN_Q) {
        /* Integer-origin pullbacks divide one factor of each term by the
         * same power of two. Every partial product can be lifted using its
         * original numerator width and that one denominator. */
        if (meta->exponent_upper)
            return meta->axis_count_high <= SIZE_MAX && meta->exponent_upper <= SIZE_MAX &&
                   mesh_api_mul_size(entries, (size_t)meta->axis_count_high, bits) &&
                   mesh_api_add_size(*bits, (size_t)meta->exponent_upper, bits);
        /* Point queries select one coefficient per axis and term. */
        if (!mesh_api_mul_size(meta->layout[MESH_PRODUCT_TERMS],
                               point ? entries : meta->layout[MESH_PRODUCT_STRIDE], &entries))
            return false;
    }
    return mesh_api_mul_size(entries, meta->info.coefficient_bits_upper, bits);
}

/* Every expanded monomial uses at most one coefficient from each axis and
 * operand. Lift all terms to the product of the input denominators. A lifted
 * monomial contains at most one numerator or denominator per rational slot,
 * and at most one integer factor per integer axis. This also bounds every
 * canonical partial reduction. mesh_num_bound budgets unreduced arithmetic. */
bool mesh_separated_reduction_width(const MeshMetadata *left, const MeshMetadata *right,
                                               bool point, size_t *bits)
{
    size_t pairs = left->layout[MESH_PRODUCT_TERMS];
    if (right && !mesh_api_mul_size(pairs, right->layout[MESH_PRODUCT_TERMS], &pairs))
        return false;
    if (!pairs) {
        *bits = 1;
        return true;
    }
    const size_t axes = left->layout[MESH_PRODUCT_AXES], local_entries = left->layout[MESH_PRODUCT_STRIDE];
    if (local_entries < axes)
        return false;
    /* Each local arity a satisfies a <= 2^(a-1). */
    size_t sum_bits = axes && !point ? local_entries - axes : 0;
    for (size_t count = pairs - 1; count; count >>= 1)
        if (!mesh_api_add_size(sum_bits, 1, &sum_bits))
            return false;
    size_t left_bits, right_bits = 0;
    return cp_lifted_factor_bits(left, point, &left_bits) &&
           (!right || cp_lifted_factor_bits(right, point, &right_bits)) &&
           mesh_api_add_size(left_bits, right_bits, bits) && mesh_api_add_size(*bits, sum_bits, bits);
}

bool mesh_separated_cp_reduction_bits(const MeshMetadata *left, const MeshMetadata *right, size_t *bits)
{
    return mesh_separated_reduction_width(left, right, false, bits);
}

static bool cp_reduction_work(size_t n, size_t sum, size_t pairs, bool paired, size_t scalar,
                              size_t *work)
{
    size_t per_pair, coordinates, calls, visits;
    /* The term starts with one and contributes one addition. Each axis
     * initializes its sum and multiplies that sum into the term. */
    if (!mesh_api_mul_size(n, 2, &per_pair) ||
        !mesh_api_mul_size(sum, paired ? 2 : 1, &coordinates) ||
        !mesh_api_add_size(per_pair, coordinates, &per_pair) ||
        !mesh_api_add_size(per_pair, 2, &per_pair) ||
        !mesh_api_mul_size(per_pair, pairs, &calls) ||
        !mesh_api_add_size(calls, 1, &calls) ||
        !mesh_api_mul_size(calls, scalar, work))
        return false;
    /* One term visit, four per axis and four per coordinate. */
    return mesh_api_add_size(n, n ? sum : 0, &visits) &&
           mesh_api_mul_size(visits, 4, &visits) && mesh_api_add_size(visits, 1, &visits) &&
           mesh_api_mul_size(visits, pairs, &visits) && mesh_api_add_size(*work, visits, work);
}

MeshApiStatus mesh_separated_probe_distribution_metered(MeshContext *ctx, const MeshBuiltinRoute *r,
                                                        const MeshMetadata *const *in, const MeshRequest *req,
                                                        MeshMetadata *out, MeshApiBound *b)
{
    if (req->attr_count)
        return MESH_INVALID;
    MeshDomain d = in[0]->info.domain;
    if (d != MESH_DOMAIN_Z && d != MESH_DOMAIN_NAT && d != MESH_DOMAIN_Q && d != MESH_DOMAIN_INTERVAL)
        return MESH_UNSUPPORTED;
    const bool reuse_mass = !strcmp(r->operation_id, MESH_UNIT_MASS_EXPECTATION);
    if (reuse_mass && !mesh_api_certified_unit_mass(in[0]))
        return MESH_UNSUPPORTED;
    if (r->input_count == 2) {
        MeshDomain od = in[1]->info.domain;
        bool compatible = od == d || (d == MESH_DOMAIN_Q && (od == MESH_DOMAIN_Z || od == MESH_DOMAIN_NAT)) ||
                          ((d == MESH_DOMAIN_Z || d == MESH_DOMAIN_NAT) && od == MESH_DOMAIN_Q);
        if (!compatible || in[0]->layout[MESH_PRODUCT_AXES] != in[1]->layout[MESH_PRODUCT_AXES] ||
            in[0]->layout[MESH_PRODUCT_STRIDE] != in[1]->layout[MESH_PRODUCT_STRIDE])
            return MESH_INVALID;
    }
    const MeshMetadata *weights = in[0], *observable = r->input_count == 2 ? in[1] : NULL;
    size_t n = weights->layout[MESH_PRODUCT_AXES], rank = weights->layout[MESH_PRODUCT_TERMS],
           sum = weights->layout[MESH_PRODUCT_STRIDE];
    const bool metered = mesh_api_v2(ctx);
    size_t bits = 64, total_bits = 64, numerator_bits = 64, work, ss, bytes = 0;
    size_t ops = 0, rows, sw;
    if (!metered) {
        if (!mesh_api_add_size(rank, 1, &rows) || !mesh_api_add_size(sum, 1, &ops) ||
            !mesh_api_mul_size(ops, rows, &ops))
            return MESH_RANGE;
        if (observable && (!mesh_api_add_size(observable->layout[MESH_PRODUCT_TERMS], 1, &rows) ||
                           !mesh_api_mul_size(ops, rows, &ops)))
            return MESH_RANGE;
    }
    if (d != MESH_DOMAIN_INTERVAL) {
        total_bits = 0;
        numerator_bits = weights->info.coefficient_bits_upper;
        if ((!reuse_mass && !mesh_separated_cp_reduction_bits(weights, NULL, &total_bits)) ||
            (observable && !mesh_separated_cp_reduction_bits(weights, observable, &numerator_bits)) ||
            !mesh_api_add_size(total_bits, numerator_bits, &bits))
            return MESH_RANGE;
    }
    MeshDomain result_domain = d == MESH_DOMAIN_INTERVAL ? d : MESH_DOMAIN_Q;
    /* A single interval contraction uses at most 4*(sum+1) scalar calls
     * per rank pair. The remaining margin covers shape checks and setup. */
    const size_t reduction_factor = reuse_mass && d == MESH_DOMAIN_INTERVAL ? 6 : 8;
    if (!mesh_num_bound(result_domain, bits, &sw, &ss))
        return MESH_RANGE;
    if (metered) {
        size_t count, scan, mass = 0, paired = 0, output_calls = 2, scalar, scratch;
        if (!mesh_api_mul_size(rank, sum, &count) || !mesh_api_add_size(count, n, &scan) ||
            !mesh_api_add_size(scan, 1, &scan) ||
            (!reuse_mass && (!mesh_num_bound(result_domain, total_bits, &scalar, &scratch) ||
                             !cp_reduction_work(n, sum, rank, false, scalar, &mass))) ||
            (observable && (!mesh_api_mul_size(rank, observable->layout[MESH_PRODUCT_TERMS], &rows) ||
                            !mesh_num_bound(result_domain, numerator_bits, &scalar, &scratch) ||
                            !cp_reduction_work(n, sum, rows, true, scalar, &paired))) ||
            (!reuse_mass && !mesh_api_add_size(output_calls, 3, &output_calls)) ||
            (!observable && !mesh_api_add_size(output_calls, count, &output_calls)) ||
            !mesh_api_mul_size(output_calls, sw, &work) || !mesh_api_add_size(work, mass, &work) ||
            !mesh_api_add_size(work, paired, &work) || !mesh_api_add_size(work, scan, &work) ||
            (observable && !mesh_api_add_size(work, rank, &work)) ||
            (!reuse_mass && !mesh_api_add_size(work, rank, &work)) ||
            !mesh_api_add_size(work, count, &work) || !mesh_api_add_size(work, count, &work) ||
            !mesh_api_add_size(work, 8192, &work))
            return MESH_RANGE;
    } else if (!mesh_api_mul_size(ops, sw, &work) || !mesh_api_mul_size(work, reduction_factor, &work) ||
               !mesh_api_add_size(work, 8192, &work))
        return MESH_RANGE;
    if (r->input_count == 1) {
        MeshApiStatus st = mesh_separated_cp_metadata(result_domain, n, rank, sum, bits, out, &bytes);
        if (st != MESH_OK)
            return st;
        out->info.semantic_kind = "distribution";
        out->unit_mass = result_domain == MESH_DOMAIN_Q;
        /* Integral source terms need only the common positive mass as
         * denominator after normalization. Lift unscaled partials to it
         * only when joined to a scaled term. */
        if (metered && (d == MESH_DOMAIN_Z || d == MESH_DOMAIN_NAT))
            out->factor_table_bits_upper = total_bits;
        out->normalized_enclosure = result_domain == MESH_DOMAIN_INTERVAL;
        size_t heap = out->retained_bytes - sizeof(MeshValue) - bytes;
        if (metered && !mesh_api_add_size(work, bytes, &work))
            return MESH_RANGE;
        if (!mesh_api_add_size(ss, heap, &ss))
            return MESH_RANGE;
    } else {
        *out = mesh_api_metadata(mesh_num_kind(result_domain), 0, 0, 0);
        out->info.domain = result_domain;
        out->info.coefficient_bits_upper = bits;
    }
    out->info.guarantee = d == MESH_DOMAIN_INTERVAL ? MESH_PRECISION_ENCLOSED : MESH_PRECISION_EXACT;
    if (!mesh_api_add_size(bytes, ss, &ss) || !mesh_api_add_size(ss, 8192, &ss))
        return MESH_RANGE;
    b->work = work;
    b->live_bytes = ss;
    return MESH_OK;
}

MeshApiStatus mesh_separated_probe_distribution(const MeshBuiltinRoute *route,
                                                const MeshMetadata *const *in, const MeshRequest *req,
                                                MeshMetadata *out, MeshApiBound *bound)
{
    return mesh_separated_probe_distribution_metered(NULL, route, in, req, out, bound);
}

MeshApiStatus mesh_separated_probe_pullback(const MeshMetadata *const *in, const MeshRequest *req,
                                            MeshMetadata *out, MeshApiBound *b)
{
    if (req->attr_count)
        return MESH_INVALID;
    MeshDomain d = in[0]->info.domain;
    if (d != MESH_DOMAIN_Z && d != MESH_DOMAIN_NAT && d != MESH_DOMAIN_Q)
        return MESH_UNSUPPORTED;
    size_t n = in[0]->layout[MESH_PRODUCT_AXES], sum = in[0]->layout[MESH_PRODUCT_STRIDE],
           k = in[1]->layout[MESH_CONTROL_BITS], contexts = in[1]->layout[MESH_CONTROL_CONTEXTS], rank, bytes,
           bits, sw, ss, work;
    if (n != in[1]->layout[MESH_CONTROL_AXES] || n > SIZE_MAX / 2 || (n && sum != 2 * n) || (!n && sum != 1))
        return MESH_INVALID;
    if (!mesh_api_mul_size(contexts, contexts, &rank) ||
        !mesh_api_mul_size(rank, in[0]->layout[MESH_PRODUCT_TERMS], &rank) ||
        !mesh_api_add_size(in[0]->info.coefficient_bits_upper, k + 1, &bits))
        return MESH_RANGE;
    MeshApiStatus s = mesh_separated_cp_metadata(MESH_DOMAIN_Q, n, rank, sum, bits, out, &bytes);
    if (s != MESH_OK)
        return s;
    if (d == MESH_DOMAIN_Z || d == MESH_DOMAIN_NAT) {
        /* The output numerators are bounded by the source coefficients.
         * The first factor has a denominator dividing 2^k. */
        out->axis_count_high = in[0]->info.coefficient_bits_upper;
        out->exponent_upper = k + 1;
    }
    if (!mesh_num_bound(MESH_DOMAIN_Q, bits, &sw, &ss) || !mesh_api_mul_size(rank, sum, &work) ||
        !mesh_api_mul_size(work, k + 4, &work) || !mesh_api_mul_size(work, sw, &work) ||
        !mesh_api_add_size(work, 4096, &work) || !mesh_api_add_size(ss, bytes, &ss) ||
        !mesh_api_add_size(ss, 4096, &ss))
        return MESH_RANGE;
    size_t heap = out->retained_bytes - sizeof(MeshValue) - bytes;
    if (!mesh_api_add_size(ss, heap, &ss))
        return MESH_RANGE;
    b->work = work;
    b->live_bytes = ss;
    return MESH_OK;
}

MeshApiStatus mesh_separated_run_transform(MeshContext *ctx, const MeshBuiltinRoute *route,
                                           const MeshValue *const *in, const MeshRequest *req,
                                           MeshValue **out)
{
    const MeshMetadata *im[] = {&in[0]->meta, &in[1]->meta};
    MeshMetadata m;
    MeshApiBound b;
    MeshApiStatus s = mesh_separated_probe_transform(route, im, req, &m, &b);
    if (s != MESH_OK)
        return s;
    const MeshValue *a = in[0], *c = in[1];
    size_t n = m.layout[MESH_PRODUCT_AXES], sum = m.layout[MESH_PRODUCT_STRIDE],
           ra = a->meta.layout[MESH_PRODUCT_TERMS], rb = c->meta.layout[MESH_PRODUCT_TERMS];
    s = mesh_api_admit(ctx, b.work, b.live_bytes);
    if (s != MESH_OK)
        return s;
    s = mesh_api_begin_kernel(ctx, b.work);
    if (s != MESH_OK)
        return s;
    MeshValue *v = NULL;
#ifdef MESH_BENCH_RECOUNT
    if (mesh_api_v2(ctx))
        mesh_recount_expected(a->meta.layout[MESH_PRODUCT_AXES] + 1);
#endif
    s = mesh_api_charge(ctx, n + 1);
    if (s != MESH_OK)
        goto done;
    for (size_t i = 0; i < n; i++)
        if (mesh_separated_ids(a)[i] != mesh_separated_ids(c)[i] ||
            mesh_separated_arities(a)[i] != mesh_separated_arities(c)[i]) {
            s = MESH_INVALID;
            goto done;
        }
    size_t bytes = m.info.stored_bytes;
    s = mesh_native_new(ctx, &m, bytes, &v);
    if (s != MESH_OK)
        goto done;
    if (n) {
        memcpy(mesh_separated_ids(v), mesh_separated_ids(a), n * sizeof(uint64_t));
        memcpy(mesh_separated_arities(v), mesh_separated_arities(a), n * sizeof(uint64_t));
    }
    if (!strcmp(route->operation_id, "function.add")) {
        for (size_t i = 0; i < (ra + rb) * sum; i++) {
            const MeshNum *x =
                i < ra * sum ? &mesh_separated_factors(a)[i] : &mesh_separated_factors(c)[i - ra * sum];
            s = mesh_num_copy(ctx, x, &mesh_separated_factors(v)[i]);
            if (s != MESH_OK)
                goto done;
        }
    } else
        for (size_t i = 0; i < ra; i++)
            for (size_t j = 0; j < rb; j++)
                for (size_t k = 0; k < sum; k++) {
                    s = mesh_num_mul(ctx, m.info.domain, &mesh_separated_factors(a)[i * sum + k],
                                     &mesh_separated_factors(c)[j * sum + k],
                                     &mesh_separated_factors(v)[(i * rb + j) * sum + k]);
                    if (s != MESH_OK)
                        goto done;
                }
    *out = v;
    v = NULL;
done:
    if (v)
        mesh_value_release(v);
    mesh_api_end_kernel(ctx);
    return s;
}

static size_t selected(const MeshAttr *a, uint64_t id)
{
    for (size_t i = 0; i < a->as.u64_list.length; i++)
        if (a->as.u64_list.data[i] == id)
            return i;
    return SIZE_MAX;
}

MeshApiStatus mesh_separated_run_condition(MeshContext *ctx, const MeshValue *v, const MeshRequest *req,
                                           MeshValue **out)
{
    MeshMetadata m;
    MeshApiBound b;
    MeshApiStatus s = mesh_separated_probe_condition(&v->meta, req, &m, &b);
    if (s != MESH_OK)
        return s;
    const MeshAttr *selection = mesh_native_attr(req, "axes", MESH_ATTR_U64_LIST);
    if (!selection->as.u64_list.length) {
        MeshValue *same = (MeshValue *)v;
        s = mesh_api_charge(ctx, 1);
        if (s == MESH_OK)
            s = mesh_value_retain(same);
        if (s == MESH_OK)
            *out = same;
        return s;
    }
    const MeshAttr *a = mesh_native_attr(req, "axes", MESH_ATTR_U64_LIST),
                   *x = mesh_native_attr(req, "indices", MESH_ATTR_U64_LIST);
    size_t n = v->meta.layout[MESH_PRODUCT_AXES], rank = v->meta.layout[MESH_PRODUCT_TERMS],
           oldsum = v->meta.layout[MESH_PRODUCT_STRIDE], sum = 0, bytes, ab, cb;
    MeshDomain d = v->meta.info.domain;
    s = mesh_api_admit(ctx, b.work, b.live_bytes);
    if (s != MESH_OK)
        return s;
    s = mesh_api_begin_kernel(ctx, b.work);
    if (s != MESH_OK)
        return s;
    MeshValue *result = NULL;
    MeshNum scale = {0};
    for (size_t j = 0; j < a->as.u64_list.length; j++) {
        size_t k = 0;
        for (; k < n && mesh_separated_ids(v)[k] != a->as.u64_list.data[j]; k++)
            ;
        if (k == n || x->as.u64_list.data[j] >= mesh_separated_arities(v)[k]) {
            s = MESH_INVALID;
            goto done;
        }
        for (size_t z = 0; z < j; z++)
            if (a->as.u64_list.data[z] == a->as.u64_list.data[j]) {
                s = MESH_INVALID;
                goto done;
            }
    }
    for (size_t k = 0; k < n; k++)
        if (selected(a, mesh_separated_ids(v)[k]) == SIZE_MAX)
            sum += (size_t)mesh_separated_arities(v)[k];
    if (!m.layout[MESH_PRODUCT_AXES])
        sum = 1;
    if (!mesh_api_mul_size(m.layout[MESH_PRODUCT_AXES], 2 * sizeof(uint64_t), &ab) ||
        !mesh_api_mul_size(rank, sum, &cb) || !mesh_api_mul_size(cb, sizeof(MeshNum), &cb) ||
        !mesh_api_add_size(ab, cb, &bytes)) {
        s = MESH_RANGE;
        goto done;
    }
    m = mesh_api_metadata(v->meta.kind, bytes, n - a->as.u64_list.length, n - a->as.u64_list.length);
    m.layout[MESH_PRODUCT_AXES] = n - a->as.u64_list.length;
    m.layout[MESH_PRODUCT_TERMS] = rank;
    m.layout[MESH_PRODUCT_CAPACITY] = rank;
    m.layout[MESH_PRODUCT_STRIDE] = sum;
    m.info.domain = d;
    m.info.guarantee = v->meta.info.guarantee;
    m.info.rank_upper = rank;
    m.info.terms_upper = rank;
    m.info.coefficient_bits_upper = mesh_separated_fixed_cp_width(d);
    if (!m.info.coefficient_bits_upper &&
        !mesh_api_mul_size(v->meta.info.coefficient_bits_upper, a->as.u64_list.length + 1,
                           &m.info.coefficient_bits_upper)) {
        s = MESH_RANGE;
        goto done;
    }
    size_t heap, number_count;
    if (!mesh_api_mul_size(rank, sum, &number_count) ||
        !mesh_separated_bound_retained(&m, d, m.info.coefficient_bits_upper, number_count, &heap)) {
        s = MESH_RANGE;
        goto done;
    }
    s = mesh_native_new(ctx, &m, bytes, &result);
    if (s != MESH_OK)
        goto done;
    size_t axis = 0;
    for (size_t k = 0; k < n; k++)
        if (selected(a, mesh_separated_ids(v)[k]) == SIZE_MAX) {
            mesh_separated_ids(result)[axis] = mesh_separated_ids(v)[k];
            mesh_separated_arities(result)[axis++] = mesh_separated_arities(v)[k];
        }
    for (size_t r = 0; r < rank; r++) {
        s = mesh_num_i64(ctx, d, d == MESH_DOMAIN_MINPLUS ? 0 : 1, &scale);
        if (s != MESH_OK)
            goto done;
        size_t off = 0;
        for (size_t k = 0; k < n; k++) {
            size_t q = selected(a, mesh_separated_ids(v)[k]);
            if (q != SIZE_MAX) {
                s = mesh_separated_accumulate(
                    ctx, d, &scale,
                    &mesh_separated_factors(v)[r * oldsum + off + (size_t)x->as.u64_list.data[q]], true);
                if (s != MESH_OK)
                    goto done;
            }
            off += (size_t)mesh_separated_arities(v)[k];
        }
        if (!m.layout[MESH_PRODUCT_AXES]) {
            s = mesh_num_copy(ctx, &scale, &mesh_separated_factors(result)[r * sum]);
            if (s != MESH_OK)
                goto done;
        } else {
            off = 0;
            size_t dest = 0;
            bool first = true;
            for (size_t k = 0; k < n; k++) {
                if (selected(a, mesh_separated_ids(v)[k]) == SIZE_MAX) {
                    for (size_t j = 0; j < (size_t)mesh_separated_arities(v)[k]; j++) {
                        s = first ? mesh_num_mul(ctx, d, &scale,
                                                 &mesh_separated_factors(v)[r * oldsum + off + j],
                                                 &mesh_separated_factors(result)[r * sum + dest + j])
                                  : mesh_num_copy(ctx, &mesh_separated_factors(v)[r * oldsum + off + j],
                                                  &mesh_separated_factors(result)[r * sum + dest + j]);
                        if (s != MESH_OK)
                            goto done;
                    }
                    dest += (size_t)mesh_separated_arities(v)[k];
                    first = false;
                }
                off += (size_t)mesh_separated_arities(v)[k];
            }
        }
        mesh_num_clear(ctx, &scale);
    }
    *out = result;
    result = NULL;
done:
    mesh_num_clear(ctx, &scale);
    if (result)
        mesh_value_release(result);
    mesh_api_end_kernel(ctx);
    return s;
}

MeshApiStatus mesh_separated_run_pullback(MeshContext *ctx, const MeshValue *const *in,
                                          const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *im[] = {&in[0]->meta, &in[1]->meta};
    MeshMetadata m;
    MeshApiBound b;
    MeshApiStatus s = mesh_separated_probe_pullback(im, req, &m, &b);
    if (s != MESH_OK)
        return s;
    s = mesh_api_check_metadata(ctx, &m);
    if (s != MESH_OK)
        return s;
    const MeshValue *v = in[0];
    size_t n, k, stride, contexts;
    const uint64_t *axis_ids, *control, *masks;
    s = mesh_discrete_control_view(in[1], &n, &k, &stride, &contexts, &axis_ids, &control, &masks);
    if (s != MESH_OK)
        return s;
    s = mesh_api_admit(ctx, b.work, b.live_bytes);
    if (s != MESH_OK)
        return s;
    s = mesh_api_begin_kernel(ctx, b.work);
    if (s != MESH_OK)
        return s;
    MeshValue *result = NULL;
    MeshNum two = {0}, denom = {0}, tmp = {0}, neg = {0};
    for (size_t i = 0; i < n; i++)
        if (mesh_separated_ids(v)[i] != axis_ids[i] || mesh_separated_arities(v)[i] != 2) {
            s = MESH_INVALID;
            goto done;
        }
    s = mesh_num_i64(ctx, MESH_DOMAIN_Q, 2, &two);
    if (s != MESH_OK)
        goto done;
    s = mesh_num_pow(ctx, MESH_DOMAIN_Q, &two, k, &denom);
    if (s != MESH_OK)
        goto done;
    s = mesh_native_new(ctx, &m, m.info.stored_bytes, &result);
    if (s != MESH_OK)
        goto done;
    if (n) {
        memcpy(mesh_separated_ids(result), mesh_separated_ids(v), n * sizeof(uint64_t));
        memcpy(mesh_separated_arities(result), mesh_separated_arities(v), n * sizeof(uint64_t));
    }
    size_t sum = v->meta.layout[MESH_PRODUCT_STRIDE], rank = v->meta.layout[MESH_PRODUCT_TERMS], dest = 0;
    for (size_t r = 0; r < rank; r++)
        for (size_t context = 0; context < contexts; context++)
            for (size_t character = 0; character < contexts; character++) {
                unsigned global = 0;
                for (size_t h = 0; h < k; h++)
                    global ^= (unsigned)(((character >> h) & 1u) & ((context >> h) & 1u));
                if (!n) {
                    s = mesh_num_div(ctx, MESH_DOMAIN_Q, &mesh_separated_factors(v)[r * sum], &denom,
                                     &mesh_separated_factors(result)[dest++]);
                    if (s != MESH_OK)
                        goto done;
                    continue;
                }
                for (size_t i = 0; i < n; i++) {
                    unsigned flip = (unsigned)((masks[context * stride + i / 64] >> (i % 64)) & 1u), sign = 0;
                    for (size_t h = 0; h < k; h++)
                        sign ^= (unsigned)(((character >> h) & 1u) &
                                           ((control[h * stride + i / 64] >> (i % 64)) & 1u));
                    for (unsigned x = 0; x < 2; x++) {
                        const MeshNum *src = &mesh_separated_factors(v)[r * sum + 2 * i + (x ^ flip)];
                        bool minus = (sign && x) ^ (i == 0 && global);
                        if (minus) {
                            s = mesh_num_neg(ctx, MESH_DOMAIN_Q, src, &neg);
                            if (s != MESH_OK)
                                goto done;
                            src = &neg;
                        }
                        if (i == 0)
                            s = mesh_num_div(ctx, MESH_DOMAIN_Q, src, &denom, &tmp);
                        else
                            s = mesh_num_copy(ctx, src, &tmp);
                        mesh_num_clear(ctx, &neg);
                        if (s != MESH_OK)
                            goto done;
                        mesh_separated_factors(result)[dest++] = tmp;
                        tmp = (MeshNum){0};
                    }
                }
            }
    *out = result;
    result = NULL;
done:
    mesh_num_clear(ctx, &two);
    mesh_num_clear(ctx, &denom);
    mesh_num_clear(ctx, &tmp);
    mesh_num_clear(ctx, &neg);
    if (result)
        mesh_value_release(result);
    mesh_api_end_kernel(ctx);
    return s;
}

static MeshApiStatus cp_reduce(MeshContext *ctx, const MeshValue *v, const MeshValue *w, MeshDomain d,
                               MeshNum *out)
{
    size_t n = v->meta.layout[MESH_PRODUCT_AXES], rank = v->meta.layout[MESH_PRODUCT_TERMS],
           sum = v->meta.layout[MESH_PRODUCT_STRIDE];
    const bool metered = mesh_api_v2(ctx);
    MeshNum total = {0}, prod = {0}, local = {0}, tmp = {0};
    MeshApiStatus s = mesh_separated_identity(ctx, d, false, &total);
    if (s != MESH_OK)
        goto done;
    for (size_t r = 0; r < rank; r++) {
        if (metered) {
            s = mesh_api_charge(ctx, 1);
            if (s != MESH_OK)
                goto done;
        }
        for (size_t z = 0; z < (w ? w->meta.layout[MESH_PRODUCT_TERMS] : 1); z++) {
            if (metered) {
                s = mesh_api_charge(ctx, 1);
                if (s != MESH_OK)
                    goto done;
            }
            s = mesh_separated_identity(ctx, d, true, &prod);
            if (s != MESH_OK)
                goto done;
            if (!n) {
                s = mesh_separated_accumulate(ctx, d, &prod, &mesh_separated_factors(v)[r * sum], true);
                if (s != MESH_OK)
                    goto done;
                if (w) {
                    s = mesh_separated_accumulate(ctx, d, &prod, &mesh_separated_factors(w)[z * sum], true);
                    if (s != MESH_OK)
                        goto done;
                }
            }
            size_t off = 0;
            for (size_t k = 0; k < n; k++) {
                if (metered) {
                    s = mesh_api_charge(ctx, 4);
                    if (s != MESH_OK)
                        goto done;
                }
                s = mesh_separated_identity(ctx, d, false, &local);
                if (s != MESH_OK)
                    goto done;
                for (size_t j = 0; j < (size_t)mesh_separated_arities(v)[k]; j++) {
                    if (metered) {
                        s = mesh_api_charge(ctx, 4);
                        if (s != MESH_OK)
                            goto done;
                    }
                    const MeshNum *f = &mesh_separated_factors(v)[r * sum + off + j];
                    if (w) {
                        s = mesh_num_mul(ctx, d, f, &mesh_separated_factors(w)[z * sum + off + j], &tmp);
                        if (s != MESH_OK)
                            goto done;
                        f = &tmp;
                    }
                    s = mesh_separated_accumulate(ctx, d, &local, f, false);
                    mesh_num_clear(ctx, &tmp);
                    if (s != MESH_OK)
                        goto done;
                }
                s = mesh_separated_accumulate(ctx, d, &prod, &local, true);
                mesh_num_clear(ctx, &local);
                if (s != MESH_OK)
                    goto done;
                off += (size_t)mesh_separated_arities(v)[k];
            }
            s = mesh_separated_accumulate(ctx, d, &total, &prod, false);
            mesh_num_clear(ctx, &prod);
            if (s != MESH_OK)
                goto done;
        }
    }
    *out = total;
    total = (MeshNum){0};
done:
    mesh_num_clear(ctx, &total);
    mesh_num_clear(ctx, &prod);
    mesh_num_clear(ctx, &local);
    mesh_num_clear(ctx, &tmp);
    return s;
}

MeshApiStatus mesh_separated_run_distribution(MeshContext *ctx, const MeshBuiltinRoute *r,
                                              const MeshValue *const *in, const MeshRequest *req,
                                              MeshValue **out)
{
    const MeshMetadata *im[] = {&in[0]->meta, r->input_count == 2 ? &in[1]->meta : NULL};
    MeshMetadata m;
    MeshApiBound b;
    const bool metered = mesh_api_v2(ctx);
    MeshApiStatus s = mesh_separated_probe_distribution_metered(ctx, r, im, req, &m, &b);
    if (s != MESH_OK)
        return s;
    const MeshValue *v = in[0], *w = r->input_count == 2 ? in[1] : NULL;
    size_t n = v->meta.layout[MESH_PRODUCT_AXES], rank = v->meta.layout[MESH_PRODUCT_TERMS],
           sum = v->meta.layout[MESH_PRODUCT_STRIDE], count = rank * sum;
    MeshDomain d = v->meta.info.domain, rd = m.info.domain;
    const bool reuse_mass = !strcmp(r->operation_id, MESH_UNIT_MASS_EXPECTATION);
    MeshValue *result = NULL;
    MeshNum z = {0}, t = {0}, q = {0};
    s = mesh_api_admit(ctx, metered ? 0 : b.work, b.live_bytes);
    if (s != MESH_OK)
        return s;
    s = metered ? MESH_OK : mesh_api_begin_kernel(ctx, b.work);
    if (s != MESH_OK)
        return s;
    if (metered)
        mesh_api_work_stage(ctx, "CP distribution validation");
#ifdef MESH_BENCH_RECOUNT
    if (metered) {
        size_t expected = 1 + n;
        for (size_t row = 0; row < rank; ++row)
            expected += sum;
        mesh_recount_expected(expected);
    }
#endif
    s = mesh_api_charge(ctx, count + n + 1);
    if (s != MESH_OK)
        goto done;
    for (size_t i = 0; !reuse_mass && i < count; i++) {
        const MeshNum *f = &mesh_separated_factors(v)[i];
        if ((d == MESH_DOMAIN_INTERVAL && f->interval.lower < 0) ||
            (d != MESH_DOMAIN_INTERVAL && f->numerator.sign < 0)) {
            s = MESH_GUARANTEE;
            goto done;
        }
    }
    if (w)
        for (size_t i = 0; i < n; i++)
            if (mesh_separated_ids(v)[i] != mesh_separated_ids(w)[i] ||
                mesh_separated_arities(v)[i] != mesh_separated_arities(w)[i]) {
                s = MESH_INVALID;
                goto done;
            }
    if (metered)
        mesh_api_work_stage(ctx, "CP distribution contraction");
    if (reuse_mass) {
        s = cp_reduce(ctx, v, w, rd, &q);
        if (s == MESH_OK)
            s = mesh_native_number(ctx, rd, &q, out);
        goto done;
    }
    s = cp_reduce(ctx, v, NULL, rd, &t);
    if (s != MESH_OK)
        goto done;
    s = mesh_num_i64(ctx, rd, 0, &z);
    if (s != MESH_OK)
        goto done;
    int cmp = 0;
    s = mesh_num_compare(ctx, rd, &t, &z, &cmp);
    mesh_num_clear(ctx, &z);
    if (s != MESH_OK || cmp <= 0) {
        if (s == MESH_OK)
            s = MESH_GUARANTEE;
        goto done;
    }
    if (w) {
        s = cp_reduce(ctx, v, w, rd, &q);
        if (s != MESH_OK)
            goto done;
        s = mesh_num_div(ctx, rd, &q, &t, &z);
        if (s == MESH_OK)
            s = mesh_native_number(ctx, rd, &z, out);
        goto done;
    }
    if (metered)
        mesh_api_work_stage(ctx, "CP distribution result");
    if (metered) {
        /* Reserve cleanup visits before exposing initialized slots. */
#ifdef MESH_BENCH_RECOUNT
        size_t expected = 0;
        for (size_t row = 0; row < rank; ++row)
            expected += sum;
        mesh_recount_expected(expected + n * (sizeof(uint64_t) / 2));
#endif
        s = mesh_api_charge(ctx, count + mesh_api_byte_work(n * (2 * sizeof(uint64_t))));
        if (s != MESH_OK)
            goto done;
    }
    s = mesh_native_new(ctx, &m, m.info.stored_bytes, &result);
    if (s != MESH_OK)
        goto done;
    if (n) {
        memcpy(mesh_separated_ids(result), mesh_separated_ids(v), n * sizeof(uint64_t));
        memcpy(mesh_separated_arities(result), mesh_separated_arities(v), n * sizeof(uint64_t));
    }
    size_t first = n ? (size_t)mesh_separated_arities(v)[0] : 1;
    for (size_t i = 0; i < count; i++) {
        if (metered) {
            s = mesh_api_charge(ctx, 1);
            if (s != MESH_OK)
                goto done;
        }
        if (i % sum < first)
            s = mesh_num_div(ctx, rd, &mesh_separated_factors(v)[i], &t, &mesh_separated_factors(result)[i]);
        else
            s = mesh_num_copy(ctx, &mesh_separated_factors(v)[i], &mesh_separated_factors(result)[i]);
        if (s != MESH_OK)
            goto done;
    }
    *out = result;
    result = NULL;
done:
    if (result)
        mesh_value_release(result);
    mesh_num_clear(ctx, &z);
    mesh_num_clear(ctx, &t);
    mesh_num_clear(ctx, &q);
    if (!metered)
        mesh_api_end_kernel(ctx);
    return s;
}
