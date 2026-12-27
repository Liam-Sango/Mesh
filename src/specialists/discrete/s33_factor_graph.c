/* S33 — bounded width factor graphs. */
/* Multiply scoped factor tables and eliminate selected axes in the supplied order. Use at most 63
 * axes. Intermediate tables must fit max_terms. Signed observable input requires one factor
 * whose scope fits a weight factor for expectation. */
/* Each eliminated bucket enumerates the product of its axis arities. Each visit scans factor
 * slots. Witnesses also retain choices for traceback. */

#include "api/native.h"
#include "core/numeric.h"
#include <mesh/formats/structured_discrete.h>
#include <string.h>

enum { MESH_FACTOR_AXES = 0, MESH_FACTOR_COUNT = 1, MESH_FACTOR_MAX_CELLS = 2, MESH_FACTOR_STEPS = 3 };

typedef struct {
    uint64_t id;
    size_t arity;
} Axis;
typedef struct {
    uint64_t scope;
    size_t size, start;
} Factor;
typedef struct {
    size_t n, f, k, total, max_cells, final_cells;
    MeshDomain domain;
    bool observable;
} Graph;
static Axis *ax(Graph *g)
{
    return (Axis *)(g + 1);
}
static size_t *order(Graph *g)
{
    return (size_t *)(ax(g) + g->n);
}
static Factor *factors(Graph *g)
{
    return (Factor *)(void *)(order(g) + g->k);
}
static MeshNum *entries(Graph *g)
{
    return (MeshNum *)(void *)(factors(g) + g->f);
}
static bool szadd(size_t a, size_t b, size_t *out)
{
    return mesh_api_add_size(a, b, out);
}
static bool szmul(size_t a, size_t b, size_t *out)
{
    return mesh_api_mul_size(a, b, out);
}
static bool payload_size(size_t n, size_t k, size_t f, size_t t, size_t *z)
{
    size_t a, b;
    return szmul(n, sizeof(Axis), &a) && szmul(k, sizeof(size_t), &b) && szadd(a, b, &a) &&
           szmul(f, sizeof(Factor), &b) && szadd(a, b, &a) && szmul(t, sizeof(MeshNum), &b) &&
           szadd(a, b, &a) && szadd(a, sizeof(Graph), z);
}
static bool scope_size(uint64_t mask, const size_t *arity, size_t n, size_t *out)
{
    size_t z = 1;
    for (size_t i = 0; i < n; i++)
        if (mask & (UINT64_C(1) << i))
            if (!szmul(z, arity[i], &z))
                return false;
    *out = z;
    return true;
}
static bool allowed(MeshDomain d)
{
    return d == MESH_DOMAIN_NAT || d == MESH_DOMAIN_BOOL || d == MESH_DOMAIN_Q || d == MESH_DOMAIN_MINPLUS ||
           d == MESH_DOMAIN_INTERVAL;
}
static size_t bitlen(uint32_t x)
{
    size_t n = 0;
    while (x) {
        x >>= 1;
        n++;
    }
    return n;
}
static MeshApiStatus import_graph(MeshContext *c, const char *id, const void *arg, size_t size,
                                  MeshValue **out)
{
    bool observable = !strcmp(id, "factor.graph@1/observable-input");
    if (!observable && strcmp(id, "factor.graph@1"))
        return MESH_UNSUPPORTED;
    if (!arg || size != sizeof(MeshFactorGraphInput))
        return MESH_INVALID;
    const MeshFactorGraphInput *x = arg;
    size_t n = x->axis_count, f = x->factor_count, k = x->elimination_count, total = 0,
           bits = x->domain == MESH_DOMAIN_INTERVAL ? 64 : 1, bytes, work, live;
    if (n > 63 || k > n || (n && (!x->axis_ids || !x->arities)) || (k && !x->elimination_order) ||
        (f && !x->factors))
        return MESH_INVALID;
    if (!allowed(x->domain) ||
        (observable && (f != 1 || (x->domain != MESH_DOMAIN_Q && x->domain != MESH_DOMAIN_INTERVAL))))
        return MESH_UNSUPPORTED;
    if (n > c->config.budget.max_terms || f > c->config.budget.max_terms)
        return MESH_BUDGET;
    MeshApiStatus s = mesh_api_charge(c, n * (n + 8) + 8 * k + 16);
    if (s != MESH_OK)
        return s;
    uint64_t seen = 0, valid = n ? (UINT64_C(1) << n) - 1 : 0;
    size_t arity[63];
    for (size_t i = 0; i < n; i++) {
        if (!x->arities[i])
            return MESH_INVALID;
        arity[i] = x->arities[i];
        for (size_t j = 0; j < i; j++)
            if (x->axis_ids[j] == x->axis_ids[i])
                return MESH_INVALID;
    }
    for (size_t i = 0; i < k; i++) {
        size_t z = x->elimination_order[i];
        if (z >= n || (seen & (UINT64_C(1) << z)))
            return MESH_INVALID;
        seen |= UINT64_C(1) << z;
    }
    for (size_t i = 0; i < f; i++) {
        const MeshFactorInput *p = &x->factors[i];
        size_t z, validation;
        s = mesh_api_charge(c, 4 * n + 16);
        if (s != MESH_OK)
            return s;
        if ((p->scope & ~valid) || !scope_size(p->scope, arity, n, &z) || z != p->entry_count || !p->entries)
            return MESH_INVALID;
        if (z > c->config.budget.max_terms || !szadd(total, z, &total) || total > c->config.budget.max_terms)
            return MESH_BUDGET;
        if (!szmul(z, 96, &validation))
            return MESH_RANGE;
        s = mesh_api_charge(c, validation);
        if (s != MESH_OK)
            return s;
        for (size_t j = 0; j < z; j++) {
            const MeshNumberInput *v = &p->entries[j];
            const MeshIntegerInput *ins[2] = {&v->numerator, &v->denominator};
            if (!observable && (x->domain == MESH_DOMAIN_Q || x->domain == MESH_DOMAIN_NAT)) {
                if (v->numerator.sign < 0)
                    return MESH_INVALID;
            }
            if (!observable && x->domain == MESH_DOMAIN_INTERVAL && v->interval.lower < 0)
                return MESH_INVALID;
            if (x->domain != MESH_DOMAIN_INTERVAL)
                for (size_t t = 0; t < 2; t++) {
                    size_t count = ins[t]->limb_count;
                    if (count && !ins[t]->limbs)
                        return MESH_INVALID;
                    if (count > SIZE_MAX / 32)
                        return MESH_RANGE;
                    if (count) {
                        size_t width = (count - 1) * 32 + bitlen(ins[t]->limbs[count - 1]);
                        if (width > bits)
                            bits = width;
                    }
                }
        }
    }
    if (total > c->config.budget.max_terms)
        return MESH_BUDGET;
    /* Symbolic fill simulation: unary identity factors represent isolated axes.
     */
    size_t slots;
    if (!szadd(f, n, &slots) || !szadd(slots, k, &slots) || !szadd(slots, 1, &slots) ||
        !szmul(slots, slots, &work) || !szmul(work, n + 1, &work) || !szmul(work, 32, &work) ||
        !szadd(work, 4096, &work) || !payload_size(n, k, f, total, &bytes) ||
        !szmul(slots, sizeof(uint64_t), &live) || !szadd(live, bytes, &live) || !szadd(live, 8192, &live))
        return MESH_RANGE;
    size_t nw, ns, heap, table_bits = 0;
    if ((x->domain == MESH_DOMAIN_Q && !szmul(bits, total, &table_bits)) ||
        !mesh_num_bound(x->domain, bits, &nw, &ns) || !mesh_num_heap_bound(x->domain, bits, total, &heap) ||
        !szadd(live, heap, &live) || !szadd(live, ns, &live) || !szmul(total, nw, &nw) ||
        !szadd(work, nw, &work))
        return MESH_RANGE;
    s = mesh_api_admit(c, work, live);
    if (s != MESH_OK)
        return s;
    s = mesh_api_begin_kernel(c, work);
    if (s != MESH_OK)
        return s;
    size_t sb = slots * sizeof(uint64_t);
    void *mem = NULL;
    s = mesh_api_alloc(c, sb, &mem);
    if (s != MESH_OK)
        goto done;
    uint64_t *sc = mem;
    size_t used = 0, maxcells = 1, finalcells = 1;
    for (size_t i = 0; i < f; i++)
        sc[used++] = x->factors[i].scope;
    for (size_t i = 0; i < n; i++)
        sc[used++] = UINT64_C(1) << i;
    for (size_t i = 0; i < k; i++) {
        uint64_t bit = UINT64_C(1) << x->elimination_order[i], union_scope = 0;
        for (size_t j = 0; j < used; j++)
            if (sc[j] & bit) {
                union_scope |= sc[j];
                sc[j] = 0;
            }
        size_t cells;
        if (!scope_size(union_scope, arity, n, &cells)) {
            s = MESH_RANGE;
            break;
        }
        if (cells > c->config.budget.max_terms) {
            s = MESH_BUDGET;
            break;
        }
        if (cells > maxcells)
            maxcells = cells;
        sc[used++] = union_scope & ~bit;
    }
    if (s == MESH_OK) {
        uint64_t u = 0;
        for (size_t j = 0; j < used; j++)
            u |= sc[j];
        if (!scope_size(u, arity, n, &finalcells))
            finalcells = SIZE_MAX;
    }
    mesh_api_free(c, mem, sb);
    if (s != MESH_OK)
        goto done;
    MeshMetadata m = mesh_api_metadata(MESH_KIND_FACTOR_GRAPH, bytes, n, total);
    m.layout[MESH_FACTOR_AXES] = n;
    m.layout[MESH_FACTOR_COUNT] = f;
    m.layout[MESH_FACTOR_MAX_CELLS] = maxcells;
    m.layout[MESH_FACTOR_STEPS] = k;
    m.exponent_upper = observable ? 1 : 0;
    m.axis_count_high = finalcells;
    m.info.domain = x->domain;
    m.info.coefficient_bits_upper = bits;
    m.factor_table_bits_upper = table_bits;
    m.info.guarantee = x->domain == MESH_DOMAIN_INTERVAL ? MESH_PRECISION_ENCLOSED : MESH_PRECISION_EXACT;
    s = mesh_native_new(c, &m, bytes, out);
    if (s != MESH_OK)
        goto done;
    Graph *g = (*out)->data.native.payload;
    g->n = n;
    g->f = f;
    g->k = k;
    g->total = total;
    g->max_cells = maxcells;
    g->final_cells = finalcells;
    g->domain = x->domain;
    g->observable = observable;
    for (size_t i = 0; i < n; i++)
        ax(g)[i] = (Axis){x->axis_ids[i], x->arities[i]};
    if (k)
        memcpy(order(g), x->elimination_order, k * sizeof(size_t));
    size_t pos = 0;
    for (size_t i = 0; i < f && s == MESH_OK; i++) {
        factors(g)[i] = (Factor){x->factors[i].scope, x->factors[i].entry_count, pos};
        for (size_t j = 0; j < x->factors[i].entry_count; j++, pos++) {
            s = mesh_num_import(c, x->domain, &x->factors[i].entries[j], &entries(g)[pos]);
            if (s != MESH_OK)
                break;
            size_t h = mesh_num_heap_bytes(&entries(g)[pos]);
            (*out)->meta.info.stored_bytes += h;
            (*out)->meta.retained_bytes += h;
        }
    }
    if (s != MESH_OK) {
        mesh_value_release(*out);
        *out = NULL;
    }
done:
    mesh_api_end_kernel(c);
    return s;
}
typedef struct {
    uint64_t scope;
    size_t size;
    MeshNum *data;
    bool active, owned, unit;
} WorkFactor;
static size_t index_for(uint64_t scope, const size_t *arity, const size_t *coord, size_t n)
{
    size_t z = 0;
    for (size_t i = 0; i < n; i++)
        if (scope & (UINT64_C(1) << i))
            z = z * arity[i] + coord[i];
    return z;
}
static void decode(size_t index, uint64_t scope, const size_t *arity, size_t n, size_t *coord)
{
    for (size_t i = n; i > 0; i--)
        if (scope & (UINT64_C(1) << (i - 1))) {
            coord[i - 1] = index % arity[i - 1];
            index /= arity[i - 1];
        }
}

