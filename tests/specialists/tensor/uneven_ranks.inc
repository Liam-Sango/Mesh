static void check_uneven_mpo_fill(void) {
  for (size_t variant = 0; variant < 2; ++variant) {
    const FillFixture f = fill_fixture(variant);
    for (size_t method = 0; method < 2; ++method) {
      fill_check_caps(&f, variant, method != 0);
      fill_check_matrix(&f, MESH_DOMAIN_Z, method != 0);
    }
    fill_check_matrix(&f, MESH_DOMAIN_Q, variant != 0);
    fill_check_f02(&f, false);
    fill_check_f02(&f, true);
  }
  const struct { MeshDomain domain; unsigned compositions, applications; } receipts[] = {
      {MESH_DOMAIN_Q, 1, 2}, {MESH_DOMAIN_Z, 2, 4},
  };
  for (size_t i = 0; i < sizeof receipts / sizeof *receipts; ++i) {
    const int domain = (int)receipts[i].domain;
    printf("registration_oracle S19.mpo.compose.v1 inputs=%d,%d domain=%d case=uneven-mpo-compose checks=%u\n",
           domain, domain, domain, receipts[i].compositions * FILL_N * FILL_N);
    printf("registration_oracle S19.mpo.apply.v1 inputs=%d,%d domain=%d case=uneven-mpo-apply checks=%u\n",
           domain, domain, domain, receipts[i].applications * FILL_N * FILL_N);
  }
}

enum { FILL_SAMPLES = 3, FILL_UNCERTAIN = 2 };
static const size_t fill_sample_indices[FILL_SAMPLES] = {0, 3, 7};
static const uint64_t fill_signal_ranks[] = {1, 2, 1, 2, 1}, fill_observer_ranks[] = {1, 2, 2, 1, 1};
static const int64_t fill_signal_cells[] = {1, -1, 2, 1, 0, 2, -1, 2, 1, 0, 1, 2, -2, 1};
static const int64_t fill_observer_cells[] = {-1, 1, 2, -2, 1, 1, 0, 2, 2, 1, -2, 2, 1, -1, 1, 1};
static const size_t fill_signal_uncertain[FILL_UNCERTAIN] = {0, 9}, fill_observer_uncertain[FILL_UNCERTAIN] = {1, 10};

typedef struct {
  int64_t cells[FILL_PRODUCT_CORES];
  size_t offsets[FILL_AXES], uncertain[FILL_UNCERTAIN], count;
} FillIntervalOperator;

typedef struct {
  GrowthRange scalar, action[FILL_N], sample[FILL_SAMPLES];
} FillIntervalOracle;

typedef enum { FILL_INTERVAL_FUSED, FILL_INTERVAL_DISABLED, FILL_INTERVAL_OBSERVED } FillIntervalMode;

static void fill_interval_numbers(MeshNumberInput *out, const int64_t *lifted, size_t count,
                                  const size_t *uncertain, bool point) {
  for (size_t i = 0; i < count; ++i) {
    const double lower = (double)lifted[i] / 2;
    const bool widen = !point && (i == uncertain[0] || i == uncertain[1]);
    out[i] = (MeshNumberInput){.interval = {lower, lower + (widen ? 0.5 : 0)}};
  }
}

static MeshValue *fill_interval_mpo(MeshContext *ctx, size_t rows, size_t cols, const uint64_t *ranks,
                                    const int64_t *lifted, size_t count, const size_t *uncertain, bool point) {
  MeshNumberInput core[FILL_PRODUCT_CORES];
  assert(count <= FILL_PRODUCT_CORES);
  fill_interval_numbers(core, lifted, count, uncertain, point);
  const MeshMpoInput input = {MESH_DOMAIN_INTERVAL, fill_ids[rows], fill_ids[cols], fill_dims[rows], fill_dims[cols],
                              ranks, FILL_AXES, core, count};
  MeshValue *value = NULL;
  assert(mesh_value_import(ctx, "linear.mpo@1", &input, sizeof input, &value) == MESH_OK);
  return value;
}

