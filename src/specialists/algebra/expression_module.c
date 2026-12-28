/* Validate the expression graph once and mark dependencies reachable from its root. Forward and
 * reverse differentiation share primal values and local slopes. */
#include "specialists/algebra/expression_module.h"

bool mesh_expression_is_binary(MeshExpressionOp op)
{
    return op >= MESH_EXPR_ADD && op <= MESH_EXPR_DIVIDE;
}

bool mesh_expression_has_child(MeshExpressionOp op)
{
    return op == MESH_EXPR_POWER || mesh_expression_is_binary(op);
}

static uint64_t exponent_magnitude(int64_t exponent)
{
    return exponent < 0 ? UINT64_C(0) - (uint64_t)exponent : (uint64_t)exponent;
}

static size_t power_bits(uint64_t magnitude)
{
    size_t bits = 0;
    for (; magnitude; magnitude >>= 1)
        ++bits;
    return bits;
}

static void *array(MeshContext *ctx, size_t count, size_t width, MeshApiStatus *status)
{
    if (*status != MESH_OK || !count)
        return NULL;
    size_t bytes;
    if (!mesh_api_mul_size(count, width, &bytes)) {
        *status = MESH_BUDGET;
        return NULL;
    }
    void *out = NULL;
#ifdef MESH_BENCH_RECOUNT
    if (mesh_api_v2(ctx))
        mesh_recount_expected(count * width);
#endif
    *status = mesh_api_charge(ctx, bytes);
    if (*status == MESH_OK)
        *status = mesh_api_alloc(ctx, bytes, &out);
    if (*status == MESH_OK)
        memset(out, 0, bytes);
    return out;
}

static size_t plus(size_t a, size_t b)
{
    size_t sum;
    return mesh_api_add_size(a, b, &sum) ? sum : SIZE_MAX;
}

static size_t times(size_t a, uint64_t b)
{
    size_t product;
    return b <= SIZE_MAX && mesh_api_mul_size(a, (size_t)b, &product) ? product : SIZE_MAX;
}

static size_t wider(size_t a, size_t b)
{
    return a > b ? a : b;
}

static size_t merged(size_t a, size_t b)
{
    if (!a || !b)
        return a ? a : b;
    return plus(plus(a, b), 1);
}

static size_t propagated(size_t a, size_t b)
{
    return a && b ? plus(a, b) : 0;
}

/* For each reverse edge, differentiate the product of adjoint and slope.
 * The second slope is cheap to recover, so reuse its cell for the tangent
 * of the adjoint after the forward pass. No additional import storage. */
static void reverse_bound(Growth *child, Growth parent, size_t slope, size_t change)
{
    child->adjoint = merged(child->adjoint, propagated(parent.adjoint, slope));
    child->second = merged(child->second, propagated(parent.second, slope));
    child->second = merged(child->second, propagated(parent.adjoint, change));
}

/* Multipliers for rational coefficient widths. Cross multiplication adds
 * operand widths; sums require one carry bit. Reverse adjoints from
 * multiple uses are bounded by the same addition rule. */
