/* S60. Exact algebraic decision diagrams with a common ordered Boolean domain. */
#include "specialists/discrete/diagrams.h"

static void destroy_add(MeshValue *v)
{
    Diagram *d = v->data.native.payload;
    if (d)
        for (size_t i = 0; i < d->used; ++i)
            mesh_num_clear(v->context, &d->cells[i].number);
}

/* MeshNum import and arithmetic reduce fractions and encode a unit
 * denominator as zero limbs. Compare those canonical limbs directly. */
static bool same_integer(const MeshInteger *a, const MeshInteger *b)
{
    return a->sign == b->sign && a->size == b->size &&
           !memcmp(a->heap ? a->heap : a->small, b->heap ? b->heap : b->small,
                   a->size * sizeof(uint32_t));
}

static size_t intern(Diagram *d, MeshNum *x)
{
    size_t hash = 0;
    const MeshInteger *parts[] = {&x->numerator, &x->denominator};
    for (size_t k = 0; k < 2; ++k) {
        const MeshInteger *part = parts[k];
        const uint32_t *limbs = part->heap ? part->heap : part->small;
        hash = 257u * hash + (size_t)(part->sign + 1);
        for (size_t j = 0; j < part->size; ++j)
            hash = 65537u * hash + limbs[j];
    }
    size_t bucket = hash % d->capacity;
    for (size_t link = d->cells[bucket].head; link; link = d->cells[link - 1].next) {
        size_t i = link - 1;
        MeshNum *y = &d->cells[i].number;
        if (d->cells[i].edge.level == d->n && same_integer(&x->numerator, &y->numerator) &&
            same_integer(&x->denominator, &y->denominator))
            return i;
    }
    d->cells[d->used].edge.level = d->n;
    d->cells[d->used].number = *x;
    *x = (MeshNum){0};
    return dd_insert(d, bucket);
}

static MeshApiStatus import_add(MeshContext *c, const char *id, const void *arg, size_t size, MeshValue **out)
{
    if (strcmp(id, "function.add@1"))
        return MESH_UNSUPPORTED;
    if (!arg || size != sizeof(MeshAddInput))
        return MESH_INVALID;
    const MeshAddInput *x = arg;
    const MeshDomain domain = x->domain;
    if (domain != MESH_DOMAIN_Z && domain != MESH_DOMAIN_Q)
        return MESH_UNSUPPORTED;
    size_t n = x->axis_count, leaves = x->leaf_count, cap, total, bytes, work, bits = 1, denom = 0;
    if (!leaves || !x->leaves || (n && !x->axis_ids) || (x->node_count && !x->nodes))
        return MESH_INVALID;
    if (!dd_add(leaves, x->node_count, &cap) || !dd_add(cap, n, &total) || !dd_mul(leaves, 96, &work))
        return MESH_RANGE;
    if (x->root >= cap)
        return MESH_INVALID;
    if (n > c->config.budget.max_terms || cap > c->config.budget.max_terms)
        return MESH_BUDGET;
    MeshApiStatus s = mesh_api_charge(c, work);
    if (s != MESH_OK)
        return s;
    for (size_t i = 0; i < leaves; ++i) {
        const MeshIntegerInput *parts[] = {&x->leaves[i].numerator, &x->leaves[i].denominator};
        for (size_t j = 0; j < 2; ++j) {
            size_t count = parts[j]->limb_count;
            if (!count)
                continue;
            if (!parts[j]->limbs)
                return MESH_INVALID;
            if (count > SIZE_MAX / 32)
                return MESH_RANGE;
            size_t width = (count - 1) * 32;
            if (width >= c->config.budget.max_coefficient_bits)
                return MESH_BUDGET;
            uint32_t top = parts[j]->limbs[count - 1];
            if (!top)
                return MESH_INVALID;
            for (; top; top >>= 1)
                ++width;
            if (bits < width)
                bits = width;
            if (j && width > 1 && !dd_add(denom, width, &denom))
                return MESH_RANGE;
        }
    }
    MeshMetadata m;
    MeshApiBound b;
    if (!dd_meta(domain, n, cap, leaves, bits, &m, &bytes) ||
        !dd_cost(n, cap, total, domain, bits, leaves, &b))
        return MESH_RANGE;
    m.factor_table_bits_upper = denom;
    s = dd_begin(c, b, cap, bits);
    if (s != MESH_OK)
        return s;
    MeshValue *v = NULL;
    void *mem = NULL;
    if (!dd_order(n, x->axis_ids, leaves, x->node_count, x->nodes))
        s = MESH_INVALID;
    if (s == MESH_OK)
        s = mesh_api_alloc(c, cap * sizeof(size_t), &mem);
    if (s == MESH_OK)
        s = dd_create(c, &m, bytes, x->axis_ids, &v);
    if (s == MESH_OK) {
        Diagram *d = v->data.native.payload;
        size_t *map = mem;
        for (size_t i = 0; i < leaves; ++i) {
            MeshNum num = {0};
            s = mesh_num_import(c, domain, &x->leaves[i], &num);
            if (s != MESH_OK)
                break;
            map[i] = intern(d, &num);
            mesh_num_clear(c, &num);
        }
        if (s == MESH_OK) {
            for (size_t i = 0; i < x->node_count; ++i) {
                MeshBddNode e = x->nodes[i];
                map[leaves + i] = dd_node(d, false, e.level, map[e.low], map[e.high]);
            }
            d->root = map[x->root];
            dd_publish(v);
            *out = v;
        } else
            mesh_value_release(v);
    }
    mesh_api_free(c, mem, cap * sizeof(size_t));
    mesh_api_end_kernel(c);
    return s;
}

