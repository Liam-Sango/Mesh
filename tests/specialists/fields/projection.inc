static void projection_tests(void)
{
    uint64_t ids[] = {10, 11, 12}, dims[] = {2, 2, 2};
    int64_t factors[] = {1, 2, 3, 4, 5, 6};
    MeshCpI64Input spec = {ids, dims, 3, 1, factors, 6};
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = SIZE_MAX;
    MeshContext *c = NULL;
    MeshValue *f = NULL, *projected = NULL, *result = NULL;
    assert(mesh_context_create(&cfg, &c) == MESH_OK);
    assert(mesh_value_import(c, "function.cp@1", &spec, sizeof spec, &f) == MESH_OK);
    MeshAttr component = {.key = "component", .kind = MESH_ATTR_U64, .as.u64 = 7};
    MeshRequest wrap = {"convert.field", &component, 1};
    const MeshValue *wrap_args[] = {f};
    MeshValue *field = NULL, *alias = NULL;
    assert(mesh_call(c, &wrap, wrap_args, 1, NULL, &field) == MESH_OK);
    MeshAxisGroup group;
    assert(mesh_value_axis_group(field, "domain", 2, &group) == MESH_OK && group.id_base == 12 &&
           group.arity == 2);
    MeshRequest unwrap = {"convert.function", &component, 1};
    const MeshValue *unwrap_args[] = {field};
    assert(mesh_call(c, &unwrap, unwrap_args, 1, NULL, &alias) == MESH_OK);
    assert(alias == f);
    mesh_value_release(alias);
    mesh_value_release(field);
    uint64_t component_ids[] = {7, 8};
    const MeshValue *components[] = {f, f};
    MeshStructuredVectorFieldInput vector_field = {2, component_ids, components};
    MeshValue *vf = NULL;
    assert(mesh_value_import(c, "field.cp_or_tt@1/vector-input", &vector_field, sizeof vector_field - 1, &vf) ==
           MESH_INVALID && !vf);
    assert(mesh_value_import(c, "field.cp_or_tt@1/vector-input", &vector_field, sizeof vector_field, &vf) == MESH_OK);
    MeshValueInfo field_info;
    assert(mesh_value_describe(vf, &field_info) == MESH_OK && !strcmp(field_info.format_id, "field.cp_or_tt@1"));
    if (sizeof(MeshStructuredFieldInput) != sizeof vector_field) {
        MeshValue *legacy = NULL;
        assert(mesh_value_import(c, "field.cp_or_tt@1", &vector_field, sizeof vector_field, &legacy) == MESH_OK);
        mesh_value_release(legacy);
    }
    component.as.u64 = 8;
    const MeshValue *vfa[] = {vf};
    assert(mesh_call(c, &unwrap, vfa, 1, NULL, &alias) == MESH_OK && alias == f);
    mesh_value_release(alias);
    uint64_t wp[] = {0, 0, 0, 1, 1, 1};
    MeshAttr wattr[] = {{.key = "component", .kind = MESH_ATTR_U64, .as.u64 = 8},
                        {.key = "points", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {wp, 6}},
                        {.key = "count", .kind = MESH_ATTR_U64, .as.u64 = 2}};
    MeshRequest wsample = {"field.sample_points", wattr, 3};
    MeshValue *ws = NULL;
    assert(mesh_call(c, &wsample, vfa, 1, NULL, &ws) == MESH_OK);
    assert(entry(c, ws, 0) == 15 && entry(c, ws, 1) == 48);
    mesh_value_release(ws);
    uint64_t ranks[] = {1, 1, 1, 1};
    MeshTtI64Input tts = {ids, dims, ranks, 3, factors, 6};
    MeshValue *tt = NULL, *tf = NULL;
    assert(mesh_value_import(c, "function.tt@1", &tts, sizeof tts, &tt) == MESH_OK);
    MeshStructuredFieldInput tfi = {8, tt};
    assert(mesh_value_import(c, "field.cp_or_tt@1", &tfi, sizeof tfi, &tf) == MESH_OK);
    const MeshValue *tfa[] = {tf};
    assert(mesh_call(c, &wsample, tfa, 1, NULL, &ws) == MESH_OK);
    assert(entry(c, ws, 0) == 15 && entry(c, ws, 1) == 48);
    mesh_value_release(ws);
    uint64_t tz[] = {12}, ts[] = {0, 0}, tl[] = {2, 2};
    MeshAttr tattrs[] = {{.key = "component", .kind = MESH_ATTR_U64, .as.u64 = 8},
                         {.key = "axes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {tz, 1}},
                         {.key = "starts", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {ts, 2}},
                         {.key = "sizes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {tl, 2}}};
    MeshRequest tpr = {"field.materialize_projected_tile", tattrs, 4};
    assert(mesh_call(c, &tpr, tfa, 1, NULL, &ws) == MESH_OK);
    assert(entry(c, ws, 0) == 33 && entry(c, ws, 1) == 44 && entry(c, ws, 2) == 66 &&
           entry(c, ws, 3) == 88);
    mesh_value_release(ws);
    mesh_value_release(tf);
    mesh_value_release(tt);
    MeshGraph *graph = NULL;
    MeshPlan *plan = NULL;
    MeshNodeId source, pr, tn;
    assert(mesh_graph_create(c, &graph) == MESH_OK);
    assert(mesh_graph_input(graph, 0, &source) == MESH_OK);
    uint64_t za[] = {12}, starts0[] = {0, 0}, sizes0[] = {2, 2};
    MeshAttr ga[] = {{.key = "component", .kind = MESH_ATTR_U64, .as.u64 = 8},
                     {.key = "axes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {za, 1}}};
    MeshRequest gp = {"field.project", ga, 2};
    assert(mesh_graph_add(graph, &gp, &source, 1, &pr) == MESH_OK);
    MeshAttr window[] = {{.key = "starts", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {starts0, 2}},
                         {.key = "sizes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {sizes0, 2}}};
    MeshRequest gt = {"field.materialize_tile", window, 2};
    assert(mesh_graph_add(graph, &gt, &pr, 1, &tn) == MESH_OK);
    assert(mesh_graph_set_outputs(graph, &tn, 1) == MESH_OK);
    MeshPolicy policy = mesh_policy_default();
    policy.compact_only = false;
    policy.allow_dense = true;
    assert(mesh_plan_compile(c, graph, vfa, 1, &policy, &plan) == MESH_OK);
    MeshBlob explanation = {0};
    assert(mesh_plan_explain(c, plan, &explanation) == MESH_OK);
    assert(strstr(explanation.data, "operation=field.project") && !strstr(explanation.data, "fusion=F06"));
    mesh_blob_release(c, &explanation);
    MeshValue *gpixels = NULL;
    assert(mesh_plan_run(c, plan, vfa, 1, &gpixels, 1) == MESH_OK);
    assert(entry(c, gpixels, 0) == 33 && entry(c, gpixels, 3) == 88);
    mesh_value_release(gpixels);
    assert(mesh_call(c, &tpr, vfa, 1, &policy, &gpixels) == MESH_OK);
    assert(entry(c, gpixels, 0) == 33 && entry(c, gpixels, 1) == 44 && entry(c, gpixels, 2) == 66 &&
           entry(c, gpixels, 3) == 88);
    mesh_value_release(gpixels);
    mesh_plan_release(plan);
    mesh_graph_release(graph);
    mesh_value_release(vf);
    component.as.u64 = 7;
    uint64_t axis[] = {12};
    MeshAttr a = {.key = "axes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {axis, 1}};
    MeshRequest p = {"field.project", &a, 1};
    const MeshValue *pa[] = {f};
    assert(mesh_call(c, &p, pa, 1, NULL, &projected) == MESH_OK);
    uint64_t idx[] = {1, 1};
    MeshAttr i = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {idx, 2}};
    MeshRequest ev = {"function.evaluate", &i, 1};
    const MeshValue *ea[] = {projected};
    assert(mesh_call(c, &ev, ea, 1, NULL, &result) == MESH_OK);
    int64_t v;
    assert(mesh_value_get_i64(c, result, &v) == MESH_OK && v == 88);
    mesh_value_release(result);
    uint64_t start[] = {0, 0}, sizes[] = {2, 2};
    MeshAttr ta[] = {{.key = "axes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {axis, 1}},
                     {.key = "starts", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {start, 2}},
                     {.key = "sizes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {sizes, 2}}};
    uint64_t chosen[] = {1};
    MeshAttr sa[] = {{.key = "axes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {axis, 1}},
                     {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {chosen, 1}}};
    MeshRequest sr = {"field.slice", sa, 2};
    MeshValue *slice = NULL, *sample = NULL;
    assert(mesh_call(c, &sr, pa, 1, NULL, &slice) == MESH_OK);
    const MeshValue *slice_args[] = {slice};
    assert(mesh_call(c, &ev, slice_args, 1, NULL, &sample) == MESH_OK);
    assert(mesh_value_get_i64(c, sample, &v) == MESH_OK && v == 48);
    mesh_value_release(sample);
    mesh_value_release(slice);
    MeshRequest tr = {"field.materialize_projected_tile", ta, 3};
    MeshValue *tile = NULL;
    assert(mesh_call(c, &tr, pa, 1, NULL, &tile) == MESH_OK);
    assert(entry(c, tile, 0) == 33 && entry(c, tile, 1) == 44 && entry(c, tile, 2) == 66 &&
           entry(c, tile, 3) == 88);
    uint64_t pt[] = {0, 0, 0, 1, 1, 1};
    MeshAttr pta[] = {{.key = "points", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {pt, 6}},
                      {.key = "count", .kind = MESH_ATTR_U64, .as.u64 = 2}};
    MeshRequest ptr = {"field.sample_points", pta, 2};
    MeshValue *samples = NULL;
    assert(mesh_call(c, &ptr, pa, 1, NULL, &samples) == MESH_OK);
    assert(entry(c, samples, 0) == 15 && entry(c, samples, 1) == 48);
    mesh_value_release(samples);
    mesh_value_release(tile);
    mesh_value_release(projected);
    mesh_value_release(f);
    assert(mesh_context_destroy(c) == MESH_OK);
    cfg.budget.output_bytes = 1;
    c = NULL;
    f = NULL;
    result = NULL;
    assert(mesh_context_create(&cfg, &c) == MESH_OK);
    assert(mesh_value_import(c, "function.cp@1", &spec, sizeof spec, &f) == MESH_OK);
    const MeshValue *limited_args[] = {f};
    assert(mesh_call(c, &ptr, limited_args, 1, NULL, &result) == MESH_BUDGET && result == NULL);
    assert(mesh_context_usage(c).emitted_bytes == 0);
    mesh_value_release(f);
    assert(mesh_context_destroy(c) == MESH_OK);
}
static MeshAccounting instance_repeat_run(uint64_t repeats)
{
    uint32_t one = 1;
    MeshNumberInput z = {0}, o = {.numerator = {1, 1, &one}};
    MeshAffine3Input transform = {
        .domain = MESH_DOMAIN_Q, .matrix = {o, z, z, z, o, z, z, z, o}, .bias = {o, z, z}};
    MeshNumberInput lower[] = {z, z, z}, upper[] = {o, o, o};
    MeshBoxInput bs = {MESH_DOMAIN_Q, 3, lower, upper};
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = SIZE_MAX;
    MeshContext *c = NULL;
    MeshValue *a = NULL, *box = NULL, *instances = NULL, *hull = NULL;
    assert(mesh_context_create(&cfg, &c) == MESH_OK);
    assert(mesh_value_import(c, "geometry.affine3@1", &transform, sizeof transform, &a) == MESH_OK);
    assert(mesh_value_import(c, "bounds.box@1", &bs, sizeof bs, &box) == MESH_OK);
    MeshAffine3InstanceGroup group = {a, box, repeats};
    MeshAffine3InstancesInput is = {1, &group};
    assert(mesh_value_import(c, "geometry.affine3_instances@1", &is, sizeof is, &instances) == MESH_OK);
    MeshRequest req = {"geometry.instance_bounds", NULL, 0};
    const MeshValue *inputs[] = {instances};
    assert(mesh_call(c, &req, inputs, 1, NULL, &hull) == MESH_OK);
    assert(endpoint(c, hull, 0, false) == 1 && endpoint(c, hull, 0, true) == 2);
    MeshAccounting usage = mesh_context_usage(c);
    mesh_value_release(hull);
    mesh_value_release(instances);
    mesh_value_release(box);
    mesh_value_release(a);
    assert(mesh_context_destroy(c) == MESH_OK);
    return usage;
}
