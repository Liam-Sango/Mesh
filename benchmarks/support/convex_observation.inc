/* Both bounded LP values and support queries import a table and a
 * direction. Include the optional support accessor in the timed trial. */
static ReductionTrial convex_observation(const MeshNumericVectorInput *data,
                                         const MeshNumericVectorInput *direction, size_t resident,
                                         bool vertices, bool pinned, uint64_t expected, ReductionLimit cap)
{
    MeshConfig cfg = mesh_config_default();
    cfg.budget.resident_bytes = resident;
    cfg.budget.work_units = cap.work;
    cfg.budget.live_bytes = cap.bytes;
    cfg.budget.output_bytes = cap.output;
    MeshContext *ctx = NULL;
    MeshValue *p = NULL, *u = NULL, *obs = NULL, *result = NULL;
    ReductionTrial t = {.stage = "context", .status = mesh_context_create(&cfg, &ctx)};
    if (t.status == MESH_OK) {
        t.stage = "import";
        t.status = mesh_value_import(ctx, "vector.number@1", data, sizeof *data, &p);
    }
    if (t.status == MESH_OK)
        t.status = mesh_value_import(ctx, "vector.number@1", direction, sizeof *direction, &u);
    if (t.status == MESH_OK && vertices)
        t.status = exact_step(&t, ctx, pinned ? "S99.support.vertices.v1" : NULL,
                              "support.vertices", p, u, NULL, &obs);
    if (t.status == MESH_OK && vertices)
        t.status = exact_step(&t, ctx, pinned ? "S99.support.value.v1" : NULL,
                              "support.value", obs, NULL, NULL, &result);
    if (t.status == MESH_OK && !vertices)
        t.status = exact_step(&t, ctx, pinned ? "S89.lp.value.v1" : NULL, "lp.value", p, u, NULL, &result);
    if (t.status == MESH_OK) {
        int64_t answer = INT64_MIN;
        t.stage = "decode";
        t.status = mesh_value_get_i64(ctx, result, &answer);
        if (t.status == MESH_OK ? (uint64_t)answer != expected : answer != INT64_MIN)
            exit(2);
    }
    if (t.status != MESH_BUDGET)
        CHECK(t.status);
    if (t.status == MESH_OK)
        t.stage = "complete";
    if (ctx) {
        MeshAccounting used = mesh_context_usage(ctx);
        t.work = used.charged_work;
        t.peak = used.peak_bytes;
        if (t.work > cap.work || t.peak > cap.bytes ||
            used.emitted_bytes != (t.status == MESH_OK ? sizeof(int64_t) : 0))
            exit(2);
        mesh_value_release(result);
        mesh_value_release(obs);
        mesh_value_release(u);
        mesh_value_release(p);
        CHECK(mesh_context_destroy(ctx));
    }
    return t;
}