/* Elimination multiplies disjoint buckets of original factors. Each expanded
 * term chooses one entry per factor. A common denominator uses at most one
 * denominator per rational table entry, and each lifted term replaces only
 * the chosen entries with their numerators. Each eliminated axis has arity
 * at most the largest bucket table. */
static bool reduction_bits(size_t term_bits, size_t eliminated, size_t max_cells, size_t *bits)
{
    size_t width = 0, assignments;
    for (size_t n = max_cells ? max_cells - 1 : 0; n; n >>= 1)
        ++width;
    return szmul(eliminated, width, &assignments) && szadd(term_bits, assignments, bits);
}

static MeshApiStatus factor_graph_probe(const MeshBuiltinRoute *r, const MeshMetadata *const *in,
                                        const MeshRequest *req, MeshMetadata *out, MeshApiBound *b)
{
    const bool reuse_mass = !strcmp(r->operation_id, MESH_UNIT_MASS_EXPECTATION);
    bool eval = !strcmp(r->operation_id, "function.evaluate"),
         normal = !strcmp(r->operation_id, "distribution.normalize"),
         expectation = reuse_mass || !strcmp(r->operation_id, "distribution.expectation");
    if (r->input_count != (expectation ? 2u : 1u))
        return MESH_INVALID;
    const MeshMetadata *observable = expectation ? in[1] : NULL;
    if (expectation && !observable)
        return MESH_INVALID;
    const MeshAttr *input = mesh_native_attr(req, "input", MESH_ATTR_U64_LIST);
    if (eval ? (req->attr_count != 1 || !input ||
                input->as.u64_list.length != in[0]->layout[MESH_FACTOR_AXES] ||
                (input->as.u64_list.length && !input->as.u64_list.data))
             : req->attr_count != 0)
        return MESH_INVALID;
    size_t n = in[0]->layout[MESH_FACTOR_AXES], f = in[0]->layout[MESH_FACTOR_COUNT],
           max = in[0]->layout[MESH_FACTOR_MAX_CELLS], k = in[0]->layout[MESH_FACTOR_STEPS],
           bits = in[0]->info.coefficient_bits_upper;
    MeshDomain d = in[0]->info.domain;
    if ((normal || expectation) && in[0]->exponent_upper)
        return MESH_UNSUPPORTED;
    if ((normal || expectation) && d != MESH_DOMAIN_Q && d != MESH_DOMAIN_INTERVAL)
        return MESH_UNSUPPORTED;
    if (reuse_mass && !mesh_api_certified_unit_mass(in[0]))
        return MESH_UNSUPPORTED;
    if (observable && (observable->layout[MESH_FACTOR_AXES] != n ||
                       observable->layout[MESH_FACTOR_COUNT] != 1 || observable->info.domain != d))
        return MESH_UNSUPPORTED;
    bool marginal = !strcmp(r->operation_id, "function.marginal"),
         witness = !strcmp(r->operation_id, "constraints.witness");
    if (marginal && in[0]->axis_count_high > max)
        max = (size_t)in[0]->axis_count_high;
    if (!marginal && !eval && k != n)
        return MESH_UNSUPPORTED;
    if (witness && d != MESH_DOMAIN_BOOL && d != MESH_DOMAIN_MINPLUS)
        return MESH_UNSUPPORTED;
    size_t factor, coeff, work, live, t, heap, scratch, nwork, bytes;
    if (expectation && !szadd(f, 1, &f))
        return MESH_RANGE;
    if (!szadd(f, n, &factor) || !szadd(factor, 2, &factor) || !szmul(factor, max, &coeff) ||
        !szadd(coeff, 16, &coeff))
        return MESH_RANGE;
    if (d == MESH_DOMAIN_BOOL)
        bits = 1;
    else if (d == MESH_DOMAIN_Q || d == MESH_DOMAIN_NAT) {
        size_t term_bits = in[0]->factor_table_bits_upper, mass_bits = 0;
        if ((d == MESH_DOMAIN_NAT && !szmul(bits, f, &term_bits)) ||
            (observable && ((!reuse_mass && !reduction_bits(term_bits, k, max, &mass_bits)) ||
                            !szadd(term_bits, observable->factor_table_bits_upper, &term_bits))) ||
            !reduction_bits(term_bits, eval ? 0 : k, max, &bits) || !szadd(bits, mass_bits, &bits))
            return MESH_RANGE;
        if (!bits)
            bits = 1; /* Semiring identity. */
    } else if (d == MESH_DOMAIN_MINPLUS) {
        /* Minimum selects a single candidate. Each finite candidate sums
         * at most one entry per original factor in its bucket. */
        size_t width = 0;
        for (size_t z = f ? f - 1 : 0; z; z >>= 1)
            ++width;
        if (!szmul(bits, f, &bits) || !szadd(bits, width, &bits))
            return MESH_RANGE;
        if (!bits)
            bits = 1;
    }
    if (!mesh_num_bound(d, bits, &nwork, &scratch) || !mesh_num_heap_bound(d, bits, coeff, &heap) ||
        !szmul(coeff, sizeof(MeshNum) + sizeof(size_t), &live) || !szadd(live, heap, &live) ||
        !szadd(live, scratch, &live) || !szadd(live, 65536, &live))
        return MESH_RANGE;
    /* A bucket visits at most max assignments. Each assignment scans the
     * factor slots and can multiply at most f + k nonidentity values.
     * Charge scalar initialization, the sum and witness comparison too. */
    size_t visits, scalar_ops, scan_ops, width;
    if (!szmul(eval ? 0 : k, max, &visits) || !szadd(visits, marginal ? max : 1, &visits) ||
        !szadd(f, k + 5, &scalar_ops) || !szmul(scalar_ops, 4, &scalar_ops) ||
        !szmul(scalar_ops, nwork, &scalar_ops) || !szadd(factor, k, &width) ||
        !szmul(width, n + 3, &scan_ops) || !szadd(scan_ops, scalar_ops, &work) ||
        !szmul(visits, work, &work) || !szadd(work, live, &work) || !szadd(work, 65536, &work))
        return MESH_RANGE;
    if (normal || expectation) {
        if (!szmul(work, reuse_mass ? 2 : 4, &work) || !szmul(live, 3, &live))
            return MESH_RANGE;
    }
    if (normal) {
        size_t resultbytes, count;
        if (!szadd(in[0]->info.terms_upper, 1, &count) || !payload_size(n, k, f + 1, count, &resultbytes))
            return MESH_RANGE;
        *out = mesh_api_metadata(MESH_KIND_FACTOR_GRAPH, resultbytes, n, count);
        if (!szadd(out->retained_bytes, heap, &out->retained_bytes) ||
            !szadd(out->info.stored_bytes, heap, &out->info.stored_bytes))
            return MESH_RANGE;
        out->layout[MESH_FACTOR_AXES] = n;
        out->layout[MESH_FACTOR_COUNT] = f + 1;
        out->layout[MESH_FACTOR_MAX_CELLS] = max;
        out->layout[MESH_FACTOR_STEPS] = k;
        out->axis_count_high = in[0]->axis_count_high;
        out->info.domain = d;
        out->info.guarantee = d == MESH_DOMAIN_INTERVAL ? MESH_PRECISION_ENCLOSED : MESH_PRECISION_EXACT;
        out->info.coefficient_bits_upper = bits;
        out->unit_mass = d == MESH_DOMAIN_Q;
        out->normalized_enclosure = d == MESH_DOMAIN_INTERVAL;
        if (d == MESH_DOMAIN_Q && !szadd(in[0]->factor_table_bits_upper, bits, &out->factor_table_bits_upper))
            return MESH_RANGE;
    } else if (witness) {
        if (!szmul(n, sizeof(uint64_t), &bytes))
            return MESH_RANGE;
        *out = mesh_api_metadata(MESH_KIND_U64_VECTOR, bytes, 0, 0);
        out->layout[MESH_VECTOR_LENGTH] = n;
    } else if (marginal) {
        if (!payload_size(n - k, 0, 1, max, &bytes) || !szadd(bytes, heap, &t))
            return MESH_RANGE;
        *out = mesh_api_metadata(MESH_KIND_FACTOR_GRAPH, bytes, n - k, max);
        if (!szadd(out->retained_bytes, heap, &out->retained_bytes) ||
            !szadd(out->info.stored_bytes, heap, &out->info.stored_bytes))
            return MESH_RANGE;
        out->layout[MESH_FACTOR_AXES] = n - k;
        out->layout[MESH_FACTOR_COUNT] = 1;
        out->layout[MESH_FACTOR_MAX_CELLS] = max;
        out->layout[MESH_FACTOR_STEPS] = 0;
        out->exponent_upper = in[0]->exponent_upper;
        out->info.domain = d;
        out->info.guarantee = d == MESH_DOMAIN_INTERVAL ? MESH_PRECISION_ENCLOSED : MESH_PRECISION_EXACT;
        out->info.coefficient_bits_upper = bits;
        if (d == MESH_DOMAIN_Q && !szmul(max, bits, &out->factor_table_bits_upper))
            return MESH_RANGE;
    } else
        *out = mesh_native_scalar_metadata(d, bits);
    b->work = work;
    b->live_bytes = live;
    return MESH_OK;
}
static MeshApiStatus create_number(MeshContext *c, MeshDomain d, bool identity, MeshNum *out)
{
    if (d == MESH_DOMAIN_MINPLUS && !identity) {
        out->positive_infinity = true;
        return MESH_OK;
    }
    return mesh_num_i64(c, d, d == MESH_DOMAIN_MINPLUS ? 0 : (identity ? 1 : 0), out);
}
static MeshApiStatus product(MeshContext *c, MeshDomain d, WorkFactor *fs, size_t used, uint64_t bucket,
                             const size_t *arity, const size_t *coord, size_t n, MeshNum *out)
{
    MeshApiStatus s = create_number(c, d, true, out);
    for (size_t i = 0; i < used && s == MESH_OK; i++)
        if (fs[i].active && (!bucket || (fs[i].scope & bucket)) && !fs[i].unit) {
            MeshNum next = {0};
            s = mesh_num_mul(c, d, out, &fs[i].data[index_for(fs[i].scope, arity, coord, n)], &next);
            mesh_num_clear(c, out);
            *out = next;
        }
    return s;
}
static void factor_graph_destroy(MeshValue *v)
{
    Graph *g = v->data.native.payload;
    for (size_t i = 0; i < g->total; i++)
        mesh_num_clear(v->context, &entries(g)[i]);
}

