/* Coordinate separable grid and filter routes. The compact kernels and explicit output have
 * different storage costs. */
#include "specialists/fields/grid_module.h"

static MeshApiStatus grid_axis(const MeshValue *value, const char *space, size_t i, MeshAxisGroup *out);

static bool grid_domain(MeshDomain domain)
{
    return domain == MESH_DOMAIN_Q || domain == MESH_DOMAIN_INTERVAL;
}

static MeshPrecision precision(MeshDomain domain)
{
    return domain == MESH_DOMAIN_INTERVAL ? MESH_PRECISION_ENCLOSED : MESH_PRECISION_EXACT;
}

void *mesh_grid_array(MeshContext *ctx, size_t count, size_t width, MeshApiStatus *status)
{
    if (*status != MESH_OK || !count)
        return NULL;
    size_t bytes;
    if (!mesh_api_mul_size(count, width, &bytes)) {
        *status = MESH_BUDGET;
        return NULL;
    }
    void *storage = NULL;
#ifdef MESH_BENCH_RECOUNT
    mesh_recount_expected(count * width);
#endif
    *status = mesh_api_charge(ctx, bytes);
    if (*status == MESH_OK)
        *status = mesh_api_alloc(ctx, bytes, &storage);
    if (*status == MESH_OK)
        memset(storage, 0, bytes);
    return storage;
}

static void grid_destroy(MeshValue *value)
{
    if (value->meta.kind == MESH_KIND_SEPARABLE_FIELD) {
        mesh_value_release(((Field *)value->data.native.payload)->function);
        return;
    }
    Kernel *kernel = value->data.native.payload;
    MeshContext *ctx = value->context;
    if (!kernel->axes)
        return;
    for (size_t i = 0; i < value->meta.layout[MESH_GRID_AXES]; ++i) {
        GridAxis *axis = &kernel->axes[i];
        mesh_num_clear(ctx, &axis->spacing);
        if (axis->entries) {
            for (size_t j = 0; j < axis->taps; ++j)
                mesh_num_clear(ctx, &axis->entries[j].weight);
            mesh_api_free(ctx, axis->entries, axis->taps * sizeof *axis->entries);
        }
    }
    mesh_api_free(ctx, kernel->axes, value->meta.layout[MESH_GRID_AXES] * sizeof *kernel->axes);
}

