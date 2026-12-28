/* Exact systems share operations by operand kind. Symbolic patterns and
 * numerical factors have separate owners and independent lifetimes. */
#include "specialists/linear/bareiss.h"
#include "specialists/linear/pattern.h"
#include "specialists/linear/schur.h"

#define ROUTE(FAMILY, PIN, OP, N, A, B, OUT, OWNER)                                                \
    {FAMILY, FAMILY "." PIN ".v1", "linear." OP, N, {MESH_KIND_##A, MESH_KIND_##B}, MESH_KIND_##OUT, \
     MESH_PRECISION_EXACT, &mesh_##OWNER##_module, false}

static const MeshBuiltinRoute block_routes[] = {
    ROUTE("S64", "blocks.apply", "block_apply", 2, BLOCKS, NUM_VECTOR, NUM_VECTOR, blocks),
    ROUTE("S64", "blocks.solve", "solve", 2, BLOCKS, NUM_VECTOR, NUM_VECTOR, blocks),
    ROUTE("S64", "blocks.trace", "block_trace", 1, BLOCKS, BLOCKS, NUM_Q, blocks),
    ROUTE("S64", "blocks.determinant", "determinant", 1, BLOCKS, BLOCKS, NUM_Q, blocks),
};

static const MeshBuiltinRoute pattern_routes[] = {
    ROUTE("S66", "pattern.analyze", "elimination_pattern", 1, CSR, CSR, PATTERN, pattern),
    ROUTE("S66", "pattern.describe", "describe_pattern", 1, PATTERN, PATTERN, NUM_VECTOR, pattern),
};

static const MeshBuiltinRoute ldlt_routes[] = {
    ROUTE("S67", "ldlt.factor", "ldlt", 2, CSR, PATTERN, LDLT, ldlt),
    ROUTE("S67", "ldlt.solve", "solve", 2, LDLT, NUM_VECTOR, NUM_VECTOR, ldlt),
};

static const MeshBuiltinRoute bareiss_routes[] = {
    ROUTE("S71", "bareiss.solve", "solve", 2, BAREISS, NUM_VECTOR, NUM_VECTOR, bareiss),
    ROUTE("S71", "bareiss.determinant", "determinant", 1, BAREISS, BAREISS, NUM_Q, bareiss),
};

static const MeshBuiltinRoute schur_routes[] = {
    ROUTE("S72", "schur.condense", "condense", 2, SCHUR, NUM_VECTOR, NUM_VECTOR, schur),
    ROUTE("S72", "schur.solve", "schur_solve", 2, SCHUR, NUM_VECTOR, NUM_VECTOR, schur),
};

#undef ROUTE

static MeshApiStatus import_schur(MeshContext *ctx, const char *id, const void *input, size_t size,
                                  MeshValue **out)
{
    return strcmp(id, "linear.schur@1") ? MESH_UNSUPPORTED : mesh_schur_import(ctx, input, size, out);
}

#define TABLE(routes) routes, sizeof routes / sizeof routes[0]

const MeshNativeModule mesh_blocks_module = {
    TABLE(block_routes), mesh_blocks_import, mesh_blocks_probe, mesh_blocks_run, NULL, NULL, mesh_blocks_destroy, NULL};
const MeshNativeModule mesh_pattern_module = {
    TABLE(pattern_routes), NULL, mesh_pattern_probe, mesh_pattern_run, NULL, NULL, NULL, NULL};
const MeshNativeModule mesh_ldlt_module = {
    TABLE(ldlt_routes), NULL, mesh_ldlt_probe, mesh_ldlt_run, NULL, NULL, mesh_ldlt_destroy, NULL};
const MeshNativeModule mesh_bareiss_module = {
    TABLE(bareiss_routes), mesh_bareiss_import, mesh_bareiss_probe, mesh_bareiss_run, NULL, NULL,
    mesh_bareiss_destroy, NULL};
const MeshNativeModule mesh_schur_module = {
    TABLE(schur_routes), import_schur, mesh_schur_probe, mesh_schur_run, NULL, NULL, mesh_schur_clear, NULL};
