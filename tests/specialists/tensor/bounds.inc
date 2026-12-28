static void check_f02_growth_case(const F02GrowthFixture *f, const F02GrowthReference *reference, bool observed) {
  MeshConfig config = mesh_config_default();
  config.budget.max_rank = f->action_rank - !observed;
  config.budget.work_units = UINT32_C(1200000000);
  MeshContext *ctx = NULL;
  assert(mesh_context_create(&config, &ctx) == MESH_OK);
  MeshValue *operands[] = {f02_growth_import(ctx, f, 0), f02_growth_import(ctx, f, 1), f02_growth_import(ctx, f, 2)};
  const MeshValue *values[] = {operands[0], operands[1], operands[2]};
  MeshPolicy policy = tensor_test_policy(MESH_DOMAIN_INTERVAL);
  const double scalar_scale = ldexp(1.0, 3 * FILL_AXES * f->fractional_bits);
  const size_t count = observed ? 2 : 1;
  MeshGraph *graph = NULL;
  MeshNodeId slots[3], roots[2];
  assert(mesh_graph_create(ctx, &graph) == MESH_OK);
  for (size_t i = 0; i < 3; ++i) assert(mesh_graph_input(graph, i, &slots[i]) == MESH_OK);
  assert(mesh_graph_add(graph, &fill_apply, slots + 1, 2, &roots[1]) == MESH_OK);
  const MeshNodeId pair[] = {slots[0], roots[1]};
  assert(mesh_graph_add(graph, &fill_contract, pair, 2, &roots[0]) == MESH_OK);
  assert(mesh_graph_set_outputs(graph, roots, count) == MESH_OK);
  MeshPlan *plan = NULL;
  assert(mesh_plan_compile(ctx, graph, values, 3, &policy, &plan) == MESH_OK);
  MeshBlob explain = {0};
  assert(mesh_plan_explain(ctx, plan, &explain) == MESH_OK);
  assert((strstr(explain.data, "fusion=F02") != NULL) == !observed);
  if (observed) assert(strstr(explain.data, "reason=intermediate_observed\n"));
  else assert(strstr(explain.data, "implementation=S19.mpo.contract_applied.v1"));
  mesh_blob_release(ctx, &explain);
  MeshValue *results[] = {NULL, NULL};
  const MeshApiStatus status = mesh_plan_run(ctx, plan, values, 3, results, count);
  if (status != MESH_OK)
    fprintf(stderr, "F02 %zux%zu action rank %zu, %d fractional bits, %s: %s (%s)\n",
            f->rows, f->columns, f->action_rank, f->fractional_bits, observed ? "observed" : "fused",
            mesh_status_string(status), mesh_context_diagnostic(ctx).message);
  assert(status == MESH_OK);
  fill_check_enclosure(ctx, results[0], reference->scalar, scalar_scale);
  if (observed) {
    MeshValueInfo info;
    assert(mesh_value_describe(results[1], &info) == MESH_OK && info.rank_upper == f->action_rank &&
           info.domain == MESH_DOMAIN_INTERVAL);
    for (size_t axis = 0; axis < FILL_AXES; ++axis)
      check_tensor_axis(results[1], "domain", axis, fill_ids[2][axis], f->shape[0][axis]);
    const double action_scale = ldexp(1.0, 2 * FILL_AXES * f->fractional_bits);
    for (size_t row = 0; row < f->rows; ++row) {
      uint64_t point[FILL_AXES];
      fill_coordinates(row, f->shape[0], point);
      MeshValue *entry = tensor_at(ctx, results[1], &policy, point, FILL_AXES);
      fill_check_enclosure(ctx, entry, reference->action[row], action_scale);
      mesh_value_release(entry);
    }
  }
  fill_interval_release(results, count);
  mesh_plan_release(plan);
  plan = NULL;

  if (!observed) {
    const MeshRequest transfer = {.operation_id = "linear.contract_applied"};
    const char *pin = "S19.mpo.contract_applied.v1";
    MeshValue *direct = tensor_registration_call(ctx, pin, &transfer, values, 3, &policy);
    fill_check_enclosure(ctx, direct, reference->scalar, scalar_scale);
    mesh_value_release(direct);
    policy.disable_fusion = true;
    assert(mesh_plan_compile(ctx, graph, values, 3, &policy, &plan) == MESH_BUDGET && !plan);
    policy.disable_fusion = false;
    assert(mesh_graph_set_outputs(graph, roots, 2) == MESH_OK);
    assert(mesh_plan_compile(ctx, graph, values, 3, &policy, &plan) == MESH_BUDGET && !plan);
    assert(mesh_graph_set_outputs(graph, roots, 1) == MESH_OK);
    policy.use_abs_tolerance = true;
    policy.abs_tolerance = (double)(reference->scalar.high - reference->scalar.low) / (2 * scalar_scale);
    assert(mesh_plan_compile(ctx, graph, values, 3, &policy, &plan) == MESH_OK);
    MeshValue *unchanged = operands[0];
    const MeshAccounting before = mesh_context_usage(ctx);
    assert(mesh_plan_run(ctx, plan, values, 3, &unchanged, 1) == MESH_GUARANTEE);
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(unchanged == operands[0] && mesh_context_diagnostic(ctx).node == roots[0]);
    assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes &&
           after.charged_work > before.charged_work);
    mesh_plan_release(plan);
  }
  mesh_graph_release(graph);
  fill_interval_release(operands, 3);
  assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_f02_growth(void) {
  const uint32_t seeds[] = {UINT32_C(0xe9b170d5), UINT32_C(0x591c18bf), UINT32_C(0x36d075ab)};
  const struct {
    size_t extent, rank;
    int fractional_bits;
  } sweep[] = {{0, 2, 2}, {1, 2, 2}, {2, 2, 2}, {0, 3, 2}, {0, 4, 2}, {0, 2, 3}, {0, 2, 4}};
  size_t cases = 0;
  for (size_t seed = 0; seed < sizeof seeds / sizeof *seeds; ++seed)
    for (size_t i = 0; i < sizeof sweep / sizeof *sweep; ++i) {
      const F02GrowthFixture f = f02_growth_fixture(sweep[i].extent, sweep[i].rank, sweep[i].fractional_bits, seeds[seed]);
      const F02GrowthReference reference = f02_growth_reference(&f);
      check_f02_growth_case(&f, &reference, false);
      check_f02_growth_case(&f, &reference, true);
      ++cases;
    }
  transfer_oracle("S19.mpo.contract_applied.v1", MESH_DOMAIN_INTERVAL, "seeded-shape-rank-dyadic-growth", cases);
  printf("Enclosed F02 growth passed %zu seeded cases with adjacent action ranks and strict scalar tolerances.\n", cases);
}