static MeshApiStatus import_kernel(MeshContext *ctx, MeshKind kind, const MeshGridKernelInput *spec,
                                   MeshValue **out)
{
    if (!grid_domain(spec->domain) || !spec->axis_count || !spec->axes ||
        (kind == MESH_KIND_FILTER_KERNEL && (spec->axis_count < 2 || spec->axis_count > 3)) ||
        (spec->boundary != MESH_BOUNDARY_ZERO && spec->boundary != MESH_BOUNDARY_PERIODIC))
        return MESH_INVALID;
    const size_t n = spec->axis_count;
    size_t work;
    if (!mesh_api_mul_size(n, n, &work))
        return MESH_BUDGET;
#ifdef MESH_BENCH_RECOUNT
    /* A visit for each axis and two visits for each unordered pair. */
    mesh_recount_expected(n + n * (n - 1));
#endif
    MeshApiStatus status = mesh_api_charge(ctx, work);
    MeshMetadata meta = mesh_api_metadata(kind, sizeof(Kernel), n, n);
    meta.info.domain = spec->domain;
    meta.info.guarantee = precision(spec->domain);
    meta.info.coefficient_bits_upper = 0;
    meta.layout[MESH_GRID_AXES] = n;
    MeshValue *value = NULL;
    if (status == MESH_OK)
        status = mesh_native_new(ctx, &meta, sizeof(Kernel), &value);
    if (status != MESH_OK)
        return status;
    Kernel *kernel = value->data.native.payload;
    kernel->boundary = spec->boundary;
    kernel->axes = mesh_grid_array(ctx, n, sizeof *kernel->axes, &status);
    size_t sum = 0, max_taps = 0, local_dense = 0, bits = 0, total = 0, heap = 0;
    for (size_t i = 0; status == MESH_OK && i < n; ++i) {
        const MeshGridKernelAxis *src = &spec->axes[i];
        GridAxis *axis = &kernel->axes[i];
        if (!src->length || src->length > SIZE_MAX || (src->tap_count && (!src->offsets || !src->weights))) {
            status = MESH_INVALID;
            break;
        }
        axis->id = src->axis_id;
        axis->length = (size_t)src->length;
        axis->taps = src->tap_count;
        for (size_t j = 0; j < i; ++j)
            if (kernel->axes[j].id == axis->id)
                status = MESH_INVALID;
        if (status != MESH_OK)
            break;
        if (!mesh_api_add_size(sum, axis->length, &sum) || !mesh_api_add_size(total, axis->taps, &total) ||
            total > ctx->config.budget.max_terms) {
            status = MESH_BUDGET;
            break;
        }
        size_t square;
        if (!mesh_api_mul_size(axis->length, axis->length, &square) ||
            !mesh_api_add_size(local_dense, square, &local_dense))
            local_dense = SIZE_MAX;
        if (axis->taps > max_taps)
            max_taps = axis->taps;
        if (kind == MESH_KIND_GRID_STENCIL) {
            status = mesh_num_import(ctx, spec->domain, &src->spacing, &axis->spacing);
            const bool positive = spec->domain == MESH_DOMAIN_Q ? axis->spacing.numerator.sign > 0
                                                                : axis->spacing.interval.lower > 0.0;
            if (status == MESH_OK && !positive)
                status = MESH_GUARANTEE;
            if (!mesh_api_add_size(heap, mesh_num_heap_bytes(&axis->spacing), &heap))
                status = MESH_BUDGET;
        }
        axis->entries = mesh_grid_array(ctx, axis->taps, sizeof *axis->entries, &status);
        for (size_t j = 0; status == MESH_OK && j < axis->taps; ++j) {
            Tap *tap = &axis->entries[j];
            tap->offset = src->offsets[j];
            status = mesh_num_import(ctx, spec->domain, &src->weights[j], &tap->weight);
            const size_t width = mesh_num_bits(spec->domain, &tap->weight);
            if (width > bits)
                bits = width;
            if (!mesh_api_add_size(heap, mesh_num_heap_bytes(&tap->weight), &heap))
                status = MESH_BUDGET;
        }
    }
    if (status == MESH_OK) {
        size_t axes, taps;
        if (!mesh_api_mul_size(n, sizeof(GridAxis), &axes) || !mesh_api_mul_size(total, sizeof(Tap), &taps) ||
            !mesh_api_add_size(axes, taps, &axes) || !mesh_api_add_size(axes, heap, &axes) ||
            !mesh_api_add_size(value->meta.retained_bytes, axes, &value->meta.retained_bytes))
            status = MESH_BUDGET;
        value->meta.info.stored_bytes = value->meta.retained_bytes - sizeof *value;
        value->meta.info.coefficient_bits_upper = bits;
        value->meta.info.terms_upper = total;
        value->meta.layout[MESH_GRID_LENGTH_SUM] = sum;
        value->meta.layout[MESH_GRID_MAX_TAPS] = max_taps;
        value->meta.layout[MESH_GRID_DENSE_CELLS] = local_dense;
    }
    if (status == MESH_OK)
        *out = value;
    else
        mesh_value_release(value);
    return status;
}