static MeshApiStatus numeric_terminal(MeshContext *c, Diagram *a, Diagram *b, Diagram *z, size_t i, size_t j,
                                      MeshDomain domain, bool product, size_t *id)
{
    MeshNum v = {0};
    const MeshNum *x = &a->cells[i].number, *y = &b->cells[j].number;
    MeshApiStatus s = product ? mesh_num_mul(c, domain, x, y, &v) : mesh_num_add(c, domain, x, y, &v);
    if (s == MESH_OK)
        *id = intern(z, &v);
    mesh_num_clear(c, &v);
    return s;
}

/* A common denominator divides the product of the input denominators.
 * A sum over n free bits adds at most n bits of magnitude. Charge wider
 * cross products before rational normalization separately. */
typedef struct {
    MeshMetadata diagram;
    size_t payload, cells, bits;
} ApplyBound;

static MeshApiStatus estimate(const MeshBuiltinRoute *r, const MeshMetadata *const *in, const MeshRequest *req,
                              MeshMetadata *out, MeshApiBound *bound, ApplyBound *p)
{
    MeshDomain domain = in[0]->info.domain;
    size_t n = in[0]->layout[DD_AXES], cap = in[0]->layout[DD_CELLS], leaves = in[0]->layout[DD_LEAVES];
    size_t bits = in[0]->info.coefficient_bits_upper, denom = in[0]->factor_table_bits_upper;
    size_t unique = 0, ops = 1;
    if (!strcmp(r->operation_id, "function.evaluate")) {
        if (!dd_point(req, n))
            return MESH_INVALID;
        *out = mesh_native_scalar_metadata(domain, bits);
        cap = n;
    } else {
        if (req->attr_count)
            return MESH_INVALID;
        if (r->input_count == 2) {
            if (in[1]->info.domain != domain || in[1]->layout[DD_AXES] != n)
                return MESH_INVALID;
            const size_t rhs = in[1]->info.coefficient_bits_upper;
            const bool addition = !strcmp(r->operation_id, "function.add");
            /* Integer sums need one carry bit beyond the wider magnitude.
             * Products and the cross products of rational sums use both widths. */
            if (addition && domain == MESH_DOMAIN_Z)
                bits = bits > rhs ? bits : rhs;
            else if (!dd_add(bits, rhs, &bits))
                return MESH_RANGE;
            if (!dd_mul(cap, in[1]->layout[DD_CELLS], &cap) ||
                !dd_mul(leaves, in[1]->layout[DD_LEAVES], &leaves) ||
                !dd_add(denom, in[1]->factor_table_bits_upper, &denom) ||
                !dd_add(bits, addition, &bits) ||
                !dd_meta(domain, n, cap, leaves, bits, &p->diagram, &p->payload))
                return MESH_RANGE;
            p->diagram.factor_table_bits_upper = denom;
            unique = cap;
            ops = leaves;
        }
        if (r->output == MESH_KIND_ADD)
            *out = p->diagram;
        else {
            size_t sum_ops;
            if (!dd_add(bits, denom, &bits) || !dd_add(bits, n, &bits) ||
                !dd_mul(cap, 3, &sum_ops) || !dd_add(sum_ops, 2, &sum_ops) || !dd_add(ops, sum_ops, &ops))
                return MESH_RANGE;
            *out = mesh_native_scalar_metadata(domain, bits);
        }
    }
    p->cells = cap;
    p->bits = bits;
    if (domain == MESH_DOMAIN_Q && !dd_mul(bits, 2, &bits))
        return MESH_RANGE;
    return dd_cost(n, cap, unique, domain, bits, ops, bound) ? MESH_OK : MESH_RANGE;
}