static void infer_bounds(const Expression *code, size_t n, Growth *growth, MeshMetadata *meta)
{
    size_t value_width = 1, derivative_width = 1, ops = 0;
    for (size_t i = 0; i < n; ++i) {
        const ExprNode *node = &code->nodes[i];
        if (!node->used)
            continue;
        Growth *cell = &growth[i];
        cell->value = 1;
        size_t node_ops = 2;
        if (node->op == MESH_EXPR_INPUT)
            cell->forward = 1;
        if (mesh_expression_has_child(node->op)) {
            const Growth a = growth[node->first];
            const Growth b = mesh_expression_is_binary(node->op) ? growth[node->second] : (Growth){0};
            /* One primal, local slopes, and at most two derivative updates. */
            node_ops = 7;
            switch (node->op) {
            case MESH_EXPR_ADD:
            case MESH_EXPR_SUBTRACT:
                cell->value = merged(a.value, b.value);
                cell->first = cell->second = 1;
                break;
            case MESH_EXPR_MULTIPLY:
                cell->value = plus(a.value, b.value);
                cell->first = b.value;
                cell->second = a.value;
                break;
            case MESH_EXPR_DIVIDE:
                cell->value = plus(a.value, b.value);
                cell->first = b.value;
                cell->second = plus(a.value, times(b.value, 2));
                node_ops = 10;
                break;
            case MESH_EXPR_POWER: {
                const uint64_t exponent = exponent_magnitude(node->exponent);
                const size_t exponent_bits = power_bits(exponent);
                /* The primal and slope each need at most two products per
                 * exponent bit, plus copies, scaling or reciprocal steps. */
                node_ops = 4 * exponent_bits + 10;
                if (exponent) {
                    cell->value = times(a.value, exponent);
                    cell->first = plus(exponent_bits, node->exponent < 0 ? plus(cell->value, a.value)
                                                                         : times(a.value, exponent - 1));
                }
                break;
            }
            default:
                break;
            }
            cell->forward = merged(propagated(a.forward, cell->first), propagated(b.forward, cell->second));
        }
        ops = plus(ops, node_ops);
        value_width = wider(value_width, cell->value);
        derivative_width = wider(derivative_width, wider(cell->first, cell->second));
        derivative_width = wider(derivative_width, cell->forward);
        cell->second = 0; /* Now available for the reverse sweep. */
    }
    growth[code->root].adjoint = 1;
    size_t all_inputs = 0, all_changes = 0, hvp_width = 1;
    for (size_t i = n; i-- > 0;) {
        const ExprNode *node = &code->nodes[i];
        const Growth cell = growth[i];
        if (!node->used)
            continue;
        derivative_width = wider(derivative_width, cell.adjoint);
        hvp_width = wider(hvp_width, cell.second);
        if (node->op == MESH_EXPR_INPUT) {
            all_inputs = merged(all_inputs, cell.adjoint);
            all_changes = merged(all_changes, cell.second);
        }
        if (!mesh_expression_has_child(node->op))
            continue;
        Growth *a = &growth[node->first];
        Growth *b = mesh_expression_is_binary(node->op) ? &growth[node->second] : NULL;
        size_t second = 1, da = 0, db = 0;
        if (node->op == MESH_EXPR_MULTIPLY) {
            second = a->value;
            da = b->forward;
            db = a->forward;
        } else if (node->op == MESH_EXPR_DIVIDE) {
            second = plus(cell.value, b->value);
            da = plus(b->forward, times(b->value, 2));
            db = plus(merged(cell.forward, plus(second, b->forward)), b->value);
        } else if (node->op == MESH_EXPR_POWER && node->exponent != 0 && node->exponent != 1) {
            /* e(e-1)x^(e-2) dx. Include room for the signed decrement. */
            da = plus(plus(cell.first, a->value),
                      plus(1 + power_bits(exponent_magnitude(node->exponent)), a->forward));
        }
        hvp_width = wider(hvp_width, wider(da, db));
        reverse_bound(a, cell, cell.first, da);
        if (b)
            reverse_bound(b, cell, second, db);
    }
    /* Private width multiplier for the S86 probe. */
    meta->factor_table_bits_upper = wider(hvp_width, all_changes);
    meta->layout[MESH_EXPR_VALUE_WIDTH] = value_width;
    meta->layout[MESH_EXPR_DERIVATIVE_WIDTH] = wider(value_width, wider(derivative_width, all_inputs));
    meta->axis_count_high = ops;
}

static void expression_destroy(MeshValue *value)
{
    Expression *code = value->data.native.payload;
    MeshContext *ctx = value->context;
    const size_t n = value->meta.layout[MESH_EXPR_NODES], inputs = value->meta.layout[MESH_EXPR_INPUTS];
    if (code->nodes) {
        for (size_t i = 0; i < n; ++i)
            mesh_num_clear(ctx, &code->nodes[i].constant);
    }
    mesh_api_free(ctx, code->nodes, n * sizeof *code->nodes);
    mesh_api_free(ctx, code->labels, inputs * sizeof *code->labels);
}