static MeshValue *fill_interval_train(MeshContext *ctx, bool observer, bool point, const uint64_t *ids) {
  const size_t space = observer ? 2 : 0;
  const size_t count = observer ? sizeof fill_observer_cells / sizeof *fill_observer_cells
                                : sizeof fill_signal_cells / sizeof *fill_signal_cells;
  MeshNumberInput core[sizeof fill_observer_cells / sizeof *fill_observer_cells];
  fill_interval_numbers(core, observer ? fill_observer_cells : fill_signal_cells, count,
                        observer ? fill_observer_uncertain : fill_signal_uncertain, point);
  const MeshTtInput input = {MESH_DOMAIN_INTERVAL, ids ? ids : fill_ids[space], fill_dims[space],
                             observer ? fill_observer_ranks : fill_signal_ranks, FILL_AXES, core, count};
  MeshValue *value = NULL;
  assert(mesh_value_import(ctx, "function.tt@1", &input, sizeof input, &value) == MESH_OK);
  return value;
}

static MeshInterval fill_check_enclosure(MeshContext *ctx, const MeshValue *value, GrowthRange expected,
                                         double denominator) {
  MeshInterval got;
  assert(mesh_value_get_interval(ctx, value, &got) == MESH_OK);
  assert(isfinite(got.lower) && isfinite(got.upper));
  assert(got.lower <= (double)expected.low / denominator && got.upper >= (double)expected.high / denominator);
  return got;
}

static void fill_check_enclosed_action(MeshContext *ctx, const MeshValue *action, const GrowthRange *action_bounds,
                                       double denominator, size_t rank) {
  MeshValueInfo info;
  assert(mesh_value_describe(action, &info) == MESH_OK && info.rank_upper == rank && info.domain == MESH_DOMAIN_INTERVAL);
  for (size_t i = 0; i < FILL_AXES; ++i) check_tensor_axis(action, "domain", i, fill_ids[2][i], fill_dims[2][i]);
  const MeshPolicy policy = tensor_test_policy(MESH_DOMAIN_INTERVAL);
  for (size_t i = 0; i < FILL_N; ++i) {
    uint64_t point[FILL_AXES];
    fill_coordinates(i, fill_dims[2], point);
    const MeshAttr indices = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {point, FILL_AXES}};
    const MeshRequest request = {"function.evaluate", &indices, 1};
    const MeshValue *args[] = {action};
    MeshValue *entry = tensor_registration_call(ctx, "S18.tt.evaluate.v1", &request, args, 1, &policy);
    fill_check_enclosure(ctx, entry, action_bounds[i], denominator);
    mesh_value_release(entry);
  }
}

static void fill_enclosed_matrix(const FillFixture *base) {
  /* Each monomial uses one coefficient from each core. Four independent
   * boxes are therefore multi-affine and attain extrema at these corners. */
  const size_t uncertain[2][FILL_UNCERTAIN] = {{0, base->counts[0] - 3}, {2, base->counts[1] - 5}};
  GrowthRange reference[FILL_N][FILL_N] = {{{0, 0}}};
  for (size_t corner = 0; corner < 16; ++corner) {
    FillFixture sample = *base;
    for (size_t side = 0; side < 2; ++side)
      for (size_t j = 0; j < FILL_UNCERTAIN; ++j)
        sample.cores[side][uncertain[side][j]] += (int64_t)((corner >> (side * FILL_UNCERTAIN + j)) & 1u);
    fill_dense_product(&sample);
    for (size_t row = 0; row < FILL_N; ++row)
      for (size_t col = 0; col < FILL_N; ++col)
        growth_range(&reference[col][row], sample.matrix[row][col], corner);
  }
  bool nonpoint = false;
  for (size_t row = 0; row < FILL_N; ++row)
    for (size_t col = 0; col < FILL_N; ++col)
      if (reference[col][row].low < reference[col][row].high)
        nonpoint = true;
  assert(nonpoint);

  for (size_t routed = 0; routed < 2; ++routed) {
    MeshConfig config = mesh_config_default();
    config.budget.max_rank = 12;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *left = fill_interval_mpo(ctx, 2, 1, base->ranks[0], base->cores[0], base->counts[0], uncertain[0], false);
    MeshValue *right = fill_interval_mpo(ctx, 1, 0, base->ranks[1], base->cores[1], base->counts[1], uncertain[1], false);
    const MeshValue *in[] = {left, right};
    const MeshPolicy policy = tensor_test_policy(MESH_DOMAIN_INTERVAL);
    MeshValue *product = NULL;
    const MeshApiStatus status = routed ? mesh_call(ctx, &fill_compose, in, 2, &policy, &product) :
      mesh_call_specialist(ctx, "S19.mpo.compose.v1", &fill_compose, in, 2, &policy, &product);
    assert(status == MESH_OK);
    fill_check_layout(ctx, base, product);
    mesh_value_release(right);
    mesh_value_release(left);
    for (size_t col = 0; col < FILL_N; ++col) {
      MeshValue *basis = fill_basis(ctx, MESH_DOMAIN_INTERVAL, col);
      const MeshValue *args[] = {product, basis};
      MeshValue *action = tensor_registration_call(ctx, "S19.mpo.apply.v1", &fill_apply, args, 2, &policy);
      fill_check_enclosed_action(ctx, action, reference[col], 256, 12);
      mesh_value_release(action);
      mesh_value_release(basis);
    }
    mesh_value_release(product);
    assert(mesh_context_destroy(ctx) == MESH_OK);
  }
}