static MeshApiStatus grid_import(MeshContext *ctx, const char *id, const void *input, size_t size,
                                 MeshValue **out)
{
    if (!strcmp(id, "field.separable_discrete@1")) {
        if (size != sizeof(MeshSeparableFieldInput))
            return MESH_INVALID;
        const MeshValue *cp = ((const MeshSeparableFieldInput *)input)->function;
        if (!cp || cp->context != ctx || cp->meta.kind != MESH_KIND_CP ||
            cp->meta.layout[MESH_PRODUCT_AXES] < 2 || cp->meta.layout[MESH_PRODUCT_AXES] > 3 ||
            !grid_domain(cp->meta.info.domain))
            return MESH_INVALID;
        return mesh_grid_wrap_field(ctx, (MeshValue *)cp, out);
    }
    const bool stencil = !strcmp(id, "linear.grid_stencil@1"),
               filter = !strcmp(id, "signal.separable_kernel@1");
    if (!stencil && !filter)
        return MESH_UNSUPPORTED;
    if (size != sizeof(MeshGridKernelInput))
        return MESH_INVALID;
    return import_kernel(ctx, stencil ? MESH_KIND_GRID_STENCIL : MESH_KIND_FILTER_KERNEL, input, out);
}

static MeshApiStatus grid_axis(const MeshValue *value, const char *space, size_t i, MeshAxisGroup *out)
{
    if (value->meta.kind == MESH_KIND_SEPARABLE_FIELD) {
        return mesh_value_axis_group(((const Field *)value->data.native.payload)->function, space, i, out);
    }
    if ((strcmp(space, "domain") && strcmp(space, "input") && strcmp(space, "output")) ||
        i >= value->meta.layout[MESH_GRID_AXES])
        return MESH_INVALID;
    const GridAxis *axis_data = &((const Kernel *)value->data.native.payload)->axes[i];
    *out = (MeshAxisGroup){axis_data->id, 1, axis_data->length};
    return MESH_OK;
}

/* An unrepresentable signed sum never occurs in index arithmetic. A
 * periodic large offset is reduced before it is added or subtracted. */
bool mesh_grid_neighbor(const Kernel *kernel, size_t n, size_t j, int64_t offset, bool convolution,
                        size_t *result)
{
    const bool backwards = (offset < 0) != convolution;
    const uint64_t distance = offset < 0 ? UINT64_C(0) - (uint64_t)offset : (uint64_t)offset;
    if (kernel->boundary == MESH_BOUNDARY_ZERO) {
        if (backwards) {
            if (distance > j)
                return false;
            *result = j - (size_t)distance;
        } else {
            if (distance >= n - j)
                return false;
            *result = j + (size_t)distance;
        }
    } else {
        const size_t shift = (size_t)(distance % n);
        if (backwards)
            *result = shift > j ? n - (shift - j) : j - shift;
        else
            *result = shift >= n - j ? shift - (n - j) : j + shift;
    }
    return true;
}

MeshApiStatus mesh_grid_add_to(MeshContext *ctx, MeshDomain d, MeshNum *total, const MeshNum *x)
{
    MeshNum sum = {0};
    MeshApiStatus status = mesh_num_add(ctx, d, total, x, &sum);
    if (status == MESH_OK) {
        mesh_num_clear(ctx, total);
        *total = sum;
    }
    return status;
}

MeshApiStatus mesh_grid_add_product(MeshContext *ctx, MeshDomain d, MeshNum *total, const MeshNum *x,
                                    const MeshNum *y)
{
    MeshNum product = {0};
    MeshApiStatus status = mesh_num_mul(ctx, d, x, y, &product);
    if (status == MESH_OK)
        status = mesh_grid_add_to(ctx, d, total, &product);
    mesh_num_clear(ctx, &product);
    return status;
}

MeshApiStatus mesh_grid_local_action(MeshContext *ctx, const Kernel *kernel, MeshDomain d,
                                     const GridAxis *axis, size_t j, bool convolution, const MeshNum *factor,
                                     size_t stride, MeshNum *out)
{
    MeshApiStatus status = MESH_OK;
    for (size_t t = 0; status == MESH_OK && t < axis->taps; ++t) {
        size_t at;
        if (mesh_grid_neighbor(kernel, axis->length, j, axis->entries[t].offset, convolution, &at))
            status = mesh_grid_add_product(ctx, d, out, &axis->entries[t].weight, &factor[at * stride]);
    }
    return status;
}

