/* Coordinate Boolean polynomial and Walsh operations. Account for intermediate candidate growth
 * before equal masks can be combined. */
#include "specialists/algebra/symbolic_module.h"
#include "specialists/discrete/discrete.h"

static bool sizes(size_t n, size_t t, size_t *words, size_t *bytes)
{
    size_t a, b, c;
    if (n > SIZE_MAX - 63)
        return false;
    *words = (n + 63) / 64;
    return mesh_api_mul_size(t, *words, &a) && mesh_api_add_size(a, n, &a) &&
           mesh_api_mul_size(a, sizeof(uint64_t), &b) && mesh_api_mul_size(t, sizeof(MeshNum), &c) &&
           mesh_api_add_size(sizeof(Symbolic), b, &b) && mesh_api_add_size(b, c, bytes);
}

static size_t expansion_add(size_t a, size_t b)
{
    size_t sum;
    return mesh_api_add_size(a, b, &sum) ? sum : SIZE_MAX;
}

static size_t expansion_multiply(size_t a, size_t b)
{
    size_t product;
    return mesh_api_mul_size(a, b, &product) ? product : SIZE_MAX;
}

static size_t expansion_uniform(size_t terms, size_t degree)
{
    if (!terms)
        return 0;
    if (degree >= sizeof(size_t) * CHAR_BIT)
        return SIZE_MAX;
    return expansion_multiply(terms, (size_t)1 << degree);
}

static size_t next_expansion_bound(size_t candidates, size_t degree)
{
    /* A support of size j contributes 2^j subsets with total next
     * expansion size 3^j. Apply the maximum ratio (3/2)^degree. */
    for (size_t i = 0; candidates && candidates != SIZE_MAX && i < degree; ++i)
        candidates = expansion_add(candidates, candidates / 2 + candidates % 2);
    return candidates;
}

void mesh_symbolic_finalize(MeshValue *v)
{
    Symbolic *p = v->data.native.payload;
    size_t bits = 0, k = 0, candidates = 0;
    for (size_t i = 0; i < p->terms; i++) {
        size_t b = mesh_num_bits(p->domain, &mesh_symbolic_coeff(p)[i]),
               w = mesh_symbolic_weight(mesh_symbolic_masks(p) + i * p->words, p->words);
        if (b > bits)
            bits = b;
        if (w > k)
            k = w;
        candidates = expansion_add(candidates, expansion_uniform(1, w));
    }
    size_t words, base, heap = 0;
    if (sizes(p->n, p->capacity, &words, &base)) {
        for (size_t i = 0; i < p->terms; i++) {
            MeshNum *c = &mesh_symbolic_coeff(p)[i];
            if (c->numerator.heap)
                heap += c->numerator.capacity * sizeof(uint32_t);
            if (c->denominator.heap)
                heap += c->denominator.capacity * sizeof(uint32_t);
        }
        v->meta.info.stored_bytes = base + heap;
        v->meta.retained_bytes = sizeof(MeshValue) + base + heap;
    }
    v->meta.info.coefficient_bits_upper = bits;
    v->meta.info.terms_upper = p->terms;
    v->meta.layout[MESH_SYMBOLIC_TERMS] = p->terms;
    v->meta.layout[MESH_SYMBOLIC_CANDIDATES] = candidates;
    v->meta.layout[MESH_SYMBOLIC_DEGREE] = k;
}

static MeshApiStatus symbolic_bound(MeshMetadata *m, MeshApiBound *b)
{
    /* The payload already contains a MeshNum for every candidate. Finalized
     * coefficients use inline limbs through 64 bits. Reserve extra storage
     * only for their compacted heaps, even before equal supports coalesce.
     * The caller separately budgets arithmetic scratch at the raw width. */
    size_t heap;
    if (!mesh_num_heap_bound(m->info.domain, m->info.coefficient_bits_upper,
                             m->layout[MESH_SYMBOLIC_TERMS], &heap) ||
        !mesh_api_add_size(m->info.stored_bytes, heap, &m->info.stored_bytes) ||
        !mesh_api_add_size(m->retained_bytes, heap, &m->retained_bytes) ||
        !mesh_api_add_size(b->live_bytes, heap, &b->live_bytes))
        return MESH_RANGE;
    return MESH_OK;
}

MeshApiStatus mesh_symbolic_new(MeshContext *ctx, const MeshMetadata *meta, MeshValue **out)
{
    size_t words, bytes;
    if (!sizes(meta->layout[MESH_SYMBOLIC_AXES], meta->layout[MESH_SYMBOLIC_TERMS], &words, &bytes))
        return MESH_RANGE;
    return mesh_native_new(ctx, meta, bytes, out);
}

static void symbolic_destroy(MeshValue *v)
{
    Symbolic *p = v->data.native.payload;
    if (!p)
        return;
    for (size_t i = 0; i < p->terms; i++)
        mesh_num_clear(v->context, &mesh_symbolic_coeff(p)[i]);
}

