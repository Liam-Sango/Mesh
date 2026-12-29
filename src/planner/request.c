/* Deep-copy request identifiers and variable-length attributes. On failure release only
 * initialized members, using the context that allocated them. */
#include "planner/plan.h"
#include "core/execution.h"
#include <string.h>

/* Public identifier strings are limited so validation itself stays bounded. */
#define MESH_API_MAX_TEXT 4096u
MeshApiStatus mesh_plan_text_length(MeshContext *c, const char *s, size_t *length)
{
    if (!s)
        return MESH_INVALID;
    if (mesh_api_v2(c)) {
        for (size_t i = 0; i <= MESH_API_MAX_TEXT; ++i) {
            if (i % 4 == 0) {
                const MeshApiStatus status = mesh_api_charge(c, 1);
                if (status != MESH_OK)
                    return status;
            }
            if (!s[i]) {
                *length = i;
                return MESH_OK;
            }
        }
        return MESH_INVALID;
    }
    /* Admit a prefix before reading it, then debit exactly the bytes
     * inspected, including the terminator. No callbacks or other charges
     * intervene. A short budget still stops before the next byte. */
    const MeshExecution *exec = c->execution;
    const size_t available = exec->work_reserved ? exec->reserved_work
                                                 : exec->limits.work - exec->usage.work;
    const size_t limit = available > MESH_API_MAX_TEXT ? MESH_API_MAX_TEXT + 1u : available;
    size_t n = 0;
    while (n < limit && s[n])
        ++n;
    MeshApiStatus status = mesh_api_charge(c, n < limit ? n + 1 : n);
    if (status != MESH_OK)
        return status;
    if (n == limit)
        return limit > MESH_API_MAX_TEXT ? MESH_INVALID : MESH_BUDGET;
    *length = n;
    return MESH_OK;
}

char *mesh_plan_copy_string(MeshContext *c, const char *s, MeshApiStatus *status)
{
    size_t length;
    *status = mesh_plan_text_length(c, s, &length);
    if (*status != MESH_OK)
        return NULL;
    if (mesh_api_v2(c)) {
        const size_t size = sizeof(size_t) + length + 1;
        size_t *allocation = mesh_api_alloc_storage(c, size, status);
        if (!allocation)
            return NULL;
        *status = mesh_api_charge(c, 1 + mesh_api_byte_work(length + 1));
        if (*status != MESH_OK) {
            mesh_api_free(c, allocation, size);
            return NULL;
        }
        *allocation = size;
        char *text = (char *)(allocation + 1);
        memcpy(text, s, length + 1);
        return text;
    }
    *status = mesh_api_charge(c, length + 1);
    if (*status != MESH_OK)
        return NULL;
    char *p = mesh_api_alloc_storage(c, length + 1, status);
    if (p)
        memcpy(p, s, length + 1);
    return p;
}

void mesh_plan_free_string(MeshContext *c, const char *s)
{
    if (!s)
        return;
    if (mesh_api_v2(c)) {
        size_t *allocation = (size_t *)(void *)s - 1;
        mesh_api_free(c, allocation, *allocation);
    } else
        mesh_api_free(c, (void *)s, strlen(s) + 1);
}

/* Only owned requests reach this function, including partially copied ones. */
void mesh_plan_free_request(MeshContext *ctx, MeshRequest *request)
{
    for (size_t i = 0; i < request->attr_count; ++i) {
        const MeshAttr *attr = &request->attrs[i];
        mesh_plan_free_string(ctx, attr->key);
        if (attr->kind == MESH_ATTR_STRING)
            mesh_plan_free_string(ctx, attr->as.string);
        else if (attr->kind == MESH_ATTR_U64_LIST && attr->as.u64_list.data)
            mesh_api_free(ctx, (void *)attr->as.u64_list.data, attr->as.u64_list.length * sizeof(uint64_t));
    }
    if (request->attrs)
        mesh_api_free(ctx, (void *)request->attrs, request->attr_count * sizeof(MeshAttr));
    mesh_plan_free_string(ctx, request->operation_id);
    *request = (MeshRequest){0};
}

static MeshApiStatus check_distinct_key(MeshContext *ctx, const char *left, const char *right)
{
    if (!mesh_api_v2(ctx))
        return strcmp(left, right) == 0 ? MESH_INVALID : MESH_OK;
    for (size_t i = 0;; ++i) {
        if (i % 4 == 0) {
            const MeshApiStatus status = mesh_api_charge(ctx, 2);
            if (status != MESH_OK)
                return status;
        }
        if (left[i] != right[i])
            return MESH_OK;
        if (!left[i])
            return MESH_INVALID;
    }
}