static MeshApiStatus expression_import(MeshContext *ctx, const char *format, const void *data, size_t size,
                            MeshValue **out)
{
    if (strcmp(format, "expression.dag@1"))
        return MESH_UNSUPPORTED;
    if (size != sizeof(MeshExpressionInput))
        return MESH_INVALID;
    const MeshExpressionInput *spec = data;
    const size_t n = spec->node_count, inputs = spec->input_count;
    const MeshDomain domain = spec->domain;
    if ((domain != MESH_DOMAIN_Q && domain != MESH_DOMAIN_INTERVAL) || !n || !spec->nodes || spec->root >= n)
        return MESH_INVALID;
    size_t total, nodes_bytes, labels_bytes, scan;
    if (!mesh_api_mul_size(n, sizeof(ExprNode), &nodes_bytes) ||
        !mesh_api_mul_size(inputs, sizeof(uint64_t), &labels_bytes) ||
        !mesh_api_add_size(nodes_bytes, labels_bytes, &total) ||
        !mesh_api_add_size(total, sizeof(Expression), &total) ||
        !mesh_api_mul_size(inputs, spec->input_ids ? inputs : 1, &scan) || !mesh_api_add_size(scan, n, &scan))
        return MESH_BUDGET;
    MeshMetadata meta = mesh_api_metadata(MESH_KIND_EXPRESSION, total, inputs, inputs);
    meta.info.domain = domain;
    meta.info.guarantee = domain == MESH_DOMAIN_INTERVAL ? MESH_PRECISION_ENCLOSED : MESH_PRECISION_EXACT;
    meta.info.terms_upper = n;
    meta.info.coefficient_bits_upper = 0;
    meta.layout[MESH_EXPR_NODES] = n;
    meta.layout[MESH_EXPR_INPUTS] = inputs;
    MeshValue *value = NULL;
    MeshApiStatus status = mesh_api_charge(ctx, scan);
    if (status == MESH_OK)
        status = mesh_native_new(ctx, &meta, sizeof(Expression), &value);
    if (status != MESH_OK)
        return status;
    Expression *code = value->data.native.payload;
    code->root = spec->root;
    code->nodes = array(ctx, n, sizeof *code->nodes, &status);
    code->labels = array(ctx, inputs, sizeof *code->labels, &status);
    for (size_t i = 0; status == MESH_OK && i < inputs; ++i) {
        code->labels[i] = spec->input_ids ? spec->input_ids[i] : i;
        if (spec->input_ids) {
            for (size_t j = 0; j < i; ++j)
                if (code->labels[i] == code->labels[j])
                    status = MESH_INVALID;
        }
    }
    size_t heap = 0;
    for (size_t i = 0; status == MESH_OK && i < n; ++i) {
        const MeshExpressionNode *node = &spec->nodes[i];
        ExprNode *entry = &code->nodes[i];
        if (node->op < MESH_EXPR_INPUT || node->op > MESH_EXPR_POWER ||
            (node->op == MESH_EXPR_INPUT && node->slot >= inputs) ||
            (mesh_expression_has_child(node->op) && node->left >= i) ||
            (mesh_expression_is_binary(node->op) && node->right >= i)) {
            status = MESH_INVALID;
            break;
        }
        entry->op = node->op;
        if (node->op == MESH_EXPR_INPUT)
            entry->first = node->slot;
        else if (mesh_expression_has_child(node->op))
            entry->first = node->left;
        if (mesh_expression_is_binary(node->op))
            entry->second = node->right;
        if (node->op == MESH_EXPR_POWER)
            entry->exponent = node->exponent;
        if (node->op == MESH_EXPR_CONSTANT) {
            status = mesh_num_import(ctx, domain, &node->constant, &entry->constant);
            if (!mesh_api_add_size(heap, mesh_num_heap_bytes(&entry->constant), &heap))
                status = MESH_BUDGET;
        }
    }
    if (status == MESH_OK) {
        size_t constants = 0, active = 0;
        code->nodes[code->root].used = true;
        for (size_t i = n; i-- > 0;) {
            ExprNode *node = &code->nodes[i];
            if (!node->used)
                continue;
            ++active;
            if (mesh_expression_has_child(node->op))
                code->nodes[node->first].used = true;
            if (mesh_expression_is_binary(node->op))
                code->nodes[node->second].used = true;
            if (node->op == MESH_EXPR_CONSTANT)
                constants = wider(constants, mesh_num_bits(domain, &node->constant));
        }
        const ExprNode *root = &code->nodes[code->root];
        code->unit_power =
            active == 2 && root->op == MESH_EXPR_POWER && code->nodes[root->first].op == MESH_EXPR_INPUT;
        Growth *growth = array(ctx, n, sizeof *growth, &status);
        if (status == MESH_OK)
            infer_bounds(code, n, growth, &value->meta);
        mesh_api_free(ctx, growth, n * sizeof *growth);
        value->meta.info.coefficient_bits_upper = constants;
        value->meta.exponent_upper = code->unit_power ? 1 : 0;
        if (!mesh_api_add_size(value->meta.retained_bytes, heap, &value->meta.retained_bytes) ||
            !mesh_api_add_size(value->meta.info.stored_bytes, heap, &value->meta.info.stored_bytes))
            status = MESH_BUDGET;
    }
    if (status == MESH_OK)
        *out = value;
    else
        mesh_value_release(value);
    return status;
}