static MeshApiStatus factor_graph_axis(const MeshValue *value, const char *space, size_t i,
                                       MeshAxisGroup *out)
{
    Graph *g = value->data.native.payload;
    if (strcmp(space, "domain") || i >= g->n)
        return MESH_INVALID;
    const Axis a = ax(g)[i];
    *out = (MeshAxisGroup){a.id, 1, a.arity};
    return MESH_OK;
}

static MeshApiStatus bridge(MeshContext *, const MeshBuiltinRoute *, const MeshValue *const *,
                            const MeshApiBound *, MeshValue **);
/* Replace one bucket by a factor over its surviving axes. Register the
 * allocation before arithmetic so the caller owns it even on partial failure. */
static MeshApiStatus eliminate_bucket(MeshContext *c, Graph *g, WorkFactor *fs, size_t *count, size_t step,
                                      const size_t *arity, size_t *coord, uint64_t *step_scope,
                                      size_t *step_size, size_t *trace, bool witness)
{
    MeshApiStatus s = MESH_OK;
    size_t n = g->n, max = g->max_cells, used = *count;
    size_t variable = order(g)[step];
    uint64_t bit = UINT64_C(1) << variable, unions = 0;
    for (size_t j = 0; j < used; j++)
        if (fs[j].active && (fs[j].scope & bit))
            unions |= fs[j].scope;
    uint64_t remain = unions & ~bit;
    size_t cells = 0;
    (void)scope_size(remain, arity, n, &cells);
    step_scope[step] = remain;
    step_size[step] = cells;
    size_t bytes = cells * sizeof(MeshNum);
    void *p = NULL;
    s = mesh_api_alloc(c, bytes, &p);
    if (s != MESH_OK)
        return s;
    memset(p, 0, bytes);
    WorkFactor *res = &fs[used++];
    *count = used;
    *res = (WorkFactor){remain, cells, p, false, true, false};
    for (size_t ix = 0; ix < cells && s == MESH_OK; ix++) {
        decode(ix, remain, arity, n, coord);
        MeshNum sum = {0};
        s = create_number(c, g->domain, false, &sum);
        size_t best = 0;
        for (size_t value = 0; value < arity[variable] && s == MESH_OK; value++) {
            coord[variable] = value;
            MeshNum term = {0}, next = {0};
            s = product(c, g->domain, fs, used, bit, arity, coord, n, &term);
            if (s == MESH_OK && witness) {
                if (g->domain == MESH_DOMAIN_BOOL) {
                    if (mesh_num_is_zero(g->domain, &sum) && !mesh_num_is_zero(g->domain, &term))
                        best = value;
                } else {
                    int cmp;
                    s = mesh_num_compare(c, g->domain, &term, &sum, &cmp);
                    if (s == MESH_OK && cmp < 0)
                        best = value;
                }
            }
            if (s == MESH_OK)
                s = mesh_num_add(c, g->domain, &sum, &term, &next);
            mesh_num_clear(c, &sum);
            mesh_num_clear(c, &term);
            sum = next;
        }
        if (s == MESH_OK) {
            res->data[ix] = sum;
            if (witness)
                trace[step * max + ix] = best;
        } else
            mesh_num_clear(c, &sum);
    }
    for (size_t j = 0; j + 1 < used; j++)
        if (fs[j].active && (fs[j].scope & bit))
            fs[j].active = false;
    res->active = true;
    return s;
}

