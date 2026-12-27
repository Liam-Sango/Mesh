/* S47 — separable grid stencils. */
/* Sum axis-local stencils on a Cartesian grid. Offset s reads the input at j+s. Choose zero
 * padding or periodic wrap. Supply positive spacings and include physical scaling in the
 * weights. */
/* Each axis stores its taps. For d axes, application increases CP rank by at most a factor of d
 * and TT bond ranks by at most a factor of two. */

#include "specialists/fields/grid_module.h"

static MeshApiStatus publish_tensor(MeshValue *value, const MeshNum *cells, size_t count)
{
    size_t bits = 0, retained;
    if (!mesh_api_add_size(sizeof *value, value->data.native.bytes, &retained))
        return MESH_BUDGET;
    for (size_t i = 0; i < count; ++i) {
        const size_t width = mesh_num_bits(value->meta.info.domain, &cells[i]);
        if (width > bits)
            bits = width;
        if (!mesh_api_add_size(retained, mesh_num_heap_bytes(&cells[i]), &retained))
            return MESH_BUDGET;
    }
    value->meta.info.coefficient_bits_upper = bits;
    value->meta.retained_bytes = retained;
    return MESH_OK;
}

MeshApiStatus mesh_grid_tt_apply(MeshContext *ctx, const MeshValue *operator, const MeshValue * input,
                                 const MeshMetadata *meta, MeshValue **out)
{
    const Kernel *kernel = operator->data.native.payload;
    const MeshDomain d = meta->info.domain;
    MeshTensorTrainView tt;
    MeshApiStatus status = mesh_tensor_tt_view(input, &tt);
    if (status != MESH_OK)
        return status;
    const size_t n = tt.axis_count;
    if (!mesh_grid_equal_axes(kernel, tt.axis_ids, tt.arities, n))
        return MESH_INVALID;
    uint64_t *ranks = mesh_grid_array(ctx, n + 1, sizeof *ranks, &status);
    if (status != MESH_OK)
        return status;
    size_t count = 0;
    /* Duplicate internal bonds to track whether the path has applied its stencil. Every path starts
     * in state zero and must enter state one exactly once. */
    ranks[0] = ranks[n] = 1;
    for (size_t i = 1; i < n; ++i)
        ranks[i] = 2 * tt.ranks[i];
    for (size_t i = 0; i < n; ++i)
        count += (size_t)(ranks[i] * tt.arities[i] * ranks[i + 1]);
    MeshMetadata actual;
    status = mesh_tensor_tt_metadata(d, n, count, meta->info.rank_upper, meta->info.coefficient_bits_upper,
                                     &actual);
    MeshValue *value = NULL;
    MeshNum *coeff = NULL;
    if (status == MESH_OK)
        status = mesh_tensor_tt_new(ctx, &actual, tt.axis_ids, tt.arities, ranks, &value, &coeff);
    size_t src_offset = 0, dst_offset = 0;
    for (size_t i = 0; status == MESH_OK && i < n; ++i) {
        const GridAxis *a = &kernel->axes[i];
        const size_t len = a->length, prev = (size_t)tt.ranks[i], next = (size_t)tt.ranks[i + 1];
        const size_t new_next = (size_t)ranks[i + 1];
        for (size_t l = 0; status == MESH_OK && l < ranks[i]; ++l) {
            const size_t s = i ? l / prev : 0;
            for (size_t j = 0; status == MESH_OK && j < len; ++j) {
                for (size_t r = 0; status == MESH_OK && r < new_next; ++r) {
                    const size_t target = i + 1 == n ? 1 : r / next;
                    const MeshNum *local = tt.coefficients + src_offset + (l % prev) * len * next + r % next;
                    MeshNum *dest = &coeff[dst_offset + (l * len + j) * new_next + r];
                    if (target == s)
                        status = mesh_num_copy(ctx, &local[j * next], dest);
                    else if (s == 0 && target == 1)
                        status = mesh_grid_local_action(ctx, kernel, d, a, j, false, local, next, dest);
                }
            }
        }
        src_offset += prev * len * next;
        dst_offset += (size_t)ranks[i] * len * new_next;
    }
    mesh_api_free(ctx, ranks, (n + 1) * sizeof *ranks);
    if (status == MESH_OK)
        status = publish_tensor(value, coeff, count);
    if (status == MESH_OK)
        *out = value;
    else
        mesh_value_release(value);
    return status;
}