static FillIntervalOperator fill_interval_operator(const FillFixture *shape, size_t variant) {
  FillIntervalOperator op = {0};
  for (size_t i = 0; i < FILL_AXES; ++i) {
    op.offsets[i] = op.count;
    op.count += (size_t)(fill_dims[2][i] * fill_dims[0][i] * shape->product_ranks[i] * shape->product_ranks[i + 1]);
  }
  assert(op.count <= FILL_PRODUCT_CORES);
  for (size_t i = 0; i < op.count; ++i)
    op.cells[i] = (int64_t)((17 * i + i / 9 + 3 * variant) % 5) - 2;
  op.uncertain[0] = 2;
  op.uncertain[1] = op.count - 4;
  return op;
}

static FillIntervalOracle fill_interval_oracle(const FillFixture *f, const FillIntervalOperator *op, bool point) {
  FillIntervalOracle oracle = {0};
  /* Inputs here are a directly imported MPO box, a signal box and an
   * observer box. Enumerate their 64 corners as independent exact paths. */
  for (size_t corner = 0; corner < (point ? 1u : 64u); ++corner) {
    FillIntervalOperator sampled = *op;
    int64_t v[sizeof fill_signal_cells / sizeof *fill_signal_cells];
    int64_t u[sizeof fill_observer_cells / sizeof *fill_observer_cells];
    memcpy(v, fill_signal_cells, sizeof v);
    memcpy(u, fill_observer_cells, sizeof u);
    for (size_t i = 0; i < FILL_UNCERTAIN; ++i) {
      sampled.cells[op->uncertain[i]] += (int64_t)((corner >> i) & 1u);
      v[fill_signal_uncertain[i]] += (int64_t)((corner >> (i + 2)) & 1u);
      u[fill_observer_uncertain[i]] += (int64_t)((corner >> (i + 4)) & 1u);
    }
    int64_t input[FILL_N], observer[FILL_N];
    fill_train_dense(fill_dims[0], fill_signal_ranks, v, input, FILL_N);
    fill_train_dense(fill_dims[2], fill_observer_ranks, u, observer, FILL_N);
    for (size_t i = 0; i < FILL_SAMPLES; ++i)
      growth_range(&oracle.sample[i], input[fill_sample_indices[i]], corner);
    int64_t scalar = 0;
    for (size_t row = 0; row < FILL_N; ++row) {
      int64_t action = 0;
      for (size_t col = 0; col < FILL_N; ++col)
        action += fill_mpo_entry(f->product_ranks, fill_dims[2], fill_dims[0], sampled.offsets,
                                 sampled.cells, row, col) * input[col];
      growth_range(&oracle.action[row], action, corner);
      scalar += observer[row] * action;
    }
    growth_range(&oracle.scalar, scalar, corner);
  }
  return oracle;
}

static MeshGraph *fill_interval_graph(MeshContext *ctx, MeshNodeId roots[3], bool observed) {
  MeshGraph *graph = NULL;
  MeshNodeId slots[3];
  assert(mesh_graph_create(ctx, &graph) == MESH_OK);
  for (size_t i = 0; i < 3; ++i) assert(mesh_graph_input(graph, i, &slots[i]) == MESH_OK);
  uint64_t points[FILL_SAMPLES * FILL_AXES];
  for (size_t i = 0; i < FILL_SAMPLES; ++i)
    fill_coordinates(fill_sample_indices[i], fill_dims[0], points + i * FILL_AXES);
  const MeshAttr query[] = {
      {.key = "points", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {points, FILL_SAMPLES * FILL_AXES}},
      {.key = "count", .kind = MESH_ATTR_U64, .as.u64 = FILL_SAMPLES},
  };
  const MeshRequest sampling = {"field.sample_points", query, 2};
  assert(mesh_graph_add(graph, &sampling, &slots[2], 1, &roots[0]) == MESH_OK);
  assert(mesh_graph_add(graph, &fill_apply, slots + 1, 2, &roots[2]) == MESH_OK);
  const MeshNodeId args[] = {slots[0], roots[2]};
  assert(mesh_graph_add(graph, &fill_contract, args, 2, &roots[1]) == MESH_OK);
  assert(mesh_graph_set_outputs(graph, roots, observed ? 3 : 2) == MESH_OK);
  return graph;
}