/* Walk the recorded choices backwards. Later axes must already be assigned
 * before indexing the surviving scope of an earlier elimination. */
static MeshApiStatus recover_witness(MeshContext *c, Graph *g, const size_t *arity, size_t *coord,
                                     const uint64_t *step_scope, const size_t *step_size, const size_t *trace,
                                     MeshValue **out)
{
    const size_t n = g->n, k = g->k, max = g->max_cells;
    MeshApiStatus s = MESH_OK;
    uint64_t w[63] = {0};
    for (size_t j = k; j > 0; j--) {
        size_t step = j - 1, ix = index_for((uint64_t)step_scope[step], arity, coord, n);
        if (ix >= step_size[step]) {
            s = MESH_INVALID;
            break;
        }
        size_t v = order(g)[step];
        coord[v] = trace[step * max + ix];
        w[v] = (uint64_t)coord[v];
    }
    if (s == MESH_OK)
        s = mesh_native_u64_vector(c, w, n, out);
    return s;
}

/* Materialize just the remaining scope. On failure release the partial
 * table, including numerical cells initialized before the failed product. */
static MeshApiStatus build_marginal(MeshContext *c, Graph *g, WorkFactor *fs, size_t used, uint64_t remaining,
                                    size_t cells, const size_t *arity, size_t *coord, size_t bits,
                                    MeshValue **out)
{
    const size_t n = g->n, k = g->k;
    MeshApiStatus s;
    size_t rn = n - k, bytes;
    if (!payload_size(rn, 0, 1, cells, &bytes)) {
        return MESH_RANGE;
    }
    MeshMetadata m = mesh_api_metadata(MESH_KIND_FACTOR_GRAPH, bytes, rn, cells);
    m.layout[MESH_FACTOR_AXES] = rn;
    m.layout[MESH_FACTOR_COUNT] = 1;
    m.layout[MESH_FACTOR_MAX_CELLS] = cells;
    m.layout[MESH_FACTOR_STEPS] = 0;
    m.exponent_upper = g->observable ? 1 : 0;
    m.axis_count_high = cells;
    m.info.domain = g->domain;
    m.info.guarantee = g->domain == MESH_DOMAIN_INTERVAL ? MESH_PRECISION_ENCLOSED : MESH_PRECISION_EXACT;
    m.info.coefficient_bits_upper = bits;
    if (g->domain == MESH_DOMAIN_Q &&
        !szmul(cells, m.info.coefficient_bits_upper, &m.factor_table_bits_upper)) {
        return MESH_RANGE;
    }
    s = mesh_native_new(c, &m, bytes, out);
    if (s == MESH_OK) {
        Graph *z = (*out)->data.native.payload;
        z->n = rn;
        z->k = 0;
        z->f = 1;
        z->total = cells;
        z->max_cells = cells;
        z->final_cells = cells;
        z->domain = g->domain;
        z->observable = g->observable;
        size_t q = 0;
        for (size_t i = 0; i < n; i++)
            if (remaining & (UINT64_C(1) << i))
                ax(z)[q++] = ax(g)[i];
        factors(z)[0] = (Factor){rn ? (UINT64_C(1) << rn) - 1 : 0, cells, 0};
        for (size_t i = 0; i < cells && s == MESH_OK; i++) {
            decode(i, remaining, arity, n, coord);
            s = product(c, g->domain, fs, used, 0, arity, coord, n, &entries(z)[i]);
            if (s == MESH_OK) {
                size_t h = mesh_num_heap_bytes(&entries(z)[i]);
                (*out)->meta.info.stored_bytes += h;
                (*out)->meta.retained_bytes += h;
            }
        }
        if (s != MESH_OK) {
            mesh_value_release(*out);
            *out = NULL;
        }
    }
    return s;
}

