/* S33 — bounded width factor graphs. */
/* Multiply scoped factor tables and eliminate selected axes in the supplied order. Use at most 63
 * axes. Intermediate tables must fit max_terms. Signed observable input requires one factor
 * whose scope fits a weight factor for expectation. */
/* Each eliminated bucket enumerates the product of its axis arities. Each visit scans factor
 * slots. Witnesses also retain choices for traceback. */

#include "api/native.h"
#include "specialists/discrete/factor_graph_storage.h"
#include <mesh/formats/structured_discrete.h>
#include <string.h>

enum { MESH_FACTOR_AXES = 0, MESH_FACTOR_COUNT = 1, MESH_FACTOR_MAX_CELLS = 2, MESH_FACTOR_STEPS = 3 };

typedef MeshFactorGraphAxis Axis;
typedef MeshFactorGraphFactor Factor;
typedef MeshFactorGraphPayload Graph;

static Axis *ax(Graph *g)
{
    return (Axis *)(void *)((unsigned char *)g + mesh_factor_graph_axes_offset());
}
static size_t *order(Graph *g)
{
    return (size_t *)(void *)((unsigned char *)g + mesh_factor_graph_order_offset(g->n));
}
static Factor *factors(Graph *g)
{
    return (Factor *)(void *)((unsigned char *)g + mesh_factor_graph_factors_offset(g->n, g->k));
}
static MeshNum *entries(Graph *g)
{
    return (MeshNum *)(void *)((unsigned char *)g + mesh_factor_graph_entries_offset(g->n, g->k, g->f));
}
static bool szadd(size_t a, size_t b, size_t *out)
{
    return mesh_api_add_size(a, b, out);
}
static bool szmul(size_t a, size_t b, size_t *out)
{
    return mesh_api_mul_size(a, b, out);
}
static bool append_region(size_t *offset, size_t count, size_t width, size_t alignment)
{
    size_t bytes;
    return szadd(*offset, mesh_factor_graph_padding(*offset, alignment), offset) &&
           szmul(count, width, &bytes) && szadd(*offset, bytes, offset);
}
static bool payload_size(size_t n, size_t k, size_t f, size_t t, size_t *z)
{
    size_t bytes = sizeof(Graph);
    if (!append_region(&bytes, n, sizeof(Axis), _Alignof(Axis)) ||
        !append_region(&bytes, k, sizeof(size_t), _Alignof(size_t)) ||
        !append_region(&bytes, f, sizeof(Factor), _Alignof(Factor)) ||
        !append_region(&bytes, t, sizeof(MeshNum), _Alignof(MeshNum)))
        return false;
    *z = bytes;
    return true;
}
/* A structural step has an exact debit. Its reservation closes immediately,
 * so a refusal cannot strand capacity or retain unfinished numeric work. */
static MeshApiStatus graph_step(MeshContext *c, size_t work)
{
    if (!mesh_api_incremental(c))
        return mesh_api_charge(c, work);
    MeshWorkScope phase = {0};
    MeshApiStatus s = mesh_api_reserve_work(c, &phase, work);
    if (s == MESH_OK) {
        s = mesh_api_charge(c, work);
        mesh_api_release_work(c, &phase);
    }
    return s;
}

/* Keep v2-only metering calls and work computations off the v1 path. */
#define GRAPH_STEP(v2, c, work) ((v2) ? graph_step((c), (work)) : MESH_OK)

static MeshApiStatus scope_size(MeshContext *c, bool v2, uint64_t mask, const size_t *arity, size_t n, size_t *out)
{
    size_t z = 1;
    for (size_t i = 0; i < n; i++) {
        MeshApiStatus s = GRAPH_STEP(v2, c, 3);
        if (s != MESH_OK)
            return s;
        if (mask & (UINT64_C(1) << i)) {
            s = GRAPH_STEP(v2, c, 3);
            if (s != MESH_OK)
                return s;
            if (!szmul(z, arity[i], &z))
                return MESH_RANGE;
        }
    }
    *out = z;
    return MESH_OK;
}
static bool allowed(MeshDomain d)
{
    return d == MESH_DOMAIN_NAT || d == MESH_DOMAIN_BOOL || d == MESH_DOMAIN_Q || d == MESH_DOMAIN_MINPLUS ||
           d == MESH_DOMAIN_INTERVAL;
}
static MeshApiStatus limb_width(MeshContext *c, bool v2, uint32_t x, size_t *width)
{
    size_t n = 0;
    while (x) {
        MeshApiStatus s = GRAPH_STEP(v2, c, 3);
        if (s != MESH_OK)
            return s;
        x >>= 1;
        n++;
    }
    *width = n;
    return MESH_OK;
}

/* Simulate variable elimination using scopes alone. Unary identities keep
 * isolated axes in the analysis. Retired scopes become zero, and each
 * elimination adds at most one new slot. A final dense cardinality that
 * cannot fit size_t does not invalidate a compact factorization. */
