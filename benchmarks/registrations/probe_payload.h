/* Benchmark-only traversal of immutable values. Encode logical fields and
 * active cells. Native payloads may contain pointers, padding or spare cells. */
#include "specialists/algebra/expression_module.h"
#include "specialists/algebra/polynomial_module.h"
#include "specialists/algebra/separated_module.h"
#include "specialists/algebra/symbolic_module.h"
#include "specialists/discrete/diagrams.h"
#include "specialists/discrete/circuit.h"
#include "specialists/fields/grid_module.h"
#include "specialists/linear/bareiss.h"
#include "specialists/linear/inverse.h"
#include "specialists/linear/pattern.h"
#include "specialists/linear/tensor_module.h"
#include "specialists/process/process_module.h"

static uint64_t payload_bytes(uint64_t hash, const void *buffer, size_t count)
{
    const unsigned char *bytes = buffer;
    hash = hash_number(hash, count);
    for (size_t i = 0; i < count; ++i)
        hash = (hash ^ bytes[i]) * UINT64_C(1099511628211);
    return hash;
}

static uint64_t payload_words(uint64_t hash, const uint64_t *words, size_t count)
{
    hash = hash_number(hash, count);
    for (size_t i = 0; i < count; ++i)
        hash = hash_number(hash, words[i]);
    return hash;
}

static uint64_t payload_integer(uint64_t hash, const MeshInteger *integer)
{
    hash = hash_number(hash, (uint64_t)integer->sign);
    hash = hash_number(hash, integer->size);
    const uint32_t *limbs = integer->heap ? integer->heap : integer->small;
    for (size_t i = 0; i < integer->size; ++i)
        hash = hash_number(hash, limbs[i]);
    return hash;
}

static uint64_t payload_interval(uint64_t hash, MeshInterval interval)
{
    hash = hash_float(hash, interval.lower);
    return hash_float(hash, interval.upper);
}

static uint64_t payload_number(uint64_t hash, MeshDomain domain, const MeshNum *number)
{
    if (domain == MESH_DOMAIN_INTERVAL)
        return payload_interval(hash, number->interval);
    hash = hash_number(hash, number->positive_infinity);
    if (number->positive_infinity)
        return hash;
    hash = payload_integer(hash, &number->numerator);
    return payload_integer(hash, &number->denominator);
}

static uint64_t payload_numbers(uint64_t hash, MeshDomain domain, const MeshNum *cells, size_t count)
{
    hash = hash_number(hash, count);
    for (size_t i = 0; i < count; ++i)
        hash = payload_number(hash, domain, cells + i);
    return hash;
}

static uint64_t payload_signed(uint64_t hash, const int64_t *cells, size_t count)
{
    hash = hash_number(hash, count);
    for (size_t i = 0; i < count; ++i)
        hash = hash_number(hash, (uint64_t)cells[i]);
    return hash;
}