static MeshApiStatus expression_axis(const MeshValue *value, const char *space, size_t i, MeshAxisGroup *out)
{
    if (strcmp(space, "domain"))
        return MESH_INVALID;
    if (i >= value->meta.layout[MESH_EXPR_INPUTS])
        return MESH_RANGE;
    const Expression *code = value->data.native.payload;
    *out = (MeshAxisGroup){code->labels[i], 1, 0};
    return MESH_OK;
}

static MeshApiStatus power_value(MeshContext *ctx, MeshDomain domain, const MeshNum *base, int64_t exponent,
                                 MeshNum *out)
{
    if (exponent >= 0)
        return mesh_num_pow(ctx, domain, base, (uint64_t)exponent, out);
    MeshNum positive = {0}, one = {0};
    MeshApiStatus status = mesh_num_pow(ctx, domain, base, exponent_magnitude(exponent), &positive);
    if (status == MESH_OK)
        status = mesh_num_i64(ctx, domain, 1, &one);
    if (status == MESH_OK)
        status = mesh_num_div(ctx, domain, &one, &positive, out);
    mesh_num_clear(ctx, &positive);
    mesh_num_clear(ctx, &one);
    return status;
}

MeshApiStatus mesh_expression_primal(MeshContext *ctx, MeshDomain domain, const ExprNode *node,
                                     const MeshNum *point, const MeshNum *values, MeshNum *out)
{
    switch (node->op) {
    case MESH_EXPR_INPUT:
        return mesh_num_copy(ctx, &point[node->first], out);
    case MESH_EXPR_CONSTANT:
        return mesh_num_copy(ctx, &node->constant, out);
    case MESH_EXPR_ADD:
        return mesh_num_add(ctx, domain, &values[node->first], &values[node->second], out);
    case MESH_EXPR_SUBTRACT:
        return mesh_num_sub(ctx, domain, &values[node->first], &values[node->second], out);
    case MESH_EXPR_MULTIPLY:
        return mesh_num_mul(ctx, domain, &values[node->first], &values[node->second], out);
    case MESH_EXPR_DIVIDE:
        return mesh_num_div(ctx, domain, &values[node->first], &values[node->second], out);
    case MESH_EXPR_POWER:
        return power_value(ctx, domain, &values[node->first], node->exponent, out);
    }
    return MESH_INTERNAL;
}

static MeshApiStatus power_slope(MeshContext *ctx, MeshDomain d, const MeshNum *base,
                                 const MeshNum *primal_value, int64_t exponent, MeshNum *out)
{
    if (!exponent)
        return mesh_num_i64(ctx, d, 0, out);
    MeshNum p = {0}, e = {0};
    MeshApiStatus status = mesh_num_i64(ctx, d, exponent, &e);
    if (status == MESH_OK)
        status = exponent < 0 ? mesh_num_div(ctx, d, primal_value, base, &p)
                              : mesh_num_pow(ctx, d, base, (uint64_t)(exponent - 1), &p);
    if (status == MESH_OK)
        status = mesh_num_mul(ctx, d, &p, &e, out);
    mesh_num_clear(ctx, &p);
    mesh_num_clear(ctx, &e);
    return status;
}

