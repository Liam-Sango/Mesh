static MeshGraph *f01_graph(MeshContext *ctx, MeshNodeId outputs[2]) {
  MeshGraph *graph = NULL;
  MeshNodeId inputs[2];
  const MeshRequest multiply = {"function.multiply", NULL, 0};
  const MeshRequest sum = {"function.sum", NULL, 0};
  assert(mesh_graph_create(ctx, &graph) == MESH_OK);
  assert(mesh_graph_input(graph, 0, &inputs[0]) == MESH_OK);
  assert(mesh_graph_input(graph, 1, &inputs[1]) == MESH_OK);
  assert(mesh_graph_add(graph, &multiply, inputs, 2, &outputs[1]) == MESH_OK);
  assert(mesh_graph_add(graph, &sum, &outputs[1], 1, &outputs[0]) == MESH_OK);
  return graph;
}

static void check_f01(void) {
  const uint64_t ids[] = {3, 7}, dims[] = {2, 2}, ranks[] = {1, 2, 1};
  const int64_t left_cores[] = {1, 0, 0, 1, 2, 3, 5, 7};
  const int64_t right_cores[] = {0, 1, 1, -1, 2, 1, -3, 4};
  const MeshTtI64Input left = {ids, dims, ranks, 2, left_cores, 8};
  const MeshTtI64Input right = {ids, dims, ranks, 2, right_cores, 8};
  const int64_t left_dense[] = {2, 3, 5, 7};
  const int64_t right_dense[] = {-3, 4, 5, -3};
  int64_t expected = 0;
  for (size_t i = 0; i < 4; i++) expected += left_dense[i] * right_dense[i];

  for (size_t cap = 3; cap <= 4; cap++) {
    MeshConfig config = mesh_config_default();
    config.budget.max_rank = cap;
    MeshContext *ctx = NULL;
    MeshValue *a = NULL, *b = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "function.tt@1", &left, sizeof left, &a) == MESH_OK);
    assert(mesh_value_import(ctx, "function.tt@1", &right, sizeof right, &b) == MESH_OK);
    const MeshValue *values[] = {a, b};
    MeshNodeId outputs[2];
    MeshGraph *graph = f01_graph(ctx, outputs);
    for (size_t mode = 0; mode < 3; mode++) {
      const size_t count = mode == 2 ? 2 : 1;
      MeshPolicy policy = mesh_policy_default();
      policy.disable_fusion = mode == 1;
      MeshPlan *plan = NULL;
      assert(mesh_graph_set_outputs(graph, outputs, count) == MESH_OK);
      const MeshApiStatus status = mesh_plan_compile(ctx, graph, values, 2, &policy, &plan);
      if (cap == 3 && mode != 0) {
        assert(status == MESH_BUDGET && !plan);
        continue;
      }
      assert(status == MESH_OK);
      MeshBlob explain = {0};
      assert(mesh_plan_explain(ctx, plan, &explain) == MESH_OK);
      assert((strstr(explain.data, "fusion=F01") != NULL) == (mode == 0));
      MeshValue *results[2] = {0};
      assert(mesh_plan_run(ctx, plan, values, 2, results, count) == MESH_OK);
      int64_t got;
      assert(mesh_value_get_i64(ctx, results[0], &got) == MESH_OK && got == expected);
      if (count == 2) {
        const MeshValue *product[] = {results[1]};
        for (uint64_t i = 0; i < 4; i++) {
          const uint64_t point[] = {i / 2, i % 2};
          const MeshAttr indices = {.key = "indices", .kind = MESH_ATTR_U64_LIST,
                                    .as.u64_list = {point, 2}};
          const MeshRequest eval = {"function.evaluate", &indices, 1};
          MeshValue *entry = NULL;
          assert(mesh_call(ctx, &eval, product, 1, NULL, &entry) == MESH_OK);
          assert(mesh_value_get_i64(ctx, entry, &got) == MESH_OK &&
                 got == left_dense[i] * right_dense[i]);
          mesh_value_release(entry);
        }
        mesh_value_release(results[1]);
      }
      mesh_value_release(results[0]);
      mesh_blob_release(ctx, &explain);
      mesh_plan_release(plan);
    }
    mesh_graph_release(graph);
    mesh_value_release(b);
    mesh_value_release(a);
    assert(mesh_context_destroy(ctx) == MESH_OK);
  }
}