static MeshApiStatus import_symbolic(MeshContext *ctx, const char *id, const void *input, size_t size,
                                     MeshValue **out)
{
    MeshKind kind;
    if (!strcmp(id, "polynomial.boolean_sparse@1"))
        kind = MESH_KIND_POLY_BOOL;
    else if (!strcmp(id, "function.walsh@1"))
        kind = MESH_KIND_WALSH;
    else
        return MESH_UNSUPPORTED;
    if (!input || size != sizeof(MeshSymbolicInput))
        return MESH_INVALID;
    const MeshSymbolicInput *x = input;
    if ((x->axis_count && !x->axis_ids) || (x->term_count && !x->coefficients))
        return MESH_INVALID;
    if ((kind == MESH_KIND_POLY_BOOL && x->domain != MESH_DOMAIN_Z && x->domain != MESH_DOMAIN_Q &&
         x->domain != MESH_DOMAIN_GF2) ||
        (kind == MESH_KIND_WALSH && x->domain != MESH_DOMAIN_Z && x->domain != MESH_DOMAIN_Q &&
         x->domain != MESH_DOMAIN_INTERVAL))
        return MESH_UNSUPPORTED;
    size_t words, bytes, work, wb, scratch, bits = 1;
    if (!sizes(x->axis_count, x->term_count, &words, &bytes))
        return MESH_RANGE;
    if (words && x->term_count && !x->supports)
        return MESH_INVALID;
    if (x->term_count > ctx->config.budget.max_terms)
        return MESH_BUDGET;
    for (size_t i = 0; i < x->term_count; i++) {
        size_t limbs = x->coefficients[i].numerator.limb_count;
        if (x->coefficients[i].denominator.limb_count > limbs)
            limbs = x->coefficients[i].denominator.limb_count;
        if (limbs > SIZE_MAX / 32)
            return MESH_RANGE;
        if (limbs * 32 > bits)
            bits = limbs * 32;
    }
    if (ctx->config.budget.max_coefficient_bits <= SIZE_MAX - 31 &&
        bits > ctx->config.budget.max_coefficient_bits + 31)
        return MESH_BUDGET;
    if (!mesh_num_bound(x->domain, bits, &wb, &scratch) ||
        (x->domain == MESH_DOMAIN_Q && !mesh_api_add_size(wb, 1024, &wb)) ||
        !mesh_api_mul_size(x->term_count, wb, &work) || !mesh_api_add_size(work, bytes, &work) ||
        !mesh_api_add_size(work, bytes, &work) || !mesh_api_add_size(work, 1024, &work))
        return MESH_RANGE;
    MeshApiStatus s = mesh_api_begin_kernel(ctx, work);
    if (s != MESH_OK)
        return s;
    s = mesh_api_charge(ctx, bytes);
    if (s != MESH_OK)
        goto done;
    for (size_t i = 1; i < x->axis_count; i++)
        if (x->axis_ids[i - 1] >= x->axis_ids[i]) {
            s = MESH_INVALID;
            goto done;
        }
    size_t max_support = 0;
    for (size_t i = 0; i < x->term_count; i++) {
        const uint64_t *m = words ? x->supports + i * words : NULL;
        size_t k = mesh_symbolic_weight(m, words);
        if (k > max_support)
            max_support = k;
        if (words && (x->axis_count % 64) && (m[words - 1] >> (x->axis_count % 64))) {
            s = MESH_INVALID;
            goto done;
        }
        if (i && (!words || mesh_symbolic_mask_compare(m - words, m, words) >= 0)) {
            s = MESH_INVALID;
            goto done;
        }
    }
    MeshMetadata meta = mesh_api_metadata(kind, bytes, x->axis_count, x->term_count);
    meta.info.domain = x->domain;
    meta.info.guarantee = x->domain == MESH_DOMAIN_INTERVAL ? MESH_PRECISION_ENCLOSED : MESH_PRECISION_EXACT;
    meta.info.coefficient_bits_upper = 0;
    meta.layout[MESH_SYMBOLIC_AXES] = x->axis_count;
    meta.layout[MESH_SYMBOLIC_TERMS] = x->term_count;
    meta.layout[MESH_SYMBOLIC_DEGREE] = max_support;
    MeshValue *v = NULL;
    s = mesh_native_new(ctx, &meta, bytes, &v);
    if (s != MESH_OK)
        goto done;
    Symbolic *p = v->data.native.payload;
    p->n = x->axis_count;
    p->terms = x->term_count;
    p->words = words;
    p->capacity = p->terms;
    p->domain = x->domain;
    if (p->n)
        memcpy(mesh_symbolic_axes(p), x->axis_ids, p->n * sizeof(uint64_t));
    if (p->terms && p->words)
        memcpy(mesh_symbolic_masks(p), x->supports, p->terms * p->words * sizeof(uint64_t));
    MeshDenominatorBound denominator = {.lcm = 1};
    for (size_t i = 0; i < p->terms; i++) {
        s = mesh_num_import(ctx, p->domain, &x->coefficients[i], &mesh_symbolic_coeff(p)[i]);
        if (s != MESH_OK || mesh_num_is_zero(p->domain, &mesh_symbolic_coeff(p)[i])) {
            if (s == MESH_OK)
                s = MESH_INVALID;
            mesh_value_release(v);
            goto done;
        }
        size_t coefficient_bits = mesh_num_bits(p->domain, &mesh_symbolic_coeff(p)[i]);
        if (coefficient_bits > v->meta.info.coefficient_bits_upper)
            v->meta.info.coefficient_bits_upper = coefficient_bits;
        if (p->domain == MESH_DOMAIN_Q)
            mesh_num_denominator_add(&denominator, &mesh_symbolic_coeff(p)[i]);
    }
    if (p->domain == MESH_DOMAIN_Q)
        mesh_api_add_size(mesh_num_denominator_log2(denominator), 1, &v->meta.factor_table_bits_upper);
    s = mesh_api_check_metadata(ctx, &v->meta);
    if (s != MESH_OK) {
        mesh_value_release(v);
        goto done;
    }
    mesh_symbolic_finalize(v);
    *out = v;
done:
    mesh_api_end_kernel(ctx);
    return s;
}

static MeshApiStatus symbolic_axis(const MeshValue *v, const char *space, size_t i, MeshAxisGroup *out)
{
    if (!space || strcmp(space, "domain") || !out)
        return MESH_INVALID;
    Symbolic *p = v->data.native.payload;
    if (i >= p->n)
        return MESH_RANGE;
    *out = (MeshAxisGroup){mesh_symbolic_axes(p)[i], 1, 2};
    return MESH_OK;
}

#define ROUTE(id, impl, kind)                                                                                \
    {id,                                                                                                     \
     impl,                                                                                                   \
     "function.evaluate",                                                                                    \
     1,                                                                                                      \
     {kind, 0, 0},                                                                                           \
     MESH_KIND_NUM_Z,                                                                                        \
     MESH_PRECISION_EXACT,                                                                                   \
     &mesh_symbolic_module,                                                                                  \
     false}
static const MeshBuiltinRoute routes[] = {ROUTE("S23", "S23.boolean.evaluate.v1", MESH_KIND_POLY_BOOL),
                                          ROUTE("S24", "S24.walsh.evaluate.v1", MESH_KIND_WALSH),
                                          {"S23",
                                           "S23.boolean.add.v1",
                                           "function.add",
                                           2,
                                           {MESH_KIND_POLY_BOOL, MESH_KIND_POLY_BOOL, 0},
                                           MESH_KIND_POLY_BOOL,
                                           MESH_PRECISION_EXACT,
                                           &mesh_symbolic_module,
                                           false},
                                          {"S23",
                                           "S23.boolean.multiply.v1",
                                           "function.multiply",
                                           2,
                                           {MESH_KIND_POLY_BOOL, MESH_KIND_POLY_BOOL, 0},
                                           MESH_KIND_POLY_BOOL,
                                           MESH_PRECISION_EXACT,
                                           &mesh_symbolic_module,
                                           false},
                                          {"S23",
                                           "S23.boolean.partial.v1",
                                           "calculus.partial",
                                           1,
                                           {MESH_KIND_POLY_BOOL, 0, 0},
                                           MESH_KIND_POLY_BOOL,
                                           MESH_PRECISION_EXACT,
                                           &mesh_symbolic_module,
                                           false},
                                          {"S23",
                                           "S23.boolean.expectation.v1",
                                           "distribution.expectation",
                                           1,
                                           {MESH_KIND_POLY_BOOL, 0, 0},
                                           MESH_KIND_NUM_Q,
                                           MESH_PRECISION_EXACT,
                                           &mesh_symbolic_module,
                                           false},
                                          {"S23",
                                           "S23.boolean.box_integral.v1",
                                           "calculus.box_integral",
                                           1,
                                           {MESH_KIND_POLY_BOOL, 0, 0},
                                           MESH_KIND_NUM_Q,
                                           MESH_PRECISION_EXACT,
                                           &mesh_symbolic_module,
                                           false},
                                          {"S24",
                                           "S24.walsh.multiply.v1",
                                           "function.multiply",
                                           2,
                                           {MESH_KIND_WALSH, MESH_KIND_WALSH, 0},
                                           MESH_KIND_WALSH,
                                           MESH_PRECISION_EXACT,
                                           &mesh_symbolic_module,
                                           false},
                                          {"S24",
                                           "S24.walsh.sum.v1",
                                           "function.sum",
                                           1,
                                           {MESH_KIND_WALSH, 0, 0},
                                           MESH_KIND_NUM_Z,
                                           MESH_PRECISION_EXACT,
                                           &mesh_symbolic_module,
                                           false},
                                          {"S24",
                                           "S24.walsh.inner_mean.v1",
                                           "function.inner_mean",
                                           2,
                                           {MESH_KIND_WALSH, MESH_KIND_WALSH, 0},
                                           MESH_KIND_NUM_Z,
                                           MESH_PRECISION_EXACT,
                                           &mesh_symbolic_module,
                                           false},
                                          {"S24",
                                           "S24.walsh.laplacian.v1",
                                           "spectral.hypercube_laplacian",
                                           1,
                                           {MESH_KIND_WALSH, 0, 0},
                                           MESH_KIND_WALSH,
                                           MESH_PRECISION_EXACT,
                                           &mesh_symbolic_module,
                                           false},
                                          {"S24",
                                           "S24.walsh.inverse.v1",
                                           "spectral.hypercube_inverse",
                                           1,
                                           {MESH_KIND_WALSH, 0, 0},
                                           MESH_KIND_WALSH,
                                           MESH_PRECISION_EXACT,
                                           &mesh_symbolic_module,
                                           false},
                                          {"S24",
                                           "S24.walsh.noise.v1",
                                           "spectral.noise",
                                           1,
                                           {MESH_KIND_WALSH, 0, 0},
                                           MESH_KIND_WALSH,
                                           MESH_PRECISION_EXACT,
                                           &mesh_symbolic_module,
                                           false},
                                          {"S24",
                                           "S24.walsh.pullback.v1",
                                           "function.pullback",
                                           2,
                                           {MESH_KIND_WALSH, MESH_KIND_AFFINE_GF2, 0},
                                           MESH_KIND_WALSH,
                                           MESH_PRECISION_EXACT,
                                           &mesh_symbolic_module,
                                           false},
                                          {"S23",
                                           "B07.boolean.walsh.v1",
                                           "convert.walsh",
                                           1,
                                           {MESH_KIND_POLY_BOOL, 0, 0},
                                           MESH_KIND_WALSH,
                                           MESH_PRECISION_EXACT,
                                           &mesh_symbolic_module,
                                           false},
                                          {"S24",
                                           "B08.walsh.boolean.v1",
                                           "convert.polynomial_boolean",
                                           1,
                                           {MESH_KIND_WALSH, 0, 0},
                                           MESH_KIND_POLY_BOOL,
                                           MESH_PRECISION_EXACT,
                                           &mesh_symbolic_module,
                                           false},
                                          {"S23",
                                           "B09.boolean.cp.v1",
                                           "convert.cp",
                                           1,
                                           {MESH_KIND_POLY_BOOL, 0, 0},
                                           MESH_KIND_CP,
                                           MESH_PRECISION_EXACT,
                                           &mesh_symbolic_module,
                                           false}};
