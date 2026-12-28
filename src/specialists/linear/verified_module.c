/* A solver's proposal and an independently supplied proposal share the
 * same S74 certificate. The pair descriptor alone makes no accuracy claim. */
#include "specialists/linear/inverse.h"
#include "specialists/linear/krylov.h"
#include "specialists/linear/qr.h"

static MeshApiStatus import_schedule(MeshContext *ctx, const char *id, const void *input, size_t size,
                                     MeshValue **out)
{
    if (strcmp(id, "linear.qr_schedule@1"))
        return MESH_UNSUPPORTED;
    return input ? mesh_qr_import(ctx, input, size, out) : MESH_INVALID;
}

#define QR(OP, N, A, B, OUT)                                                                                 \
    {"S68", "S68.qr." OP ".v1", "linear.qr_" OP, N, {MESH_KIND_##A, MESH_KIND_##B}, MESH_KIND_##OUT,           \
     MESH_PRECISION_EXACT, &mesh_qr_module, false}

static const MeshBuiltinRoute qr[] = {
    QR("factor", 2, CSR, QR_SCHEDULE, QR),
    QR("apply", 2, QR, NUM_VECTOR, NUM_VECTOR),
    QR("transpose", 2, QR, NUM_VECTOR, NUM_VECTOR),
    QR("solve", 2, QR, NUM_VECTOR, NUM_VECTOR),
    QR("norms", 1, QR, QR, NUM_VECTOR)
};
#undef QR

static const MeshBuiltinRoute cg = {
    "S69", "S69.cg.solve.v1", "linear.cg", 2, {MESH_KIND_CSR, MESH_KIND_NUM_VECTOR},
    MESH_KIND_NUM_VECTOR, MESH_PRECISION_EXACT, &mesh_cg_module, false};
static const MeshBuiltinRoute gmres = {
    "S70", "S70.gmres.solve.v1", "linear.gmres", 2, {MESH_KIND_INVERSE, MESH_KIND_NUM_VECTOR},
    MESH_KIND_NUM_VECTOR, MESH_PRECISION_EXACT, &mesh_gmres_module, false};
static const MeshBuiltinRoute inverse = {
    "S74", "S74.inverse.certify.v1", "linear.certify_inverse", 3,
    {MESH_KIND_INVERSE, MESH_KIND_NUM_VECTOR, MESH_KIND_NUM_VECTOR},
    MESH_KIND_NUM_VECTOR, MESH_PRECISION_EXACT, &mesh_inverse_module, false};

const MeshNativeModule mesh_qr_module = {
    qr, sizeof qr / sizeof qr[0], import_schedule, mesh_qr_probe, mesh_qr_run, NULL, NULL, mesh_qr_destroy, NULL};
const MeshNativeModule mesh_cg_module = {
    &cg, 1, NULL, mesh_cg_probe, mesh_cg_run, NULL, NULL, NULL, NULL};
const MeshNativeModule mesh_gmres_module = {
    &gmres, 1, NULL, mesh_gmres_probe, mesh_gmres_run, NULL, NULL, NULL, NULL};
const MeshNativeModule mesh_inverse_module = {
    &inverse, 1, mesh_inverse_import, mesh_inverse_probe, mesh_inverse_run, NULL, NULL, mesh_inverse_destroy, NULL};
