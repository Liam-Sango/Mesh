/* Shared public-API checks for explicit ascending rational coefficients. */
#ifndef MESH_TEST_DENSE_POLY_CASES_H
#define MESH_TEST_DENSE_POLY_CASES_H

#include <mesh/formats/vector.h>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>
#include <string.h>

static MeshValue *coordinates(MeshContext *ctx, size_t n, const int *values, const uint64_t *labels)
{
    uint32_t limbs[256];
    MeshNumberInput input[256] = {0};
    assert(n <= 256);
    for (size_t i = 0; i < n; ++i) {
        if (!values[i])
            continue;
        limbs[i] = (uint32_t)(values[i] < 0 ? -values[i] : values[i]);
        input[i].numerator = (MeshIntegerInput){values[i] < 0 ? -1 : 1, 1, limbs + i};
    }
    const MeshNumericVectorInput vec = {MESH_DOMAIN_Q, n, labels, input};
    MeshValue *v = NULL;
    assert(mesh_value_import(ctx, "vector.number@1", &vec, sizeof vec, &v) == MESH_OK);
    return v;
}

static MeshValue *invoke(MeshContext *ctx, const char *pin, const char *operation, MeshValue *a,
                         MeshValue *b, const MeshAttr *bits, MeshApiStatus expected)
{
    const MeshRequest req = {operation, bits, bits != NULL};
    const MeshValue *args[] = {a, b};
    MeshValue *result = a;
    MeshApiStatus s = pin ? mesh_call_specialist(ctx, pin, &req, args, b ? 2 : 1, NULL, &result)
                          : mesh_call(ctx, &req, args, b ? 2 : 1, NULL, &result);
    if (s != expected)
        fprintf(stderr, "%s returned %d expected %d (%s)\n", operation, s, expected,
                mesh_context_diagnostic(ctx).message);
    assert(s == expected);
    if (s != MESH_OK) {
        assert(result == a);
        return NULL;
    }
    return result;
}

static MeshValue *entry(MeshContext *ctx, MeshValue *v, size_t i)
{
    const MeshAttr index = {"index", MESH_ATTR_U64, {.u64 = i}};
    return invoke(ctx, NULL, "vector.entry", v, NULL, &index, MESH_OK);
}

static void expect_scalar(MeshContext *ctx, MeshValue *v, const char *expected)
{
    MeshBlob text = {0};
    assert(mesh_value_export(ctx, v, "text/canonical", NULL, 0, &text) == MESH_OK);
    if (strcmp(text.data, expected))
        fprintf(stderr, "expected %s got %s\n", expected, (const char *)text.data);
    assert(!strcmp(text.data, expected));
    mesh_blob_release(ctx, &text);
    mesh_value_release(v);
}
#endif