static void check_malformed_mpo_imports(void) {
  const uint64_t input_axes[] = {7, 23}, output_axes[] = {41, 3};
  const uint64_t input_shape[] = {2, 3}, output_shape[] = {2, 2}, bonds[] = {1, 2, 1};
  const int64_t cores[] = {1, 0, 2, -1, 0, 3, -2, 1,
                           2, -1, 0, 1, 3, -2, -1, 2, 3, 0, -2, 1, 7};
  const MeshMpoI64Input input = {output_axes, input_axes, output_shape, input_shape, bonds, 2, cores, 20};
  const uint64_t duplicate_input[] = {7, 7}, duplicate_output[] = {41, 41};
  const uint64_t zero_bond[] = {1, 0, 1}, wrong_left[] = {2, 2, 1}, wrong_right[] = {1, 2, 2};
  const uint64_t zero_arity[] = {2, 0}, huge_arity[] = {SIZE_MAX, 2};
  MeshMpoI64Input invalid[9];
  for (size_t i = 0; i < sizeof invalid / sizeof *invalid; ++i) invalid[i] = input;
  invalid[0].input_axis_ids = duplicate_input;
  invalid[1].output_axis_ids = duplicate_output;
  invalid[2].ranks = zero_bond;
  invalid[3].ranks = wrong_left;
  invalid[4].ranks = wrong_right;
  invalid[5].input_arities = zero_arity;
  invalid[6].coefficient_count = 19;
  invalid[7].coefficient_count = 21;
  invalid[8].output_arities = huge_arity;
  MeshContext *ctx = NULL;
  MeshValue *mpo = NULL, *vector = NULL;
  assert(mesh_context_create(NULL, &ctx) == MESH_OK);
  assert(mesh_value_import(ctx, "linear.mpo@1", &input, sizeof input, &mpo) == MESH_OK);
  for (size_t i = 0; i < sizeof invalid / sizeof *invalid; ++i) {
    const MeshApiStatus expected = i == 8 ? MESH_RANGE : MESH_INVALID;
    MeshValue *previous = mpo;
    const MeshAccounting before = mesh_context_usage(ctx);
    assert(mesh_value_import(ctx, "linear.mpo@1", &invalid[i], sizeof invalid[i], &previous) == expected);
    assert(previous == mpo && mesh_context_diagnostic(ctx).code == expected);
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
    assert(after.charged_work >= before.charged_work);
  }

  const uint64_t unit_bonds[] = {1, 1, 1};
  const int64_t vector_cores[] = {1, -2, 2, 0, 1};
  const MeshTtI64Input vector_input = {input_axes, input_shape, unit_bonds, 2, vector_cores, 5};
  assert(mesh_value_import(ctx, "function.tt@1", &vector_input, sizeof vector_input, &vector) == MESH_OK);
  const MeshRequest apply = {.operation_id = "linear.apply"};
  const MeshValue *args[] = {mpo, vector};
  for (size_t pinned = 0; pinned < 2; ++pinned) {
    MeshValue *out = NULL;
    const MeshApiStatus status = pinned ? mesh_call_specialist(ctx, "S19.mpo.apply.v1", &apply, args, 2, NULL, &out)
                                         : mesh_call(ctx, &apply, args, 2, NULL, &out);
    assert(status == MESH_OK);
    const MeshValue *single[] = {out};
    for (uint64_t a = 0; a < 2; ++a)
      for (uint64_t b = 0; b < 2; ++b) {
        int64_t expected = 0;
        for (size_t x = 0; x < 2; ++x)
          for (size_t y = 0; y < 3; ++y)
            for (size_t r = 0; r < 2; ++r)
              expected += cores[(a * 2 + x) * 2 + r] * cores[8 + (r * 2 + b) * 3 + y] *
                          vector_cores[x] * vector_cores[2 + y];
        const uint64_t point[] = {a, b};
        const MeshAttr at = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {point, 2}};
        const MeshRequest query = {"function.evaluate", &at, 1};
        MeshValue *found = NULL;
        int64_t actual = 0;
        assert(mesh_call(ctx, &query, single, 1, NULL, &found) == MESH_OK);
        assert(mesh_value_get_i64(ctx, found, &actual) == MESH_OK && actual == expected);
        mesh_value_release(found);
      }
    mesh_value_release(out);
  }
  binary_oracle("S19.mpo.apply.v1", MESH_DOMAIN_Z, MESH_DOMAIN_Z, MESH_DOMAIN_Z, "retained-mpo-after-bad-imports", 4);
  mesh_value_release(vector);
  mesh_value_release(mpo);
  assert(mesh_context_destroy(ctx) == MESH_OK);
}
