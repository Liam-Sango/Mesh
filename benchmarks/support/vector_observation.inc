/* Import one to three vectors and decode one coordinate under the same caps. */
static ReductionTrial vector_observation3(const MeshNumericVectorInput *a, const MeshNumericVectorInput *b,
                                         const MeshNumericVectorInput *c, size_t resident, const char *pin, const char *op,
                                         const MeshAttr *attr, size_t coordinate, int64_t expected,
                                         bool pinned, ReductionLimit cap)
{
    MeshConfig cfg = mesh_config_default();
    cfg.budget.resident_bytes = resident;
    cfg.budget.work_units = cap.work;
    cfg.budget.live_bytes = cap.bytes;
    cfg.budget.output_bytes = cap.output;
    MeshContext *ctx = NULL;
    MeshValue *v = NULL, *second = NULL, *third = NULL, *result = NULL, *entry = NULL;
    ReductionTrial t = {.stage = "context", .status = mesh_context_create(&cfg, &ctx)};
    if (t.status == MESH_OK) {
        t.stage = "import";
        t.status = mesh_value_import(ctx, "vector.number@1", a, sizeof *a, &v);
    }
    if (t.status == MESH_OK && b)
        t.status = mesh_value_import(ctx, "vector.number@1", b, sizeof *b, &second);
    if (t.status == MESH_OK && c)
        t.status = mesh_value_import(ctx, "vector.number@1", c, sizeof *c, &third);
    if (t.status == MESH_OK && c) {
        t.stage = op;
        const MeshValue *inputs[] = {v, second, third};
        const MeshRequest req = {op, attr, attr != NULL};
        t.status = pinned ? mesh_call_specialist(ctx, pin, &req, inputs, 3, NULL, &result)
                          : mesh_call(ctx, &req, inputs, 3, NULL, &result);
        if (t.status != MESH_OK && result)
            exit(2);
    } else if (t.status == MESH_OK)
        t.status = exact_step(&t, ctx, pinned ? pin : NULL, op, v, second, attr, &result);
    if (t.status == MESH_OK) {
        const MeshAttr index = {"index", MESH_ATTR_U64, {.u64 = coordinate}};
        t.status = exact_step(&t, ctx, pinned ? "mesh.vector.entry.v1" : NULL, "vector.entry",
                              result, NULL, &index, &entry);
    }
    if (t.status == MESH_OK) {
        int64_t answer = INT64_MIN;
        t.stage = "decode";
        t.status = mesh_value_get_i64(ctx, entry, &answer);
        if (t.status == MESH_OK ? answer != expected : answer != INT64_MIN)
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
        mesh_value_release(entry);
        mesh_value_release(result);
        mesh_value_release(third);
        mesh_value_release(second);
        mesh_value_release(v);
        CHECK(mesh_context_destroy(ctx));
    }
    return t;
}

static ReductionTrial vector_observation(const MeshNumericVectorInput *a, const MeshNumericVectorInput *b,
                                         size_t resident, const char *pin, const char *op,
                                         const MeshAttr *attr, size_t coordinate, int64_t expected,
                                         bool pinned, ReductionLimit cap)
{
    return vector_observation3(a, b, NULL, resident, pin, op, attr, coordinate, expected, pinned, cap);
}