static long double fill_interval_samples(MeshContext *ctx, const MeshValue *value, const FillIntervalOracle *expected) {
  MeshValueInfo info;
  assert(mesh_value_describe(value, &info) == MESH_OK &&
         info.domain == MESH_DOMAIN_INTERVAL && info.logical_axis_count == FILL_SAMPLES);
  long double widest = 0;
  const MeshPolicy policy = tensor_test_policy(MESH_DOMAIN_INTERVAL);
  const MeshValue *args[] = {value};
  for (size_t i = 0; i < FILL_SAMPLES; ++i) {
    const MeshAttr index = {.key = "index", .kind = MESH_ATTR_U64, .as.u64 = i};
    const MeshRequest request = {"vector.entry", &index, 1};
    MeshValue *entry = tensor_registration_call(ctx, "mesh.vector.entry.v1", &request, args, 1, &policy);
    const MeshInterval r = fill_check_enclosure(ctx, entry, expected->sample[i], 16);
    widest = fmaxl(widest, (long double)r.upper - r.lower);
    mesh_value_release(entry);
  }
  return widest;
}

static MeshContext *fill_interval_context(const FillFixture *f, const FillIntervalOperator *op, bool observed,
                                          size_t output_cap, MeshValue **in) {
  MeshConfig config = mesh_config_default();
  config.budget.max_rank = observed ? 24 : 23;
  config.budget.work_units = UINT32_C(1200000000);
  config.budget.output_bytes = output_cap;
  MeshContext *ctx = NULL;
  assert(mesh_context_create(&config, &ctx) == MESH_OK);
  in[0] = fill_interval_train(ctx, true, false, NULL);
  in[1] = fill_interval_mpo(ctx, 2, 0, f->product_ranks, op->cells, op->count, op->uncertain, false);
  in[2] = fill_interval_train(ctx, false, false, NULL);
  return ctx;
}

static void fill_interval_release(MeshValue **values, size_t count) {
  for (size_t i = 0; i < count; ++i) mesh_value_release(values[i]);
}

static void fill_check_output_cap(const FillFixture *f, const FillIntervalOperator *op, bool observed, size_t cap) {
  for (size_t below = 0; below < 2; ++below) {
    MeshValue *source[3];
    MeshContext *ctx = fill_interval_context(f, op, observed, cap - below, source);
    const MeshValue *in[] = {source[0], source[1], source[2]};
    const MeshPolicy policy = tensor_test_policy(MESH_DOMAIN_INTERVAL);
    MeshNodeId roots[3];
    MeshGraph *graph = fill_interval_graph(ctx, roots, observed);
    MeshPlan *plan = NULL;
    assert(mesh_plan_compile(ctx, graph, in, 3, &policy, &plan) == MESH_OK);
    MeshValue *out[] = {source[0], source[1], source[2]};
    const MeshAccounting before = mesh_context_usage(ctx);
    const MeshApiStatus status = mesh_plan_run(ctx, plan, in, 3, out, observed ? 3 : 2);
    const MeshAccounting after = mesh_context_usage(ctx);
    if (below) {
      assert(status == MESH_BUDGET && out[0] == source[0] && out[1] == source[1] && out[2] == source[2]);
      assert(mesh_context_diagnostic(ctx).node == roots[0]);
      assert(after.emitted_bytes == before.emitted_bytes && after.live_bytes == before.live_bytes);
      assert(after.charged_work > before.charged_work);
    } else {
      assert(status == MESH_OK && after.emitted_bytes - before.emitted_bytes == cap);
      fill_interval_release(out, observed ? 3 : 2);
    }
    mesh_plan_release(plan);
    mesh_graph_release(graph);
    fill_interval_release(source, 3);
    assert(mesh_context_destroy(ctx) == MESH_OK);
  }
}