static MeshApiStatus factor_graph_run(MeshContext *c, const MeshBuiltinRoute *r, const MeshValue *const *in,
                                      const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *mi[] = {&in[0]->meta, r->input_count == 2 ? &in[1]->meta : NULL};
    MeshMetadata mo;
    MeshApiBound bound;
    MeshApiStatus s = factor_graph_probe(r, mi, req, &mo, &bound);
    if (s != MESH_OK)
        return s;
    if (mo.info.coefficient_bits_upper > c->config.budget.max_coefficient_bits)
        return MESH_BUDGET;
    if (!strcmp(r->operation_id, "function.marginal") &&
        in[0]->meta.axis_count_high > c->config.budget.max_terms)
        return MESH_BUDGET;
    s = mesh_api_admit(c, bound.work, bound.live_bytes);
    if (s != MESH_OK)
        return s;
    if (!strcmp(r->operation_id, "distribution.normalize") ||
        !strcmp(r->operation_id, "distribution.expectation") ||
        !strcmp(r->operation_id, MESH_UNIT_MASS_EXPECTATION))
        return bridge(c, r, in, &bound, out);
    s = mesh_api_begin_kernel(c, bound.work);
    if (s != MESH_OK)
        return s;
    Graph *g = in[0]->data.native.payload;
    size_t n = g->n, k = g->k, f = g->f, max = g->max_cells, slots = f + n + k + 1;
    size_t arity[63], coord[63] = {0}, step_size[63] = {0};
    uint64_t step_scope[63] = {0};
    for (size_t i = 0; i < n; i++)
        arity[i] = ax(g)[i].arity;
    size_t wfbytes = slots * sizeof(WorkFactor), tracebytes = k * max * sizeof(size_t);
    void *mem = NULL, *trmem = NULL;
    s = mesh_api_alloc(c, wfbytes, &mem);
    if (s != MESH_OK)
        goto done;
    memset(mem, 0, wfbytes);
    WorkFactor *fs = mem;
    size_t used = 0;
    for (size_t i = 0; i < f; i++) {
        Factor x = factors(g)[i];
        fs[used++] = (WorkFactor){x.scope, x.size, entries(g) + x.start, true, false, false};
    }
    for (size_t i = 0; i < n; i++)
        fs[used++] = (WorkFactor){UINT64_C(1) << i, arity[i], NULL, true, false, true};
    bool witness = !strcmp(r->operation_id, "constraints.witness"),
         marginal = !strcmp(r->operation_id, "function.marginal");
    if (!strcmp(r->operation_id, "function.evaluate")) {
        const MeshAttr *a = mesh_native_attr(req, "input", MESH_ATTR_U64_LIST);
        for (size_t i = 0; i < n; i++) {
            if (a->as.u64_list.data[i] >= arity[i]) {
                s = MESH_INVALID;
                goto clean;
            }
            coord[i] = (size_t)a->as.u64_list.data[i];
        }
        MeshNum z = {0};
        s = product(c, g->domain, fs, used, 0, arity, coord, n, &z);
        if (s == MESH_OK)
            s = mesh_native_number(c, g->domain, &z, out);
        mesh_num_clear(c, &z);
        goto clean;
    }
    if (witness) {
        s = mesh_api_alloc(c, tracebytes, &trmem);
        if (s != MESH_OK)
            goto clean;
    }
    size_t *trace = trmem;
    for (size_t step = 0; step < k && s == MESH_OK; step++)
        s = eliminate_bucket(c, g, fs, &used, step, arity, coord, step_scope, step_size, trace, witness);
    if (s == MESH_OK) {
        uint64_t remaining = 0;
        for (size_t i = 0; i < used; i++)
            if (fs[i].active)
                remaining |= fs[i].scope;
        size_t cells = 0;
        (void)scope_size(remaining, arity, n, &cells);
        if (!marginal) {
            MeshNum result = {0};
            s = product(c, g->domain, fs, used, 0, arity, coord, n, &result);
            if (s == MESH_OK && witness) {
                if ((g->domain == MESH_DOMAIN_BOOL && mesh_num_is_zero(g->domain, &result)) ||
                    (g->domain == MESH_DOMAIN_MINPLUS && result.positive_infinity))
                    s = MESH_INVALID;
                else {
                    s = recover_witness(c, g, arity, coord, step_scope, step_size, trace, out);
                }
            } else if (s == MESH_OK)
                s = mesh_native_number(c, g->domain, &result, out);
            mesh_num_clear(c, &result);
        } else {
            s = build_marginal(c, g, fs, used, remaining, cells, arity, coord, mo.info.coefficient_bits_upper,
                               out);
        }
    }
clean:
    for (size_t i = 0; i < used; i++)
        if (fs[i].owned) {
            for (size_t j = 0; j < fs[i].size; j++)
                mesh_num_clear(c, &fs[i].data[j]);
            mesh_api_free(c, fs[i].data, fs[i].size * sizeof(MeshNum));
        }
    if (trmem)
        mesh_api_free(c, trmem, tracebytes);
    mesh_api_free(c, mem, wfbytes);
done:
    mesh_api_end_kernel(c);
    return s;
}
extern const MeshNativeModule mesh_factor_graph_module;
#define R(name, op, out)                                                                                     \
    {"S33",                                                                                                  \
     "S33.factor_graph." name ".v1",                                                                         \
     op,                                                                                                     \
     1,                                                                                                      \
     {MESH_KIND_FACTOR_GRAPH},                                                                               \
     MESH_KIND_##out,                                                                                        \
     MESH_PRECISION_EXACT,                                                                                   \
     &mesh_factor_graph_module,                                                                              \
     false}