static MeshApiStatus add_probe(const MeshBuiltinRoute *r, const MeshMetadata *const *in,
                               const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    ApplyBound p = {0};
    return estimate(r, in, req, out, bound, &p);
}

/* These temporaries leave scope after cleanup. Inline limbs have no owned
 * allocation and need no reset. */
static inline void clear_sum_temporary(MeshContext *c, MeshNum *number)
{
    if (number->numerator.heap || number->denominator.heap)
        mesh_num_clear(c, number);
}

static MeshApiStatus sum(MeshContext *c, Diagram *d, MeshDomain domain, MeshValue **out)
{
    void *mem = NULL;
    size_t bytes = d->used * sizeof(MeshNum);
    MeshApiStatus s = mesh_api_alloc(c, bytes, &mem);
    if (s != MESH_OK)
        return s;
    MeshNum *v = memset(mem, 0, bytes);
    for (size_t i = 0; i < d->used && s == MESH_OK; ++i) {
        MeshBddNode e = d->cells[i].edge;
        if (e.level == d->n) {
            s = mesh_num_copy(c, &d->cells[i].number, &v[i]);
            continue;
        }
        MeshNum low = {0}, high = {0};
        s = mesh_num_shift(c, &v[e.low], d->cells[e.low].edge.level - e.level - 1, &low);
        if (s == MESH_OK)
            s = mesh_num_shift(c, &v[e.high], d->cells[e.high].edge.level - e.level - 1, &high);
        if (s == MESH_OK)
            s = mesh_num_add(c, domain, &low, &high, &v[i]);
        clear_sum_temporary(c, &low);
        clear_sum_temporary(c, &high);
    }
    MeshNum result = {0};
    if (s == MESH_OK)
        s = mesh_num_shift(c, &v[d->root], d->cells[d->root].edge.level, &result);
    if (s == MESH_OK)
        s = mesh_native_number(c, domain, &result, out);
    clear_sum_temporary(c, &result);
    for (size_t i = 0; i < d->used; ++i)
        clear_sum_temporary(c, &v[i]);
    mesh_api_free(c, mem, bytes);
    return s;
}

static MeshApiStatus add_run(MeshContext *c, const MeshBuiltinRoute *r, const MeshValue *const *in,
                             const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *mi[] = {&in[0]->meta, r->input_count == 2 ? &in[1]->meta : NULL};
    MeshMetadata m;
    MeshApiBound bound;
    ApplyBound p = {0};
    MeshApiStatus s = estimate(r, mi, req, &m, &bound, &p);
    if (s != MESH_OK)
        return s;
    s = dd_begin(c, bound, p.cells, p.bits);
    if (s != MESH_OK)
        return s;
    Diagram *a = in[0]->data.native.payload;
    MeshDomain domain = m.info.domain;
    MeshValue *v = NULL;
    if (r->input_count == 2) {
        Diagram *b = in[1]->data.native.payload;
        if (memcmp(dd_axes(a), dd_axes(b), a->n * sizeof(uint64_t)))
            s = MESH_INVALID;
        else
            s = dd_create(c, &p.diagram, p.payload, dd_axes(a), &v);
        if (s == MESH_OK) {
            a = v->data.native.payload;
            s = dd_apply(c, in[0]->data.native.payload, b, a, domain,
                         strcmp(r->operation_id, "function.add") != 0, numeric_terminal);
        }
    }
    if (s == MESH_OK) {
        if (m.kind == MESH_KIND_ADD) {
            dd_publish(v);
            *out = v;
            v = NULL;
        } else if (!strcmp(r->operation_id, "function.evaluate"))
            s = dd_eval(c, a, domain, req, out);
        else
            s = sum(c, a, domain, out);
    }
    mesh_value_release(v);
    mesh_api_end_kernel(c);
    return s;
}

#define R(name, n, out) \
    {"S60", "S60.add." name ".v1", "function." name, n, {MESH_KIND_ADD, MESH_KIND_ADD}, \
     MESH_KIND_##out, MESH_PRECISION_EXACT, &mesh_add_module, false}
static const MeshBuiltinRoute routes[] = {
    R("add", 2, ADD), R("multiply", 2, ADD), R("evaluate", 1, NUM_Q), R("sum", 1, NUM_Q),
    R("weighted_sum", 2, NUM_Q)};
const MeshNativeModule mesh_add_module = {.routes = routes,
                                          .route_count = sizeof routes / sizeof routes[0],
                                          .import = import_add,
                                          .probe = add_probe,
                                          .run = add_run,
                                          .axis = dd_axis,
                                          .destroy = destroy_add};