static void check_enclosed_f01(MeshContext *ctx) {
  const uint64_t ids[] = {3}, dims[] = {2}, ranks[] = {1, 1};
  const MeshNumberInput cores[][2] = {
      {{.interval = {0.25, 0.5}}, {.interval = {0.5, 0.75}}},
      {{.interval = {1.0, 1.25}}, {.interval = {-1.0, -0.75}}},
  };
  for (size_t kind = 0; kind < 2; ++kind) {
    MeshValue *values[2] = {NULL, NULL};
    for (size_t side = 0; side < 2; ++side) {
      const MeshTtInput tt = {MESH_DOMAIN_INTERVAL, ids, dims, ranks, 1, cores[side], 2};
      const MeshCpInput cp = {MESH_DOMAIN_INTERVAL, ids, dims, 1, 1, cores[side], 2};
      const MeshApiStatus status = kind ? mesh_value_import(ctx, "function.cp@1", &cp, sizeof cp, &values[side]) :
          mesh_value_import(ctx, "function.tt@1", &tt, sizeof tt, &values[side]);
      assert(status == MESH_OK);
    }
    const MeshValue *inputs[] = {values[0], values[1]};
    MeshNodeId outputs[2];
    MeshGraph *graph = f01_graph(ctx, outputs);
    assert(mesh_graph_set_outputs(graph, outputs, 1) == MESH_OK);
    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_ENCLOSED;
    policy.use_abs_tolerance = true;
    policy.abs_tolerance = 0.76;
    MeshPlan *plan = NULL;
    MeshBlob explain = {0};
    MeshValue *result = NULL;
    MeshInterval enclosure;
    assert(mesh_plan_compile(ctx, graph, inputs, 2, &policy, &plan) == MESH_OK);
    assert(mesh_plan_explain(ctx, plan, &explain) == MESH_OK);
    assert(strstr(explain.data, "fusion=F01"));
    assert(mesh_plan_run(ctx, plan, inputs, 2, &result, 1) == MESH_OK);
    assert(mesh_value_get_interval(ctx, result, &enclosure) == MESH_OK);
    /* Both coordinate products have disjoint source entries. */
    assert(enclosure.lower <= -0.5 && enclosure.upper >= 0.25 && enclosure.upper - enclosure.lower <= 0.76);
    mesh_value_release(result);
    mesh_blob_release(ctx, &explain);
    mesh_plan_release(plan);
    mesh_graph_release(graph);
    mesh_value_release(values[1]);
    mesh_value_release(values[0]);
  }
}

enum { LONG_TT_AXES = 128, LONG_TT_FIRST = 2, LONG_TT_LAST = 3 };
static const size_t long_tt_ranks[] = {2, 3};
static const int long_tt_first[2][6] = {{3, -4, -7, 5}, {-5, 6, -2, 2, -3, 7}};
static const int long_tt_last[2][9] = {{1, -2, 3, 0, -1, 2}, {-1, 3, 1, 2, -2, 0, 1, 1, -3}};