bool mesh_grid_equal_axes(const Kernel *kernel, const uint64_t *ids, const uint64_t *arities, size_t n)
{
    for (size_t i = 0; i < n; ++i)
        if (kernel->axes[i].id != ids[i] || kernel->axes[i].length != arities[i])
            return false;
    return true;
}

void mesh_grid_clear_nums(MeshContext *ctx, MeshNum *items, size_t count)
{
    if (!items)
        return;
    for (size_t i = 0; i < count; ++i)
        mesh_num_clear(ctx, &items[i]);
    mesh_api_free(ctx, items, count * sizeof *items);
}

static MeshApiStatus kernel_probe(const MeshBuiltinRoute *route, const MeshMetadata *const *inputs,
                                  const MeshRequest *request, MeshMetadata *out, MeshApiBound *bound)
{
    const MeshMetadata *a = inputs[0], *b = route->input_count > 1 ? inputs[1] : NULL;
    const MeshDomain d = a->info.domain;
    if (a->kind == MESH_KIND_SEPARABLE_FIELD) {
        MeshMetadata cp = mesh_grid_as_cp(a);
        if (route->output == MESH_KIND_CP) {
            if (request->attr_count)
                return MESH_INVALID;
            *out = cp;
            *bound = (MeshApiBound){.work = 32};
            return MESH_OK;
        }
        const MeshBuiltinRoute *down = mesh_grid_cp_route(request->operation_id);
        if (!down)
            return MESH_NO_ROUTE;
        const MeshMetadata *args[] = {&cp};
        return down->module->probe(down, args, request, out, bound);
    }
    if (request->attr_count)
        return MESH_INVALID;
    const size_t n = a->layout[MESH_GRID_AXES], sum = a->layout[MESH_GRID_LENGTH_SUM],
                 taps = a->layout[MESH_GRID_MAX_TAPS];
    const bool filter = a->kind == MESH_KIND_FILTER_KERNEL;
    size_t bits = a->info.coefficient_bits_upper, cells, operations, scratch = 0, per, widths, temp;
    MeshApiStatus status;
    if (!b) {
        if (a->layout[MESH_GRID_DENSE_CELLS] == SIZE_MAX ||
            !mesh_api_mul_size(a->layout[MESH_GRID_DENSE_CELLS], n, &cells) ||
            !mesh_api_mul_size(sum, taps, &operations) || !mesh_api_add_size(cells, operations, &operations))
            return MESH_BUDGET;
        if (!mesh_api_add_size(bits, 1, &bits) || !mesh_api_mul_size(bits, taps ? taps : 1, &bits))
            return MESH_BUDGET;
        if (d == MESH_DOMAIN_INTERVAL)
            bits = 64;
        status = mesh_tensor_kron_metadata(d, n, n, sum, a->layout[MESH_GRID_DENSE_CELLS], bits, out);
    } else {
        if (b->layout[MESH_AXIS_COUNT] != n || !mesh_grid_compatible(d, b->info.domain) ||
            (b->kind != MESH_KIND_TT && sum != b->layout[MESH_PRODUCT_STRIDE]))
            return MESH_INVALID;
        if (!mesh_api_add_size(taps, 1, &per))
            return MESH_BUDGET;
        if (d == MESH_DOMAIN_INTERVAL) {
            bits = 64;
        } else if (route->output == MESH_KIND_NUM_Q) {
            /* In each local Rayleigh quotient the common denominator of
             * the squared vector cancels. Lift the sum of local quotients
             * with at most two copies of each vector denominator and one
             * copy of each stencil denominator across all axes. The local
             * summand counts contribute at most sum + total taps bits. */
            size_t axis_bits = 0;
            for (size_t axes = n ? n - 1 : 0; axes; axes >>= 1)
                ++axis_bits;
            if (!mesh_api_mul_size(bits, a->info.terms_upper, &bits) ||
                !mesh_api_mul_size(b->info.coefficient_bits_upper, sum, &temp) ||
                !mesh_api_mul_size(temp, 2, &temp) || !mesh_api_add_size(bits, temp, &bits) ||
                !mesh_api_add_size(bits, sum, &bits) || !mesh_api_add_size(bits, a->info.terms_upper, &bits) ||
                !mesh_api_add_size(bits, axis_bits, &bits))
                return MESH_BUDGET;
        } else if (!mesh_api_add_size(bits, b->info.coefficient_bits_upper, &bits) ||
                   !mesh_api_add_size(bits, 2, &bits) || !mesh_api_mul_size(bits, per, &bits)) {
            return MESH_BUDGET;
        }
        if (route->output == MESH_KIND_NUM_Q) {
            if (b->layout[MESH_PRODUCT_TERMS] != 1)
                return MESH_INVALID;
            /* Each tap contributes a multiply and an add. Each position
             * adds two more products, and each axis divides and accumulates. */
            if (!mesh_api_add_size(taps, 2, &temp) || !mesh_api_mul_size(temp, sum, &operations) ||
                !mesh_api_add_size(operations, n, &operations) || !mesh_api_mul_size(operations, 2, &operations))
                return MESH_BUDGET;
            cells = 0;
            *out = mesh_native_scalar_metadata(d, bits);
            status = MESH_OK;
        } else if (route->output == MESH_KIND_TT) {
            size_t rank;
            if (!mesh_api_mul_size(b->layout[MESH_TRAIN_CELLS], n > 1 ? 4u : 1u, &cells) ||
                !mesh_api_mul_size(b->layout[MESH_TRAIN_MAX_RANK], n > 1 ? 2u : 1u, &rank) ||
                !mesh_api_mul_size(cells, per, &operations))
                return MESH_BUDGET;
            if (d == MESH_DOMAIN_INTERVAL)
                bits = 64;
            status = mesh_tensor_tt_metadata(d, n, cells, rank, bits, out);
        } else {
            size_t rank, payload;
            if (!mesh_api_mul_size(b->layout[MESH_PRODUCT_TERMS], filter ? 1 : n, &rank) ||
                !mesh_api_mul_size(rank, sum, &cells) || !mesh_api_mul_size(cells, per, &operations))
                return MESH_BUDGET;
            if (d == MESH_DOMAIN_INTERVAL)
                bits = 64;
            MeshMetadata cp;
            status = mesh_separated_cp_metadata(d, n, rank, sum, bits, &cp, &payload);
            if (status != MESH_OK)
                return status;
            if (route->output == MESH_KIND_SEPARABLE_FIELD)
                status = mesh_grid_field_metadata(&cp, out);
            else
                *out = cp;
            if (!mesh_api_mul_size(cells, sizeof(MeshNum), &scratch) ||
                !mesh_num_heap_bound(d, bits, cells, &temp) || !mesh_api_add_size(scratch, temp, &scratch))
                return MESH_BUDGET;
        }
    }
    if (status != MESH_OK)
        return status;
    if (!mesh_num_bound(d, bits, &per, &widths) || !mesh_api_mul_size(widths, 14, &widths) ||
        !mesh_api_add_size(cells, n, &temp) || !mesh_api_add_size(operations, temp, &operations) ||
        (route->output != MESH_KIND_NUM_Q && !mesh_api_mul_size(operations, 4, &operations)) ||
        !mesh_api_mul_size(operations, per, &bound->work) ||
        !mesh_api_add_size(bound->work, scratch, &bound->work) ||
        !mesh_api_add_size(bound->work, out->retained_bytes, &bound->work) ||
        !mesh_api_add_size(bound->work, 1024, &bound->work) ||
        !mesh_api_add_size(scratch, out->retained_bytes, &scratch) ||
        !mesh_api_add_size(scratch, widths, &scratch) ||
        !mesh_api_add_size(scratch, 4096, &bound->live_bytes))
        return MESH_BUDGET;
    return MESH_OK;
}

