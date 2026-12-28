#ifndef MESH_TEST_RATIONAL_ORACLE_H
#define MESH_TEST_RATIONAL_ORACLE_H

#include "../harness/check.h"
#include <string.h>

static inline void check_rational(const char *pin, MeshContext *ctx, const MeshValue *value,
                                  const char *expected)
{
    MeshBlob text = {0};
    TEST_STATUS(pin, mesh_value_export(ctx, value, "text/canonical", NULL, 0, &text), MESH_OK);
    if (strcmp(text.data, expected) != 0) {
        fprintf(stderr, "%s expected %s, got %s\n", pin, expected, (const char *)text.data);
        abort();
    }
    mesh_blob_release(ctx, &text);
}

#endif