static MeshValue *long_interval_tt(MeshContext *ctx, size_t side, const uint64_t *labels, const uint64_t *dimensions) {
  uint64_t ranks[LONG_TT_AXES + 1];
  const size_t rank = long_tt_ranks[side];
  ranks[0] = ranks[LONG_TT_AXES] = 1;
  for (size_t axis = 1; axis < LONG_TT_AXES; ++axis) ranks[axis] = rank;
  MeshNumberInput *cells = calloc(LONG_TT_AXES * LONG_TT_LAST * rank * rank, sizeof *cells);
  assert(cells);
  size_t count = 0;
  for (size_t x = 0; x < LONG_TT_FIRST; ++x) {
    for (size_t bond = 0; bond < rank; ++bond) {
      const int low = long_tt_first[side][x * rank + bond];
      const int high = bond == 0 ? low + 2 : low;
      cells[count++].interval = (MeshInterval){ldexp(low, -3), ldexp(high, -3)};
    }
  }
  for (size_t axis = 1; axis + 1 < LONG_TT_AXES; ++axis) {
    const size_t dim = (size_t)dimensions[axis];
    for (size_t bond = 0; bond < rank; ++bond) {
      const double diagonal = axis == 1 && bond == 0 ? -1 : 1;
      for (size_t x = 0; x < dim; ++x)
        if (axis < 4 ? x < 2 : x == axis % dim)
          cells[count + (bond * dim + x) * rank + bond].interval = (MeshInterval){diagonal, diagonal};
    }
    count += dim * rank * rank;
  }
  for (size_t i = 0; i < LONG_TT_LAST * rank; ++i) {
    const double value = long_tt_last[side][i];
    cells[count++].interval = (MeshInterval){value, value};
  }
  const MeshTtInput model = {MESH_DOMAIN_INTERVAL, labels, dimensions, ranks, LONG_TT_AXES, cells, count};
  MeshValue *train = NULL;
  assert(mesh_value_import(ctx, "function.tt@1", &model, sizeof model, &train) == MESH_OK);
  free(cells);
  return train;
}

static MeshInterval long_tt_corner_oracle(void) {
  int64_t lower = INT64_MAX, upper = INT64_MIN;
  for (unsigned corner = 0; corner < 16; ++corner) {
    int64_t total = 0;
    for (size_t x = 0; x < LONG_TT_FIRST; ++x) {
      for (size_t y = 0; y < LONG_TT_LAST; ++y) {
        int64_t endpoint[2] = {0};
        for (size_t side = 0; side < 2; ++side) {
          for (size_t bond = 0; bond < long_tt_ranks[side]; ++bond) {
            int a = long_tt_first[side][x * long_tt_ranks[side] + bond];
            if (!bond && (corner & (1u << (LONG_TT_FIRST * side + x)))) a += 2;
            endpoint[side] += (bond ? a : -a) * long_tt_last[side][bond * LONG_TT_LAST + y];
          }
        }
        /* Three interior axes have two active coordinates. All remaining
         * interior axes select one, and their bond slices are identities. */
        total += 8 * endpoint[0] * endpoint[1];
      }
    }
    if (total < lower) lower = total;
    if (total > upper) upper = total;
  }
  assert(lower < upper);
  return (MeshInterval){ldexp((double)lower, -6), ldexp((double)upper, -6)};
}

