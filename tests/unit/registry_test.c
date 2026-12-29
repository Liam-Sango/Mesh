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
    assert(((const char *)description.data)[description.size] == '\0');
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

static void check_description_work(void)
{
    MeshContext *v1 = NULL, *ctx = NULL;
    MeshBlob expected = {0};
    TEST_STATUS("v1 create", mesh_context_create(NULL, &v1), MESH_OK);
    TEST_STATUS("v1 description", mesh_registry_describe(v1, "S01", &expected), MESH_OK);
    MeshContextConfigV2 config = {
        .version = MESH_CONTEXT_CONFIG_V2_VERSION, .config = mesh_config_default(),
        .work_model = MESH_WORK_MODEL_V2, .work_policy = MESH_WORK_INCREMENTAL,
        .work_limit = SIZE_MAX,
    };
    size_t exact = 0;
    for (size_t i = 0; i < 4; ++i) {
        if (i)
            config.work_limit = exact - (i == 2);
        if (i == 3)
            config.config.budget.output_bytes = expected.size - 1;
        TEST_STATUS("v2 create", mesh_context_create_v2(&config, &ctx), MESH_OK);
        const MeshAccounting before = mesh_context_usage(ctx);
        MeshBlob description = {.size = 123};
        TEST_STATUS("describe", mesh_registry_describe(ctx, "S01", &description),
                    i < 2 ? MESH_OK : MESH_BUDGET);
        const MeshWorkDiagnosticV2 d = mesh_context_work_diagnostic_v2(ctx);
        const MeshAccounting after = mesh_context_usage(ctx);
        assert(d.charged_delta == after.charged_work - before.charged_work);
        assert(d.charged_delta && !d.reserved_work && !d.broken_proof);
        if (i < 2) {
            if (!i)
                exact = after.charged_work;
            assert(exact == after.charged_work);
            assert(description.size == expected.size);
            assert(!memcmp(description.data, expected.data, expected.size + 1));
            mesh_blob_release(ctx, &description);
        } else {
            assert(description.size == 123 && !description.data && !description._owned);
            assert(!after.emitted_bytes && d.code == MESH_BUDGET);
            assert(d.resource == (i == 2 ? MESH_RESOURCE_WORK : MESH_RESOURCE_OUTPUT));
            assert(d.requested > d.remaining && !strcmp(d.phase, "registry_description"));
        }
        assert(mesh_context_usage(ctx).live_bytes == before.live_bytes);
        TEST_STATUS("v2 destroy", mesh_context_destroy(ctx), MESH_OK);
    }
    mesh_blob_release(v1, &expected);
    TEST_STATUS("v1 destroy", mesh_context_destroy(v1), MESH_OK);
}

int main(void)
{
    printf("mesh_size_bits=%zu\n", sizeof(size_t) * CHAR_BIT);
    check_registry();
    check_descriptions();
    check_description_work();
    return 0;
}