static size_t fill_enclosed_f02(const FillFixture *f, const FillIntervalOperator *op, size_t variant, FillIntervalMode mode,
                                const FillIntervalOracle *expected, const FillIntervalOracle *point_expected) {
  const bool observed = mode == FILL_INTERVAL_OBSERVED;
  const size_t count = observed ? 3 : 2;
  const char *names[] = {"fused", "disabled", "observed"};
  MeshValue *source[3];
  /* Materializing the 24-wide action is allowed only in the separate cases. */
  MeshContext *ctx = fill_interval_context(f, op, mode != FILL_INTERVAL_FUSED, mesh_config_default().budget.output_bytes,
                                           source);
  const MeshValue *in[] = {source[0], source[1], source[2]};
  MeshPolicy policy = tensor_test_policy(MESH_DOMAIN_INTERVAL);
  policy.disable_fusion = mode == FILL_INTERVAL_DISABLED;
  MeshNodeId roots[3];
  MeshGraph *graph = fill_interval_graph(ctx, roots, observed);
  MeshPlan *plan = NULL;
  assert(mesh_plan_compile(ctx, graph, in, 3, &policy, &plan) == MESH_OK);
  MeshBlob explain = {0};
  assert(mesh_plan_explain(ctx, plan, &explain) == MESH_OK);
  assert((strstr(explain.data, "fusion=F02") != NULL) == (mode == FILL_INTERVAL_FUSED));
  if (mode != FILL_INTERVAL_FUSED)
    assert(strstr(explain.data, mode == FILL_INTERVAL_OBSERVED ? "reason=intermediate_observed\n" : "reason=disabled_by_policy\n"));
  mesh_blob_release(ctx, &explain);

  if (mode == FILL_INTERVAL_FUSED) {
    const MeshRequest transfer = {"linear.contract_applied", NULL, 0};
    MeshValue *direct = tensor_registration_call(ctx, "S19.mpo.contract_applied.v1", &transfer, in, 3, &policy);
    fill_check_enclosure(ctx, direct, expected->scalar, 4096);
    mesh_value_release(direct);
    direct = NULL;
    assert(mesh_call(ctx, &transfer, in, 3, &policy, &direct) == MESH_OK);
    fill_check_enclosure(ctx, direct, expected->scalar, 4096);
    mesh_value_release(direct);
  } else if (observed) {
    const MeshValue *args[] = {source[1], source[2]};
    MeshValue *action = tensor_registration_call(ctx, "S19.mpo.apply.v1", &fill_apply, args, 2, &policy);
    fill_check_enclosed_action(ctx, action, expected->action, 256, 24);
    mesh_value_release(action);
  }

  MeshValue *out[3] = {0};
  const size_t emitted = mesh_context_usage(ctx).emitted_bytes;
  assert(mesh_plan_run(ctx, plan, in, 3, out, count) == MESH_OK);
  const size_t explicit_bytes = mesh_context_usage(ctx).emitted_bytes - emitted;
  assert(explicit_bytes > 0);
  const long double sample_width = fill_interval_samples(ctx, out[0], expected);
  const MeshInterval scalar = fill_check_enclosure(ctx, out[1], expected->scalar, 4096);
  if (observed) fill_check_enclosed_action(ctx, out[2], expected->action, 256, 24);
  fill_interval_release(out, count);
  mesh_plan_release(plan);
  plan = NULL;

  const long double width = (long double)scalar.upper - scalar.lower;
  assert(width > sample_width);
  policy.use_abs_tolerance = true;
  if (observed) {
    /* The valid sample and scalar must roll back when the third root is
     * an unverified compact enclosure. */
    policy.abs_tolerance = 1 + (double)width;
    assert(mesh_plan_compile(ctx, graph, in, 3, &policy, &plan) == MESH_OK);
    const MeshAccounting before = mesh_context_usage(ctx);
    MeshValue *result[] = {source[0], source[1], source[2]};
    assert(mesh_plan_run(ctx, plan, in, 3, result, count) == MESH_GUARANTEE);
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(mesh_context_diagnostic(ctx).node == roots[2]);
    assert(result[0] == source[0] && result[1] == source[1] && result[2] == source[2]);
    assert(after.charged_work > before.charged_work && after.live_bytes == before.live_bytes &&
           after.emitted_bytes == before.emitted_bytes);
    mesh_plan_release(plan);
    plan = NULL;
    /* Keep the separate action as an intermediate for the same scalar
     * tolerance comparison. Inspect its public form without a tolerance. */
    assert(mesh_graph_set_outputs(graph, roots, 2) == MESH_OK);
    policy.disable_fusion = true;
  }
  /* Find the real boundary around the observed binary64 width, accounting
   * for the public tolerance check's conservative rounding on each host. */
  double candidate = nextafter(nextafter((double)width, 0), 0), refused = 0, accepted = 0;
  MeshPlan *tight = NULL;
  for (size_t step = 0; step < 6; ++step, candidate = nextafter(candidate, INFINITY)) {
    policy.abs_tolerance = candidate;
    assert(mesh_plan_compile(ctx, graph, in, 3, &policy, &plan) == MESH_OK);
    const MeshAccounting before = mesh_context_usage(ctx);
    MeshValue *result[] = {source[0], source[1], source[2]};
    const MeshApiStatus status = mesh_plan_run(ctx, plan, in, 3, result, 2);
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(after.charged_work > before.charged_work);
    if (status == MESH_OK) {
      assert(after.emitted_bytes - before.emitted_bytes == explicit_bytes);
      fill_check_enclosure(ctx, result[1], expected->scalar, 4096);
      fill_interval_release(result, 2);
      accepted = candidate;
      mesh_plan_release(plan);
      plan = NULL;
      break;
    }
    assert(status == MESH_GUARANTEE && mesh_context_diagnostic(ctx).node == roots[1]);
    assert(result[0] == source[0] && result[1] == source[1] && result[2] == source[2]);
    assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
    mesh_plan_release(tight);
    tight = plan;
    plan = NULL;
    refused = candidate;
  }
  assert(tight && accepted > 0 && nextafter(refused, INFINITY) == accepted);

  MeshValue *points[] = {
      fill_interval_train(ctx, true, true, NULL),
      fill_interval_mpo(ctx, 2, 0, f->product_ranks, op->cells, op->count, op->uncertain, true),
      fill_interval_train(ctx, false, true, NULL),
  };
  const uint64_t swapped[] = {fill_ids[0][2], fill_ids[0][1], fill_ids[0][0], fill_ids[0][3]};
  MeshValue *reordered = fill_interval_train(ctx, false, true, swapped);
  const MeshValue *stale[] = {points[0], points[1], reordered};
  MeshValue *replay[] = {source[0], source[1], source[2]};
  const MeshAccounting before = mesh_context_usage(ctx);
  assert(mesh_plan_run(ctx, tight, stale, 3, replay, 2) == MESH_STALE_PLAN);
  assert(replay[0] == source[0] && replay[1] == source[1] && replay[2] == source[2]);
  assert(mesh_context_usage(ctx).live_bytes == before.live_bytes && mesh_context_usage(ctx).emitted_bytes == before.emitted_bytes);
  const MeshValue *replacement[] = {points[0], points[1], points[2]};
  assert(mesh_plan_run(ctx, tight, replacement, 3, replay, 2) == MESH_OK);
  assert(mesh_context_usage(ctx).emitted_bytes - before.emitted_bytes == explicit_bytes);
  fill_interval_samples(ctx, replay[0], point_expected);
  fill_check_enclosure(ctx, replay[1], point_expected->scalar, 4096);
  fill_interval_release(replay, 2);
  if (observed) {
    policy.use_abs_tolerance = false;
    assert(mesh_graph_set_outputs(graph, roots, count) == MESH_OK);
    assert(mesh_plan_compile(ctx, graph, in, 3, &policy, &plan) == MESH_OK);
    assert(mesh_plan_run(ctx, plan, replacement, 3, replay, count) == MESH_OK);
    fill_check_enclosed_action(ctx, replay[2], point_expected->action, 256, 24);
    fill_interval_release(replay, count);
    mesh_plan_release(plan);
  }

  if (mode == FILL_INTERVAL_FUSED) {
    MeshPlan *absent = NULL;
    policy.use_abs_tolerance = false;
    policy.disable_fusion = true;
    assert(mesh_plan_compile(ctx, graph, in, 3, &policy, &absent) == MESH_BUDGET && absent == NULL);
    policy.disable_fusion = false;
    assert(mesh_graph_set_outputs(graph, roots, 3) == MESH_OK);
    assert(mesh_plan_compile(ctx, graph, in, 3, &policy, &absent) == MESH_BUDGET && absent == NULL);
  }
  printf("Enclosed uneven MPO %zu %s refused width %a, admitted %a, emitted %zu bytes on replay.\n",
         variant, names[mode], refused, accepted, explicit_bytes);
  mesh_plan_release(tight);
  mesh_graph_release(graph);
  mesh_value_release(reordered);
  fill_interval_release(points, 3);
  fill_interval_release(source, 3);
  assert(mesh_context_destroy(ctx) == MESH_OK);
  return explicit_bytes;
}

