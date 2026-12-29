/* The callback state belongs to the host and outlives the context.
 * Track outstanding allocations independently of Mesh's logical byte count. */
#include "../common/example.h"
#include <mesh/adapters/vector.h>

static void *acquire(void *user, size_t bytes)
{
    void *ptr = malloc(bytes);
    if (ptr)
        ++*(size_t *)user;
    return ptr;
}

static void discard(void *user, void *ptr)
{
    if (ptr)
        --*(size_t *)user;
    free(ptr);
}

static void *resize(void *user, void *ptr, size_t bytes)
{
    if (!ptr)
        return acquire(user, bytes);
    if (!bytes) {
        discard(user, ptr);
        return NULL;
    }
    /* On failure realloc leaves the original allocation live. */
    return realloc(ptr, bytes);
}

int main(void)
{
    size_t outstanding = 0;
    MeshConfig cfg = mesh_config_default();
    cfg.allocator = (MeshAllocator){&outstanding, acquire, resize, discard};
    MeshContext *ctx = NULL;
    MeshValue *input = NULL, *output = NULL;
    const uint64_t axis = 5, arity = 2;
    const int64_t entries[] = {3, 4};
    const MeshCpI64Input v = {&axis, &arity, 1, 1, entries, 2};
    MeshApiStatus status;
    EX_TRY(mesh_context_create(&cfg, &ctx));
    EX_TRY(mesh_vector_factors(ctx, &v, &input));
    EX_TRY(mesh_vector_dot(ctx, input, input, NULL, &output));
    int64_t value;
    EX_TRY(mesh_value_get_i64(ctx, output, &value));
    EX_CHECK(value == 25 && outstanding);
    printf("Squared norm 25, %zu live allocation(s) before cleanup\n", outstanding);
cleanup:
    mesh_value_release(output);
    mesh_value_release(input);
    int result = example_finish(ctx, status);
    if (outstanding) {
        fprintf(stderr, "%zu allocation(s) still live\n", outstanding);
        return EXIT_FAILURE;
    }
    return result;
}
