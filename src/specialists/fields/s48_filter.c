/* S48 — separable image filters. */
/* Apply a product of one-dimensional convolution kernels to a CP function or a two- or
 * three-dimensional separated field. Supply two or three axes with matching lengths and IDs.
 * Offset s reads j−s with zero padding or periodic wrap. */
/* Rank R filtering uses O(R Σ N_i k_i) scalar operations for lengths N_i and tap counts k_i. The
 * output preserves rank. */

#include "specialists/fields/grid_module.h"

MeshApiStatus mesh_grid_field_metadata(const MeshMetadata *cp, MeshMetadata *out)
{
    *out = mesh_api_metadata(MESH_KIND_SEPARABLE_FIELD, sizeof(Field), cp->layout[MESH_PRODUCT_AXES],
                             cp->layout[MESH_PRODUCT_AXES]);
    const char *format = out->info.format_id;
    out->info = cp->info;
    out->info.format_id = format;
    out->info.semantic_kind = "field";
    memcpy(out->layout, cp->layout, sizeof out->layout);
    if (!mesh_api_add_size(cp->info.stored_bytes, sizeof(Field), &out->info.stored_bytes) ||
        !mesh_api_add_size(cp->retained_bytes, out->retained_bytes, &out->retained_bytes))
        return MESH_BUDGET;
    return MESH_OK;
}

MeshApiStatus mesh_grid_wrap_field(MeshContext *ctx, MeshValue *cp, MeshValue **out)
{
    MeshMetadata meta;
    MeshApiStatus status = mesh_grid_field_metadata(&cp->meta, &meta);
    MeshValue *value = NULL;
    if (status == MESH_OK)
        status = mesh_native_new(ctx, &meta, sizeof(Field), &value);
    if (status == MESH_OK)
        status = mesh_value_retain(cp);
    if (status == MESH_OK) {
        ((Field *)value->data.native.payload)->function = cp;
        *out = value;
    } else {
        mesh_value_release(value);
    }
    return status;
}

const MeshBuiltinRoute *mesh_grid_cp_route(const char *operation)
{
    for (size_t i = 0; i < mesh_separated_module.route_count; ++i) {
        const MeshBuiltinRoute *route = &mesh_separated_module.routes[i];
        if (route->input_count == 1 && route->inputs[0] == MESH_KIND_CP &&
            !strcmp(route->operation_id, operation))
            return route;
    }
    return NULL;
}

MeshMetadata mesh_grid_as_cp(const MeshMetadata *field)
{
    MeshMetadata meta = *field;
    meta.kind = MESH_KIND_CP;
    meta.info.format_id = "function.cp@1";
    meta.info.semantic_kind = "function";
    return meta;
}

bool mesh_grid_compatible(MeshDomain operation, MeshDomain argument)
{
    return operation == argument ||
           (operation == MESH_DOMAIN_Q && (argument == MESH_DOMAIN_Z || argument == MESH_DOMAIN_NAT));
}

MeshApiStatus mesh_grid_cp_apply(MeshContext *ctx, const MeshValue *operator, const MeshValue * input,
                                 const MeshMetadata *meta, MeshValue **out)
{
    const Kernel *kernel = operator->data.native.payload;
    const bool filter = operator->meta.kind == MESH_KIND_FILTER_KERNEL;
    const bool field = meta->kind == MESH_KIND_SEPARABLE_FIELD;
    const MeshDomain d = meta->info.domain;
    const MeshValue *cp = input->meta.kind == MESH_KIND_SEPARABLE_FIELD
                              ? ((const Field *)input->data.native.payload)->function
                              : input;
    const uint64_t *ids, *arities;
    const MeshNum *coeff;
    size_t n, r, sum;
    MeshApiStatus status = mesh_separated_cp_view(cp, &n, &r, &sum, &ids, &arities, &coeff);
    if (status != MESH_OK)
        return status;
    if (!mesh_grid_equal_axes(kernel, ids, arities, n))
        return MESH_INVALID;
    const size_t terms = meta->layout[MESH_PRODUCT_TERMS], count = terms * sum;
    MeshNum *result = mesh_grid_array(ctx, count, sizeof *result, &status);
    /* A separable filter transforms all axes of one product. A stencil sums one transformed axis at a
     * time and therefore needs one product per selection. */
    const size_t repeats = filter ? 1 : n;
    for (size_t t = 0; status == MESH_OK && t < r; ++t) {
        for (size_t selected = 0; status == MESH_OK && selected < repeats; ++selected) {
            const size_t start = (t * repeats + selected) * sum;
            size_t offset = 0;
            for (size_t a = 0; status == MESH_OK && a < n; ++a) {
                const GridAxis *axis_data = &kernel->axes[a];
                const MeshNum *local = coeff + t * sum + offset;
                for (size_t j = 0; status == MESH_OK && j < axis_data->length; ++j) {
                    MeshNum *cell = &result[start + offset + j];
                    status = filter || a == selected ? mesh_grid_local_action(ctx, kernel, d, axis_data, j,
                                                                              filter, local, 1, cell)
                                                     : mesh_num_copy(ctx, &local[j], cell);
                }
                offset += axis_data->length;
            }
        }
    }
    size_t bits = 0;
    for (size_t i = 0; status == MESH_OK && i < count; ++i) {
        const size_t width = mesh_num_bits(d, &result[i]);
        if (width > bits)
            bits = width;
    }
    MeshMetadata cp_meta;
    size_t bytes;
    if (status == MESH_OK)
        status = mesh_separated_cp_metadata(d, n, terms, sum, bits, &cp_meta, &bytes);
    MeshValue *value = NULL;
    if (status == MESH_OK)
        status = mesh_separated_cp_new(ctx, &cp_meta, ids, arities, result, &value);
    mesh_grid_clear_nums(ctx, result, count);
    if (status == MESH_OK && field) {
        status = mesh_grid_wrap_field(ctx, value, out);
        mesh_value_release(value);
    } else if (status == MESH_OK)
        *out = value;
    return status;
}