#undef ROUTE
static size_t u64_bits(uint64_t x)
{
    size_t n = 0;
    do {
        n++;
        x >>= 1;
    } while (x);
    return n;
}

static bool symbolic_product_bound(MeshDomain domain, size_t axis_count, size_t words, size_t left_terms,
                                   size_t candidates, size_t bytes, size_t raw_bits, MeshApiBound *bound)
{
    size_t entry, structural, numeric, work, scratch, visits, indices;
    const size_t levels = mesh_api_ceil_log2(candidates);
    /* Apply one stable packed-support sort and one permutation/merge.
     * Finalization counts up to 64 set bits per packed word. */
    return mesh_api_mul_size(candidates, 2 * sizeof(size_t), &indices) &&
           mesh_api_mul_size(words, 16, &entry) && mesh_api_add_size(entry, 128, &entry) &&
           mesh_api_mul_size(candidates, levels, &structural) &&
           mesh_api_mul_size(structural, entry, &structural) && mesh_api_mul_size(words, 640, &entry) &&
           mesh_api_add_size(entry, sizeof(MeshNum) * 4 + 512, &entry) &&
           mesh_api_mul_size(candidates, entry, &visits) &&
           mesh_api_add_size(structural, visits, &structural) && mesh_api_mul_size(left_terms, 16, &visits) &&
           mesh_api_add_size(structural, visits, &structural) && mesh_api_mul_size(axis_count, 16, &visits) &&
           mesh_api_add_size(structural, visits, &structural) &&
           mesh_api_add_size(structural, bytes, &structural) &&
           mesh_num_bound(domain, raw_bits, &work, &scratch) && mesh_api_mul_size(candidates, 4, &visits) &&
           mesh_api_mul_size(visits, work, &numeric) &&
           mesh_api_add_size(structural, numeric, &bound->work) &&
           mesh_api_add_size(bound->work, 4096, &bound->work) && mesh_api_mul_size(scratch, 4, &scratch) &&
           mesh_api_add_size(bytes, scratch, &bound->live_bytes) &&
           mesh_api_add_size(bound->live_bytes, indices, &bound->live_bytes) &&
           mesh_api_mul_size(words, sizeof(uint64_t), &entry) &&
           mesh_api_add_size(bound->live_bytes, entry, &bound->live_bytes) &&
           mesh_api_add_size(bound->live_bytes, 4096, &bound->live_bytes);
}

static bool symbolic_denominator_log(const MeshMetadata *meta, size_t *bits)
{
    if (meta->factor_table_bits_upper) {
        *bits = meta->factor_table_bits_upper - 1;
        return true;
    }
    return mesh_api_mul_size(meta->layout[MESH_SYMBOLIC_TERMS], meta->info.coefficient_bits_upper, bits);
}

static bool expansion_width(const MeshMetadata *input, bool to_walsh, size_t *bits, size_t *raw_bits,
                            size_t *denominator_bits)
{
    const size_t terms = input->layout[MESH_SYMBOLIC_TERMS], degree = input->layout[MESH_SYMBOLIC_DEGREE],
                 input_bits = input->info.coefficient_bits_upper;
    const bool rational = to_walsh || input->info.domain == MESH_DOMAIN_Q;
    *denominator_bits = 0;
    if (!terms) {
        *bits = *raw_bits = 0;
        if (rational)
            *denominator_bits = 1;
        return true;
    }
    size_t shifted;
    const size_t carries = mesh_api_ceil_log2(terms);
    if (!mesh_api_add_size(input_bits, degree, &shifted))
        return false;
    if (!rational) {
        if (!mesh_api_add_size(shifted, carries, bits))
            return false;
        *raw_bits = *bits;
        return true;
    }

    size_t denominator_log = 0;
    if (input->info.domain == MESH_DOMAIN_Q && !symbolic_denominator_log(input, &denominator_log))
        return false;
    if ((to_walsh && !mesh_api_add_size(denominator_log, degree, &denominator_log)) ||
        !mesh_api_add_size(denominator_log, 1, denominator_bits))
        return false;
    if (terms == 1) {
        /* The common-denominator field encodes 1 + ceil(log2(D)).
         * For D = 7 that is four, even though D fits in three bits. */
        *bits = *raw_bits = shifted;
        return true;
    }
    /* Each support gets at most one summand from each input term. Q
     * addition also forms an unreduced product with the next denominator. */
    size_t candidate_denominator = to_walsh ? shifted : input_bits;
    if (candidate_denominator > *denominator_bits)
        candidate_denominator = *denominator_bits;
    return mesh_api_add_size(to_walsh ? input_bits : shifted, *denominator_bits, bits) &&
           mesh_api_add_size(*bits, carries, bits) &&
           mesh_api_add_size(*bits, candidate_denominator, raw_bits) &&
           mesh_api_add_size(*raw_bits, 1, raw_bits);
}

static bool expansion_bound(MeshDomain domain, size_t n, size_t terms, size_t degree, size_t candidates,
                            size_t words, size_t bytes, size_t raw_bits, MeshApiBound *bound)
{
    size_t indices, index_work, visit, visits, sort, entry, scalar, scratch;
    const size_t levels = mesh_api_ceil_log2(candidates);
    return mesh_api_mul_size(candidates, 2 * sizeof(size_t), &indices) &&
           mesh_api_mul_size(n, terms, &index_work) && mesh_api_mul_size(index_work, 16, &index_work) &&
           /* Sort indices by packed supports, then permute the entries
            * and coalesce them in one pass. Include final popcounts. */
           mesh_api_mul_size(words, 16, &entry) && mesh_api_add_size(entry, 128, &entry) &&
           mesh_api_mul_size(candidates, levels, &sort) && mesh_api_mul_size(sort, entry, &sort) &&
           mesh_api_mul_size(words, 640, &visit) &&
           mesh_api_add_size(visit, sizeof(MeshNum) * 4 + 512, &visit) &&
           mesh_api_mul_size(degree, 16, &visits) && mesh_api_add_size(visit, visits, &visit) &&
           mesh_api_mul_size(candidates, visit, &visits) &&
           mesh_num_bound(domain, raw_bits, &scalar, &scratch) && mesh_api_mul_size(candidates, 6, &entry) &&
           mesh_api_mul_size(entry, scalar, &entry) && mesh_api_add_size(sort, visits, &bound->work) &&
           mesh_api_add_size(bound->work, entry, &bound->work) &&
           mesh_api_add_size(bound->work, index_work, &bound->work) &&
           mesh_api_add_size(bound->work, bytes, &bound->work) &&
           mesh_api_add_size(bound->work, 4096, &bound->work) && mesh_api_mul_size(scratch, 4, &scratch) &&
           mesh_api_add_size(bytes, scratch, &bound->live_bytes) &&
           mesh_api_add_size(bound->live_bytes, indices, &bound->live_bytes) &&
           mesh_api_mul_size(words, sizeof(uint64_t), &entry) &&
           mesh_api_add_size(bound->live_bytes, entry, &bound->live_bytes) &&
           mesh_api_add_size(bound->live_bytes, 4096, &bound->live_bytes);
}