static void check_enclosed_uneven_mpo(void) {
  for (size_t variant = 0; variant < 2; ++variant) {
    const FillFixture base = fill_fixture(variant);
    fill_enclosed_matrix(&base);
    const FillIntervalOperator op = fill_interval_operator(&base, variant);
    const FillIntervalOracle expected = fill_interval_oracle(&base, &op, false);
    const FillIntervalOracle point = fill_interval_oracle(&base, &op, true);
    assert(expected.scalar.low < expected.scalar.high);
    for (FillIntervalMode mode = FILL_INTERVAL_FUSED; mode <= FILL_INTERVAL_OBSERVED; ++mode) {
      const size_t emitted = fill_enclosed_f02(&base, &op, variant, mode, &expected, &point);
      if (!variant && mode != FILL_INTERVAL_DISABLED)
        fill_check_output_cap(&base, &op, mode == FILL_INTERVAL_OBSERVED, emitted);
    }
  }
  const int domain = (int)MESH_DOMAIN_INTERVAL;
  printf("registration_oracle S19.mpo.compose.v1 inputs=%d,%d domain=%d case=enclosed-uneven-compose checks=%d\n",
         domain, domain, domain, 2 * FILL_N * FILL_N);
  printf("registration_oracle S19.mpo.apply.v1 inputs=%d,%d domain=%d case=enclosed-uneven-apply checks=%d\n",
         domain, domain, domain, 4 * FILL_N * FILL_N + 2 * FILL_N);
  printf("registration_oracle S19.mpo.contract_applied.v1 inputs=%d,%d,%d domain=%d case=enclosed-uneven-transfer checks=2\n",
         domain, domain, domain, domain);
  printf("registration_oracle S18.tt.evaluate.v1 inputs=%d domain=%d case=enclosed-uneven-action checks=%d\n",
         domain, domain, 4 * FILL_N * FILL_N + 6 * FILL_N);
  unary_oracle("mesh.vector.entry.v1", MESH_DOMAIN_INTERVAL, MESH_DOMAIN_INTERVAL,
               "uneven-enclosed-tensor-samples", FILL_SAMPLES);
}

