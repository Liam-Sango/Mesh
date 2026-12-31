/* One row of representatives at a time, using only installed Mesh APIs. */
#include "strip.h"
#include <mesh/formats/matrix.h>
#include <mesh/formats/vector.h>
#include <stdio.h>
#include <string.h>

static MeshNumberInput integer(int64_t x, uint32_t limbs[2])
{
    const uint64_t mag = x < 0 ? 0 - (uint64_t)x : (uint64_t)x;
    limbs[0] = (uint32_t)mag;
    limbs[1] = (uint32_t)(mag >> 32);
    MeshNumberInput v = {0};
    if (mag)
        v.numerator = (MeshIntegerInput){x < 0 ? -1 : 1, limbs[1] ? 2u : 1u, limbs};
    return v;
}

static bool valid(MeshApiStatus status, const MeshValue *v, const char *format)
{
    MeshValueInfo info;
    if (status != MESH_OK) {
        fprintf(stderr, "%s: %s\n", format, mesh_status_string(status));
        return false;
    }
    return mesh_value_describe(v, &info) == MESH_OK && info.domain == MESH_DOMAIN_Z &&
           info.guarantee == MESH_PRECISION_EXACT && !strcmp(info.format_id, format);
}

bool strip_matrix(MeshContext *ctx, Scratch *s, size_t width, MeshValue **out)
{
    size_t used = 0;
    s->offsets[0] = 0;
    for (size_t x = 0; x < width; ++x) {
        for (size_t j = 0; j < LANES; ++j) {
            if (s->row[x][j]) {
                s->columns[used] = LANES * x + j;
                s->values[used] = integer(s->row[x][j], s->limbs[used]);
                ++used;
            }
        }
        s->offsets[x + 1] = used;
    }
    const MeshCsrInput input = {MESH_DOMAIN_Z, width, width * LANES, used, s->offsets,
                                s->columns, width + 1, used, s->values, used};
    const MeshApiStatus status =
        mesh_value_import(ctx, "linear.csr@1", &input, sizeof input, out);
    return valid(status, *out, "linear.csr@1");
}

bool strip_apply(MeshContext *ctx, Scratch *s, size_t width, const MeshValue *matrix,
                 int64_t *next)
{
    for (size_t x = 0; x < width; ++x)
        for (size_t j = 0; j < LANES; ++j) {
            const size_t i = x * LANES + j;
            s->values[i] = integer(s->row[x][j], s->limbs[i]);
        }
    const MeshNumericVectorInput input = {MESH_DOMAIN_Z, width * LANES, NULL, s->values};
    MeshValue *rhs = NULL, *result = NULL;
    MeshBlob block = {0};
    MeshPolicy policy = mesh_policy_default();
    policy.allow_dense = true;
    policy.compact_only = false;
    policy.precision = MESH_PRECISION_EXACT;
    MeshApiStatus status =
        mesh_value_import(ctx, "vector.number@1", &input, sizeof input, &rhs);
    bool ok = valid(status, rhs, "vector.number@1");
    if (ok) {
        const MeshValue *args[] = {matrix, rhs};
        const MeshRequest req = {"linear.apply", NULL, 0};
        status = mesh_call_specialist(ctx, "S21.csr.apply.v1", &req, args, 2, &policy, &result);
        ok = valid(status, result, "vector.number@1");
    }
    if (ok) {
        status = mesh_value_export(ctx, result, "array/row-major-i64", NULL, 0, &block);
        ok = status == MESH_OK && block.size == width * sizeof *next;
        if (ok)
            memcpy(next, block.data, block.size);
        else
            fprintf(stderr, "row export: %s\n", mesh_status_string(status));
    }
    mesh_blob_release(ctx, &block);
    mesh_value_release(result);
    mesh_value_release(rhs);
    return ok;
}