static MeshApiStatus probe_cp(const MeshMetadata *const *in, const MeshRequest *req, MeshMetadata *out,
                              MeshApiBound *b)
{
    const size_t n = in[0]->layout[MESH_SYMBOLIC_AXES], terms = in[0]->layout[MESH_SYMBOLIC_TERMS];
    const size_t bits = in[0]->info.coefficient_bits_upper;
    const MeshDomain domain = in[0]->info.domain;
    if (req->attr_count)
        return MESH_INVALID;
    if (domain != MESH_DOMAIN_Z && domain != MESH_DOMAIN_Q)
        return MESH_UNSUPPORTED;
    size_t local = 1, payload, cells, temporary, limbs, axes_bytes, scalar_work, scalar_live, ops;
    if (n && !mesh_api_mul_size(n, 2, &local))
        return MESH_RANGE;
    MeshApiStatus status = mesh_separated_cp_metadata(domain, n, terms, local, bits, out, &payload);
    if (status != MESH_OK)
        return status;
    /* All factors outside the coefficient slot contain only 0 and 1.
     * In Q each term supplies at most one denominator to the lift. */
    if (domain == MESH_DOMAIN_Z)
        out->factor_table_bits_upper = bits;
    else
        mesh_api_mul_size(terms, bits, &out->factor_table_bits_upper);
    /* The first factor carries the coefficient. Both the temporary
     * factor and the constructed CP own copies until construction ends. */
    if (!mesh_api_mul_size(terms, local, &cells) || !mesh_api_mul_size(cells, sizeof(MeshNum), &temporary) ||
        !mesh_num_heap_bound(domain, bits, cells, &limbs) ||
        !mesh_api_add_size(temporary, limbs, &temporary) ||
        !mesh_api_mul_size(n, sizeof(uint64_t), &axes_bytes) ||
        !mesh_api_add_size(temporary, axes_bytes, &temporary) ||
        !mesh_num_bound(domain, bits, &scalar_work, &scalar_live) || !mesh_api_add_size(cells, 1, &ops) ||
        !mesh_api_mul_size(ops, scalar_work, &b->work) || !mesh_api_add_size(b->work, payload, &b->work) ||
        !mesh_api_add_size(temporary, scalar_live, &b->live_bytes) ||
        !mesh_api_add_size(b->live_bytes, out->retained_bytes, &b->live_bytes) ||
        !mesh_api_add_size(b->live_bytes, 4096, &b->live_bytes))
        return MESH_RANGE;
    return MESH_OK;
}

static MeshApiStatus probe_basis_change(const MeshBuiltinRoute *r, const MeshMetadata *const *in,
                                        const MeshRequest *req, MeshMetadata *out, MeshApiBound *b)
{
    bool to_walsh = !strcmp(r->operation_id, "convert.walsh");
    const size_t cap = in[0]->layout[MESH_SYMBOLIC_CANDIDATES];
    size_t n = in[0]->layout[MESH_SYMBOLIC_AXES], t = in[0]->layout[MESH_SYMBOLIC_TERMS],
           k = in[0]->layout[MESH_SYMBOLIC_DEGREE], words, bytes, bits, raw_bits, denominator_bits;
    if (req->attr_count)
        return MESH_INVALID;
    if (in[0]->info.domain != MESH_DOMAIN_Z && in[0]->info.domain != MESH_DOMAIN_Q)
        return MESH_UNSUPPORTED;
    if (cap == SIZE_MAX)
        return MESH_BUDGET;
    const MeshDomain domain = to_walsh ? MESH_DOMAIN_Q : in[0]->info.domain;
    if (!sizes(n, cap, &words, &bytes) ||
        !expansion_width(in[0], to_walsh, &bits, &raw_bits, &denominator_bits) ||
        !expansion_bound(domain, n, t, k, cap, words, bytes, raw_bits, b))
        return MESH_RANGE;
    *out = mesh_api_metadata(r->output, bytes, n, n);
    out->layout[MESH_SYMBOLIC_AXES] = n;
    out->layout[MESH_SYMBOLIC_TERMS] = cap;
    out->layout[MESH_SYMBOLIC_CANDIDATES] = next_expansion_bound(cap, k);
    out->layout[MESH_SYMBOLIC_DEGREE] = k;
    out->info.domain = domain;
    out->info.guarantee = MESH_PRECISION_EXACT;
    out->info.terms_upper = cap;
    out->info.coefficient_bits_upper = bits;
    out->factor_table_bits_upper = denominator_bits;
    return symbolic_bound(out, b);
}

static MeshApiStatus probe_pullback(const MeshMetadata *const *in, const MeshRequest *req, MeshMetadata *out,
                                    MeshApiBound *b, const MeshMetadata *rhs)
{
    if (req->attr_count || !rhs || in[0]->layout[MESH_SYMBOLIC_AXES] != rhs->layout[MESH_AFFINE_OUTPUTS])
        return MESH_INVALID;
    const size_t n = rhs->layout[MESH_AFFINE_INPUTS], t = in[0]->layout[MESH_SYMBOLIC_TERMS],
                 rows = in[0]->layout[MESH_SYMBOLIC_AXES], degree = in[0]->layout[MESH_SYMBOLIC_DEGREE],
                 input_bits = in[0]->info.coefficient_bits_upper;
    const MeshDomain domain = in[0]->info.domain;
    size_t words, bytes, bits = input_bits, raw_bits, denominator_bits = 0, denominator_log, scan, xor_work;
    if (domain == MESH_DOMAIN_INTERVAL) {
        bits = raw_bits = 64;
    } else {
        if (!mesh_api_add_size(bits, mesh_api_ceil_log2(t), &bits))
            return MESH_RANGE;
        if (domain == MESH_DOMAIN_Q) {
            /* The pullback changes only signs and supports. Every
             * collision sum still uses the source common denominator. */
            if (!symbolic_denominator_log(in[0], &denominator_log) ||
                !mesh_api_add_size(denominator_log, 1, &denominator_bits) ||
                (t > 1 && !mesh_api_add_size(bits, denominator_log, &bits)))
                return MESH_RANGE;
        }
        raw_bits = bits;
        if (domain == MESH_DOMAIN_Q && t > 1 &&
            (!mesh_api_add_size(raw_bits, input_bits < denominator_bits ? input_bits : denominator_bits,
                                &raw_bits) ||
             !mesh_api_add_size(raw_bits, 1, &raw_bits)))
            return MESH_RANGE;
    }
    if (!sizes(n, t, &words, &bytes) || !symbolic_product_bound(domain, n, words, t, t, bytes, raw_bits, b) ||
        !mesh_api_mul_size(degree, words, &xor_work) || !mesh_api_add_size(rows, xor_work, &scan) ||
        !mesh_api_mul_size(scan, t, &scan) ||
        /* The output-axis comparison also runs for empty spectra. */
        !mesh_api_add_size(scan, rows, &scan) || !mesh_api_mul_size(scan, 16, &scan) ||
        !mesh_api_add_size(b->work, scan, &b->work))
        return MESH_RANGE;
    *out = mesh_api_metadata(MESH_KIND_WALSH, bytes, n, n);
    out->layout[MESH_SYMBOLIC_AXES] = n;
    out->layout[MESH_SYMBOLIC_TERMS] = t;
    out->layout[MESH_SYMBOLIC_CANDIDATES] = expansion_uniform(t, n);
    out->layout[MESH_SYMBOLIC_DEGREE] = n;
    out->info.domain = in[0]->info.domain;
    out->info.guarantee = in[0]->info.guarantee;
    out->info.terms_upper = t;
    out->info.coefficient_bits_upper = bits;
    out->factor_table_bits_upper = denominator_bits;
    return symbolic_bound(out, b);
}

