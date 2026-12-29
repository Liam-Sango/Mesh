#ifndef MESH_CLIENT_EXAMPLE_H
#define MESH_CLIENT_EXAMPLE_H

/* Small, public-API-only helpers shared by the worked calculations.
 * Each client owns its handles. Initialize them before the first EX_TRY
 * and release them in reverse order at the cleanup label. */
#include <mesh/mesh.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define EX_TRY(call) do {                                                    \
    status = (call);                                                         \
    if (status != MESH_OK) {                                                 \
        fprintf(stderr, "%s:%d: %s failed (%s)\n", __FILE__, __LINE__,       \
                #call, mesh_status_string(status));                          \
        goto cleanup;                                                        \
    }                                                                        \
} while (0)

/* Keep mathematical comparisons active even in release builds. */
#define EX_CHECK(condition) do {                                             \
    if (!(condition)) {                                                      \
        fprintf(stderr, "%s:%d: verification failed: %s\n",                  \
                __FILE__, __LINE__, #condition);                             \
        status = MESH_INTERNAL;                                              \
        goto cleanup;                                                        \
    }                                                                        \
} while (0)

/* The positive numerator borrows a uint32_t limb until import. */
#define EX_NUMBER(x) ((MeshNumberInput){.numerator = {1, 1, &(x)}})

static inline MeshApiStatus example_call(MeshContext *ctx, const char *op, const MeshAttr *attrs,
                                         size_t attr_count, const MeshValue *const *operands,
                                         size_t operand_count, MeshValue **out)
{
    const MeshRequest request = {op, attrs, attr_count};
    return mesh_call(ctx, &request, operands, operand_count, NULL, out);
}

static inline MeshApiStatus example_expect_text(MeshContext *ctx, const MeshValue *value,
                                                const char *expected)
{
    MeshBlob text = {0};
    MeshApiStatus status = mesh_value_export(ctx, value, "text/canonical", NULL, 0, &text);
    /* Compare exactly the payload bytes. The text terminator is outside size. */
    if (status == MESH_OK &&
        (text.size != strlen(expected) || memcmp(text.data, expected, text.size) != 0)) {
        fprintf(stderr, "Expected %s, observed ", expected);
        fwrite(text.data, 1, text.size, stderr);
        fputc('\n', stderr);
        status = MESH_INTERNAL;
    }
    mesh_blob_release(ctx, &text);
    return status;
}

static inline MeshApiStatus example_expect_entry(MeshContext *ctx, const MeshValue *vector,
                                                 uint64_t index, const char *expected)
{
    const MeshAttr position = {.key = "index", .kind = MESH_ATTR_U64, .as.u64 = index};
    MeshValue *entry = NULL;
    MeshApiStatus status = example_call(ctx, "vector.entry", &position, 1, &vector, 1, &entry);
    if (status == MESH_OK)
        status = example_expect_text(ctx, entry, expected);
    mesh_value_release(entry);
    return status;
}

static inline int example_finish(MeshContext *ctx, MeshApiStatus status)
{
    if (ctx && mesh_context_destroy(ctx) != MESH_OK) {
        fputs("Could not destroy context. Check outstanding handles.\n", stderr);
        return EXIT_FAILURE;
    }
    return status == MESH_OK ? EXIT_SUCCESS : EXIT_FAILURE;
}

#endif