static const MeshBuiltinRoute routes[] = {R("normalize", "distribution.normalize", FACTOR_GRAPH),
                                          {"S33",
                                           "S33.factor_graph.expectation.v1",
                                           "distribution.expectation",
                                           2,
                                           {MESH_KIND_FACTOR_GRAPH, MESH_KIND_FACTOR_GRAPH},
                                           MESH_KIND_NUM_Q,
                                           MESH_PRECISION_EXACT,
                                           &mesh_factor_graph_module,
                                           false},
                                          {"S33",
                                           "S33.factor_graph.expectation_unit_mass.v1",
                                           MESH_UNIT_MASS_EXPECTATION,
                                           2,
                                           {MESH_KIND_FACTOR_GRAPH, MESH_KIND_FACTOR_GRAPH, 0},
                                           MESH_KIND_NUM_Q,
                                           MESH_PRECISION_EXACT,
                                           &mesh_factor_graph_module,
                                           false},
                                          R("evaluate", "function.evaluate", NUM_NAT),
                                          R("sum", "function.sum", NUM_NAT),
                                          R("marginal", "function.marginal", FACTOR_GRAPH),
                                          R("witness", "constraints.witness", U64_VECTOR)};
const MeshNativeModule mesh_factor_graph_module = {.routes = routes,
                                                   .route_count = sizeof routes / sizeof routes[0],
                                                   .import = import_graph,
                                                   .probe = factor_graph_probe,
                                                   .run = factor_graph_run,
                                                   .destroy = factor_graph_destroy,
                                                   .axis = factor_graph_axis};