static MeshApiStatus probe_walsh(const MeshBuiltinRoute *r, const MeshMetadata *const *in,
                                 const MeshRequest *req, MeshMetadata *out, MeshApiBound *b,
                                 const MeshMetadata *rhs)
{
    bool sum = !strcmp(r->operation_id, "function.sum"),
         inner = !strcmp(r->operation_id, "function.inner_mean"),
         noise = !strcmp(r->operation_id, "spectral.noise"),
         inverse = !strcmp(r->operation_id, "spectral.hypercube_inverse");
    size_t n = in[0]->layout[MESH_SYMBOLIC_AXES], t = in[0]->layout[MESH_SYMBOLIC_TERMS],
           bits = in[0]->info.coefficient_bits_upper, words, bytes, w, scratch, ops;
    if (inner && (!rhs || rhs->info.domain != in[0]->info.domain || rhs->layout[MESH_SYMBOLIC_AXES] != n))
        return MESH_INVALID;
    const size_t other_terms = inner ? rhs->layout[MESH_SYMBOLIC_TERMS] : 0;
    const size_t matches = t < other_terms ? t : other_terms;
    const size_t degree = in[0]->layout[MESH_SYMBOLIC_DEGREE];
    const MeshDomain domain = in[0]->info.domain;
    size_t raw_bits = 0;
    if (inverse && in[0]->info.domain != MESH_DOMAIN_Q)
        return MESH_UNSUPPORTED;
    if (noise) {
        const MeshAttr *a = mesh_native_attr(req, "numerator", MESH_ATTR_I64),
                       *denominator_attr = mesh_native_attr(req, "denominator", MESH_ATTR_U64);
        if (req->attr_count != 2 || !a || !denominator_attr || !denominator_attr->as.u64)
            return MESH_INVALID;
        if (in[0]->info.domain == MESH_DOMAIN_Z && denominator_attr->as.u64 != 1)
            return MESH_UNSUPPORTED;
    } else if (req->attr_count)
        return MESH_INVALID;
    if (domain == MESH_DOMAIN_INTERVAL) {
        raw_bits = bits = 64;
    } else if (inner) {
        size_t product_bits = 0;
        if (matches && !mesh_api_add_size(bits, rhs->info.coefficient_bits_upper, &product_bits))
            return MESH_RANGE;
        if (!mesh_api_add_size(product_bits, mesh_api_ceil_log2(matches), &bits))
            return MESH_RANGE;
        raw_bits = bits;
        if (domain == MESH_DOMAIN_Q && matches > 1) {
            size_t left, right, common;
            if (!symbolic_denominator_log(in[0], &left) || !symbolic_denominator_log(rhs, &right) ||
                !mesh_api_add_size(left, right, &common) ||
                !mesh_api_add_size(bits, common, &bits) || !mesh_api_add_size(common, 1, &common))
                return MESH_RANGE;
            if (!mesh_api_add_size(bits, product_bits < common ? product_bits : common, &raw_bits) ||
                !mesh_api_add_size(raw_bits, 1, &raw_bits))
                return MESH_RANGE;
        }
    } else if (sum) {
        if (t && !mesh_api_add_size(bits, n, &bits))
            return MESH_RANGE;
        raw_bits = bits;
    } else {
        size_t extra = u64_bits(degree) + 1, setup_bits = extra;
        if (noise) {
            int64_t x = mesh_native_attr(req, "numerator", MESH_ATTR_I64)->as.i64;
            uint64_t mag = x < 0 ? (uint64_t)(-(x + 1)) + 1 : (uint64_t)x,
                     den = mesh_native_attr(req, "denominator", MESH_ATTR_U64)->as.u64;
            setup_bits = u64_bits(mag) > u64_bits(den) ? u64_bits(mag) : u64_bits(den);
            if (!mesh_api_mul_size(setup_bits, degree, &extra))
                return MESH_RANGE;
        }
        if (!mesh_api_add_size(bits, extra, &bits))
            return MESH_RANGE;
        raw_bits = bits > setup_bits ? bits : setup_bits;
    }
    if (!sizes(n, sum || inner ? 0 : t, &words, &bytes) || !mesh_num_bound(domain, raw_bits, &w, &scratch) ||
        !mesh_api_mul_size(scratch, 8, &b->live_bytes) ||
        !mesh_api_add_size(b->live_bytes, bytes, &b->live_bytes) ||
        !mesh_api_add_size(b->live_bytes, 4096, &b->live_bytes))
        return MESH_RANGE;
    /* A sparse merge can scan either full input and compare every word
     * of the support. Only matching supports contribute arithmetic. */
    if (inner) {
        size_t steps, per_step, axes_work;
        if (!mesh_api_add_size(t, other_terms, &steps) || !mesh_api_mul_size(words, 4, &per_step) ||
            !mesh_api_add_size(per_step, 8, &per_step) || !mesh_api_mul_size(steps, per_step, &steps) ||
            !mesh_api_mul_size(n, sizeof(uint64_t), &axes_work) || !mesh_api_mul_size(matches, 4, &ops) ||
            !mesh_api_add_size(ops, 4, &ops) || !mesh_api_mul_size(ops, w, &b->work) ||
            !mesh_api_add_size(b->work, steps, &b->work) ||
            !mesh_api_add_size(b->work, axes_work, &b->work) || !mesh_api_add_size(b->work, 1024, &b->work))
            return MESH_RANGE;
    } else {
        const size_t pow_steps = 2 * u64_bits(sum ? n : degree) + 3;
        size_t scan;
        if (sum) {
            ops = domain == MESH_DOMAIN_INTERVAL ? pow_steps + 4 : 3;
        } else if (!mesh_api_mul_size(t, noise ? pow_steps + 1 : 2, &ops) ||
                   !mesh_api_add_size(ops, 4, &ops)) {
            return MESH_RANGE;
        }
        if (!mesh_api_mul_size(sum ? 1 : t, words, &scan) || !mesh_api_mul_size(scan, 640, &scan) ||
            !mesh_api_mul_size(ops, w, &b->work) || !mesh_api_add_size(b->work, scan, &b->work) ||
            !mesh_api_add_size(b->work, bytes, &b->work) || !mesh_api_add_size(b->work, 4096, &b->work))
            return MESH_RANGE;
    }
    if (sum || inner)
        *out = mesh_api_metadata(mesh_num_kind(in[0]->info.domain), 0, 0, 0);
    else {
        *out = mesh_api_metadata(MESH_KIND_WALSH, bytes, n, n);
        out->layout[MESH_SYMBOLIC_AXES] = n;
        out->layout[MESH_SYMBOLIC_TERMS] = t;
        out->layout[MESH_SYMBOLIC_CANDIDATES] = in[0]->layout[MESH_SYMBOLIC_CANDIDATES];
        out->layout[MESH_SYMBOLIC_DEGREE] = in[0]->layout[MESH_SYMBOLIC_DEGREE];
        out->info.terms_upper = t;
    }
    out->info.domain = in[0]->info.domain;
    out->info.guarantee = in[0]->info.guarantee;
    out->info.coefficient_bits_upper = bits;
    if (!sum && !inner)
        return symbolic_bound(out, b);
    return MESH_OK;
}