static void check_long_enclosed_contraction(void) {
  MeshConfig config = mesh_config_default();
  config.budget.max_rank = 3;
  MeshContext *ctx = NULL;
  assert(mesh_context_create(&config, &ctx) == MESH_OK);
  uint64_t labels[LONG_TT_AXES], dimensions[LONG_TT_AXES];
  for (size_t i = 0; i < LONG_TT_AXES; ++i) {
    labels[i] = 9 * (LONG_TT_AXES - i) + 2;
    dimensions[i] = i % 3 == 1 ? 3 : 2;
  }
  dimensions[LONG_TT_AXES - 1] = LONG_TT_LAST;
  MeshValue *left = long_interval_tt(ctx, 0, labels, dimensions), *right = long_interval_tt(ctx, 1, labels, dimensions);
  const MeshValue *inputs[] = {left, right};
  const MeshInterval expected = long_tt_corner_oracle();
  const MeshRequest contract = {.operation_id = "function.contract"};
  MeshPolicy policy = mesh_policy_default();
  policy.precision = MESH_PRECISION_ENCLOSED;
  policy.use_abs_tolerance = true;
  policy.abs_tolerance = 2048;
  MeshNodeId roots[2];
  MeshGraph *graph = f01_graph(ctx, roots);
  assert(mesh_graph_set_outputs(graph, roots, 1) == MESH_OK);
  MeshPlan *plan = NULL;
  assert(mesh_plan_compile(ctx, graph, inputs, 2, &policy, &plan) == MESH_OK);
  MeshBlob explanation = {0};
  assert(mesh_plan_explain(ctx, plan, &explanation) == MESH_OK);
  assert(strstr(explanation.data, "fusion=F01") && strstr(explanation.data, "implementation=S18.tt.contract.v1"));
  mesh_blob_release(ctx, &explanation);
  for (size_t method = 0; method < 3; ++method) {
    MeshValue *value = NULL;
    const size_t work = mesh_context_usage(ctx).charged_work;
    const MeshApiStatus status = method == 0 ?
      mesh_call_specialist(ctx, "S18.tt.contract.v1", &contract, inputs, 2, &policy, &value) : method == 1 ?
      mesh_call(ctx, &contract, inputs, 2, &policy, &value) : mesh_plan_run(ctx, plan, inputs, 2, &value, 1);
    if (status != MESH_OK)
      fprintf(stderr, "Long interval TT contraction: %s\n", mesh_status_string(status));
    assert(status == MESH_OK);
    if (!method) printf("128-axis enclosed TT contraction charged %zu work units.\n", mesh_context_usage(ctx).charged_work - work);
    MeshInterval enclosure;
    assert(mesh_value_get_interval(ctx, value, &enclosure) == MESH_OK);
    assert(enclosure.lower <= expected.lower && enclosure.upper >= expected.upper);
    assert(enclosure.upper - enclosure.lower <= policy.abs_tolerance);
    mesh_value_release(value);
  }
  mesh_plan_release(plan);
  plan = NULL;
  policy.disable_fusion = true;
  assert(mesh_plan_compile(ctx, graph, inputs, 2, &policy, &plan) == MESH_BUDGET && !plan);
  policy.disable_fusion = false;
  assert(mesh_graph_set_outputs(graph, roots, 2) == MESH_OK);
  assert(mesh_plan_compile(ctx, graph, inputs, 2, &policy, &plan) == MESH_BUDGET && !plan);
  assert(mesh_graph_set_outputs(graph, roots, 1) == MESH_OK);
  policy.abs_tolerance = 0;
  assert(mesh_plan_compile(ctx, graph, inputs, 2, &policy, &plan) == MESH_OK);
  MeshValue *unchanged = left;
  const MeshAccounting before = mesh_context_usage(ctx);
  assert(mesh_plan_run(ctx, plan, inputs, 2, &unchanged, 1) == MESH_GUARANTEE && unchanged == left);
  const MeshAccounting after = mesh_context_usage(ctx);
  assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes &&
         after.charged_work > before.charged_work);
  mesh_plan_release(plan);
  mesh_graph_release(graph);
  mesh_value_release(right);
  mesh_value_release(left);
  assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_f03_value(MeshContext *ctx, const MeshValue *value,
                            MeshPrecision precision, int64_t expected) {
  if (precision == MESH_PRECISION_ENCLOSED) {
    MeshInterval enclosure;
    assert(mesh_value_get_interval(ctx, value, &enclosure) == MESH_OK);
    assert(enclosure.lower <= expected && enclosure.upper >= expected);
  } else {
    int64_t got;
    assert(mesh_value_get_i64(ctx, value, &got) == MESH_OK && got == expected);
  }
}