enum { F02_GROWTH_VALUES = 27, F02_GROWTH_CELLS = 160 };

typedef struct {
  uint64_t ranks[FILL_AXES + 1];
  size_t offsets[FILL_AXES], cells, uncertain;
  int64_t lifted[F02_GROWTH_CELLS];
} F02GrowthOperand;

typedef struct {
  F02GrowthOperand operands[3];
  const uint64_t (*shape)[FILL_AXES];
  size_t rows, columns, action_rank;
  int fractional_bits;
} F02GrowthFixture;

typedef struct {
  GrowthRange scalar, action[F02_GROWTH_VALUES];
} F02GrowthReference;

static F02GrowthFixture f02_growth_fixture(size_t extent, size_t rank, int fractional_bits, uint32_t seed) {
  static const uint64_t shapes[][2][FILL_AXES] = {
      {{2, 1, 2, 2}, {2, 2, 1, 2}}, {{2, 1, 3, 3}, {2, 3, 1, 2}},
      {{3, 1, 3, 3}, {2, 3, 2, 2}},
  };
  F02GrowthFixture f = {
      .operands = {{.ranks = {1, 2, 1, 2, 1}}, {.ranks = {1, rank, rank - 1, rank, 1}}, {.ranks = {1, 2, 2, 2, 1}}},
      .shape = shapes[extent], .rows = 1, .columns = 1, .action_rank = 2 * rank, .fractional_bits = fractional_bits,
  };
  for (size_t axis = 0; axis < FILL_AXES; ++axis) {
    f.rows *= (size_t)f.shape[0][axis];
    f.columns *= (size_t)f.shape[1][axis];
  }
  assert(f.rows <= F02_GROWTH_VALUES && f.columns <= F02_GROWTH_VALUES);
  const int64_t quarter = INT64_C(1) << (fractional_bits - 2);
  for (size_t i = 0; i < 3; ++i) {
    F02GrowthOperand *operand = &f.operands[i];
    for (size_t axis = 0; axis < FILL_AXES; ++axis) {
      const size_t local = i == 1 ? (size_t)(f.shape[0][axis] * f.shape[1][axis]) : (size_t)f.shape[i / 2][axis];
      const size_t cells = (size_t)(operand->ranks[axis] * operand->ranks[axis + 1]) * local;
      operand->offsets[axis] = operand->cells;
      assert(cells <= F02_GROWTH_CELLS - operand->cells);
      for (size_t j = 0; j < cells; ++j) {
        seed ^= seed << 13;
        seed ^= seed >> 17;
        seed ^= seed << 5;
        /* Match the MPO row sign with the observer sign. Every path in the
         * scalar then contributes with the same sign at the lower corner. */
        const size_t stride = (size_t)operand->ranks[1] * (i == 1 ? (size_t)f.shape[1][0] : 1);
        const int64_t magnitude = (seed & 1u) ? 2 * quarter : quarter;
        operand->lifted[operand->cells++] = axis == 0 && i < 2 && (j / stride) % 2 ? -magnitude : magnitude;
      }
    }
    operand->uncertain = (seed >> (5 * i)) % operand->cells;
  }
  return f;
}