MeshApiStatus mesh_symbolic_integral_bound(MeshContext *meter, bool planning,
                                             const MeshMetadata *const *in, const MeshRequest *req,
                                             MeshMetadata *out, MeshApiBound *b)
{
    const char *keys[] = {"lower_numerators", "lower_denominators", "upper_numerators", "upper_denominators"};
    size_t n = in[0]->layout[MESH_SYMBOLIC_AXES], t = in[0]->layout[MESH_SYMBOLIC_TERMS], bits, w, scratch,
           ops;
    if (in[0]->info.domain != MESH_DOMAIN_Q && in[0]->info.domain != MESH_DOMAIN_Z)
        return MESH_UNSUPPORTED;
    if (req->attr_count != 4)
        return MESH_INVALID;
    for (size_t i = 0; i < 4; i++) {
        const MeshAttr *x = mesh_native_attr(req, keys[i], MESH_ATTR_U64_LIST);
        if (!x || x->as.u64_list.length != n || (n && !x->as.u64_list.data))
            return MESH_INVALID;
    }
    bits = 1;
    for (size_t k = 0; k < 4; k++) {
        const MeshAttr *x = mesh_native_attr(req, keys[k], MESH_ATTR_U64_LIST);
        for (size_t j = 0; j < n; j++) {
            size_t z;
            if (meter) {
                /* List visit, load, and maximum comparison. Charge each
                 * bit-length iteration before its increment and shift. */
                MeshApiStatus status = mesh_api_charge(meter, 3);
                if (status != MESH_OK)
                    return status;
                uint64_t word = x->as.u64_list.data[j];
                if (!planning && (k == 1 || k == 3) && !word)
                    return MESH_INVALID;
                z = 0;
                do {
                    status = mesh_api_charge(meter, 3);
                    if (status != MESH_OK)
                        return status;
                    ++z;
                    word >>= 1;
                } while (word);
            } else {
                z = u64_bits(x->as.u64_list.data[j]);
            }
            if (z > bits)
                bits = z;
        }
    }
    const size_t endpoint = bits;
    if (!mesh_api_mul_size(bits, 8, &bits) ||
        !mesh_api_add_size(bits, in[0]->info.coefficient_bits_upper, &bits) ||
        !mesh_api_add_size(n, 1, &ops) || !mesh_api_mul_size(bits, ops, &bits) ||
        !mesh_api_add_size(t, 1, &ops) || !mesh_api_mul_size(bits, ops, &bits) ||
        !mesh_num_bound(MESH_DOMAIN_Q, bits, &w, &scratch))
        return MESH_RANGE;
    if (meter) {
        /* Both possible axis factors have denominator dividing 2*l^2*u^2,
         * where l and u are endpoint denominators. Lift to that denominator
         * before bounding a sum. Each lifted numerator uses at most 4b+2
         * bits. Charge for unreduced cross products at twice that width. */
        const size_t coeff = in[0]->info.coefficient_bits_upper;
        size_t common, lifted, raw, transient;
        if (!mesh_api_mul_size(t, coeff, &common))
            return MESH_RANGE;
        if (in[0]->info.domain == MESH_DOMAIN_Z)
            common = 0;
        else if (in[0]->factor_table_bits_upper && in[0]->factor_table_bits_upper < common)
            common = in[0]->factor_table_bits_upper;
        if (!mesh_api_mul_size(n, 4 * endpoint + 2, &lifted) ||
            !mesh_api_add_size(lifted, common, &lifted) ||
            !mesh_api_add_size(lifted, coeff, &lifted) ||
            !mesh_api_add_size(lifted, mesh_api_ceil_log2(t) + 2, &lifted) ||
            !mesh_api_mul_size(lifted, 2, &raw) || !mesh_api_add_size(raw, 1, &raw) ||
            !mesh_num_bound(MESH_DOMAIN_Q, raw, &w, &transient))
            return MESH_RANGE;
        if (scratch < transient)
            scratch = transient;
    }
    if (!mesh_api_add_size(n, 2, &ops) ||
        !mesh_api_add_size(t, 1, &t) || !mesh_api_mul_size(ops, t, &ops) ||
        !mesh_api_mul_size(ops, 24, &ops) || !mesh_api_add_size(ops, 4, &ops) ||
        !mesh_api_mul_size(ops, w, &b->work) || !mesh_api_mul_size(scratch, 16, &b->live_bytes) ||
        !mesh_api_add_size(b->live_bytes, 4096, &b->live_bytes))
        return MESH_RANGE;
    /* One planning reprobe and one execution probe may run within the
     * plan reservation. Each of four lists costs <= 3 + 3b per entry. */
    if (meter && planning) {
        size_t probes;
        if (!mesh_api_mul_size(n, 8 * (3 + 3 * endpoint), &probes) ||
            !mesh_api_add_size(b->work, probes, &b->work))
            return MESH_RANGE;
    }
    *out = mesh_api_metadata(MESH_KIND_NUM_Q, 0, 0, 0);
    out->info.coefficient_bits_upper = bits;
    return MESH_OK;
}

static MeshApiStatus probe_expectation(const MeshMetadata *const *in, const MeshRequest *req,
                                       MeshMetadata *out, MeshApiBound *b)
{
    const size_t n = in[0]->layout[MESH_SYMBOLIC_AXES], degree = in[0]->layout[MESH_SYMBOLIC_DEGREE];
    size_t t = in[0]->layout[MESH_SYMBOLIC_TERMS], bits, w, scratch, ops, scan;
    const MeshAttr *num = mesh_native_attr(req, "numerators", MESH_ATTR_U64_LIST),
                   *den = mesh_native_attr(req, "denominators", MESH_ATTR_U64_LIST);
    if (in[0]->info.domain != MESH_DOMAIN_Q && in[0]->info.domain != MESH_DOMAIN_Z)
        return MESH_UNSUPPORTED;
    if (req->attr_count != 2 || !num || !den || num->as.u64_list.length != n ||
        den->as.u64_list.length != n || (n && (!num->as.u64_list.data || !den->as.u64_list.data)))
        return MESH_INVALID;
    bits = 1;
    for (size_t j = 0; j < n; j++) {
        size_t x = u64_bits(num->as.u64_list.data[j]), y = u64_bits(den->as.u64_list.data[j]);
        if (x > bits)
            bits = x;
        if (y > bits)
            bits = y;
    }
    /* Numeric growth depends on the largest support, while reading the
     * Bernoulli lists and testing membership still costs work per axis. */
    if (!mesh_api_mul_size(bits, 4, &bits) || !mesh_api_mul_size(bits, degree, &bits) ||
        !mesh_api_add_size(in[0]->info.coefficient_bits_upper, bits, &bits) ||
        !mesh_api_add_size(t, 1, &ops) || !mesh_api_mul_size(bits, ops, &bits) ||
        !mesh_api_add_size(mesh_api_ceil_log2(t), 1, &scan) || !mesh_api_add_size(bits, scan, &bits) ||
        !mesh_num_bound(MESH_DOMAIN_Q, bits, &w, &scratch) || !mesh_api_add_size(degree, 2, &ops) ||
        !mesh_api_mul_size(ops, t, &ops) || !mesh_api_mul_size(ops, 5, &ops) ||
        !mesh_api_add_size(ops, 4, &ops) || !mesh_api_mul_size(ops, w, &b->work) ||
        !mesh_api_add_size(t, 2, &scan) || !mesh_api_mul_size(scan, n, &scan) ||
        !mesh_api_add_size(b->work, scan, &b->work) || !mesh_api_mul_size(scratch, 8, &b->live_bytes) ||
        !mesh_api_add_size(b->live_bytes, 4096, &b->live_bytes))
        return MESH_RANGE;
    *out = mesh_api_metadata(MESH_KIND_NUM_Q, 0, 0, 0);
    out->info.coefficient_bits_upper = bits;
    return MESH_OK;
}