static void check_f03_plans(MeshContext *ctx, const MeshValue *v, const MeshAttr *selection,
                            MeshPrecision precision, bool only_materialized) {
  const MeshValue *values[] = {v};
  MeshGraph *graph = NULL;
  MeshNodeId slot, outputs[2];
  const MeshRequest condition = {"function.condition", selection, 2};
  const MeshRequest sum = {"function.sum", NULL, 0};
  assert(mesh_graph_create(ctx, &graph) == MESH_OK);
  assert(mesh_graph_input(graph, 0, &slot) == MESH_OK);
  assert(mesh_graph_add(graph, &condition, &slot, 1, &outputs[1]) == MESH_OK);
  assert(mesh_graph_add(graph, &sum, &outputs[1], 1, &outputs[0]) == MESH_OK);
  for (size_t mode = 0; mode < 3; mode++) {
    MeshPolicy policy = mesh_policy_default();
    policy.precision = precision;
    policy.disable_fusion = mode == 1;
    const size_t count = mode == 2 ? 2 : 1;
    assert(mesh_graph_set_outputs(graph, outputs, count) == MESH_OK);
    MeshPlan *plan = NULL;
    const MeshApiStatus status = mesh_plan_compile(ctx, graph, values, 1, &policy, &plan);

    assert(status == MESH_OK);
    MeshBlob explanation = {0};
    assert(mesh_plan_explain(ctx, plan, &explanation) == MESH_OK);
    assert((strstr(explanation.data, "fusion=F03") != NULL) == (mode == 0 && !only_materialized));
    MeshValue *result[2] = {0};
    assert(mesh_plan_run(ctx, plan, values, 1, result, count) == MESH_OK);
    const int64_t restricted_dense[] = {6, 2};
    check_f03_value(ctx, result[0], precision, restricted_dense[0] + restricted_dense[1]);
    if (count == 2) {
      const MeshValue *conditioned[] = {result[1]};
      MeshAxisGroup axis;
      assert(mesh_value_axis_group(result[1], "domain", 0, &axis) == MESH_OK);
      assert(axis.id_base == 4 && axis.arity == 2);
      for (uint64_t i = 0; i < 2; i++) {
        const MeshAttr indices = {.key = "indices", .kind = MESH_ATTR_U64_LIST,
                                  .as.u64_list = {&i, 1}};
        const MeshRequest eval = {"function.evaluate", &indices, 1};
        MeshValue *entry = NULL;
        assert(mesh_call(ctx, &eval, conditioned, 1, &policy, &entry) == MESH_OK);
        check_f03_value(ctx, entry, precision, restricted_dense[i]);
        mesh_value_release(entry);
      }
      mesh_value_release(result[1]);
    }
    mesh_value_release(result[0]);
    mesh_blob_release(ctx, &explanation);
    mesh_plan_release(plan);
  }
  mesh_graph_release(graph);
}