static MeshApiStatus grid_run(MeshContext *ctx, const MeshBuiltinRoute *route, const MeshValue *const *in,
                         const MeshRequest *request, MeshValue **out)
{
    const MeshMetadata *metadata[] = {&in[0]->meta, route->input_count > 1 ? &in[1]->meta : NULL};
    MeshMetadata meta;
    MeshApiBound bound;
    MeshApiStatus status = kernel_probe(route, metadata, request, &meta, &bound);
    if (status != MESH_OK)
        return status;
    if (in[0]->meta.kind == MESH_KIND_SEPARABLE_FIELD) {
        MeshValue *cp = ((const Field *)in[0]->data.native.payload)->function;
        if (route->output == MESH_KIND_CP) {
            status = mesh_api_charge(ctx, 1);
            if (status == MESH_OK)
                status = mesh_value_retain(cp);
            if (status == MESH_OK)
                *out = cp;
            return status;
        }
        const MeshBuiltinRoute *down = mesh_grid_cp_route(request->operation_id);
        const MeshValue *args[] = {cp};
        return down->module->run(ctx, down, args, request, out);
    }
    status = mesh_api_admit(ctx, bound.work, bound.live_bytes);
    if (status == MESH_OK)
        status = mesh_api_begin_kernel(ctx, bound.work);
    if (status != MESH_OK)
        return status;
    switch (route->output) {
    case MESH_KIND_TT:
        status = mesh_grid_tt_apply(ctx, in[0], in[1], &meta, out);
        break;
    case MESH_KIND_KRONECKER:
        status = mesh_grid_to_kronecker(ctx, in[0], &meta, out);
        break;
    case MESH_KIND_NUM_Q:
        status = mesh_grid_rayleigh(ctx, in[0], in[1], out);
        break;
    default:
        status = mesh_grid_cp_apply(ctx, in[0], in[1], &meta, out);
        break;
    }
    mesh_api_end_kernel(ctx);
    return status;
}