static MeshApiStatus simulate_fill(MeshContext *c, const MeshFactorGraphInput *x,
                                   const size_t *arity, size_t slots, size_t *peak, size_t *final)
{
    const bool v2 = mesh_api_v2(c);
    const size_t n = x->axis_count, f = x->factor_count, k = x->elimination_count;
    size_t sb = slots * sizeof(uint64_t);
    void *mem = NULL;
    MeshApiStatus s = mesh_api_alloc(c, sb, &mem);
    if (s != MESH_OK)
        return s;
    uint64_t *sc = mem;
    size_t used = 0, maxcells = 1, finalcells = 1;
    s = GRAPH_STEP(v2, c, f);
    if (s == MESH_OK) {
        for (size_t i = 0; i < f; i++)
            sc[used++] = x->factors[i].scope;
        s = GRAPH_STEP(v2, c, 2 * n);
    }
    if (s == MESH_OK)
        for (size_t i = 0; i < n; i++)
            sc[used++] = UINT64_C(1) << i;
    for (size_t i = 0; i < k && s == MESH_OK; i++) {
        s = GRAPH_STEP(v2, c, 3);
        if (s != MESH_OK)
            break;
        uint64_t bit = UINT64_C(1) << x->elimination_order[i], union_scope = 0;
        for (size_t j = 0; j < used; j++) {
            s = GRAPH_STEP(v2, c, 2);
            if (s != MESH_OK)
                break;
            if (sc[j] & bit) {
                s = GRAPH_STEP(v2, c, 1);
                if (s != MESH_OK)
                    break;
                union_scope |= sc[j];
                sc[j] = 0;
            }
        }
        if (s != MESH_OK)
            break;
        size_t cells;
        s = scope_size(c, v2, union_scope, arity, n, &cells);
        if (s != MESH_OK)
            break;
        s = GRAPH_STEP(v2, c, 2);
        if (s != MESH_OK)
            break;
        if (cells > c->config.budget.max_terms) {
            s = MESH_BUDGET;
            break;
        }
        if (cells > maxcells)
            maxcells = cells;
        s = GRAPH_STEP(v2, c, 2);
        if (s == MESH_OK)
            sc[used++] = union_scope & ~bit;
    }
    if (s == MESH_OK) {
        uint64_t u = 0;
        size_t scan;
        if (!szmul(used, 2, &scan))
            s = MESH_RANGE;
        else
            s = GRAPH_STEP(v2, c, scan);
        if (s == MESH_OK) {
            for (size_t j = 0; j < used; j++)
                u |= sc[j];
            s = scope_size(c, v2, u, arity, n, &finalcells);
            if (s == MESH_RANGE) {
                finalcells = SIZE_MAX;
                s = MESH_OK;
            }
        }
    }
    mesh_api_free(c, mem, sb);
    if (s != MESH_OK)
        return s;
    *peak = maxcells;
    *final = finalcells;
    return MESH_OK;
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
    const bool v2 = mesh_api_v2(c);
    if (v2)
        mesh_api_work_stage(c, "factor_graph_validate");
    MeshApiStatus s = v2 ? graph_step(c, 16) : mesh_api_charge(c, n * (n + 8) + 8 * k + 16);
    if (s != MESH_OK)
        return s;
    uint64_t seen = 0, valid = n ? (UINT64_C(1) << n) - 1 : 0;
    size_t arity[63];
    for (size_t i = 0; i < n; i++) {
        s = GRAPH_STEP(v2, c, 3);
        if (s != MESH_OK)
            return s;
        if (!x->arities[i])
            return MESH_INVALID;
        arity[i] = x->arities[i];
        for (size_t j = 0; j < i; j++) {
            s = GRAPH_STEP(v2, c, 2);
            if (s != MESH_OK)
                return s;
            if (x->axis_ids[j] == x->axis_ids[i])
                return MESH_INVALID;
        }
    }
    for (size_t i = 0; i < k; i++) {
        s = GRAPH_STEP(v2, c, 2);
        if (s != MESH_OK)
            return s;
        size_t z = x->elimination_order[i];
        if (z >= n)
            return MESH_INVALID;
        s = GRAPH_STEP(v2, c, 3);
        if (s != MESH_OK)
            return s;
        uint64_t bit = UINT64_C(1) << z;
        if (seen & bit)
            return MESH_INVALID;
        s = GRAPH_STEP(v2, c, 1);
        if (s != MESH_OK)
            return s;
        seen |= bit;
    }
    for (size_t i = 0; i < f; i++) {
        const MeshFactorInput *p = &x->factors[i];
        size_t z, validation;
        s = v2 ? graph_step(c, 4) : mesh_api_charge(c, 4 * n + 16);
        if (s != MESH_OK)
            return s;
        if (p->scope & ~valid)
            return MESH_INVALID;
        s = scope_size(c, v2, p->scope, arity, n, &z);
        if (s != MESH_OK)
            return s == MESH_RANGE ? MESH_INVALID : s;
        s = GRAPH_STEP(v2, c, 6);
        if (s != MESH_OK)
            return s;
        if (z != p->entry_count || !p->entries)
            return MESH_INVALID;
        if (z > c->config.budget.max_terms || !szadd(total, z, &total) || total > c->config.budget.max_terms)
            return MESH_BUDGET;
        if (!v2) {
            if (!szmul(z, 96, &validation))
                return MESH_RANGE;
            s = mesh_api_charge(c, validation);
            if (s != MESH_OK)
                return s;
        }
        for (size_t j = 0; j < z; j++) {
            s = GRAPH_STEP(v2, c, 5);
            if (s != MESH_OK)
                return s;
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
                    s = GRAPH_STEP(v2, c, 4);
                    if (s != MESH_OK)
                        return s;
                    size_t count = ins[t]->limb_count;
                    if (count && !ins[t]->limbs)
                        return MESH_INVALID;
                    if (count > SIZE_MAX / 32)
                        return MESH_RANGE;
                    if (count) {
                        s = GRAPH_STEP(v2, c, 5);
                        if (s != MESH_OK)
                            return s;
                        size_t limb_bits;
                        s = limb_width(c, v2, ins[t]->limbs[count - 1], &limb_bits);
                        if (s != MESH_OK)
                            return s;
                        size_t width = (count - 1) * 32 + limb_bits;
                        if (width > bits)
                            bits = width;
                    }
                }
        }
    }
    if (total > c->config.budget.max_terms)
        return MESH_BUDGET;
    /* Reserve input factors, unary identities, fill scopes and a sentinel. */
    size_t slots;
    if (!szadd(f, n, &slots) || !szadd(slots, k, &slots) || !szadd(slots, 1, &slots) ||
        !payload_size(n, k, f, total, &bytes) || !szmul(slots, sizeof(uint64_t), &live) ||
        !szadd(live, bytes, &live) || !szadd(live, 8192, &live))
        return MESH_RANGE;
    work = 0;
    if (!v2 && (!szmul(slots, slots, &work) || !szmul(work, n + 1, &work) ||
                !szmul(work, 32, &work) || !szadd(work, 4096, &work)))
        return MESH_RANGE;
    size_t nw, ns, heap, table_bits = 0;
    if ((x->domain == MESH_DOMAIN_Q && !szmul(bits, total, &table_bits)) ||
        !mesh_num_bound(x->domain, bits, &nw, &ns) || !mesh_num_heap_bound(x->domain, bits, total, &heap) ||
        !szadd(live, heap, &live) || !szadd(live, ns, &live) ||
        (!v2 && (!szmul(total, nw, &nw) || !szadd(work, nw, &work))))
        return MESH_RANGE;
    if (v2)
        mesh_api_work_stage(c, "factor_graph_symbolic_fill");
    s = mesh_api_admit(c, v2 ? 0 : work, live);
    if (s != MESH_OK)
        return s;
    s = v2 ? graph_step(c, 1) : mesh_api_begin_kernel(c, work);
    if (s != MESH_OK)
        return s;
    size_t maxcells = 0, finalcells = 0;
    s = simulate_fill(c, x, arity, slots, &maxcells, &finalcells);
    if (s != MESH_OK)
        goto done;
    if (v2)
        mesh_api_work_stage(c, "factor_graph_import_tables");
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
    /* The destructor visits the entire zero-initialized table. */
    s = GRAPH_STEP(v2, c, total);
    if (s != MESH_OK)
        goto import_failed;
    g->n = n;
    g->f = f;
    g->k = k;
    g->total = total;
    g->max_cells = maxcells;
    g->final_cells = finalcells;
    g->domain = x->domain;
    g->observable = observable;
    s = GRAPH_STEP(v2, c, n);
    if (s != MESH_OK)
        goto import_failed;
    for (size_t i = 0; i < n; i++)
        ax(g)[i] = (Axis){x->axis_ids[i], x->arities[i]};
    if (k) {
        s = GRAPH_STEP(v2, c, mesh_api_byte_work(k * sizeof(size_t)));
        if (s != MESH_OK)
            goto import_failed;
        memcpy(order(g), x->elimination_order, k * sizeof(size_t));
    }
    size_t pos = 0;
    for (size_t i = 0; i < f && s == MESH_OK; i++) {
        s = GRAPH_STEP(v2, c, 1);
        if (s != MESH_OK)
            break;
        factors(g)[i] = (Factor){x->factors[i].scope, x->factors[i].entry_count, pos};
        for (size_t j = 0; j < x->factors[i].entry_count; j++, pos++) {
            s = GRAPH_STEP(v2, c, 1);
            if (s != MESH_OK)
                break;
            s = mesh_num_import(c, x->domain, &x->factors[i].entries[j], &entries(g)[pos]);
            if (s != MESH_OK)
                break;
            s = GRAPH_STEP(v2, c, 6);
            if (s != MESH_OK)
                break;
            size_t h = mesh_num_heap_bytes(&entries(g)[pos]);
            (*out)->meta.info.stored_bytes += h;
            (*out)->meta.retained_bytes += h;
        }
    }