static bool payload_value(uint64_t *digest, const MeshValue *value)
{
    MeshMetadata metadata = value->meta;
    /* Piecewise derivative metadata caches origin residency in slot three. */
    if (metadata.kind == MESH_KIND_PIECEWISE)
        metadata.layout[3] = 0;
    uint64_t hash = hash_metadata(*digest, &metadata);
    void *native = value->meta.kind >= MESH_KIND_NUM_Z ? value->data.native.payload : NULL;
    const MeshDomain domain = value->meta.info.domain;
    const size_t *layout = value->meta.layout;
    switch (value->meta.kind) {
    case MESH_KIND_AFFINE:
    case MESH_KIND_MOMENTS_MODEL:
    case MESH_KIND_LINEAR_MODEL:
    case MESH_KIND_NONLINEAR:
    case MESH_KIND_PARITY_MODEL:
    case MESH_KIND_DYNAMICS_MODEL:
    case MESH_KIND_DYNAMICS_SUMMARY:
    case MESH_KIND_CALCULUS_MODEL:
    case MESH_KIND_MOD_AFFINE: {
        /* Encoders publish a self-contained byte representation under the
         * MeshCode contract. These bytes belong to the representation. */
        const MeshCode *code = value->data.code;
        hash = payload_bytes(hash, mesh_code_data(code), mesh_code_size(code));
        break;
    }
    case MESH_KIND_I64:
        hash = hash_number(hash, (uint64_t)value->data.integer);
        break;
    case MESH_KIND_COUNT:
        hash = hash_number(hash, value->data.count.count);
        for (size_t i = 0; i < value->data.count.count; ++i) {
            hash = hash_number(hash, (uint64_t)value->data.count.terms[i].coefficient);
            hash = hash_number(hash, value->data.count.terms[i].exponent);
        }
        break;
    case MESH_KIND_INTERVAL:
        hash = payload_interval(hash, value->data.interval);
        break;
    case MESH_KIND_TUPLE:
        hash = hash_number(hash, value->data.tuple.count);
        for (size_t i = 0; i < value->data.tuple.count; ++i)
            if (!payload_value(&hash, value->data.tuple.items[i]))
                return false;
        break;
    case MESH_KIND_NUM_Z:
    case MESH_KIND_NUM_Q:
    case MESH_KIND_NUM_NAT:
    case MESH_KIND_NUM_BOOL:
    case MESH_KIND_NUM_GF2:
    case MESH_KIND_NUM_MINPLUS:
        hash = payload_number(hash, domain, native);
        break;
    case MESH_KIND_NUM_VECTOR: {
        const uint64_t *ids = native;
        const size_t n = layout[MESH_VECTOR_LENGTH];
        hash = payload_words(hash, ids, n);
        hash = payload_numbers(hash, domain, (const MeshNum *)(const void *)(ids + n), n);
        break;
    }
    case MESH_KIND_U64_VECTOR:
        hash = payload_words(hash, native, layout[MESH_VECTOR_LENGTH]);
        break;
    case MESH_KIND_TT:
        hash = payload_words(hash, native, 3 * layout[MESH_AXIS_COUNT] + 1);
        hash = payload_numbers(hash, domain, mesh_tensor_cells(value), layout[MESH_TRAIN_CELLS]);
        break;
    case MESH_KIND_MPO:
        hash = payload_words(hash, native, 5 * layout[MESH_AXIS_COUNT] + 1);
        hash = payload_numbers(hash, domain, mesh_tensor_mpo_cells(value), layout[MESH_TRAIN_CELLS]);
        break;
    case MESH_KIND_KRONECKER:
        hash = payload_words(hash, native, 4 * layout[MESH_AXIS_COUNT]);
        hash = payload_numbers(hash, domain, mesh_tensor_kron_cells(value),
                               layout[MESH_PRODUCT_TERMS] * layout[MESH_PRODUCT_STRIDE]);
        break;
    case MESH_KIND_CP:
    case MESH_KIND_CP_TROPICAL:
        hash = payload_words(hash, native, 2 * layout[MESH_PRODUCT_AXES]);
        hash = payload_numbers(hash, domain, mesh_separated_factors(value),
                               layout[MESH_PRODUCT_TERMS] * layout[MESH_PRODUCT_STRIDE]);
        break;
    case MESH_KIND_GROUPED_PRODUCT: {
        const MeshAxisGroup *groups = mesh_separated_groups(value);
        for (size_t i = 0; i < layout[MESH_AXIS_GROUP_COUNT]; ++i) {
            hash = hash_number(hash, groups[i].id_base);
            hash = hash_number(hash, groups[i].count);
            hash = hash_number(hash, groups[i].arity);
        }
        hash = payload_numbers(hash, domain, mesh_separated_group_factors(value),
                               layout[MESH_PRODUCT_STRIDE]);
        break;
    }
    case MESH_KIND_LOW_RANK:
    case MESH_KIND_BANDED:
    case MESH_KIND_BOX:
    case MESH_KIND_AFFINE_BOUNDS:
        hash = payload_numbers(hash, domain, native, layout[MESH_MATRIX_CELLS]);
        break;
    case MESH_KIND_DESIGN_LOW_RANK:
    case MESH_KIND_WOODBURY:
        hash = payload_numbers(hash, domain, native, layout[MESH_NUMERIC_CELLS]);
        break;
    case MESH_KIND_AFFINE3:
        hash = payload_numbers(hash, domain, native, 12);
        break;
    case MESH_KIND_CSR:
        hash = hash_numbers(hash, native, layout[MESH_MATRIX_ROWS] + 1 + layout[MESH_CSR_NNZ]);
        hash = payload_numbers(hash, domain, mesh_matrix_csrvalues(value), layout[MESH_CSR_NNZ]);
        break;
    case MESH_KIND_RELATION: {
        const size_t rows = layout[MESH_RELATION_ROWS], columns = layout[MESH_RELATION_COLUMNS];
        const uint64_t *ids = native;
        hash = payload_words(hash, ids, rows + columns);
        hash = payload_numbers(hash, domain, (const MeshNum *)(const void *)(ids + rows + columns),
                               rows * columns);
        break;
    }
    case MESH_KIND_HISTOGRAM:
    case MESH_KIND_JET:
        hash = payload_numbers(hash, domain, native, layout[2]);
        break;
    case MESH_KIND_HMATRIX: {
        typedef struct {
            size_t rows, cols, src, dst;
            bool internal_src, internal_dst;
        } Step;
        const size_t count = value->meta.info.terms_upper;
        const MeshNum *cells = native;
        const Step *steps = (const Step *)(const void *)(cells + count);
        hash = payload_numbers(hash, domain, cells, count);
        for (size_t i = 0; i < layout[2]; ++i) {
            const Step *step = steps + i;
            const size_t fields[] = {step->rows, step->cols, step->src, step->dst,
                step->internal_src, step->internal_dst};
            hash = hash_numbers(hash, fields, sizeof fields / sizeof *fields);
        }
        break;
    }
    case MESH_KIND_REDUCED:
    case MESH_KIND_PRODUCT_TREE:
    case MESH_KIND_MOMENTS:
    case MESH_KIND_TRANSFER:
        hash = payload_numbers(hash, domain, native, value->meta.info.terms_upper);
        break;
    case MESH_KIND_UNIVARIATE: {
        const PolyTerm *terms = native;
        for (size_t i = 0; i < layout[MESH_POLYNOMIAL_TERMS]; ++i) {
            hash = hash_number(hash, terms[i].exponent);
            hash = payload_number(hash, domain, &terms[i].coefficient);
        }
        break;
    }
    case MESH_KIND_POLY_BOOL:
    case MESH_KIND_WALSH: {
        Symbolic *p = native;
        hash = payload_words(hash, mesh_symbolic_axes(p), p->n);
        hash = payload_words(hash, mesh_symbolic_masks(p), p->terms * p->words);
        hash = payload_numbers(hash, domain, mesh_symbolic_coeff(p), p->terms);
        break;
    }
    case MESH_KIND_EXPRESSION: {
        const Expression *p = native;
        const size_t head[] = {p->root, p->unit_power};
        hash = hash_numbers(hash, head, sizeof head / sizeof *head);
        hash = payload_words(hash, p->labels, layout[MESH_EXPR_INPUTS]);
        for (size_t i = 0; i < layout[MESH_EXPR_NODES]; ++i) {
            const ExprNode *node = p->nodes + i;
            const size_t fields[] = {node->op, node->first, node->second, node->used};
            hash = hash_numbers(hash, fields, sizeof fields / sizeof *fields);
            hash = hash_number(hash, (uint64_t)node->exponent);
            hash = payload_number(hash, domain, &node->constant);
        }
        break;
    }
    case MESH_KIND_ZDD:
    case MESH_KIND_ADD: {
        Diagram *p = native;
        hash = hash_number(hash, p->root);
        hash = hash_number(hash, p->used);
        hash = payload_words(hash, dd_axes(p), p->n);
        for (size_t i = 0; i < p->used; ++i) {
            MeshBddNode node = p->cells[i].edge;
            const size_t fields[] = {node.level, node.low, node.high};
            hash = hash_numbers(hash, fields, sizeof fields / sizeof *fields);
            if (value->meta.kind == MESH_KIND_ADD && node.level == p->n)
                hash = payload_number(hash, domain, &p->cells[i].number);
        }
        break;
    }
    case MESH_KIND_INVERSE: {
        const MeshInverse *p = native;
        if (!payload_value(&hash, p->a) || !payload_value(&hash, p->m))
            return false;
        break;
    }
    case MESH_KIND_INFERENCE_INPUT: {
        const Inference *p = native;
        hash = hash_number(hash, p->stride);
        hash = payload_words(hash, p->ids, p->n);
        hash = hash_numbers(hash, p->arity, p->n);
        hash = hash_numbers(hash, p->cut, p->cuts);
        for (size_t i = 0; i < p->bags; ++i) {
            const InferenceBag *b = p->bag + i;
            const size_t fields[] = {b->parent, b->child, b->sibling, b->factor, b->degree,
                b->count, b->cells, b->offset, b->shared, b->states, b->edge};
            for (size_t j = 0; j < sizeof fields / sizeof *fields; ++j)
                hash = hash_number(hash, fields[j] == SIZE_MAX ? UINT64_MAX : fields[j]);
            hash = hash_numbers(hash, b->axes, b->count);
            hash = hash_numbers(hash, b->separator, b->shared);
        }
        for (size_t i = 0; i < p->factors; ++i) {
            const InferenceFactor *f = p->factor + i;
            hash = hash_number(hash, f->count);
            hash = hash_number(hash, f->start);
            hash = hash_number(hash, f->next == SIZE_MAX ? UINT64_MAX : f->next);
            hash = hash_numbers(hash, f->axes, f->count);
        }
        hash = payload_numbers(hash, domain, p->table, p->initialized);
        break;
    }
    case MESH_KIND_DECOMPOSITION:
    case MESH_KIND_MESSAGES: {
        const InferenceCache *p = native;
        if (!payload_value(&hash, p->source))
            return false;
        hash = payload_numbers(hash, domain, p->cells, p->count);
        break;
    }
    case MESH_KIND_BLOCKS:
    case MESH_KIND_BAREISS:
    case MESH_KIND_QR: {
        const size_t count = value->meta.kind == MESH_KIND_QR ? value->meta.info.terms_upper
                                                            : layout[EXACT_CELLS];
        const MeshNum *cells = native;
        const size_t *indices = (const size_t *)(const void *)(cells + count);
        const size_t index_count = (value->data.native.bytes - count * sizeof *cells) / sizeof *indices;
        hash = payload_numbers(hash, domain, cells, count);
        hash = hash_numbers(hash, indices, index_count);
        break;
    }
    case MESH_KIND_PATTERN:
    case MESH_KIND_QR_SCHEDULE:
        hash = hash_numbers(hash, native, value->data.native.bytes / sizeof(size_t));
        break;
    case MESH_KIND_LDLT: {
        const size_t count = layout[PATTERN_N] + layout[PATTERN_EDGES];
        const MeshPattern pattern = mesh_pattern_view(value);
        hash = payload_numbers(hash, domain, native, count);
        hash = hash_numbers(hash, pattern.order, count + layout[PATTERN_N] + 1);
        break;
    }
    case MESH_KIND_MARKOV: {
        const Markov *p = native;
        hash = payload_numbers(hash, domain, p->values, p->n * (p->n + 1));
        break;
    }
    case MESH_KIND_DAG: {
        const Dag *p = native;
        const size_t shape[] = {p->vertices, p->edges, p->source, p->sink};
        hash = hash_numbers(hash, shape, sizeof shape / sizeof *shape);
        for (size_t i = 0; i < p->edges; ++i) {
            hash = hash_number(hash, p->data[i].from);
            hash = hash_number(hash, p->data[i].to);
            hash = hash_number(hash, (uint64_t)p->data[i].weight);
        }
        break;
    }
    case MESH_KIND_PGF:
        if (layout[PGF_INTERVAL_MODE]) {
            const IntervalPgf *p = native;
            hash = hash_number(hash, p->groups);
            for (size_t i = 0; i < p->groups; ++i) {
                hash = hash_number(hash, p->data[i].repeat);
                hash = payload_interval(hash, p->data[i].probability);
            }
        } else {
            const Pgf *p = native;
            hash = hash_number(hash, p->groups);
            for (size_t i = 0; i < p->groups; ++i) {
                hash = hash_number(hash, p->data[i].repeat);
                hash = hash_number(hash, p->data[i].numerator);
                hash = hash_number(hash, p->data[i].denominator);
            }
        }
        break;
    case MESH_KIND_RECURRENCE:
        if (layout[MESH_RECURRENCE_ENCODING] == MESH_RECURRENCE_NUMERIC) {
            const NumRecurrence *p = native;
            hash = hash_number(hash, p->generic);
            hash = payload_numbers(hash, domain, p->data, 2 * p->d);
        } else if (layout[MESH_RECURRENCE_ENCODING] == MESH_RECURRENCE_MODULAR) {
            const ModRecurrence *p = native;
            hash = hash_number(hash, p->generic);
            hash = hash_number(hash, p->modulus);
            hash = payload_words(hash, p->data, 2 * p->d);
        } else {
            const Recurrence *p = native;
            hash = hash_number(hash, p->generic);
            hash = payload_signed(hash, p->data, 2 * p->d);
        }
        break;
    case MESH_KIND_AUTOMATON:
        if (layout[MESH_AUTOMATON_WEIGHTED]) {
            const WeightedAutomaton *p = native;
            hash = payload_numbers(hash, domain, p->data, p->count);
        } else {
            const Automaton *p = native;
            hash = hash_number(hash, p->start);
            hash = hash_numbers(hash, p->data, p->states * p->alphabet + p->states);
        }
        break;
    case MESH_KIND_STATS:
        if (layout[MESH_STATS_NUMERIC]) {
            const NumericStats *p = native;
            hash = payload_numbers(hash, domain, p->data, 1 + p->d + p->d * p->d);
        } else {
            const Stats *p = native;
            hash = payload_signed(hash, p->data, 1 + p->d + p->d * p->d);
        }
        break;
    case MESH_KIND_COUNT_SPARSE: {
        typedef struct { uint64_t exponent; MeshNum coefficient; } DyadicTerm;
        const DyadicTerm *p = native;
        for (size_t i = 0; i < layout[0]; ++i) {
            hash = hash_number(hash, p[i].exponent);
            hash = payload_number(hash, MESH_DOMAIN_Z, &p[i].coefficient);
        }
        break;
    }
    case MESH_KIND_UNARY: {
        const size_t count = layout[MESH_AFFINE_INPUTS];
        const uint64_t *ids = native;
        hash = payload_words(hash, ids, count);
        hash = payload_bytes(hash, ids + count, count);
        break;
    }
    case MESH_KIND_AFFINE_GF2:
    case MESH_KIND_CONSTRAINTS: {
        const size_t rows = layout[MESH_AFFINE_OUTPUTS], columns = layout[MESH_AFFINE_INPUTS];
        const size_t bias_words = rows / 64 + (rows % 64 != 0);
        hash = payload_words(hash, native, columns + rows + rows * layout[MESH_AFFINE_WORDS] + bias_words);
        break;
    }
    case MESH_KIND_CONTROL_XOR:
        hash = payload_words(hash, native, layout[MESH_CONTROL_AXES] + layout[MESH_CONTROL_WORDS] *
                             (layout[MESH_CONTROL_BITS] + layout[MESH_CONTROL_CONTEXTS]));
        break;
    case MESH_KIND_PRODUCT_SET: {
        const uint64_t *words = native;
        const size_t n = layout[MESH_SET_AXES];
        hash = payload_words(hash, words, 3 * n + 1 + (size_t)words[3 * n]);
        break;
    }
    case MESH_KIND_BDD: {
        /* S32 layout. The last header word is capacity, used only for allocation. */
        typedef struct { size_t n, count, root, cap; } Bdd;
        const Bdd *p = native;
        const uint64_t *axes = (const uint64_t *)(const void *)(p + 1);
        const MeshBddNode *nodes = (const MeshBddNode *)(const void *)(axes + p->n);
        hash = hash_number(hash, p->root);
        hash = payload_words(hash, axes, p->n);
        for (size_t i = 0; i < p->count; ++i) {
            const size_t fields[] = {nodes[i].level, nodes[i].low, nodes[i].high};
            hash = hash_numbers(hash, fields, sizeof fields / sizeof *fields);
        }
        break;
    }
    case MESH_KIND_FIELD_MOD: {
        const uint32_t *cells = native;
        for (size_t i = 0; i < layout[0]; ++i)
            hash = hash_number(hash, cells[i]);
        break;
    }
    case MESH_KIND_INTERPOLANT:
        hash = payload_numbers(hash, domain, native, 2 * layout[0]);
        break;
    case MESH_KIND_POPULATION:
        hash = payload_words(hash, native, layout[0]);
        break;
    case MESH_KIND_ACTION:
        hash = hash_numbers(hash, native, layout[0] * layout[1]);
        break;
    case MESH_KIND_GRAPH_CSR: {
        typedef struct { size_t n, e; } Graph;
        const Graph *p = native;
        const size_t *indices = (const size_t *)(const void *)(p + 1);
        hash = hash_numbers(hash, indices, p->n + 1 + p->e);
        break;
    }
    case MESH_KIND_SCHUR:
        hash = payload_numbers(hash, domain, native, value->meta.schur.sizes[value->meta.schur.blocks]);
        break;
    case MESH_KIND_CONTINUOUS_CP: {
        const size_t axes = layout[MESH_CONTINUOUS_AXES], factors = layout[MESH_CONTINUOUS_FACTORS];
        const Continuous *p = native;
        const uint64_t *ids = (const uint64_t *)(const void *)((const unsigned char *)native +
                              sizeof(uint64_t));
        MeshValue *const *children = (MeshValue *const *)(const void *)(ids + axes);
        hash = hash_number(hash, p->bounded);
        hash = payload_words(hash, ids, axes);
        for (size_t i = 0; i < factors; ++i)
            if (!payload_value(&hash, children[i]))
                return false;
        if (p->bounded) {
            size_t offset = (axes + 1) * sizeof(uint64_t) + factors * sizeof(MeshValue *);
            const size_t align = _Alignof(MeshNum);
            offset += (align - offset % align) % align;
            const MeshNum *bounds = (const MeshNum *)(const void *)((const unsigned char *)native + offset);
            hash = payload_numbers(hash, domain, bounds, 2 * axes);
        }
        break;
    }
    case MESH_KIND_PIECEWISE: {
        typedef struct { size_t count; MeshValue *origin; } Piecewise;
        const Piecewise *p = native;
        const MeshNum *breaks = (const MeshNum *)(const void *)(p + 1);
        MeshValue *const *children = (MeshValue *const *)(const void *)(breaks + p->count + 1);
        hash = payload_numbers(hash, domain, breaks, p->count + 1);
        for (size_t i = 0; i < p->count; ++i)
            if (!payload_value(&hash, children[i]))
                return false;
        hash = hash_number(hash, p->origin != NULL);
        if (p->origin && !payload_value(&hash, p->origin))
            return false;
        break;
    }
    case MESH_KIND_FIELD_CP_TT: {
        typedef struct { MeshValue *value; uint64_t label; } Component;
        typedef struct { size_t count; Component entries[]; } FieldComponents;
        const FieldComponents *p = native;
        hash = hash_number(hash, p->count);
        for (size_t i = 0; i < p->count; ++i) {
            hash = hash_number(hash, p->entries[i].label);
            if (!payload_value(&hash, p->entries[i].value))
                return false;
        }
        break;
    }
    case MESH_KIND_AFFINE3_INSTANCES: {
        typedef struct { MeshValue *transform, *box; uint64_t repeats; } Group;
        const Group *groups = native;
        for (size_t i = 0; i < layout[0]; ++i) {
            hash = hash_number(hash, groups[i].repeats);
            if (!payload_value(&hash, groups[i].transform) || !payload_value(&hash, groups[i].box))
                return false;
        }
        break;
    }
    case MESH_KIND_GRID_STENCIL:
    case MESH_KIND_FILTER_KERNEL: {
        const Kernel *p = native;
        hash = hash_number(hash, p->boundary);
        for (size_t i = 0; i < layout[MESH_GRID_AXES]; ++i) {
            const GridAxis *axis = p->axes + i;
            hash = hash_number(hash, axis->id);
            hash = hash_number(hash, axis->length);
            hash = hash_number(hash, axis->taps);
            hash = payload_number(hash, domain, &axis->spacing);
            for (size_t j = 0; j < axis->taps; ++j) {
                hash = hash_number(hash, (uint64_t)axis->entries[j].offset);
                hash = payload_number(hash, domain, &axis->entries[j].weight);
            }
        }
        break;
    }
    case MESH_KIND_SEPARABLE_FIELD: {
        const Field *p = native;
        if (!payload_value(&hash, p->function))
            return false;
        break;
    }
    case MESH_KIND_WEIGHTED_DAG: {
        typedef struct { size_t from, to; MeshNum weight; } Edge;
        typedef struct { size_t n, e, ns, nt; MeshDomain domain; } WeightedDag;
        const WeightedDag *p = native;
        const Edge *edges = (const Edge *)(const void *)(p + 1);
        const size_t *terminals = (const size_t *)(const void *)(edges + p->e);
        for (size_t i = 0; i < p->e; ++i) {
            hash = hash_number(hash, edges[i].from);
            hash = hash_number(hash, edges[i].to);
            hash = payload_number(hash, domain, &edges[i].weight);
        }
        hash = hash_numbers(hash, terminals, p->ns + p->nt);
        break;
    }
    case MESH_KIND_FACTOR_GRAPH: {
        typedef struct { uint64_t id; size_t arity; } Axis;
        typedef struct { uint64_t scope; size_t size, start; } Factor;
        typedef struct {
            size_t n, f, k, total, max_cells, final_cells;
            MeshDomain domain;
            bool observable;
        } Graph;
        const Graph *p = native;
        const Axis *axes = (const Axis *)(const void *)(p + 1);
        const size_t *order = (const size_t *)(const void *)(axes + p->n);
        const Factor *factors = (const Factor *)(const void *)(order + p->k);
        hash = hash_number(hash, p->observable);
        for (size_t i = 0; i < p->n; ++i) {
            hash = hash_number(hash, axes[i].id);
            hash = hash_number(hash, axes[i].arity);
        }
        hash = hash_numbers(hash, order, p->k);
        for (size_t i = 0; i < p->f; ++i) {
            hash = hash_number(hash, factors[i].scope);
            hash = hash_number(hash, factors[i].size);
            hash = hash_number(hash, factors[i].start);
        }
        hash = payload_numbers(hash, domain, (const MeshNum *)(const void *)(factors + p->f), p->total);
        break;
    }
    case MESH_KIND_CIRCUIT: {
        const Circuit *p = native;
        hash = payload_words(hash, p->ids, p->n);
        hash = hash_numbers(hash, p->offset, p->n + 1);
        for (size_t i = 0; i < p->nodes; ++i) {
            const MeshCircuitNode *node = p->node + i;
            hash = hash_number(hash, node->op);
            if (node->op == MESH_CIRCUIT_DECISION)
                hash = hash_number(hash, node->axis);
            hash = hash_number(hash, node->count);
            hash = hash_numbers(hash, p->children + p->start[i], node->count);
        }
        hash = payload_numbers(hash, domain, p->weight, p->values + p->nodes + p->edges);
        hash = payload_number(hash, domain, &p->total);
        break;
    }
    case MESH_KIND_FRONTIER: {
        typedef struct {
            size_t n, values, count;
            MeshNum *weight;
            uint64_t *ids;
            size_t *arity, *forget, *base;
            MeshFrontierConstraint *table;
        } Frontier;
        const Frontier *p = native;
        hash = payload_words(hash, p->ids, p->n);
        hash = hash_numbers(hash, p->arity, p->n);
        hash = hash_numbers(hash, p->forget, p->n);
        hash = payload_numbers(hash, domain, p->weight, p->values);
        hash = hash_number(hash, p->count);
        for (size_t i = 0; i < p->count; ++i) {
            const MeshFrontierConstraint *constraint = p->table + i;
            hash = hash_number(hash, constraint->axis_count);
            hash = hash_numbers(hash, constraint->axes, constraint->axis_count);
            hash = payload_bytes(hash, constraint->allowed, constraint->entry_count);
        }
        break;
    }
    case MESH_KIND_SAMPLER: {
        typedef struct { MeshNum probability; size_t width; } Choice;
        typedef struct { MeshValue *circuit; size_t count, expected; Choice choices[]; } Sampler;
        const Sampler *p = native;
        if (!payload_value(&hash, p->circuit))
            return false;
        hash = hash_number(hash, p->count);
        hash = hash_number(hash, p->expected);
        for (size_t i = 0; i < p->count; ++i) {
            hash = payload_number(hash, domain, &p->choices[i].probability);
            hash = hash_number(hash, p->choices[i].width);
        }
        break;
    }
    case MESH_KIND_RANK1_FAMILY:
    case MESH_KIND_RANK1_RESPONSE:
    case MESH_KIND_RANK1_OBSERVABLE: {
        typedef struct { bool derivative, psd; size_t axis; MeshNum cells[]; } RankOne;
        const RankOne *p = native;
        hash = hash_number(hash, p->derivative);
        hash = hash_number(hash, p->psd);
        hash = hash_number(hash, p->axis);
        hash = payload_numbers(hash, domain, p->cells, layout[3]);
        break;
    }
    case MESH_KIND_NILPOTENT_FAMILY: {
        typedef struct { size_t col, variable; MeshNum coefficient; } Edge;
        typedef struct { size_t *offsets; MeshNum *forcing; Edge *edges; } Layered;
        const Layered *p = native;
        hash = hash_numbers(hash, p->offsets, layout[0] + 1);
        hash = payload_numbers(hash, domain, p->forcing, layout[0]);
        for (size_t i = 0; i < value->meta.info.terms_upper; ++i) {
            hash = hash_number(hash, p->edges[i].col);
            hash = hash_number(hash, p->edges[i].variable);
            hash = payload_number(hash, domain, &p->edges[i].coefficient);
        }
        break;
    }
    case MESH_KIND_POLYNOMIAL_VECTOR: {
        typedef struct { size_t *counts; uint64_t *supports; MeshNum *coefficients; } PolynomialVector;
        const PolynomialVector *p = native;
        const size_t words = layout[1] / 64 + (layout[1] % 64 != 0);
        for (size_t i = 0; i < layout[0]; ++i) {
            size_t offset = i * layout[3];
            hash = payload_words(hash, words ? p->supports + offset * words : NULL, p->counts[i] * words);
            hash = payload_numbers(hash, domain, p->coefficients + offset, p->counts[i]);
        }
        break;
    }
    case MESH_KIND_LUMPING: {
        typedef struct { MeshValue *chain; size_t block[]; } Partition;
        const Partition *p = native;
        if (!payload_value(&hash, p->chain))
            return false;
        hash = hash_numbers(hash, p->block, layout[0] + layout[1]);
        break;
    }
    case MESH_KIND_LAPLACIAN: {
        typedef struct { MeshValue *factor; size_t anchor; } Network;
        const Network *p = native;
        hash = hash_number(hash, p->anchor);
        if (!payload_value(&hash, p->factor))
            return false;
        break;
    }
    case MESH_KIND_SYLVESTER: {
        typedef struct { MeshValue *source; const MeshNum *basis, *inverse, *eigenvalues; } Spectrum;
        const Spectrum *p = native;
        if (!payload_value(&hash, p->source))
            return false;
        break;
    }
    case MESH_KIND_ROUNDING: {
        typedef struct { MeshValue *train; MeshNum error; } Rounded;
        const Rounded *p = native;
        if (!payload_value(&hash, p->train))
            return false;
        hash = payload_number(hash, domain, &p->error);
        break;
    }
    case MESH_KIND_HAAR: {
        typedef struct { size_t label; MeshNum value; } Coefficient;
        typedef struct { MeshNum squared_error; Coefficient entries[]; } Haar;
        const Haar *p = native;
        hash = payload_number(hash, domain, &p->squared_error);
        for (size_t i = 0; i < value->meta.info.terms_upper; ++i) {
            hash = hash_number(hash, p->entries[i].label);
            hash = payload_number(hash, domain, &p->entries[i].value);
        }
        break;
    }
    case MESH_KIND_SUPPORT: {
        typedef struct { MeshNum value; MeshNum direction[]; } Support;
        const Support *p = native;
        hash = payload_number(hash, domain, &p->value);
        hash = payload_numbers(hash, domain, p->direction, layout[0]);
        break;
    }
    default:
        return false;
    }
    *digest = hash;
    return true;
}

static bool fingerprint_value(const MeshValue *value, uint64_t *digest)
{
    *digest = UINT64_C(14695981039346656037);
    return payload_value(digest, value);
}