/* Never install borrowed pointers in the destination, even temporarily.
 * On failure the caller can release the entire zero-initialized array. */
static MeshApiStatus copy_attr(MeshContext *ctx, const MeshAttr *src, MeshAttr *attrs, size_t index)
{
    if (!src->key || (int)src->kind < (int)MESH_ATTR_U64 || src->kind > MESH_ATTR_U64_LIST)
        return MESH_INVALID;

    MeshApiStatus status;
    MeshAttr *dst = &attrs[index];
    dst->key = mesh_plan_copy_string(ctx, src->key, &status);
    if (!dst->key)
        return status;
    if (!*dst->key)
        return MESH_INVALID;
    for (size_t i = 0; i < index; ++i) {
        status = check_distinct_key(ctx, dst->key, attrs[i].key);
        if (status != MESH_OK)
            return status;
    }

    dst->kind = src->kind;
    if (src->kind == MESH_ATTR_STRING) {
        dst->as.string = mesh_plan_copy_string(ctx, src->as.string, &status);
        return status;
    }
    if (src->kind != MESH_ATTR_U64_LIST) {
        dst->as = src->as;
        return MESH_OK;
    }

    dst->as.u64_list.data = NULL;
    dst->as.u64_list.length = 0;
    const size_t count = src->as.u64_list.length;
    if (!count)
        return MESH_OK;
    if (count > SIZE_MAX / sizeof(uint64_t) || !src->as.u64_list.data)
        return MESH_INVALID;
    const size_t bytes = count * sizeof(uint64_t);
    status = mesh_plan_charge_pass(ctx, bytes);
    if (status != MESH_OK)
        return status;
    uint64_t *data = mesh_api_alloc_storage(ctx, bytes, &status);
    if (!data)
        return status;
    memcpy(data, src->as.u64_list.data, bytes);
    dst->as.u64_list.data = data;
    dst->as.u64_list.length = count;
    return MESH_OK;
}

MeshApiStatus mesh_plan_copy_request(MeshContext *ctx, const MeshRequest *src, MeshRequest *dst)
{
    *dst = (MeshRequest){0};
    if (!src || !src->operation_id || (src->attr_count && !src->attrs) ||
        src->attr_count > SIZE_MAX / sizeof(MeshAttr))
        return MESH_INVALID;

    /* Reserve for worst-case pairwise key comparisons before scanning keys. */
    const size_t count = src->attr_count;
    size_t cost;
    MeshApiStatus status;
    if (mesh_api_v2(ctx)) {
        status = mesh_api_charge(ctx, 1);
    } else {
        if (!mesh_api_mul_size(count, count, &cost) ||
            !mesh_api_mul_size(cost, MESH_API_MAX_TEXT + 1u, &cost) ||
            !mesh_api_add_size(cost, count, &cost))
            return MESH_BUDGET;
        status = mesh_api_charge(ctx, cost);
    }
    if (status != MESH_OK)
        return status;
    dst->operation_id = mesh_plan_copy_string(ctx, src->operation_id, &status);
    if (!dst->operation_id)
        return status;
    if (!*dst->operation_id) {
        status = MESH_INVALID;
        goto fail;
    }
    if (!count)
        return MESH_OK;

    MeshAttr *attrs = mesh_api_alloc_storage(ctx, count * sizeof *attrs, &status);
    if (!attrs)
        goto fail;
    status = mesh_plan_v2_charge(ctx, count + mesh_api_byte_work(count * sizeof *attrs));
    if (status != MESH_OK) {
        mesh_api_free(ctx, attrs, count * sizeof *attrs);
        goto fail;
    }
    for (size_t i = 0; i < count; ++i)
        attrs[i] = (MeshAttr){0};
    dst->attrs = attrs;
    dst->attr_count = count;
    for (size_t i = 0; i < count; ++i) {
        status = mesh_plan_v2_charge(ctx, 1);
        if (status == MESH_OK)
            status = copy_attr(ctx, &src->attrs[i], attrs, i);
        if (status != MESH_OK)
            goto fail;
    }
    return MESH_OK;

fail:
    mesh_plan_free_request(ctx, dst);
    return status;
}

void mesh_plan_free_nodes(MeshContext *c, Node *n, size_t count)
{
    if (!n)
        return;
    for (size_t i = 0; i < count; i++) {
        mesh_plan_release_paths(c, &n[i]);
        mesh_plan_free_request(c, &n[i].req);
    }
    mesh_api_free(c, n, count * sizeof *n);
}