MeshApiStatus mesh_grid_rayleigh(MeshContext *ctx, const MeshValue *operator, const MeshValue * input,
                                 MeshValue **out)
{
    const Kernel *kernel = operator->data.native.payload;
    const MeshDomain domain = operator->meta.info.domain;
    const uint64_t *ids, *arities;
    const MeshNum *factors;
    size_t n, r, sum;
    MeshApiStatus status = mesh_separated_cp_view(input, &n, &r, &sum, &ids, &arities, &factors);
    if (status != MESH_OK)
        return status;
    if (r != 1 || !mesh_grid_equal_axes(kernel, ids, arities, n))
        return MESH_INVALID;
    MeshNum total = {0};
    size_t offset = 0;
    for (size_t i = 0; status == MESH_OK && i < n; ++i) {
        const GridAxis *a = &kernel->axes[i];
        const MeshNum *v = factors + offset;
        MeshNum numerator = {0}, norm = {0}, ratio = {0};
        for (size_t j = 0; status == MESH_OK && j < a->length; ++j) {
            MeshNum transformed = {0};
            status = mesh_grid_local_action(ctx, kernel, domain, a, j, false, v, 1, &transformed);
            if (status == MESH_OK)
                status = mesh_grid_add_product(ctx, domain, &numerator, &v[j], &transformed);
            if (status == MESH_OK)
                status = mesh_grid_add_product(ctx, domain, &norm, &v[j], &v[j]);
            mesh_num_clear(ctx, &transformed);
        }
        if (status == MESH_OK) {
            const bool positive =
                domain == MESH_DOMAIN_Q ? norm.numerator.sign > 0 : norm.interval.lower > 0.0;
            if (!positive)
                status = MESH_GUARANTEE;
        }
        if (status == MESH_OK)
            status = mesh_num_div(ctx, domain, &numerator, &norm, &ratio);
        if (status == MESH_OK)
            status = mesh_grid_add_to(ctx, domain, &total, &ratio);
        mesh_num_clear(ctx, &numerator);
        mesh_num_clear(ctx, &norm);
        mesh_num_clear(ctx, &ratio);
        offset += a->length;
    }
    if (status == MESH_OK)
        status = mesh_native_number(ctx, domain, &total, out);
    mesh_num_clear(ctx, &total);
    return status;
}

MeshApiStatus mesh_grid_to_kronecker(MeshContext *ctx, const MeshValue *operator, const MeshMetadata * meta,
                                     MeshValue **out)
{
    const Kernel *kernel = operator->data.native.payload;
    const size_t n = meta->layout[MESH_PRODUCT_AXES], local_entries = meta->layout[MESH_PRODUCT_STRIDE];
    const MeshDomain d = meta->info.domain;
    MeshApiStatus status = MESH_OK;
    uint64_t *ids = mesh_grid_array(ctx, n, sizeof *ids, &status);
    uint64_t *dimensions = mesh_grid_array(ctx, n, sizeof *dimensions, &status);
    for (size_t i = 0; status == MESH_OK && i < n; ++i) {
        ids[i] = kernel->axes[i].id;
        dimensions[i] = kernel->axes[i].length;
    }
    MeshValue *value = NULL;
    MeshNum *cells = NULL;
    if (status == MESH_OK)
        status = mesh_tensor_kron_new(ctx, meta, ids, dimensions, &value, &cells);
    for (size_t selected = 0; status == MESH_OK && selected < n; ++selected) {
        size_t offset = selected * local_entries;
        for (size_t i = 0; status == MESH_OK && i < n; ++i) {
            const GridAxis *a = &kernel->axes[i];
            for (size_t j = 0; status == MESH_OK && j < a->length; ++j) {
                MeshNum *row = cells + offset + j * a->length;
                if (i != selected) {
                    status = mesh_num_i64(ctx, d, 1, &row[j]);
                } else {
                    for (size_t t = 0; status == MESH_OK && t < a->taps; ++t) {
                        size_t at;
                        if (mesh_grid_neighbor(kernel, a->length, j, a->entries[t].offset, false, &at))
                            status = mesh_grid_add_to(ctx, d, &row[at], &a->entries[t].weight);
                    }
                }
            }
            offset += a->length * a->length;
        }
    }
    mesh_api_free(ctx, ids, n * sizeof *ids);
    mesh_api_free(ctx, dimensions, n * sizeof *dimensions);
    if (status == MESH_OK)
        status = publish_tensor(value, cells, n * local_entries);
    if (status == MESH_OK)
        *out = value;
    else
        mesh_value_release(value);
    return status;
}