static F02GrowthReference f02_growth_reference(const F02GrowthFixture *f) {
  F02GrowthReference reference = {0};
  /* Each corner chooses one endpoint per operand before independently
   * expanding every operator entry and vector point through its bond paths. */
  for (size_t corner = 0; corner < 8; ++corner) {
    F02GrowthOperand operands[3];
    memcpy(operands, f->operands, sizeof operands);
    for (size_t i = 0; i < 3; ++i)
      operands[i].lifted[operands[i].uncertain] += (int64_t)((corner >> i) & 1u);
    int64_t observer[F02_GROWTH_VALUES], signal[F02_GROWTH_VALUES], scalar = 0;
    fill_train_dense(f->shape[0], operands[0].ranks, operands[0].lifted, observer, f->rows);
    fill_train_dense(f->shape[1], operands[2].ranks, operands[2].lifted, signal, f->columns);
    for (size_t row = 0; row < f->rows; ++row) {
      int64_t action = 0;
      for (size_t col = 0; col < f->columns; ++col)
        action += fill_mpo_entry(operands[1].ranks, f->shape[0], f->shape[1], operands[1].offsets,
                                 operands[1].lifted, row, col) * signal[col];
      growth_range(&reference.action[row], action, corner);
      scalar += observer[row] * action;
    }
    /* This keeps the integer-to-double conversion in the interval oracle exact. */
    assert(scalar >= -INT64_C(9007199254740992) && scalar <= INT64_C(9007199254740992));
    growth_range(&reference.scalar, scalar, corner);
  }
  assert(reference.scalar.low < reference.scalar.high);
  return reference;
}

static MeshValue *f02_growth_import(MeshContext *ctx, const F02GrowthFixture *f, size_t i) {
  const F02GrowthOperand *operand = &f->operands[i];
  MeshNumberInput numbers[F02_GROWTH_CELLS] = {0};
  for (size_t j = 0; j < operand->cells; ++j) {
    const int64_t lo = operand->lifted[j], hi = lo + (j == operand->uncertain);
    numbers[j].interval = (MeshInterval){ldexp((double)lo, -f->fractional_bits), ldexp((double)hi, -f->fractional_bits)};
  }
  MeshValue *value = NULL;
  if (i == 1) {
    const MeshMpoInput schema = {MESH_DOMAIN_INTERVAL, fill_ids[2], fill_ids[0], f->shape[0], f->shape[1],
                                 operand->ranks, FILL_AXES, numbers, operand->cells};
    assert(mesh_value_import(ctx, "linear.mpo@1", &schema, sizeof schema, &value) == MESH_OK);
  } else {
    const MeshTtInput schema = {MESH_DOMAIN_INTERVAL, fill_ids[2 - i], f->shape[i / 2], operand->ranks, FILL_AXES,
                                numbers, operand->cells};
    assert(mesh_value_import(ctx, "function.tt@1", &schema, sizeof schema, &value) == MESH_OK);
  }
  return value;
}