MeshApiStatus mesh_expression_slopes(MeshContext *ctx, MeshDomain d, const ExprNode *node,
                                     const MeshNum *values, size_t at, MeshNum *first, MeshNum *second)
{
    const MeshNum *a = &values[node->first];
    const MeshNum *b = mesh_expression_is_binary(node->op) ? &values[node->second] : NULL;
    MeshApiStatus status;
    switch (node->op) {
    case MESH_EXPR_ADD:
    case MESH_EXPR_SUBTRACT:
        status = mesh_num_i64(ctx, d, 1, first);
        if (status == MESH_OK)
            status = mesh_num_i64(ctx, d, node->op == MESH_EXPR_ADD ? 1 : -1, second);
        return status;
    case MESH_EXPR_MULTIPLY:
        status = mesh_num_copy(ctx, b, first);
        if (status == MESH_OK)
            status = mesh_num_copy(ctx, a, second);
        return status;
    case MESH_EXPR_DIVIDE: {
        MeshNum one = {0}, quotient = {0};
        status = mesh_num_i64(ctx, d, 1, &one);
        if (status == MESH_OK)
            status = mesh_num_div(ctx, d, &one, b, first);
        /* Reuse a/b to avoid an interval underflow or overflow in b*b. */
        if (status == MESH_OK)
            status = mesh_num_div(ctx, d, &values[at], b, &quotient);
        if (status == MESH_OK)
            status = mesh_num_neg(ctx, d, &quotient, second);
        mesh_num_clear(ctx, &one);
        mesh_num_clear(ctx, &quotient);
        return status;
    }
    case MESH_EXPR_POWER:
        return power_slope(ctx, d, a, &values[at], node->exponent, first);
    default:
        return MESH_INTERNAL;
    }
}

MeshApiStatus mesh_expression_accumulate(MeshContext *ctx, MeshDomain d, MeshNum *out,
                                         const MeshNum *increment)
{
    MeshNum updated = {0};
    MeshApiStatus status = mesh_num_add(ctx, d, out, increment, &updated);
    if (status == MESH_OK) {
        mesh_num_clear(ctx, out);
        *out = updated;
    }
    return status;
}

MeshApiStatus mesh_expression_accumulate_product(MeshContext *ctx, MeshDomain d, MeshNum *out,
                                                 const MeshNum *x, const MeshNum *y)
{
    MeshNum product = {0};
    MeshApiStatus status = mesh_num_mul(ctx, d, x, y, &product);
    if (status == MESH_OK)
        status = mesh_expression_accumulate(ctx, d, out, &product);
    mesh_num_clear(ctx, &product);
    return status;
}

static ExprMode mode(const MeshRequest *request)
{
    if (!strcmp(request->operation_id, "calculus.directional_derivative"))
        return FORWARD;
    if (!strcmp(request->operation_id, "calculus.gradient"))
        return GRADIENT;
    if (!strcmp(request->operation_id, "calculus.vjp"))
        return VJP;
    return EVALUATE;
}

static bool compatible(MeshDomain model, MeshDomain value)
{
    return model == value || (model == MESH_DOMAIN_Q && (value == MESH_DOMAIN_Z || value == MESH_DOMAIN_NAT));
}