static MeshApiStatus probe_polynomial(const MeshBuiltinRoute *r, const MeshMetadata *const *in,
                                      const MeshRequest *req, MeshMetadata *out, MeshApiBound *b,
                                      const MeshMetadata *rhs)
{
    size_t n = in[0]->layout[MESH_SYMBOLIC_AXES], a = in[0]->layout[MESH_SYMBOLIC_TERMS], cap = a, words,
           bytes, bits = in[0]->info.coefficient_bits_upper, product_bits = 0, denominator_bits = 0, ops, w,
           scratch;
    const MeshDomain domain = in[0]->info.domain;
    bool partial = !strcmp(r->operation_id, "calculus.partial"),
         mult = !strcmp(r->operation_id, "function.multiply");
    if (partial) {
        const MeshAttr *x = mesh_native_attr(req, "axis", MESH_ATTR_U64);
        if (req->attr_count != 1 || !x)
            return MESH_INVALID;
    } else if (req->attr_count || !rhs || rhs->info.domain != domain || rhs->layout[MESH_SYMBOLIC_AXES] != n)
        return MESH_INVALID;
    if (!partial) {
        const size_t right_terms = rhs->layout[MESH_SYMBOLIC_TERMS],
                     right_bits = rhs->info.coefficient_bits_upper;
        if (mult ? !mesh_api_mul_size(a, right_terms, &cap) : !mesh_api_add_size(a, right_terms, &cap))
            return MESH_RANGE;
        if (!mesh_api_add_size(bits, right_bits, &product_bits))
            return MESH_RANGE;
        if (mult && domain == MESH_DOMAIN_Q) {
            /* Each pair uses one denominator from each operand. The
             * product of their common denominators serves all merges. */
            size_t left = 0, right = 0, log;
            if (cap && (!symbolic_denominator_log(in[0], &left) || !symbolic_denominator_log(rhs, &right)))
                return MESH_RANGE;
            if (!mesh_api_add_size(left, right, &log) || !mesh_api_add_size(log, 1, &denominator_bits) ||
                !mesh_api_add_size(log, cap ? product_bits : 0, &bits))
                return MESH_RANGE;
        } else {
            bits = mult && !cap ? 0 : product_bits;
        }
        if (!mesh_api_add_size(bits, mult ? mesh_api_ceil_log2(cap) + 1 : 1, &bits))
            return MESH_RANGE;
    }
    if (domain == MESH_DOMAIN_INTERVAL)
        bits = 64;
    else if (domain == MESH_DOMAIN_GF2)
        bits = 1;
    if (!sizes(n, cap, &words, &bytes))
        return MESH_RANGE;
    if (mult) {
        size_t raw_bits = bits;
        /* Fraction addition cross-multiplies by one product's
         * denominator before reducing. Reserve for that raw width. */
        if (domain == MESH_DOMAIN_Q && cap &&
            (!mesh_api_add_size(raw_bits, product_bits, &raw_bits) ||
             !mesh_api_add_size(raw_bits, 1, &raw_bits)))
            return MESH_RANGE;
        if (!symbolic_product_bound(domain, n, words, a, cap, bytes, raw_bits, b))
            return MESH_RANGE;
    } else if (!mesh_num_bound(domain, bits, &w, &scratch) || !mesh_api_add_size(cap, 1, &ops) ||
               !mesh_api_mul_size(ops, ops, &ops) || !mesh_api_mul_size(ops, words + 2, &ops) ||
               !mesh_api_mul_size(ops, w, &b->work) || !mesh_api_add_size(scratch, bytes, &b->live_bytes) ||
               !mesh_api_add_size(b->live_bytes, 4096, &b->live_bytes)) {
        return MESH_RANGE;
    }
    /* Non-product transforms copy one packed support beside the output. */
    size_t mask;
    if (!mult && (!mesh_api_mul_size(words, sizeof(uint64_t), &mask) ||
                  !mesh_api_add_size(b->live_bytes, mask, &b->live_bytes)))
        return MESH_RANGE;
    *out = mesh_api_metadata(r->output, bytes, n, n);
    out->layout[MESH_SYMBOLIC_AXES] = n;
    out->layout[MESH_SYMBOLIC_TERMS] = cap;
    const size_t left_candidates = in[0]->layout[MESH_SYMBOLIC_CANDIDATES];
    const size_t right_candidates = partial ? 0 : rhs->layout[MESH_SYMBOLIC_CANDIDATES];
    out->layout[MESH_SYMBOLIC_CANDIDATES] = mult ? expansion_multiply(left_candidates, right_candidates)
                                                 : expansion_add(left_candidates, right_candidates);
    out->layout[MESH_SYMBOLIC_DEGREE] = n;
    out->info.domain = in[0]->info.domain;
    out->info.guarantee = in[0]->info.guarantee;
    out->info.terms_upper = cap;
    out->info.coefficient_bits_upper = bits;
    out->factor_table_bits_upper = denominator_bits;
    return symbolic_bound(out, b);
}

static MeshApiStatus probe_evaluation(const MeshMetadata *const *in, const MeshRequest *req,
                                      MeshMetadata *out, MeshApiBound *b)
{
    size_t n = in[0]->layout[MESH_SYMBOLIC_AXES], t = in[0]->layout[MESH_SYMBOLIC_TERMS],
           bits = in[0]->info.coefficient_bits_upper, w, scratch, ops, growth, pending_denominator = 0;
    const MeshAttr *point = mesh_native_attr(req, "indices", MESH_ATTR_U64_LIST);
    if (req->attr_count != 1 || !point || point->as.u64_list.length != n || (n && !point->as.u64_list.data))
        return MESH_INVALID;
    if (in[0]->info.domain == MESH_DOMAIN_INTERVAL) {
        bits = 64;
    } else if (in[0]->info.domain == MESH_DOMAIN_GF2) {
        bits = 1;
    } else if (in[0]->info.domain == MESH_DOMAIN_Q) {
        const size_t common = in[0]->factor_table_bits_upper;
        if (common) {
            pending_denominator = bits < common ? bits : common;
            if (!mesh_api_add_size(bits, common, &bits) ||
                !mesh_api_add_size(bits, mesh_api_ceil_log2(t), &bits))
                return MESH_RANGE;
        } else if (!mesh_api_add_size(t, 1, &growth) || !mesh_api_add_size(bits, 1, &bits) ||
                   !mesh_api_mul_size(bits, growth, &bits)) {
            return MESH_RANGE;
        }
    } else if (!mesh_api_add_size(bits, 64, &bits))
        return MESH_RANGE;
    /* Axis checks and support tests are word operations. Each term that
     * survives adds one coefficient, with a copy or parity negation. */
    size_t scan, raw_bits = bits;
    if ((pending_denominator && (!mesh_api_add_size(raw_bits, pending_denominator, &raw_bits) ||
                                 !mesh_api_add_size(raw_bits, 1, &raw_bits))) ||
        !mesh_num_bound(in[0]->info.domain, raw_bits, &w, &scratch) || !mesh_api_add_size(t, 1, &scan) ||
        !mesh_api_mul_size(scan, n, &scan) || !mesh_api_mul_size(scan, 16, &scan) ||
        !mesh_api_mul_size(t, 3, &ops) || !mesh_api_add_size(ops, 4, &ops) ||
        !mesh_api_mul_size(ops, w, &b->work) || !mesh_api_add_size(b->work, scan, &b->work) ||
        !mesh_api_add_size(scratch, 4096, &b->live_bytes))
        return MESH_RANGE;
    *out = mesh_api_metadata(mesh_num_kind(in[0]->info.domain), 0, 0, 0);
    out->info.domain = in[0]->info.domain;
    out->info.guarantee = in[0]->info.guarantee;
    out->info.coefficient_bits_upper = bits;
    return MESH_OK;
}