static void check_f03(void) {
  const uint64_t ids[] = {11, 4, 19}, dims[] = {2, 2, 2}, ranks[] = {1, 2, 2, 1};
  const int64_t cores[] = {1, 0, 0, 1, 1, 2, 0, -1, 3, 1, 2, 0, 1, 2, 3, -1};
  const MeshTtI64Input exact = {ids, dims, ranks, 3, cores, 16};
  MeshNumberInput interval_cores[16] = {0};
  for (size_t i = 0; i < 16; i++)
    interval_cores[i].interval = (MeshInterval){(double)cores[i], (double)cores[i]};
  const MeshTtInput interval = {MESH_DOMAIN_INTERVAL, ids, dims, ranks, 3, interval_cores, 16};
  uint64_t fixed[] = {19, 11, 4}, coordinates[] = {0, 1, 1};
  MeshAttr selection[] = {
      {.key = "axes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {fixed, 2}},
      {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {coordinates, 2}},
  };
  const MeshRequest aggregate = {"function.sum_conditioned", selection, 2};

  MeshContext *ctx = NULL;
  MeshValue *v = NULL;
  assert(mesh_context_create(NULL, &ctx) == MESH_OK);
  assert(mesh_value_import(ctx, "function.tt@1", &exact, sizeof exact, &v) == MESH_OK);
  const MeshValue *inputs[] = {v};
  /* Dense entries in axis order are [7,0,-3,1,6,5,2,4]. Fixed axes are
   * deliberately supplied in a different order from the stored cores. */
  const size_t lengths[] = {2, 3, 0};
  const int64_t expected[] = {8, 2, 22};
  for (size_t i = 0; i < 3; i++) {
    selection[0].as.u64_list.length = selection[1].as.u64_list.length = lengths[i];
    MeshValue *result = NULL;
    assert(mesh_call_specialist(ctx, "S18", &aggregate, inputs, 1, NULL, &result) == MESH_OK);
    check_f03_value(ctx, result, MESH_PRECISION_EXACT, expected[i]);
    mesh_value_release(result);
  }
  selection[0].as.u64_list.length = selection[1].as.u64_list.length = 2;
  MeshValue *unchanged = v;
  fixed[1] = 19;
  assert(mesh_call_specialist(ctx, "S18", &aggregate, inputs, 1, NULL, &unchanged) == MESH_INVALID && unchanged == v);
  fixed[1] = 42;
  assert(mesh_call_specialist(ctx, "S18", &aggregate, inputs, 1, NULL, &unchanged) == MESH_INVALID && unchanged == v);
  fixed[1] = 11;
  coordinates[1] = 2;
  assert(mesh_call_specialist(ctx, "S18", &aggregate, inputs, 1, NULL, &unchanged) == MESH_INVALID && unchanged == v);
  coordinates[1] = 1;
  selection[1].as.u64_list.length = 1;
  assert(mesh_call_specialist(ctx, "S18", &aggregate, inputs, 1, NULL, &unchanged) == MESH_INVALID && unchanged == v);
  selection[1].as.u64_list.length = 2;
  check_f03_plans(ctx, v, selection, MESH_PRECISION_EXACT, false);
  mesh_value_release(v);
  assert(mesh_value_import(ctx, "function.tt@1", &interval, sizeof interval, &v) == MESH_OK);
  const MeshValue *enclosed_inputs[] = {v};
  unchanged = v;
  assert(mesh_call_specialist(ctx, "S18", &aggregate, enclosed_inputs, 1, NULL, &unchanged) == MESH_GUARANTEE &&
         unchanged == v);
  check_f03_plans(ctx, v, selection, MESH_PRECISION_ENCLOSED, false);
  mesh_value_release(v);
  assert(mesh_context_destroy(ctx) == MESH_OK);

  for (size_t cap = 14; cap <= 15; cap++) {
    MeshConfig config = mesh_config_default();
    config.budget.max_coefficient_bits = cap;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "function.tt@1", &exact, sizeof exact, &v) == MESH_OK);
    const MeshValue *capped[] = {v};
    MeshValue *result = v;
    const MeshApiStatus status = mesh_call_specialist(ctx, "S18", &aggregate, capped, 1, NULL, &result);
    if (cap == 14) assert(status == MESH_BUDGET && result == v);
    else {
      assert(status == MESH_OK);
      check_f03_value(ctx, result, MESH_PRECISION_EXACT, 8);
      mesh_value_release(result);
    }
    /* The materialized one-axis train now fits both caps. At 14 bits
     * planning must fall back from the 15-bit direct aggregate. */
    check_f03_plans(ctx, v, selection, MESH_PRECISION_EXACT, cap == 14);
    mesh_value_release(v);
    assert(mesh_context_destroy(ctx) == MESH_OK);
  }
}

static MeshValue *tensor_at(MeshContext *ctx, const MeshValue *value,
                            const MeshPolicy *policy, const uint64_t *index,
                            size_t axes);