import_failed:
    if (s != MESH_OK) {
        mesh_value_release(*out);
        *out = NULL;
    }
done:
    if (!v2)
        mesh_api_end_kernel(c);
    return s;
}
typedef struct {
    uint64_t scope;
    size_t size;
    MeshNum *data;
    bool active, owned, unit;
} WorkFactor;
static MeshApiStatus index_for(MeshContext *c, bool v2, uint64_t scope, const size_t *arity,
                                   const size_t *coord, size_t n, size_t *out)
{
    size_t z = 0;
    for (size_t i = 0; i < n; i++) {
        MeshApiStatus s = GRAPH_STEP(v2, c, 3);
        if (s != MESH_OK)
            return s;
        if (scope & (UINT64_C(1) << i)) {
            s = GRAPH_STEP(v2, c, 2);
            if (s != MESH_OK)
                return s;
            z = z * arity[i] + coord[i];
        }
    }
    *out = z;
    return MESH_OK;
}

static MeshApiStatus decode(MeshContext *c, bool v2, size_t index, uint64_t scope, const size_t *arity,
                              size_t n, size_t *coord)
{
    for (size_t i = n; i > 0; i--) {
        MeshApiStatus s = GRAPH_STEP(v2, c, 4);
        if (s != MESH_OK)
            return s;
        if (scope & (UINT64_C(1) << (i - 1))) {
            s = GRAPH_STEP(v2, c, 2);
            if (s != MESH_OK)
                return s;
            coord[i - 1] = index % arity[i - 1];
            index /= arity[i - 1];
        }
    }
    return MESH_OK;
}

