#include "../harness/check.h"
#include <assert.h>
#include <limits.h>
#include <string.h>

static void check_registry(void)
{
    MeshContext *ctx = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    const size_t count = mesh_registry_specialist_count(ctx);
#define CASE(id, pin, run) id,
    static const char *const expected[] = {
#include "../fixtures/specialists.def"
    };
#undef CASE
    assert(count == sizeof expected / sizeof expected[0]);
    for (size_t i = 0; i < count; ++i)
        assert(!strcmp(mesh_registry_specialist_id(ctx, i), expected[i]));
    assert(strcmp(mesh_registry_specialist_id(ctx, 7), "S08") == 0);
    assert(strcmp(mesh_registry_specialist_id(ctx, 0), "S01") == 0);
    assert(mesh_registry_specialist_id(ctx, count) == NULL);
    MeshBlob description = {0};
    assert(mesh_registry_describe(ctx, "S01", &description) == MESH_OK);
    assert(strstr(description.data, "map.compose") != NULL);
    assert(strstr(description.data, "map.compare") != NULL);
    assert(mesh_context_destroy(ctx) == MESH_INVALID);
    mesh_blob_release(ctx, &description);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

/* Describing a family must include its public reference implementation.
 * This tests enumeration without generating or compiling any examples. */
static void check_descriptions(void)
{
    static const struct {
        const char *family, *pin;
    } references[] = {
#define CASE(id, pin, run) {id, pin},
#include "../fixtures/specialists.def"
#undef CASE
    };
    for (size_t i = 0; i < sizeof references / sizeof references[0]; ++i) {
        const char *id = references[i].family;
        MeshContext *ctx = NULL;
        TEST_STATUS(id, mesh_context_create(NULL, &ctx), MESH_OK);
        const size_t baseline = mesh_context_usage(ctx).live_bytes;
        MeshBlob family = {0}, implementation = {0};
        TEST_STATUS(id, mesh_registry_describe(ctx, id, &family), MESH_OK);
        TEST_STATUS(id, mesh_registry_describe(ctx, references[i].pin, &implementation), MESH_OK);
        assert(family.size == strlen(family.data));
        assert(implementation.size == strlen(implementation.data));
        assert(strstr(implementation.data, references[i].pin) != NULL);
        assert(strstr(family.data, implementation.data) != NULL);
        mesh_blob_release(ctx, &implementation);
        mesh_blob_release(ctx, &family);
        assert(mesh_context_usage(ctx).live_bytes == baseline);
        TEST_STATUS(id, mesh_context_destroy(ctx), MESH_OK);
    }
}

int main(void)
{
    printf("mesh_size_bits=%zu\n", sizeof(size_t) * CHAR_BIT);
    check_registry();
    check_descriptions();
    return 0;
}
