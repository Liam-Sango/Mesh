/* Exercise the final representable coordinate without allocating a dense array. */
#include <mesh/formats/separated.h>
#include <assert.h>
#include <string.h>

static void final_entry(MeshContext *ctx)
{
    uint64_t axes[8], arities[8];
    int64_t factors[2048];
    for (size_t i = 0; i < 8; ++i) {
        axes[i] = i;
        arities[i] = 256;
    }
    for (size_t i = 0; i < 2048; ++i)
        factors[i] = 1;
    factors[2047] = 7; /* Distinguish the final entry from index zero. */
    const MeshCpI64Input cp = {axes, arities, 8, 1, factors, 2048};
    MeshValue *v = NULL;
    assert(mesh_value_import(ctx, "function.cp@1/i64-input", &cp, sizeof cp, &v) == MESH_OK);
    const char *targets[] = {"array/row-major-i64", "array/row-major-f64"};
    for (size_t i = 0; i < 2; ++i) {
        MeshAttr attrs[] = {{.key = "offset", .kind = MESH_ATTR_U64, .as.u64 = UINT64_MAX},
                            {.key = "length", .kind = MESH_ATTR_U64, .as.u64 = 1},
                            {.key = "rounding", .kind = MESH_ATTR_STRING, .as.string = "nearest-even"}};
        MeshBlob blob = {0};
        assert(mesh_value_export(ctx, v, targets[i], attrs, 2 + i, &blob) == MESH_OK);
        if (i) {
            double element;
            assert(blob.size == sizeof element);
            memcpy(&element, blob.data, sizeof element);
            assert(element == 7.0);
        } else {
            int64_t element;
            assert(blob.size == sizeof element);
            memcpy(&element, blob.data, sizeof element);
            assert(element == 7);
        }
        mesh_blob_release(ctx, &blob);
        attrs[1].as.u64 = 2;
        assert(mesh_value_export(ctx, v, targets[i], attrs, 2 + i, &blob) == MESH_INVALID);
        attrs[1].as.u64 = 0;
        assert(mesh_value_export(ctx, v, targets[i], attrs, 2 + i, &blob) == MESH_OK);
        assert(blob.size == 0);
        mesh_blob_release(ctx, &blob);
    }
    mesh_value_release(v);
}

static void final_group(MeshContext *ctx)
{
    MeshAxisGroup groups[] = {{UINT64_MAX, 1, 1}, {UINT64_MAX - 1, 1, 1}};
    const int64_t factors[] = {1, 1};
    MeshGroupedProductI64Input data = {groups, 2, factors, 2};
    MeshValue *v = NULL;
    const char *format = "function.grouped_product@1";
    assert(mesh_value_import(ctx, format, &data, sizeof data, &v) == MESH_OK);
    mesh_value_release(v);
    v = NULL;
    groups[1].count = 2;
    assert(mesh_value_import(ctx, format, &data, sizeof data, &v) == MESH_INVALID && !v);
    groups[1].count = 0;
    assert(mesh_value_import(ctx, format, &data, sizeof data, &v) == MESH_OK);
    mesh_value_release(v);
    v = NULL;
    groups[0].count = 2;
    assert(mesh_value_import(ctx, format, &data, sizeof data, &v) == MESH_INVALID && !v);
}

int main(void)
{
    MeshContext *ctx = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    final_entry(ctx);
    final_group(ctx);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    return 0;
}