/* Add one scope factor while preserving the prepared elimination order. */
static MeshApiStatus clone_plus(MeshContext *c, const MeshValue *base, uint64_t scope, size_t count,
                                const MeshNum *extra, MeshValue **out)
{
    Graph *g = base->data.native.payload;
    size_t total, bytes;
    if (!szadd(g->total, count, &total) || !payload_size(g->n, g->k, g->f + 1, total, &bytes))
        return MESH_RANGE;
    MeshMetadata m = mesh_api_metadata(MESH_KIND_FACTOR_GRAPH, bytes, g->n, total);
    m.layout[MESH_FACTOR_AXES] = g->n;
    m.layout[MESH_FACTOR_COUNT] = g->f + 1;
    m.layout[MESH_FACTOR_MAX_CELLS] = g->max_cells;
    m.layout[MESH_FACTOR_STEPS] = g->k;
    m.exponent_upper = g->observable ? 1 : 0;
    m.axis_count_high = g->final_cells;
    m.info.domain = g->domain;
    m.info.guarantee = base->meta.info.guarantee;
    m.info.coefficient_bits_upper = base->meta.info.coefficient_bits_upper;
    m.factor_table_bits_upper = base->meta.factor_table_bits_upper;
    for (size_t i = 0; i < count; ++i) {
        const size_t bits = mesh_num_bits(g->domain, &extra[i]);
        if (bits > m.info.coefficient_bits_upper)
            m.info.coefficient_bits_upper = bits;
        if (g->domain == MESH_DOMAIN_Q && !szadd(m.factor_table_bits_upper, bits, &m.factor_table_bits_upper))
            return MESH_RANGE;
    }
    MeshApiStatus s = mesh_native_new(c, &m, bytes, out);
    if (s != MESH_OK)
        return s;
    Graph *z = (*out)->data.native.payload;
    *z = *g;
    z->f++;
    z->total = total;
    if (g->n)
        memcpy(ax(z), ax(g), g->n * sizeof(Axis));
    if (g->k)
        memcpy(order(z), order(g), g->k * sizeof(size_t));
    if (g->f)
        memcpy(factors(z), factors(g), g->f * sizeof(Factor));
    factors(z)[g->f] = (Factor){scope, count, g->total};
    for (size_t i = 0; i < total && s == MESH_OK; i++) {
        const MeshNum *v = i < g->total ? &entries(g)[i] : &extra[i - g->total];
        s = mesh_num_copy(c, v, &entries(z)[i]);
        if (s == MESH_OK) {
            size_t h = mesh_num_heap_bytes(&entries(z)[i]);
            (*out)->meta.info.stored_bytes += h;
            (*out)->meta.retained_bytes += h;
        }
    }
    if (s != MESH_OK) {
        mesh_value_release(*out);
        *out = NULL;
    }
    return s;
}
static MeshApiStatus bridge(MeshContext *c, const MeshBuiltinRoute *route, const MeshValue *const *in,
                            const MeshApiBound *bound, MeshValue **out)
{
    const bool reuse_mass = !strcmp(route->operation_id, MESH_UNIT_MASS_EXPECTATION);
    const bool expectation = reuse_mass || !strcmp(route->operation_id, "distribution.expectation");
    Graph *g = in[0]->data.native.payload, *h = expectation ? in[1]->data.native.payload : NULL;
    if (g->observable)
        return MESH_UNSUPPORTED;
    if (expectation) {
        if (g->n != h->n || h->f != 1)
            return MESH_UNSUPPORTED;
        for (size_t i = 0; i < g->n; i++)
            if (ax(g)[i].id != ax(h)[i].id || ax(g)[i].arity != ax(h)[i].arity)
                return MESH_INVALID;
        uint64_t scope = factors(h)[0].scope;
        bool contained = scope == 0;
        for (size_t i = 0; i < g->f; i++)
            if ((scope & ~factors(g)[i].scope) == 0)
                contained = true;
        if (!contained)
            return MESH_UNSUPPORTED;
    }
    MeshBuiltinRoute sum = *route;
    sum.operation_id = "function.sum";
    sum.input_count = 1;
    MeshRequest req = {"function.sum", NULL, 0};
    const MeshValue *one[] = {in[0]};
    MeshValue *den = NULL, *joined = NULL, *numerator = NULL;
    MeshApiStatus s = MESH_OK;
    MeshNum z = {0};
    if (!reuse_mass) {
        s = factor_graph_run(c, &sum, one, &req, &den);
        if (s != MESH_OK)
            goto done;
        s = mesh_native_read_number(den, &z);
        if (s != MESH_OK)
            goto done;
        if (g->domain == MESH_DOMAIN_Q && z.numerator.sign <= 0) {
            s = MESH_INVALID;
            goto done;
        }
        if (g->domain == MESH_DOMAIN_INTERVAL && !(z.interval.lower > 0)) {
            s = MESH_GUARANTEE;
            goto done;
        }
    }
    if (expectation) {
        s = mesh_api_begin_kernel(c, bound->work / (reuse_mass ? 2 : 4));
        if (s != MESH_OK)
            goto done;
        s = clone_plus(c, in[0], factors(h)[0].scope, factors(h)[0].size, entries(h), &joined);
        mesh_api_end_kernel(c);
        if (s != MESH_OK)
            goto done;
        const MeshValue *j[] = {joined};
        s = factor_graph_run(c, &sum, j, &req, reuse_mass ? out : &numerator);
        if (reuse_mass)
            goto done;
        if (s != MESH_OK)
            goto done;
    }
    s = mesh_api_begin_kernel(c, bound->work / 4);
    if (s != MESH_OK)
        goto done;
    MeshNum top = {0}, answer = {0};
    if (expectation)
        s = mesh_native_read_number(numerator, &top);
    else
        s = mesh_num_i64(c, g->domain, 1, &top);
    if (s == MESH_OK)
        s = mesh_num_div(c, g->domain, &top, &z, &answer);
    if (s == MESH_OK) {
        if (expectation)
            s = mesh_native_number(c, g->domain, &answer, out);
        else {
            s = clone_plus(c, in[0], 0, 1, &answer, out);
            if (s == MESH_OK) {
                (*out)->meta.unit_mass = g->domain == MESH_DOMAIN_Q;
                (*out)->meta.normalized_enclosure = g->domain == MESH_DOMAIN_INTERVAL;
            }
        }
    }
    if (!expectation)
        mesh_num_clear(c, &top);
    mesh_num_clear(c, &answer);
    mesh_api_end_kernel(c);
done:
    if (numerator)
        mesh_value_release(numerator);
    if (joined)
        mesh_value_release(joined);
    if (den)
        mesh_value_release(den);
    return s;
}