/* Fixed-width metadata arithmetic for both 32- and 64-bit size_t. */
static size_t width_of_count(size_t count)
{
    uint64_t x = count ? count - 1 : 0;
    size_t width = 0;
    if (x >> 32) {
        x >>= 32;
        width += 32;
    }
    if (x >> 16) {
        x >>= 16;
        width += 16;
    }
    if (x >> 8) {
        x >>= 8;
        width += 8;
    }
    if (x >> 4) {
        x >>= 4;
        width += 4;
    }
    if (x >> 2) {
        x >>= 2;
        width += 2;
    }
    if (x >> 1) {
        x >>= 1;
        width++;
    }
    return width + (size_t)x;
}

/* Elimination multiplies disjoint buckets of original factors. Each expanded
 * term chooses one entry per factor. A common denominator uses at most one
 * denominator per rational table entry, and each lifted term replaces only
 * the chosen entries with their numerators. Each eliminated axis has arity
 * at most the largest bucket table. */
static bool reduction_bits(size_t term_bits, size_t eliminated, size_t max_cells, size_t *bits)
{
    size_t assignments;
    return szmul(eliminated, width_of_count(max_cells), &assignments) &&
           szadd(term_bits, assignments, bits);
}

static MeshApiStatus graph_bound(bool v2, const MeshBuiltinRoute *r, const MeshMetadata *const *in,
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
    size_t elimination_bits = 0;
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
        /* The denominator and joined numerator are separate eliminations.
         * Only their final quotient needs the sum of both width bounds. */
        if (v2 && mass_bits && d == MESH_DOMAIN_Q)
            elimination_bits = bits - mass_bits > mass_bits ? bits - mass_bits : mass_bits;
        if (!bits)
            bits = 1; /* Semiring identity. */
    } else if (d == MESH_DOMAIN_MINPLUS) {
        /* Minimum selects a single candidate. Each finite candidate sums
         * at most one entry per original factor in its bucket. */
        if (!szmul(bits, f, &bits) || !szadd(bits, width_of_count(f), &bits))
            return MESH_RANGE;
        if (!bits)
            bits = 1;
    }
    if (!mesh_num_bound(d, bits, &nwork, &scratch) || !mesh_num_heap_bound(d, bits, coeff, &heap) ||
        !szmul(coeff, sizeof(MeshNum) + sizeof(size_t), &live) || !szadd(live, heap, &live) ||
        !szadd(live, scratch, &live) || !szadd(live, 65536, &live))
        return MESH_RANGE;
    const size_t quotient_work = nwork;
    if (elimination_bits && !mesh_num_bound(d, elimination_bits, &nwork, &scratch))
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
    if (elimination_bits) {
        /* Keep full-width storage and allow four full-width numeric operations
         * for reading the reduced values, dividing and publishing the scalar. */
        size_t final;
        if (!szmul(quotient_work, 4, &final) || !szadd(work, final, &work))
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

static MeshApiStatus factor_graph_probe(const MeshBuiltinRoute *r, const MeshMetadata *const *in,
                                         const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    return graph_bound(false, r, in, req, out, bound);
}

static MeshApiStatus graph_probe_v2(MeshContext *ctx, const MeshBuiltinRoute *r,
                                    const MeshMetadata *const *in, const MeshRequest *req,
                                    MeshMetadata *out, MeshApiBound *bound)
{
    (void)ctx;
    return graph_bound(true, r, in, req, out, bound);
}

static MeshApiStatus create_number(MeshContext *c, MeshDomain d, bool identity, MeshNum *out)
{
    if (d == MESH_DOMAIN_MINPLUS && !identity) {
        out->positive_infinity = true;
        return MESH_OK;
    }
    return mesh_num_i64(c, d, d == MESH_DOMAIN_MINPLUS ? 0 : (identity ? 1 : 0), out);
}
static MeshApiStatus product(MeshContext *c, bool v2, MeshDomain d, WorkFactor *fs, size_t used, uint64_t bucket,
                             const size_t *arity, const size_t *coord, size_t n, MeshNum *out)
{
    MeshApiStatus s = GRAPH_STEP(v2, c, 1);
    if (s == MESH_OK)
        s = create_number(c, d, true, out);
    for (size_t i = 0; i < used && s == MESH_OK; i++) {
        s = GRAPH_STEP(v2, c, 2);
        if (s != MESH_OK || !fs[i].active)
            continue;
        if (bucket) {
            s = GRAPH_STEP(v2, c, 1);
            if (s != MESH_OK || !(fs[i].scope & bucket))
                continue;
        }
        s = GRAPH_STEP(v2, c, 1);
        if (s != MESH_OK || fs[i].unit)
            continue;
        size_t index;
        s = index_for(c, v2, fs[i].scope, arity, coord, n, &index);
        if (s == MESH_OK) {
            MeshNum next = {0};
            s = mesh_num_mul(c, d, out, &fs[i].data[index], &next);
            mesh_num_clear(c, out);
            *out = next;
        }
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
static MeshApiStatus eliminate_bucket(MeshContext *c, bool v2, Graph *g, WorkFactor *fs, size_t *count, size_t step,
                                      const size_t *arity, size_t *coord, uint64_t *step_scope,
                                      size_t *step_size, size_t *trace, bool witness)
{
    if (v2)
        mesh_api_work_stage(c, "factor_graph_eliminate_bucket");
    MeshApiStatus s = GRAPH_STEP(v2, c, 4);
    if (s != MESH_OK)
        return s;
    size_t n = g->n, max = g->max_cells, used = *count;
    size_t variable = order(g)[step];
    uint64_t bit = UINT64_C(1) << variable, unions = 0;
    for (size_t j = 0; j < used; j++) {
        s = GRAPH_STEP(v2, c, 2);
        if (s != MESH_OK)
            return s;
        if (fs[j].active && (fs[j].scope & bit)) {
            s = GRAPH_STEP(v2, c, 1);
            if (s != MESH_OK)
                return s;
            unions |= fs[j].scope;
        }
    }
    uint64_t remain = unions & ~bit;
    size_t cells = 0;
    s = scope_size(c, v2, remain, arity, n, &cells);
    if (s != MESH_OK && (v2 || s != MESH_RANGE))
        return s;
    step_scope[step] = remain;
    step_size[step] = cells;
    size_t bytes = cells * sizeof(MeshNum);
    void *p = NULL;
    s = mesh_api_alloc(c, bytes, &p);
    if (s != MESH_OK)
        return s;
    /* Pay for the clear and the guaranteed cleanup visits before ownership transfer. */
    size_t setup;
    if (!szadd(mesh_api_byte_work(bytes), cells, &setup) || !szadd(setup, 1, &setup))
        s = MESH_RANGE;
    else
        s = GRAPH_STEP(v2, c, setup);
    if (s != MESH_OK) {
        mesh_api_free(c, p, bytes);
        return s;
    }
    memset(p, 0, bytes);
    WorkFactor *res = &fs[used++];
    *count = used;
    *res = (WorkFactor){remain, cells, p, false, true, false};
    for (size_t ix = 0; ix < cells && s == MESH_OK; ix++) {
        s = GRAPH_STEP(v2, c, 2);
        if (s == MESH_OK)
            s = decode(c, v2, ix, remain, arity, n, coord);
        MeshNum sum = {0};
        if (s == MESH_OK)
            s = create_number(c, g->domain, false, &sum);
        size_t best = 0;
        for (size_t value = 0; value < arity[variable] && s == MESH_OK; value++) {
            s = GRAPH_STEP(v2, c, 1);
            if (s != MESH_OK)
                break;
            coord[variable] = value;
            MeshNum term = {0}, next = {0};
            s = product(c, v2, g->domain, fs, used, bit, arity, coord, n, &term);
            if (s == MESH_OK && witness) {
                if (g->domain == MESH_DOMAIN_BOOL) {
                    s = GRAPH_STEP(v2, c, 1);
                    if (s == MESH_OK && mesh_num_is_zero(g->domain, &sum)) {
                        s = GRAPH_STEP(v2, c, 1);
                        if (s == MESH_OK && !mesh_num_is_zero(g->domain, &term))
                            best = value;
                    }
                } else {
                    int cmp;
                    s = mesh_num_compare(c, g->domain, &term, &sum, &cmp);
                    if (s == MESH_OK)
                        s = GRAPH_STEP(v2, c, 1);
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
        if (s == MESH_OK && witness)
            s = GRAPH_STEP(v2, c, 2);
        if (s == MESH_OK) {
            res->data[ix] = sum;
            if (witness)
                trace[step * max + ix] = best;
        } else
            mesh_num_clear(c, &sum);
    }
    for (size_t j = 0; j + 1 < used && s == MESH_OK; j++) {
        s = GRAPH_STEP(v2, c, 2);
        if (s == MESH_OK && fs[j].active && (fs[j].scope & bit))
            fs[j].active = false;
    }
    res->active = true;
    return s;
}

/* Walk the recorded choices backwards. Later axes must already be assigned
 * before indexing the surviving scope of an earlier elimination. */
static MeshApiStatus recover_witness(MeshContext *c, bool v2, Graph *g, const size_t *arity, size_t *coord,
                                     const uint64_t *step_scope, const size_t *step_size, const size_t *trace,
                                     MeshValue **out)
{
    if (v2)
        mesh_api_work_stage(c, "factor_graph_traceback");
    const size_t n = g->n, k = g->k, max = g->max_cells;
    MeshApiStatus s = GRAPH_STEP(v2, c, mesh_api_byte_work(sizeof(uint64_t[63])));
    if (s != MESH_OK)
        return s;
    uint64_t w[63] = {0};
    for (size_t j = k; j > 0; j--) {
        s = GRAPH_STEP(v2, c, 2);
        if (s != MESH_OK)
            break;
        size_t step = j - 1, ix;
        s = index_for(c, v2, step_scope[step], arity, coord, n, &ix);
        if (s == MESH_OK)
            s = GRAPH_STEP(v2, c, 1);
        if (s != MESH_OK)
            break;
        if (ix >= step_size[step]) {
            s = MESH_INVALID;
            break;
        }
        s = GRAPH_STEP(v2, c, 2);
        if (s != MESH_OK)
            break;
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
static MeshApiStatus build_marginal(MeshContext *c, bool v2, Graph *g, WorkFactor *fs, size_t used, uint64_t remaining,
                                    size_t cells, const size_t *arity, size_t *coord, size_t bits,
                                    MeshValue **out)
{
    if (v2)
        mesh_api_work_stage(c, "factor_graph_marginal");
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
        s = GRAPH_STEP(v2, c, cells);
        if (s != MESH_OK) {
            mesh_value_release(*out);
            *out = NULL;
            return s;
        }
        z->n = rn;
        z->k = 0;
        z->f = 1;
        z->total = cells;
        z->max_cells = cells;
        z->final_cells = cells;
        z->domain = g->domain;
        z->observable = g->observable;
        size_t q = 0;
        for (size_t i = 0; i < n && s == MESH_OK; i++) {
            s = GRAPH_STEP(v2, c, 3);
            if (s == MESH_OK && (remaining & (UINT64_C(1) << i)))
                ax(z)[q++] = ax(g)[i];
        }
        if (s == MESH_OK)
            factors(z)[0] = (Factor){rn ? (UINT64_C(1) << rn) - 1 : 0, cells, 0};
        for (size_t i = 0; i < cells && s == MESH_OK; i++) {
            s = GRAPH_STEP(v2, c, 1);
            if (s == MESH_OK)
                s = decode(c, v2, i, remaining, arity, n, coord);
            if (s == MESH_OK)
                s = product(c, v2, g->domain, fs, used, 0, arity, coord, n, &entries(z)[i]);
            if (s == MESH_OK)
                s = GRAPH_STEP(v2, c, 6);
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
    MeshMetadata mo = {0};
    MeshApiBound bound = {0};
    const bool v2 = mesh_api_v2(c);
    if (v2)
        mesh_api_work_stage(c, "factor_graph_setup");
    MeshApiStatus s = GRAPH_STEP(v2, c, 1);
    if (s == MESH_OK)
        s = graph_bound(v2, r, mi, req, &mo, &bound);
    if (s != MESH_OK)
        return s;
    if (mo.info.coefficient_bits_upper > c->config.budget.max_coefficient_bits)
        return MESH_BUDGET;
    if (!strcmp(r->operation_id, "function.marginal") &&
        in[0]->meta.axis_count_high > c->config.budget.max_terms)
        return MESH_BUDGET;
    s = mesh_api_admit(c, v2 ? 0 : bound.work, bound.live_bytes);
    if (s != MESH_OK)
        return s;
    if (!strcmp(r->operation_id, "distribution.normalize") ||
        !strcmp(r->operation_id, "distribution.expectation") ||
        !strcmp(r->operation_id, MESH_UNIT_MASS_EXPECTATION))
        return bridge(c, r, in, &bound, out);
    s = v2 ? graph_step(c, 1) : mesh_api_begin_kernel(c, bound.work);
    if (s != MESH_OK)
        return s;
    Graph *g = in[0]->data.native.payload;
    size_t n = g->n, k = g->k, f = g->f, max = g->max_cells, slots = f + n + k + 1;
    s = GRAPH_STEP(v2, c, n + mesh_api_byte_work(sizeof(size_t[126]) + sizeof(uint64_t[63])));
    if (s != MESH_OK)
        goto done;
    size_t arity[63], coord[63] = {0}, step_size[63] = {0};
    uint64_t step_scope[63] = {0};
    for (size_t i = 0; i < n; i++)
        arity[i] = ax(g)[i].arity;
    size_t wfbytes = slots * sizeof(WorkFactor), tracebytes = k * max * sizeof(size_t);
    void *mem = NULL, *trmem = NULL;
    s = mesh_api_alloc(c, wfbytes, &mem);
    if (s != MESH_OK)
        goto done;
    WorkFactor *fs = mem;
    size_t used = 0;
    s = GRAPH_STEP(v2, c, mesh_api_byte_work(wfbytes));
    if (s != MESH_OK)
        goto clean;
    memset(mem, 0, wfbytes);
    for (size_t i = 0; i < f; i++) {
        s = GRAPH_STEP(v2, c, 3);
        if (s != MESH_OK)
            goto clean;
        Factor x = factors(g)[i];
        fs[used++] = (WorkFactor){x.scope, x.size, entries(g) + x.start, true, false, false};
    }
    for (size_t i = 0; i < n; i++) {
        s = GRAPH_STEP(v2, c, 3);
        if (s != MESH_OK)
            goto clean;
        fs[used++] = (WorkFactor){UINT64_C(1) << i, arity[i], NULL, true, false, true};
    }
    bool witness = !strcmp(r->operation_id, "constraints.witness"),
         marginal = !strcmp(r->operation_id, "function.marginal");
    if (!strcmp(r->operation_id, "function.evaluate")) {
        const MeshAttr *a = mesh_native_attr(req, "input", MESH_ATTR_U64_LIST);
        for (size_t i = 0; i < n; i++) {
            s = GRAPH_STEP(v2, c, 2);
            if (s != MESH_OK)
                goto clean;
            if (a->as.u64_list.data[i] >= arity[i]) {
                s = MESH_INVALID;
                goto clean;
            }
            coord[i] = (size_t)a->as.u64_list.data[i];
        }
        MeshNum z = {0};
        s = product(c, v2, g->domain, fs, used, 0, arity, coord, n, &z);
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
        s = eliminate_bucket(c, v2, g, fs, &used, step, arity, coord, step_scope, step_size, trace, witness);
    if (s == MESH_OK) {
        if (v2)
            mesh_api_work_stage(c, "factor_graph_finalize");
        uint64_t remaining = 0;
        for (size_t i = 0; i < used; i++) {
            s = GRAPH_STEP(v2, c, 2);
            if (s != MESH_OK)
                goto clean;
            if (fs[i].active) {
                s = GRAPH_STEP(v2, c, 1);
                if (s != MESH_OK)
                    goto clean;
                remaining |= fs[i].scope;
            }
        }
        size_t cells = 0;
        s = scope_size(c, v2, remaining, arity, n, &cells);
        if (s != MESH_OK && (v2 || s != MESH_RANGE))
            goto clean;
        if (!marginal) {
            MeshNum result = {0};
            s = product(c, v2, g->domain, fs, used, 0, arity, coord, n, &result);
            if (s == MESH_OK && witness) {
                if ((g->domain == MESH_DOMAIN_BOOL && mesh_num_is_zero(g->domain, &result)) ||
                    (g->domain == MESH_DOMAIN_MINPLUS && result.positive_infinity))
                    s = MESH_INVALID;
                else {
                    s = recover_witness(c, v2, g, arity, coord, step_scope, step_size, trace, out);
                }
            } else if (s == MESH_OK)
                s = mesh_native_number(c, g->domain, &result, out);
            mesh_num_clear(c, &result);
        } else {
            s = build_marginal(c, v2, g, fs, used, remaining, cells, arity, coord, mo.info.coefficient_bits_upper,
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
    if (!v2)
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
                                                   .probe_metered = graph_probe_v2,
                                                   .run = factor_graph_run,
                                                   .destroy = factor_graph_destroy,
                                                   .axis = factor_graph_axis};
static MeshApiStatus factor_number_width(MeshContext *c, bool v2, MeshDomain domain, const MeshNum *value,
                                        size_t *bits)
{
    if (!v2 || domain == MESH_DOMAIN_INTERVAL) {
        *bits = mesh_num_bits(domain, value);
        return MESH_OK;
    }
    const MeshInteger *parts[] = {&value->numerator, &value->denominator};
    *bits = 0;
    for (size_t i = 0; i < 2; i++) {
        MeshApiStatus s = GRAPH_STEP(v2, c, 2);
        if (s != MESH_OK)
            return s;
        const MeshInteger *part = parts[i];
        if (part->size != 0) {
            s = GRAPH_STEP(v2, c, 6);
            if (s != MESH_OK)
                return s;
            size_t top_bits;
            const uint32_t *limbs = part->heap ? part->heap : part->small;
            s = limb_width(c, v2, limbs[part->size - 1], &top_bits);
            if (s != MESH_OK)
                return s;
            size_t width = (part->size - 1) * 32 + top_bits;
            if (width > *bits)
                *bits = width;
        }
    }
    return MESH_OK;
}

/* Add one scope factor while preserving the prepared elimination order. */
static MeshApiStatus clone_plus(MeshContext *c, bool v2, const MeshValue *base, uint64_t scope, size_t count,
                                const MeshNum *extra, MeshValue **out)
{
    if (v2)
        mesh_api_work_stage(c, "factor_graph_clone");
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
    MeshApiStatus s = MESH_OK;
    for (size_t i = 0; i < count; ++i) {
        s = GRAPH_STEP(v2, c, 4);
        if (s != MESH_OK)
            return s;
        size_t bits;
        s = factor_number_width(c, v2, g->domain, &extra[i], &bits);
        if (s != MESH_OK)
            return s;
        if (bits > m.info.coefficient_bits_upper)
            m.info.coefficient_bits_upper = bits;
        if (g->domain == MESH_DOMAIN_Q && !szadd(m.factor_table_bits_upper, bits, &m.factor_table_bits_upper))
            return MESH_RANGE;
    }
    s = mesh_native_new(c, &m, bytes, out);
    if (s != MESH_OK)
        return s;
    Graph *z = (*out)->data.native.payload;
    size_t ownership;
    if (!szadd(total, mesh_api_byte_work(sizeof *z), &ownership))
        s = MESH_RANGE;
    else
        s = GRAPH_STEP(v2, c, ownership);
    if (s != MESH_OK)
        goto failed;
    *z = *g;
    z->f++;
    z->total = total;
    if (g->n) {
        s = GRAPH_STEP(v2, c, mesh_api_byte_work(g->n * sizeof(Axis)));
        if (s != MESH_OK)
            goto failed;
        memcpy(ax(z), ax(g), g->n * sizeof(Axis));
    }
    if (g->k) {
        s = GRAPH_STEP(v2, c, mesh_api_byte_work(g->k * sizeof(size_t)));
        if (s != MESH_OK)
            goto failed;
        memcpy(order(z), order(g), g->k * sizeof(size_t));
    }
    if (g->f) {
        s = GRAPH_STEP(v2, c, mesh_api_byte_work(g->f * sizeof(Factor)));
        if (s != MESH_OK)
            goto failed;
        memcpy(factors(z), factors(g), g->f * sizeof(Factor));
    }
    factors(z)[g->f] = (Factor){scope, count, g->total};
    for (size_t i = 0; i < total && s == MESH_OK; i++) {
        s = GRAPH_STEP(v2, c, 3);
        if (s != MESH_OK)
            break;
        const MeshNum *v = i < g->total ? &entries(g)[i] : &extra[i - g->total];
        s = mesh_num_copy(c, v, &entries(z)[i]);
        if (s == MESH_OK)
            s = GRAPH_STEP(v2, c, 6);
        if (s == MESH_OK) {
            size_t h = mesh_num_heap_bytes(&entries(z)[i]);
            (*out)->meta.info.stored_bytes += h;
            (*out)->meta.retained_bytes += h;
        }
    }
failed:
    if (s != MESH_OK) {
        mesh_value_release(*out);
        *out = NULL;
    }
    return s;
}
static MeshApiStatus bridge(MeshContext *c, const MeshBuiltinRoute *route, const MeshValue *const *in,
                            const MeshApiBound *bound, MeshValue **out)
{
    const bool v2 = mesh_api_v2(c);
    if (v2)
        mesh_api_work_stage(c, "factor_graph_distribution_validate");
    MeshApiStatus s = GRAPH_STEP(v2, c, 1);
    if (s != MESH_OK)
        return s;
    const bool reuse_mass = !strcmp(route->operation_id, MESH_UNIT_MASS_EXPECTATION);
    const bool expectation = reuse_mass || !strcmp(route->operation_id, "distribution.expectation");
    Graph *g = in[0]->data.native.payload, *h = expectation ? in[1]->data.native.payload : NULL;
    if (g->observable)
        return MESH_UNSUPPORTED;
    if (expectation) {
        if (g->n != h->n || h->f != 1)
            return MESH_UNSUPPORTED;
        for (size_t i = 0; i < g->n; i++) {
            s = GRAPH_STEP(v2, c, 2);
            if (s != MESH_OK)
                return s;
            if (ax(g)[i].id != ax(h)[i].id)
                return MESH_INVALID;
            s = GRAPH_STEP(v2, c, 1);
            if (s != MESH_OK)
                return s;
            if (ax(g)[i].arity != ax(h)[i].arity)
                return MESH_INVALID;
        }
        uint64_t scope = factors(h)[0].scope;
        bool contained = scope == 0;
        for (size_t i = 0; i < g->f; i++) {
            s = GRAPH_STEP(v2, c, 4);
            if (s != MESH_OK)
                return s;
            if ((scope & ~factors(g)[i].scope) == 0)
                contained = true;
        }
        if (!contained)
            return MESH_UNSUPPORTED;
    }
    MeshBuiltinRoute sum = *route;
    sum.operation_id = "function.sum";
    sum.input_count = 1;
    MeshRequest req = {"function.sum", NULL, 0};
    const MeshValue *one[] = {in[0]};
    MeshValue *den = NULL, *joined = NULL, *numerator = NULL;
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
        s = v2 ? graph_step(c, 1) : mesh_api_begin_kernel(c, bound->work / (reuse_mass ? 2 : 4));
        if (s != MESH_OK)
            goto done;
        s = clone_plus(c, v2, in[0], factors(h)[0].scope, factors(h)[0].size, entries(h), &joined);
        if (!v2)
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
    if (v2)
        mesh_api_work_stage(c, "factor_graph_distribution_scale");
    s = v2 ? graph_step(c, 1) : mesh_api_begin_kernel(c, bound->work / 4);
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
            s = clone_plus(c, v2, in[0], 0, 1, &answer, out);
            if (s == MESH_OK) {
                (*out)->meta.unit_mass = g->domain == MESH_DOMAIN_Q;
                (*out)->meta.normalized_enclosure = g->domain == MESH_DOMAIN_INTERVAL;
            }
        }
    }
    if (!expectation)
        mesh_num_clear(c, &top);
    mesh_num_clear(c, &answer);
    if (!v2)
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