static void check_f02(MeshContext *ctx, const MeshValue *u, const MeshValue *a,
                      const MeshValue *v, int64_t expected, const uint64_t *dims,
                      size_t axes, const int64_t *action, size_t entries) {
  const MeshValue *values[] = {u, a, v};
  MeshGraph *graph = NULL;
  MeshNodeId inputs[3], outputs[2];
  assert(mesh_graph_create(ctx, &graph) == MESH_OK);
  for (size_t i = 0; i < 3; i++)
    assert(mesh_graph_input(graph, i, &inputs[i]) == MESH_OK);
  MeshRequest apply = {"linear.apply", NULL, 0},
              contract = {"function.contract", NULL, 0};
  MeshNodeId apply_args[] = {inputs[1], inputs[2]};
  assert(mesh_graph_add(graph, &apply, apply_args, 2, &outputs[1]) == MESH_OK);
  MeshNodeId contract_args[] = {inputs[0], outputs[1]};
  assert(mesh_graph_add(graph, &contract, contract_args, 2, &outputs[0]) ==
         MESH_OK);
  for (size_t mode = 0; mode < 3; ++mode) {
    const size_t count = mode == 2 ? 2 : 1;
    assert(mesh_graph_set_outputs(graph, outputs, count) == MESH_OK);
    MeshPolicy policy = mesh_policy_default();
    policy.disable_fusion = mode == 1;
    MeshPlan *plan = NULL;
    MeshBlob explain = {0};
    MeshValue *results[2] = {0};
    int64_t got;
    assert(mesh_plan_compile(ctx, graph, values, 3, &policy, &plan) == MESH_OK);
    assert(mesh_plan_explain(ctx, plan, &explain) == MESH_OK);
    assert((strstr(explain.data, "fusion=F02") != NULL) == (mode == 0));
    if (mode) {
      assert(strstr(explain.data, "fusion_candidate=F02 ") &&
             strstr(explain.data, mode == 1 ? "reason=disabled_by_policy\n"
                                           : "reason=intermediate_observed\n"));
    } else assert(!strstr(explain.data, "fusion_candidate="));
    assert(mesh_plan_run(ctx, plan, values, 3, results, count) == MESH_OK);
    assert(mesh_value_get_i64(ctx, results[0], &got) == MESH_OK && got == expected);
    if (count == 2) {
      uint64_t index[3];
      assert(axes <= sizeof index / sizeof *index);
      for (size_t row = 0; row < entries; ++row) {
        uint64_t position = row;
        for (size_t axis = axes; axis-- > 0;) {
          index[axis] = position % dims[axis];
          position /= dims[axis];
        }
        MeshValue *entry = tensor_at(ctx, results[1], NULL, index, axes);
        assert(mesh_value_get_i64(ctx, entry, &got) == MESH_OK && got == action[row]);
        mesh_value_release(entry);
      }
      mesh_value_release(results[1]);
    }
    mesh_value_release(results[0]);
    mesh_blob_release(ctx, &explain);
    mesh_plan_release(plan);
  }
  mesh_graph_release(graph);
}

static void check_f02_axis_guards(MeshContext *ctx, const char *pin, MeshValue *u, MeshValue *operator,
                                   MeshValue *v, MeshValue *wrong_u, MeshValue *wrong_v) {
  const MeshValue *valid[] = {u, operator, v};
  const MeshRequest apply = {.operation_id = "linear.apply"}, contract = {.operation_id = "function.contract"},
                    direct = {.operation_id = "linear.contract_applied"}, sum = {.operation_id = "function.sum"};
  MeshGraph *graph = NULL;
  MeshNodeId in[3], roots[3];
  assert(mesh_graph_create(ctx, &graph) == MESH_OK);
  for (size_t i = 0; i < 3; ++i) assert(mesh_graph_input(graph, i, &in[i]) == MESH_OK);
  assert(mesh_graph_add(graph, &sum, &in[2], 1, &roots[0]) == MESH_OK);
  assert(mesh_graph_add(graph, &apply, in + 1, 2, &roots[2]) == MESH_OK);
  const MeshNodeId observation[] = {in[0], roots[2]};
  assert(mesh_graph_add(graph, &contract, observation, 2, &roots[1]) == MESH_OK);
  for (size_t side = 0; side < 2; ++side) {
    const MeshValue *bad[] = {side ? u : wrong_u, operator, side ? wrong_v : v};
    MeshValue *marker = u;
    const MeshAccounting before = mesh_context_usage(ctx);
    assert(mesh_call_specialist(ctx, pin, &direct, bad, 3, NULL, &marker) == MESH_INVALID && marker == u);
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
  }
  for (size_t mode = 0; mode < 3; ++mode) {
    MeshPolicy policy = mesh_policy_default();
    policy.disable_fusion = mode == 1;
    const size_t count = mode == 2 ? 3 : 2;
    assert(mesh_graph_set_outputs(graph, roots, count) == MESH_OK);
    MeshPlan *reusable = NULL;
    assert(mesh_plan_compile(ctx, graph, valid, 3, &policy, &reusable) == MESH_OK);
    MeshBlob explanation = {0};
    assert(mesh_plan_explain(ctx, reusable, &explanation) == MESH_OK);
    assert((strstr(explanation.data, "fusion=F02") != NULL) == (mode == 0));
    mesh_blob_release(ctx, &explanation);
    for (size_t side = 0; side < 2; ++side) {
      const MeshValue *bad[] = {side ? u : wrong_u, operator, side ? wrong_v : v};
      MeshValue *output[] = {u, operator, v};
      MeshAccounting before = mesh_context_usage(ctx);
      assert(mesh_plan_run(ctx, reusable, bad, 3, output, count) == MESH_STALE_PLAN);
      MeshAccounting after = mesh_context_usage(ctx);
      assert(output[0] == u && output[1] == operator && output[2] == v && after.live_bytes == before.live_bytes &&
             after.emitted_bytes == before.emitted_bytes);
      MeshPlan *staged = NULL;
      const MeshApiStatus admitted = mesh_plan_compile(ctx, graph, bad, 3, &policy, &staged);
      if (admitted == MESH_OK) {
        before = mesh_context_usage(ctx);
        assert(mesh_plan_run(ctx, staged, bad, 3, output, count) == MESH_INVALID);
        after = mesh_context_usage(ctx);
        assert(output[0] == u && output[1] == operator && output[2] == v && after.live_bytes == before.live_bytes &&
               after.emitted_bytes == before.emitted_bytes);
        mesh_plan_release(staged);
      } else {
        assert((admitted == MESH_INVALID || admitted == MESH_NO_ROUTE) && staged == NULL);
      }
    }
    mesh_plan_release(reusable);
  }
  mesh_graph_release(graph);
}