MeshApiStatus mesh_symbolic_probe(const MeshBuiltinRoute *r, const MeshMetadata *const *in,
                                  const MeshRequest *req, MeshMetadata *out, MeshApiBound *b)
{
    const MeshMetadata *rhs = r->input_count == 2 ? in[1] : NULL;
    if (!strcmp(r->operation_id, "convert.cp"))
        return probe_cp(in, req, out, b);
    if (!strcmp(r->operation_id, "convert.walsh") || !strcmp(r->operation_id, "convert.polynomial_boolean"))
        return probe_basis_change(r, in, req, out, b);
    if (!strcmp(r->operation_id, "function.pullback"))
        return probe_pullback(in, req, out, b, rhs);
    if (r->inputs[0] == MESH_KIND_WALSH && strcmp(r->operation_id, "function.evaluate") &&
        strcmp(r->operation_id, "function.multiply"))
        return probe_walsh(r, in, req, out, b, rhs);
    if (!strcmp(r->operation_id, "calculus.box_integral"))
        return mesh_symbolic_integral_bound(NULL, true, in, req, out, b);
    if (!strcmp(r->operation_id, "distribution.expectation"))
        return probe_expectation(in, req, out, b);
    if (strcmp(r->operation_id, "function.evaluate"))
        return probe_polynomial(r, in, req, out, b, rhs);
    return probe_evaluation(in, req, out, b);
}

int mesh_symbolic_mask_compare(const uint64_t *a, const uint64_t *b, size_t words)
{
    for (size_t i = 0; i < words; i++)
        if (a[i] != b[i])
            return a[i] < b[i] ? -1 : 1;
    return 0;
}

/* Insertion merges equal supports and deletes exact zero coefficients. */
MeshApiStatus mesh_symbolic_insert(MeshContext *ctx, Symbolic *p, const uint64_t *m, const MeshNum *c)
{
    size_t at = 0;
    while (at < p->terms &&
           mesh_symbolic_mask_compare(mesh_symbolic_masks(p) + at * p->words, m, p->words) < 0)
        at++;
    if (at < p->terms && !mesh_symbolic_mask_compare(mesh_symbolic_masks(p) + at * p->words, m, p->words)) {
        MeshNum z = {0};
        MeshApiStatus s = mesh_num_add(ctx, p->domain, &mesh_symbolic_coeff(p)[at], c, &z);
        if (s != MESH_OK)
            return s;
        mesh_num_clear(ctx, &mesh_symbolic_coeff(p)[at]);
        mesh_symbolic_coeff(p)[at] = z;
        if (mesh_num_is_zero(p->domain, &mesh_symbolic_coeff(p)[at])) {
            mesh_num_clear(ctx, &mesh_symbolic_coeff(p)[at]);
            memmove(mesh_symbolic_coeff(p) + at, mesh_symbolic_coeff(p) + at + 1,
                    (p->terms - at - 1) * sizeof(MeshNum));
            if (p->words)
                memmove(mesh_symbolic_masks(p) + at * p->words, mesh_symbolic_masks(p) + (at + 1) * p->words,
                        (p->terms - at - 1) * p->words * sizeof(uint64_t));
            p->terms--;
            memset(mesh_symbolic_coeff(p) + p->terms, 0, sizeof(MeshNum));
        }
        return MESH_OK;
    }
    if (p->terms == p->capacity)
        return MESH_INTERNAL;
    memmove(mesh_symbolic_coeff(p) + at + 1, mesh_symbolic_coeff(p) + at, (p->terms - at) * sizeof(MeshNum));
    memset(mesh_symbolic_coeff(p) + at, 0, sizeof(MeshNum));
    if (p->words) {
        memmove(mesh_symbolic_masks(p) + (at + 1) * p->words, mesh_symbolic_masks(p) + at * p->words,
                (p->terms - at) * p->words * sizeof(uint64_t));
        memcpy(mesh_symbolic_masks(p) + at * p->words, m, p->words * sizeof(uint64_t));
    }
    p->terms++;
    return mesh_num_copy(ctx, c, &mesh_symbolic_coeff(p)[at]);
}

static MeshApiStatus symbolic_run(MeshContext *ctx, const MeshBuiltinRoute *r, const MeshValue *const *in,
                                  const MeshRequest *req, MeshValue **out)
{
    if (!strcmp(r->operation_id, "convert.cp"))
        return mesh_symbolic_run_cp(ctx, r, in, req, out);
    if (!strcmp(r->operation_id, "convert.walsh") || !strcmp(r->operation_id, "convert.polynomial_boolean"))
        return mesh_symbolic_run_convert(ctx, r, in, req, out);
    if (!strcmp(r->operation_id, "function.pullback"))
        return mesh_symbolic_run_pullback(ctx, r, in, req, out);
    if (r->inputs[0] == MESH_KIND_WALSH && strcmp(r->operation_id, "function.evaluate") &&
        strcmp(r->operation_id, "function.multiply"))
        return mesh_symbolic_run_walsh(ctx, r, in, req, out);
    if (!strcmp(r->operation_id, "distribution.expectation"))
        return mesh_symbolic_run_expectation(ctx, r, in, req, out);
    if (!strcmp(r->operation_id, "calculus.box_integral"))
        return mesh_symbolic_run_integral(ctx, r, in, req, out);
    if (strcmp(r->operation_id, "function.evaluate"))
        return mesh_symbolic_run_poly(ctx, r, in, req, out);
    const MeshMetadata *im[2] = {&in[0]->meta, NULL};
    MeshMetadata meta;
    MeshApiBound b;
    MeshApiStatus s = mesh_symbolic_probe(r, im, req, &meta, &b);
    if (s != MESH_OK)
        return s;
    Symbolic *p = in[0]->data.native.payload;
    const MeshAttr *point = mesh_native_attr(req, "indices", MESH_ATTR_U64_LIST);
    for (size_t j = 0; j < p->n; j++)
        if (point->as.u64_list.data[j] > 1)
            return MESH_INVALID;
    s = mesh_api_admit(ctx, b.work, b.live_bytes);
    if (s != MESH_OK)
        return s;
    s = mesh_api_begin_kernel(ctx, b.work);
    if (s != MESH_OK)
        return s;
    MeshNum total = {0}, tmp = {0}, term = {0};
    s = mesh_num_i64(ctx, p->domain, 0, &total);
    if (s != MESH_OK)
        goto done;
    for (size_t i = 0; i < p->terms; i++) {
        bool active = true, parity = false;
        for (size_t j = 0; j < p->n; j++)
            if ((mesh_symbolic_masks(p)[i * p->words + j / 64] >> (j % 64)) & 1u) {
                if (in[0]->meta.kind == MESH_KIND_POLY_BOOL && !point->as.u64_list.data[j]) {
                    active = false;
                    break;
                }
                parity ^= point->as.u64_list.data[j] != 0;
            }
        if (!active)
            continue;
        if (in[0]->meta.kind == MESH_KIND_WALSH && parity) {
            s = mesh_num_neg(ctx, p->domain, &mesh_symbolic_coeff(p)[i], &term);
            if (s != MESH_OK)
                goto done;
        } else {
            s = mesh_num_copy(ctx, &mesh_symbolic_coeff(p)[i], &term);
            if (s != MESH_OK)
                goto done;
        }
        s = mesh_num_add(ctx, p->domain, &total, &term, &tmp);
        mesh_num_clear(ctx, &term);
        if (s != MESH_OK)
            goto done;
        mesh_num_clear(ctx, &total);
        total = tmp;
        memset(&tmp, 0, sizeof tmp);
    }
    s = mesh_native_number(ctx, p->domain, &total, out);
done:
    mesh_num_clear(ctx, &total);
    mesh_num_clear(ctx, &term);
    mesh_num_clear(ctx, &tmp);
    mesh_api_end_kernel(ctx);
    return s;
}

static MeshApiStatus symbolic_probe_v2(MeshContext *ctx, const MeshBuiltinRoute *r,
                                       const MeshMetadata *const *in, const MeshRequest *req,
                                       MeshMetadata *out, MeshApiBound *bound)
{
    if (!strcmp(r->operation_id, "calculus.box_integral"))
        return mesh_symbolic_integral_bound(ctx, true, in, req, out, bound);
    return mesh_symbolic_probe(r, in, req, out, bound);
}

const MeshNativeModule mesh_symbolic_module = {routes,
                                               sizeof routes / sizeof routes[0],
                                               import_symbolic,
                                               mesh_symbolic_probe,
                                               symbolic_run,
                                               symbolic_axis,
                                               NULL,
                                               symbolic_destroy, symbolic_probe_v2};