static MeshApiStatus expression_probe(const MeshBuiltinRoute *route, const MeshMetadata *const *in,
                           const MeshRequest *request, MeshMetadata *out, MeshApiBound *bound)
{
    const size_t n = in[0]->layout[MESH_EXPR_NODES], slots = in[0]->layout[MESH_EXPR_INPUTS];
    const MeshDomain domain = in[0]->info.domain;
    const ExprMode what = mode(request);
    if (request->attr_count || in[1]->layout[MESH_VECTOR_LENGTH] != slots ||
        !compatible(domain, in[1]->info.domain))
        return MESH_INVALID;
    if (what == FORWARD &&
        (in[2]->layout[MESH_VECTOR_LENGTH] != slots || !compatible(domain, in[2]->info.domain)))
        return MESH_INVALID;
    if (what == VJP && !compatible(domain, in[2]->info.domain))
        return MESH_INVALID;
    size_t width = wider(1, wider(in[0]->info.coefficient_bits_upper, in[1]->info.coefficient_bits_upper));
    if (route->input_count == 3)
        width = wider(width, in[2]->info.coefficient_bits_upper);
    const bool units =
        domain == MESH_DOMAIN_Q && in[0]->exponent_upper && in[1]->info.coefficient_bits_upper <= 1;
    size_t bits;
    if (domain == MESH_DOMAIN_INTERVAL)
        bits = 64;
    else if (units)
        bits = what == EVALUATE ? 1 : plus(width, 66);
    else
        bits = times(width,
                     in[0]->layout[what == EVALUATE ? MESH_EXPR_VALUE_WIDTH : MESH_EXPR_DERIVATIVE_WIDTH]);
    if (bits == SIZE_MAX)
        return MESH_BUDGET;
    MeshApiStatus status = MESH_OK;
    if (what == GRADIENT || what == VJP) {
        status = mesh_vector_metadata(domain, slots, bits, out);
    } else {
        *out = mesh_native_scalar_metadata(domain, bits);
        if (what == FORWARD) {
            const MeshMetadata scalar = *out;
            *out = mesh_api_metadata(MESH_KIND_TUPLE, 0, 0, 0);
            out->info.domain = domain;
            out->info.guarantee = in[0]->info.guarantee;
            out->info.coefficient_bits_upper = bits;
            if (!mesh_api_add_size(out->retained_bytes, times(scalar.retained_bytes, 2),
                                   &out->retained_bytes))
                return MESH_BUDGET;
        }
    }
    if (status != MESH_OK)
        return status;
    size_t work, temp, cells, limbs, array_bytes;
    const size_t scalar_ops = units ? times(n, 16) : (size_t)in[0]->axis_count_high;
    const size_t ops = plus(scalar_ops, plus(times(n, 2), plus(slots, 8)));
    if (!mesh_num_bound(domain, bits, &work, &temp) ||
        !mesh_api_mul_size(n, what == EVALUATE ? 1 : 2, &cells) ||
        !mesh_num_heap_bound(domain, bits, cells, &limbs) ||
        !mesh_api_mul_size(cells, sizeof(MeshNum), &array_bytes) ||
        !mesh_api_add_size(array_bytes, limbs, &array_bytes) || !mesh_api_mul_size(work, ops, &work) ||
        !mesh_api_add_size(work, array_bytes, &work) ||
        !mesh_api_add_size(work, out->retained_bytes, &work) || !mesh_api_add_size(work, 1024, &work) ||
        !mesh_api_mul_size(temp, 12, &temp) || !mesh_api_add_size(temp, out->retained_bytes, &temp) ||
        !mesh_api_add_size(temp, array_bytes, &temp))
        return MESH_BUDGET;
    *bound = (MeshApiBound){work, temp};
    return MESH_OK;
}

MeshApiStatus mesh_expression_labelled(const MeshValue *point, const Expression *code, const MeshNum **numbers)
{
    size_t length;
    const uint64_t *labels;
    MeshApiStatus status = mesh_vector_view(point, &length, &labels, numbers);
    if (status != MESH_OK)
        return status;
    for (size_t i = 0; i < length; ++i)
        if (labels[i] != code->labels[i])
            return MESH_INVALID;
    return MESH_OK;
}

static void clear_array(MeshContext *ctx, MeshNum *items, size_t n)
{
    if (!items)
        return;
    for (size_t i = 0; i < n; ++i)
        mesh_num_clear(ctx, &items[i]);
    mesh_api_free(ctx, items, n * sizeof *items);
}