static void check_tensor_axis(const MeshValue *value, const char *space,
                              size_t index, uint64_t id, uint64_t arity) {
  MeshAxisGroup axis;
  assert(mesh_value_axis_group(value, space, index, &axis) == MESH_OK);
  assert(axis.id_base == id && axis.arity == arity && axis.count == 1);
}

static MeshValue *tensor_at(MeshContext *ctx, const MeshValue *value,
                           const MeshPolicy *policy, const uint64_t *index,
                           size_t axes) {
  const MeshAttr indices = {"indices", MESH_ATTR_U64_LIST, {.u64_list = {index, axes}}};
  const MeshRequest eval = {"function.evaluate", &indices, 1};
  const MeshValue *args[] = {value};
  MeshValue *result = NULL;
  const MeshApiStatus status = mesh_call(ctx, &eval, args, 1, policy, &result);
  if (status != MESH_OK) {
    MeshValueInfo info;
    assert(mesh_value_describe(value, &info) == MESH_OK);
    fprintf(stderr, "Tensor evaluation in domain %d (%zu bits, %zu work charged) returned %s (%s)\n",
            (int)info.domain, info.coefficient_bits_upper, mesh_context_usage(ctx).charged_work,
            mesh_status_string(status), mesh_context_diagnostic(ctx).message);
  }
  assert(status == MESH_OK);
  return result;
}

static void check_tensor_scalar(MeshContext *ctx, MeshValue *scalar,
                                MeshDomain domain, int64_t numerator,
                                int64_t denominator) {
  if (domain == MESH_DOMAIN_INTERVAL) {
    MeshInterval enclosure;
    const double expected = (double)numerator / (double)denominator;
    assert(mesh_value_get_interval(ctx, scalar, &enclosure) == MESH_OK);
    assert(enclosure.lower <= expected && expected <= enclosure.upper);
    assert(enclosure.upper - enclosure.lower < 1e-9);
  } else if (domain == MESH_DOMAIN_Q) {
    int64_t divisor = denominator, remainder = numerator % denominator;
    if (remainder < 0) remainder = -remainder;
    while (remainder) {
      const int64_t next = divisor % remainder;
      divisor = remainder;
      remainder = next;
    }
    numerator /= divisor;
    denominator /= divisor;
    char expected[64];
    if (denominator == 1)
      snprintf(expected, sizeof expected, "%lld", (long long)numerator);
    else
      snprintf(expected, sizeof expected, "%lld/%lld", (long long)numerator, (long long)denominator);
    MeshBlob actual = {0};
    assert(mesh_value_export(ctx, scalar, "text/canonical", NULL, 0, &actual) == MESH_OK);
    assert(!strcmp(actual.data, expected));
    mesh_blob_release(ctx, &actual);
  } else {
    int64_t actual;
    assert(denominator == 1);
    assert(mesh_value_get_i64(ctx, scalar, &actual) == MESH_OK && actual == numerator);
  }
  mesh_value_release(scalar);
}