#define R(ID, IMPL, OP, N, A, B, O)                                                                          \
    {ID,                                                                                                     \
     IMPL,                                                                                                   \
     OP,                                                                                                     \
     N,                                                                                                      \
     {MESH_KIND_##A, MESH_KIND_##B},                                                                         \
     MESH_KIND_##O,                                                                                          \
     MESH_PRECISION_EXACT,                                                                                   \
     &mesh_grid_module,                                                                                      \
     false}

static const MeshBuiltinRoute routes[] = {
    R("S47", "S47.grid.cp.v1", "linear.apply", 2, GRID_STENCIL, CP, CP),
    R("S47", "S47.grid.tt.v1", "linear.apply", 2, GRID_STENCIL, TT, TT),
    R("S47", "S47.grid.rayleigh.v1", "linear.rayleigh", 2, GRID_STENCIL, CP, NUM_Q),
    R("S47", "B11.grid.kronecker.v1", "linear.to_kronecker", 1, GRID_STENCIL, I64, KRONECKER),
    R("S48", "S48.filter.cp.v1", "signal.filter", 2, FILTER_KERNEL, CP, SEPARABLE_FIELD),
    R("S48", "S48.filter.field.v1", "signal.filter", 2, FILTER_KERNEL, SEPARABLE_FIELD, SEPARABLE_FIELD),
    R("S48", "S48.field.sum.v1", "function.sum", 1, SEPARABLE_FIELD, I64, NUM_Q),
    R("S48", "S48.field.eval.v1", "function.evaluate", 1, SEPARABLE_FIELD, I64, NUM_Q),
    R("S48", "B10.separable.cp.v1", "convert.cp", 1, SEPARABLE_FIELD, I64, CP),
};
#undef R

const MeshNativeModule mesh_grid_module = {
    .routes = routes,
    .route_count = sizeof routes / sizeof routes[0],
    .import = grid_import,
    .probe = kernel_probe,
    .run = grid_run,
    .axis = grid_axis,
    .destroy = grid_destroy,
};
