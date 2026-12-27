/* Dump the default compiled registry for the offline documentation generator. */
#include <mesh/mesh.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static MeshApiStatus dump_entry(MeshContext *ctx, const char *id)
{
    if (!id) return MESH_INVALID;
    MeshBlob blob = {0};
    MeshApiStatus status = mesh_registry_describe(ctx, id, &blob);
    if (status == MESH_OK) {
        if (printf("@@ %s\n", id) < 0 || fwrite(blob.data, 1, blob.size, stdout) != blob.size)
            status = MESH_INTERNAL;
        mesh_blob_release(ctx, &blob);
    }
    return status;
}

/* Keep the documentation check tied to the compiled defaults, including
 * implicit zero initializers and platform-dependent size expressions. */
static int dump_defaults(void)
{
    const MeshBudget b = mesh_config_default().budget;
    const MeshPolicy p = mesh_policy_default();
#define LIMIT(field) printf(#field " %zu\n", b.field)
    LIMIT(work_units);
    LIMIT(live_bytes);
    LIMIT(output_bytes);
    LIMIT(resident_bytes);
    LIMIT(max_coefficient_bits);
    LIMIT(max_terms);
    LIMIT(max_rank);
    LIMIT(max_context_bits);
    LIMIT(max_plan_candidates);
    LIMIT(max_conversion_depth);
    LIMIT(max_plan_states);
#undef LIMIT
    if (p.precision != MESH_PRECISION_EXACT || !p.compact_only || p.allow_dense ||
        p.prefer_memory || p.use_abs_tolerance || p.use_rel_tolerance || p.abs_tolerance != 0 ||
        p.rel_tolerance != 0 || p.result_format || p.disable_fusion)
        return EXIT_FAILURE;
    return ferror(stdout) ? EXIT_FAILURE : EXIT_SUCCESS;
}

int main(int argc, char **argv)
{
    if (argc == 2 && strcmp(argv[1], "--defaults") == 0)
        return dump_defaults();
    if (argc != 1)
        return EXIT_FAILURE;
    MeshContext *ctx = NULL;
    MeshApiStatus status = mesh_context_create(NULL, &ctx);
    if (status != MESH_OK) return EXIT_FAILURE;
    size_t count = mesh_registry_specialist_count(ctx);
    for (size_t i = 0; status == MESH_OK && i < count; ++i)
        status = dump_entry(ctx, mesh_registry_specialist_id(ctx, i));
    if (status == MESH_OK)
        status = dump_entry(ctx, "core");
    if (status != MESH_OK)
        fprintf(stderr, "Cannot dump registry: %s\n", mesh_status_string(status));
    return mesh_context_destroy(ctx) == MESH_OK && status == MESH_OK && !ferror(stdout)
        ? EXIT_SUCCESS : EXIT_FAILURE;
}