static MeshApiStatus expression_run(MeshContext *ctx, const MeshBuiltinRoute *route,
                                    const MeshValue *const *in, const MeshRequest *request, MeshValue **out)
{
    const MeshMetadata *inputs[] = {&in[0]->meta, &in[1]->meta,
                                    route->input_count == 3 ? &in[2]->meta : NULL};
    MeshMetadata meta;
    MeshApiBound bound;
    MeshApiStatus status = expression_probe(route, inputs, request, &meta, &bound);
    if (status == MESH_OK)
        status = mesh_api_admit(ctx, bound.work, bound.live_bytes);
    if (status == MESH_OK)
        status = mesh_api_begin_kernel(ctx, bound.work);
    if (status != MESH_OK)
        return status;
    const Expression *code = in[0]->data.native.payload;
    const size_t n = in[0]->meta.layout[MESH_EXPR_NODES], slots = in[0]->meta.layout[MESH_EXPR_INPUTS];
    const MeshDomain domain = in[0]->meta.info.domain;
    const ExprMode what = mode(request);
    const MeshNum *point = NULL, *directions = NULL;
    MeshNum seed = {0};
    status = mesh_expression_labelled(in[1], code, &point);
    if (status == MESH_OK && what == FORWARD)
        status = mesh_expression_labelled(in[2], code, &directions);
    if (status == MESH_OK && what == VJP)
        status = mesh_native_read_number(in[2], &seed);
    MeshNum *values = array(ctx, n, sizeof *values, &status);
    MeshNum *derivatives = what == EVALUATE ? NULL : array(ctx, n, sizeof *derivatives, &status);
    for (size_t i = 0; status == MESH_OK && i < n; ++i) {
        const ExprNode *node = &code->nodes[i];
        if (!node->used)
            continue;
        status = mesh_expression_primal(ctx, domain, node, point, values, &values[i]);
        if (status == MESH_OK && what == FORWARD)
            status = mesh_expression_propagate_forward(ctx, domain, node, values, directions, i, derivatives);
    }
    if (status == MESH_OK && what == EVALUATE) {
        status = mesh_native_number(ctx, domain, &values[code->root], out);
    } else if (status == MESH_OK && what == FORWARD) {
        status = mesh_expression_make_dual(ctx, domain, &values[code->root], &derivatives[code->root], out);
    } else if (status == MESH_OK) {
        MeshValue *vector = NULL;
        uint64_t *axes;
        MeshNum *gradient;
        status = mesh_vector_new(ctx, &meta, &vector, &axes, &gradient);
        if (status == MESH_OK && slots)
            memcpy(axes, code->labels, slots * sizeof *axes);
        if (status == MESH_OK)
            status = mesh_expression_propagate_reverse(ctx, domain, code, n, values,
                                                       what == VJP ? &seed : NULL, derivatives, gradient);
        if (status == MESH_OK)
            *out = vector;
        else
            mesh_value_release(vector);
    }
    clear_array(ctx, derivatives, n);
    clear_array(ctx, values, n);
    mesh_api_end_kernel(ctx);
    return status;
}

static const MeshBuiltinRoute routes[] = {
    {"S45",
     "S45.expression.evaluate.v1",
     "expression.evaluate",
     2,
     {MESH_KIND_EXPRESSION, MESH_KIND_NUM_VECTOR},
     MESH_KIND_NUM_Q,
     MESH_PRECISION_EXACT,
     &mesh_expression_module,
     false},
    {"S45",
     "S45.expression.forward.v1",
     "calculus.directional_derivative",
     3,
     {MESH_KIND_EXPRESSION, MESH_KIND_NUM_VECTOR, MESH_KIND_NUM_VECTOR},
     MESH_KIND_TUPLE,
     MESH_PRECISION_EXACT,
     &mesh_expression_module,
     false},
    {"S46",
     "S46.expression.gradient.v1",
     "calculus.gradient",
     2,
     {MESH_KIND_EXPRESSION, MESH_KIND_NUM_VECTOR},
     MESH_KIND_NUM_VECTOR,
     MESH_PRECISION_EXACT,
     &mesh_expression_module,
     false},
    {"S46",
     "S46.expression.vjp.v1",
     "calculus.vjp",
     3,
     {MESH_KIND_EXPRESSION, MESH_KIND_NUM_VECTOR, MESH_KIND_NUM_Q},
     MESH_KIND_NUM_VECTOR,
     MESH_PRECISION_EXACT,
     &mesh_expression_module,
     false},
    {"S46",
     "S46.expression.vjp.interval.v1",
     "calculus.vjp",
     3,
     {MESH_KIND_EXPRESSION, MESH_KIND_NUM_VECTOR, MESH_KIND_INTERVAL},
     MESH_KIND_NUM_VECTOR,
     MESH_PRECISION_ENCLOSED,
     &mesh_expression_module,
     false},
};

const MeshNativeModule mesh_expression_module = {
    .routes = routes,
    .route_count = sizeof routes / sizeof routes[0],
    .import = expression_import,
    .probe = expression_probe,
    .run = expression_run,
    .axis = expression_axis,
    .destroy = expression_destroy,
};
