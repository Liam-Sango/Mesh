#include <mesh/formats/separated.h>
#include <mesh/formats/tensor.h>
#include <mesh/mesh.h>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void unary_oracle(const char *pin, MeshDomain input, MeshDomain output, const char *fixture, size_t checks) {
  printf("registration_oracle %s inputs=%d domain=%d case=%s checks=%zu\n", pin, (int)input, (int)output,
         fixture, checks);
}

static void binary_oracle(const char *pin, MeshDomain left, MeshDomain right, MeshDomain output,
                          const char *fixture, size_t checks) {
  printf("registration_oracle %s inputs=%d,%d domain=%d case=%s checks=%zu\n", pin, (int)left, (int)right,
         (int)output, fixture, checks);
}

static void transfer_oracle(const char *pin, MeshDomain domain, const char *fixture, size_t checks) {
  printf("registration_oracle %s inputs=%d,%d,%d domain=%d case=%s checks=%zu\n", pin, (int)domain, (int)domain,
         (int)domain, (int)domain, fixture, checks);
}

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
                            MeshPrecision precision, bool tight_cap) {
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
    if (tight_cap && mode != 0) {
      assert(status == MESH_BUDGET && !plan);
      continue;
    }
    assert(status == MESH_OK);
    MeshBlob explanation = {0};
    assert(mesh_plan_explain(ctx, plan, &explanation) == MESH_OK);
    assert((strstr(explanation.data, "fusion=F03") != NULL) == (mode == 0));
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
      check_f03_plans(ctx, v, selection, MESH_PRECISION_EXACT, true);
    }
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

static void check_cp_bridge_domains(void) {
  const uint64_t ids[] = {19, 4, 31}, dims[] = {2, 2, 2}, duplicate[] = {19, 4, 19};
  const int coefficients[] = {2, -3, 1, 2, 0, 1, 1, 2, 0, 3, 1, -2};
  const MeshDomain domains[] = {MESH_DOMAIN_Z, MESH_DOMAIN_NAT, MESH_DOMAIN_BOOL,
                                MESH_DOMAIN_Q, MESH_DOMAIN_INTERVAL};
  const MeshRequest convert = {.operation_id = "convert.tt"};
  const MeshRequest sum = {.operation_id = "function.sum"};
  const MeshAttr invalid = {"unknown", MESH_ATTR_U64, {.u64 = 1}};
  const MeshRequest malformed = {"convert.tt", &invalid, 1};
  for (size_t d = 0; d < sizeof domains / sizeof *domains; ++d) {
    const MeshDomain domain = domains[d];
    const bool dyadic = domain == MESH_DOMAIN_Q || domain == MESH_DOMAIN_INTERVAL;
    const uint32_t two = 2;
    int oracle_factors[12];
    uint32_t magnitudes[12];
    MeshNumberInput factors[12] = {0};
    for (size_t i = 0; i < 12; ++i) {
      int v = coefficients[i];
      if (domain == MESH_DOMAIN_BOOL) v = v != 0;
      if (domain == MESH_DOMAIN_NAT && v < 0) v = -v;
      oracle_factors[i] = v;
      magnitudes[i] = (uint32_t)(v < 0 ? -v : v);
      if (v) factors[i].numerator = (MeshIntegerInput){v < 0 ? -1 : 1, 1, &magnitudes[i]};
      if (domain == MESH_DOMAIN_Q) factors[i].denominator = (MeshIntegerInput){1, 1, &two};
      factors[i].interval = (MeshInterval){v / 2.0, v / 2.0};
    }
    MeshConfig config = mesh_config_default();
    config.budget.max_rank = 2;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    const MeshCpInput input = {domain, ids, dims, 3, 2, factors, 12};
    MeshValue *cp = NULL;
    assert(mesh_value_import(ctx, "function.cp@1", &input, sizeof input, &cp) == MESH_OK);
    MeshValueInfo source_info;
    assert(mesh_value_describe(cp, &source_info) == MESH_OK);
    const MeshValue *args[] = {cp};
    MeshValue *unchanged = cp;
    const MeshCpInput bad_input = {domain, duplicate, dims, 3, 2, factors, 12};
    assert(mesh_value_import(ctx, "function.cp@1", &bad_input, sizeof bad_input, &unchanged) == MESH_INVALID);
    MeshPolicy policy = mesh_policy_default();
    if (domain == MESH_DOMAIN_INTERVAL) policy.precision = MESH_PRECISION_ENCLOSED;
    assert(mesh_call_specialist(ctx, "B05.cp_to_tt.v1", &malformed, args, 1, &policy, &unchanged) == MESH_INVALID);
    assert(unchanged == cp);
    if (domain == MESH_DOMAIN_INTERVAL) {
      assert(mesh_call_specialist(ctx, "B05.cp_to_tt.v1", &convert, args, 1, NULL, &unchanged) == MESH_GUARANTEE);
      assert(unchanged == cp);
    }
    for (size_t pinned = 0; pinned < 2; ++pinned) {
      MeshValue *tt = NULL;
      const MeshApiStatus status = pinned ?
          mesh_call_specialist(ctx, "B05.cp_to_tt.v1", &convert, args, 1, &policy, &tt) :
          mesh_call(ctx, &convert, args, 1, &policy, &tt);
      assert(status == MESH_OK);
      MeshValueInfo info;
      assert(mesh_value_describe(tt, &info) == MESH_OK);
      assert(!strcmp(info.format_id, "function.tt@1") && info.domain == domain && info.guarantee == policy.precision);
      assert(info.logical_axis_count_known && info.logical_axis_count == 3 && info.rank_upper == 2);
      assert(info.coefficient_bits_upper == source_info.coefficient_bits_upper);
      for (size_t i = 0; i < 3; ++i) check_tensor_axis(tt, "domain", i, ids[i], dims[i]);
      int64_t total = 0;
      for (uint64_t x = 0; x < 8; ++x) {
        const uint64_t index[] = {x / 4, x / 2 % 2, x % 2};
        int64_t expected = 0;
        for (size_t t = 0; t < 2; ++t) {
          const int *f = oracle_factors + 6 * t;
          expected += f[index[0]] * f[2 + index[1]] * f[4 + index[2]];
        }
        if (domain == MESH_DOMAIN_BOOL) expected = expected != 0;
        total += expected;
        check_tensor_scalar(ctx, tensor_at(ctx, tt, &policy, index, 3), domain, expected, dyadic ? 8 : 1);
      }
      if (domain == MESH_DOMAIN_BOOL) total = total != 0;
      const MeshValue *converted[] = {tt};
      MeshValue *scalar = NULL;
      assert(mesh_call(ctx, &sum, converted, 1, &policy, &scalar) == MESH_OK);
      check_tensor_scalar(ctx, scalar, domain, total, dyadic ? 8 : 1);
      if (pinned) unary_oracle("B05.cp_to_tt.v1", domain, domain, "signed-cp-full-grid", 9);
      mesh_value_release(tt);
    }
    mesh_value_release(cp);
    assert(mesh_context_destroy(ctx) == MESH_OK);
  }

  MeshContext *ctx = NULL;
  assert(mesh_context_create(NULL, &ctx) == MESH_OK);
  const MeshNumberInput cost = {0};
  const MeshCpInput minplus = {MESH_DOMAIN_MINPLUS, NULL, NULL, 0, 1, &cost, 1};
  MeshValue *cp = NULL;
  assert(mesh_value_import(ctx, "function.cp@1", &minplus, sizeof minplus, &cp) == MESH_OK);
  const MeshValue *args[] = {cp};
  MeshValue *unchanged = cp;
  assert(mesh_call_specialist(ctx, "B05.cp_to_tt.v1", &convert, args, 1, NULL, &unchanged) == MESH_NO_ROUTE);
  assert(mesh_call(ctx, &convert, args, 1, NULL, &unchanged) == MESH_NO_ROUTE);
  assert(unchanged == cp);
  mesh_value_release(cp);
  assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_small_rational_cp_bridge(void) {
  const uint64_t id = 18, dim = 2;
  const uint32_t one = 1, two = 2, three = 3, four = 4;
  const MeshNumberInput factors[] = {
      {.numerator = {1, 1, &one}, .denominator = {1, 1, &two}},
      {.numerator = {1, 1, &one}, .denominator = {1, 1, &three}},
      {.numerator = {-1, 1, &one}, .denominator = {1, 1, &three}},
      {.numerator = {1, 1, &three}, .denominator = {1, 1, &four}},
  };
  const MeshRequest convert = {.operation_id = "convert.tt"};
  MeshContext *ctx = NULL;
  assert(mesh_context_create(NULL, &ctx) == MESH_OK);
  for (size_t n = 0; n <= 1; ++n) {
    const MeshCpInput input = {MESH_DOMAIN_Q, &id, &dim, n, 2, factors, n ? 4 : 2};
    MeshValue *cp = NULL, *tt = NULL;
    assert(mesh_value_import(ctx, "function.cp@1", &input, sizeof input, &cp) == MESH_OK);
    const MeshValue *args[] = {cp};
    assert(mesh_call_specialist(ctx, "B05.cp_to_tt.v1", &convert, args, 1, NULL, &tt) == MESH_OK);
    MeshValueInfo info;
    assert(mesh_value_describe(tt, &info) == MESH_OK && info.rank_upper == 1);
    assert(info.logical_axis_count_known && info.logical_axis_count == n);
    uint64_t index = 0;
    check_tensor_scalar(ctx, tensor_at(ctx, tt, NULL, &index, n), MESH_DOMAIN_Q, n ? 1 : 5, 6);
    if (n) {
      index = 1;
      check_tensor_scalar(ctx, tensor_at(ctx, tt, NULL, &index, n), MESH_DOMAIN_Q, 13, 12);
    }
    mesh_value_release(tt);
    mesh_value_release(cp);
  }
  unary_oracle("B05.cp_to_tt.v1", MESH_DOMAIN_Q, MESH_DOMAIN_Q, "scalar-and-line-cp", 3);
  assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_rectangular_mpo_bridge(void) {
  const uint64_t oa[] = {23, 4, 15}, ia[] = {41, 7, 19};
  const uint64_t od[] = {2, 3, 2}, id[] = {2, 2, 2}, ranks[] = {1, 1, 1, 1};
  const int64_t blocks[] = {
      1, -2, 3, 1,   1, 4, -1, 2, 0, 3,  2, 1, 1, -1,
      2, 1, -2, 4,   0, 2, 3, -1, 1, 2,  1, 2, 3, 1,
  };
  const int64_t right[] = {2, -1, 1, 3, -2, 1};
  const int64_t left[] = {1, -2, 2, 1, -1, 1, 3};
  const MeshKroneckerI64Input source = {oa, ia, od, id, 3, 2, blocks, 28};
  const MeshTtI64Input left_input = {oa, od, ranks, 3, left, 7};
  const MeshTtI64Input right_input = {ia, id, ranks, 3, right, 6};
  const MeshCpI64Input cp_left = {oa, od, 3, 1, left, 7};
  const MeshCpI64Input cp_right = {ia, id, 3, 1, right, 6};
  const uint64_t wrong_oa[] = {oa[2], oa[1], oa[0]}, wrong_ia[] = {ia[1], ia[0], ia[2]};
  const MeshCpI64Input wrong_cp_left = {wrong_oa, od, 3, 1, left, 7};
  const MeshCpI64Input wrong_cp_right = {wrong_ia, id, 3, 1, right, 6};
  const MeshTtI64Input wrong_tt_left = {wrong_oa, od, ranks, 3, left, 7};
  const MeshTtI64Input wrong_tt_right = {wrong_ia, id, ranks, 3, right, 6};
  const MeshRequest convert = {.operation_id = "convert.mpo"};
  const MeshRequest apply = {.operation_id = "linear.apply"};
  MeshContext *ctx = NULL;
  MeshConfig config = mesh_config_default();
  /* The sweep runs both conversion entry points and checks the full observed action. */
  config.budget.work_units = UINT32_C(3000000000);
  assert(mesh_context_create(&config, &ctx) == MESH_OK);
  MeshValue *kron = NULL, *u = NULL, *v = NULL, *cu = NULL, *cv = NULL;
  assert(mesh_value_import(ctx, "linear.kronecker_sum@1", &source, sizeof source, &kron) == MESH_OK);
  assert(mesh_value_import(ctx, "function.tt@1", &left_input, sizeof left_input, &u) == MESH_OK);
  assert(mesh_value_import(ctx, "function.tt@1", &right_input, sizeof right_input, &v) == MESH_OK);
  assert(mesh_value_import(ctx, "function.cp@1", &cp_left, sizeof cp_left, &cu) == MESH_OK);
  assert(mesh_value_import(ctx, "function.cp@1", &cp_right, sizeof cp_right, &cv) == MESH_OK);
  const MeshValue *args[] = {kron};
  const uint64_t duplicate[] = {41, 7, 41};
  const MeshKroneckerI64Input bad_label = {oa, duplicate, od, id, 3, 2, blocks, 28};
  MeshValue *unchanged = kron;
  assert(mesh_value_import(ctx, "linear.kronecker_sum@1", &bad_label, sizeof bad_label, &unchanged) == MESH_INVALID);
  const uint64_t too_large[] = {SIZE_MAX, 3, 2};
  const MeshKroneckerI64Input bad_size = {oa, ia, too_large, id, 3, 2, blocks, 28};
  assert(mesh_value_import(ctx, "linear.kronecker_sum@1", &bad_size, sizeof bad_size, &unchanged) == MESH_RANGE);
  assert(unchanged == kron);

  int64_t action[12] = {0}, observed = 0;
  for (uint64_t i = 0; i < 12; ++i) {
    const uint64_t x[] = {i / 6, i / 2 % 3, i % 2};
    for (uint64_t j = 0; j < 8; ++j) {
      const uint64_t y[] = {j / 4, j / 2 % 2, j % 2};
      int64_t entry = 0;
      for (size_t t = 0; t < 2; ++t) {
        const int64_t *k = blocks + 14 * t;
        entry += k[x[0] * 2 + y[0]] * k[4 + x[1] * 2 + y[1]] * k[10 + x[2] * 2 + y[2]];
      }
      action[i] += entry * right[y[0]] * right[2 + y[1]] * right[4 + y[2]];
    }
    observed += action[i] * left[x[0]] * left[2 + x[1]] * left[5 + x[2]];
  }
  check_f02(ctx, cu, kron, cv, observed, od, 3, action, 12);
  MeshValue *bad_cu = NULL, *bad_cv = NULL, *bad_u = NULL, *bad_v = NULL;
  assert(mesh_value_import(ctx, "function.cp@1", &wrong_cp_left, sizeof wrong_cp_left, &bad_cu) == MESH_OK);
  assert(mesh_value_import(ctx, "function.cp@1", &wrong_cp_right, sizeof wrong_cp_right, &bad_cv) == MESH_OK);
  assert(mesh_value_import(ctx, "function.tt@1", &wrong_tt_left, sizeof wrong_tt_left, &bad_u) == MESH_OK);
  assert(mesh_value_import(ctx, "function.tt@1", &wrong_tt_right, sizeof wrong_tt_right, &bad_v) == MESH_OK);
  check_f02_axis_guards(ctx, "S17.kronecker.contract_applied.v1", cu, kron, cv, bad_cu, bad_cv);
  for (size_t pinned = 0; pinned < 2; ++pinned) {
    MeshValue *mpo = NULL;
    const MeshApiStatus status = pinned ?
        mesh_call_specialist(ctx, "B06.kronecker_to_mpo.v1", &convert, args, 1, NULL, &mpo) :
        mesh_call(ctx, &convert, args, 1, NULL, &mpo);
    assert(status == MESH_OK);
    MeshValueInfo info;
    assert(mesh_value_describe(mpo, &info) == MESH_OK);
    assert(!strcmp(info.format_id, "linear.mpo@1") && info.domain == MESH_DOMAIN_Z);
    assert(info.guarantee == MESH_PRECISION_EXACT && info.rank_upper == 2);
    for (size_t i = 0; i < 3; ++i) {
      check_tensor_axis(mpo, "input", i, ia[i], id[i]);
      check_tensor_axis(mpo, "output", i, oa[i], od[i]);
    }
    const MeshValue *apply_args[] = {mpo, v};
    MeshValue *result = NULL;
    assert(mesh_call(ctx, &apply, apply_args, 2, NULL, &result) == MESH_OK);
    for (uint64_t i = 0; i < 12; ++i) {
      const uint64_t index[] = {i / 6, i / 2 % 3, i % 2};
      check_tensor_scalar(ctx, tensor_at(ctx, result, NULL, index, 3), MESH_DOMAIN_Z, action[i], 1);
    }
    check_f02(ctx, u, mpo, v, observed, od, 3, action, 12);
    if (pinned) {
      unary_oracle("B06.kronecker_to_mpo.v1", MESH_DOMAIN_Z, MESH_DOMAIN_Z, "rectangular-bridge-action", 12);
      check_f02_axis_guards(ctx, "S19.mpo.contract_applied.v1", u, mpo, v, bad_u, bad_v);
    }
    mesh_value_release(result);
    mesh_value_release(mpo);
  }
  mesh_value_release(bad_v);
  mesh_value_release(bad_u);
  mesh_value_release(bad_cv);
  mesh_value_release(bad_cu);
  mesh_value_release(cv);
  mesh_value_release(cu);
  mesh_value_release(v);
  mesh_value_release(u);
  mesh_value_release(kron);
  assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_interval_mpo_bridge(void) {
  const uint64_t axis = 61, dim = 2;
  const MeshNumberInput blocks[] = {
      {.interval = {0.5, 0.5}}, {.interval = {2, 2}}, {.interval = {-1, -1}}, {.interval = {0.75, 0.75}},
      {.interval = {-0.25, -0.25}}, {.interval = {1, 1}}, {.interval = {3, 3}}, {.interval = {-1.5, -1.5}},
  };
  const MeshKroneckerInput input = {MESH_DOMAIN_INTERVAL, &axis, &axis, &dim, &dim, 1, 2, blocks, 8};
  const MeshRequest convert = {.operation_id = "convert.mpo"};
  const MeshRequest trace = {.operation_id = "linear.trace"};
  MeshContext *ctx = NULL;
  assert(mesh_context_create(NULL, &ctx) == MESH_OK);
  MeshValue *source = NULL;
  assert(mesh_value_import(ctx, "linear.kronecker_sum@1", &input, sizeof input, &source) == MESH_OK);
  const MeshValue *args[] = {source};
  MeshValue *unchanged = source;
  assert(mesh_call_specialist(ctx, "B06.kronecker_to_mpo.v1", &convert, args, 1, NULL, &unchanged) == MESH_GUARANTEE);
  MeshKroneckerInput invalid = input;
  invalid.domain = MESH_DOMAIN_BOOL;
  assert(mesh_value_import(ctx, "linear.kronecker_sum@1", &invalid, sizeof invalid, &unchanged) == MESH_INVALID);
  assert(unchanged == source);
  MeshPolicy policy = mesh_policy_default();
  policy.precision = MESH_PRECISION_ENCLOSED;
  for (size_t pinned = 0; pinned < 2; ++pinned) {
    MeshValue *mpo = NULL;
    const MeshApiStatus status = pinned ?
        mesh_call_specialist(ctx, "B06.kronecker_to_mpo.v1", &convert, args, 1, &policy, &mpo) :
        mesh_call(ctx, &convert, args, 1, &policy, &mpo);
    assert(status == MESH_OK);
    MeshValueInfo info;
    assert(mesh_value_describe(mpo, &info) == MESH_OK);
    assert(info.domain == MESH_DOMAIN_INTERVAL && info.guarantee == MESH_PRECISION_ENCLOSED && info.rank_upper == 1);
    const MeshValue *converted[] = {mpo};
    MeshValue *scalar = NULL;
    assert(mesh_call(ctx, &trace, converted, 1, &policy, &scalar) == MESH_OK);
    check_tensor_scalar(ctx, scalar, MESH_DOMAIN_INTERVAL, -1, 2);
    if (pinned) unary_oracle("B06.kronecker_to_mpo.v1", MESH_DOMAIN_INTERVAL, MESH_DOMAIN_INTERVAL, "enclosed-bridge-trace", 1);
    mesh_value_release(mpo);
  }
  mesh_value_release(source);
  assert(mesh_context_destroy(ctx) == MESH_OK);
}

static size_t check_conversion_work(const char *format, const void *typed,
                                    size_t typed_size, const MeshRequest *request,
                                    size_t work_limit) {
  MeshConfig config = mesh_config_default();
  if (work_limit) config.budget.work_units = work_limit;
  MeshContext *ctx = NULL;
  MeshGraph *graph = NULL;
  MeshPlan *plan = NULL;
  MeshValue *source = NULL, *result = NULL;
  MeshNodeId input, output;
  assert(mesh_context_create(&config, &ctx) == MESH_OK);
  assert(mesh_value_import(ctx, format, typed, typed_size, &source) == MESH_OK);
  const MeshValue *args[] = {source};
  assert(mesh_graph_create(ctx, &graph) == MESH_OK);
  assert(mesh_graph_input(graph, 0, &input) == MESH_OK);
  assert(mesh_graph_add(graph, request, &input, 1, &output) == MESH_OK);
  assert(mesh_graph_set_outputs(graph, &output, 1) == MESH_OK);
  assert(mesh_plan_compile(ctx, graph, args, 1, NULL, &plan) == MESH_OK);
  const size_t before = mesh_context_usage(ctx).charged_work;
  assert(mesh_plan_run(ctx, plan, args, 1, &result, 1) == MESH_OK);
  const size_t after = mesh_context_usage(ctx).charged_work;
  assert(after > before);
  mesh_value_release(result);
  const MeshAccounting usage = mesh_context_usage(ctx);
  result = source;
  if (work_limit) {
    assert(mesh_plan_run(ctx, plan, args, 1, &result, 1) == MESH_BUDGET);
    assert(result == source);
    assert(mesh_context_usage(ctx).live_bytes == usage.live_bytes);
    assert(mesh_context_usage(ctx).emitted_bytes == usage.emitted_bytes);
  } else {
    assert(mesh_plan_run(ctx, plan, args, 1, &result, 1) == MESH_OK);
    assert(mesh_context_usage(ctx).charged_work - after == after - before);
    mesh_value_release(result);
  }
  mesh_plan_release(plan);
  mesh_graph_release(graph);
  mesh_value_release(source);
  assert(mesh_context_destroy(ctx) == MESH_OK);
  return after + (after - before);
}

static void check_conversion_storage(const char *format, const void *typed,
                                     size_t typed_size, const MeshRequest *request) {
  MeshConfig config = mesh_config_default();
  for (size_t capped = 0; capped < 2; ++capped) {
    MeshContext *ctx = NULL;
    MeshValue *source = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, format, typed, typed_size, &source) == MESH_OK);
    const MeshValue *args[] = {source};
    MeshValue *result = source;
    const MeshAccounting before = mesh_context_usage(ctx);
    const MeshApiStatus status = mesh_call(ctx, request, args, 1, NULL, &result);
    if (capped) {
      assert(status == MESH_BUDGET && result == source);
    } else {
      MeshValueInfo info;
      assert(status == MESH_OK && mesh_value_describe(result, &info) == MESH_OK);
      assert(info.stored_bytes > 1);
      config.budget.live_bytes = before.live_bytes + info.stored_bytes - 1;
      mesh_value_release(result);
    }
    assert(mesh_context_usage(ctx).live_bytes == before.live_bytes);
    assert(mesh_context_usage(ctx).emitted_bytes == before.emitted_bytes);
    mesh_value_release(source);
    assert(mesh_context_destroy(ctx) == MESH_OK);
  }
}

static void check_tensor_bridge_limits(void) {
  enum { TERMS = 8, CELLS = TERMS * (32 + 24 + 16) };
  const uint64_t ids[] = {4, 1, 6}, dims[] = {32, 24, 16}, one[] = {1, 1, 1};
  int64_t entries[CELLS];
  for (size_t i = 0; i < CELLS; ++i) entries[i] = (int64_t)(i % 13) - 6;
  const MeshCpI64Input cp = {ids, dims, 3, TERMS, entries, CELLS};
  const MeshKroneckerI64Input kron = {ids, ids, one, dims, 3, TERMS, entries, CELLS};
  const MeshCpI64Input empty_cp = {ids, dims, 3, 0, NULL, 0};
  const MeshKroneckerI64Input empty_kron = {ids, ids, one, dims, 3, 0, NULL, 0};
  const struct {
    const char *format, *implementation;
    const void *data, *empty;
    size_t size;
    MeshRequest request;
  } cases[] = {
      {"function.cp@1", "B05.cp_to_tt.v1", &cp, &empty_cp, sizeof cp, {.operation_id = "convert.tt"}},
      {"linear.kronecker_sum@1", "B06.kronecker_to_mpo.v1", &kron, &empty_kron, sizeof kron,
       {.operation_id = "convert.mpo"}},
  };
  for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i) {
    const size_t twice = check_conversion_work(cases[i].format, cases[i].data, cases[i].size,
                                               &cases[i].request, 0);
    check_conversion_work(cases[i].format, cases[i].data, cases[i].size, &cases[i].request, twice - 1);
    check_conversion_storage(cases[i].format, cases[i].data, cases[i].size, &cases[i].request);

    /* A term-free source has rank zero. Its explicit chain still uses
     * boundary bonds of rank one, so source import admits it at a zero cap. */
    for (size_t cap = 0; cap <= 1; ++cap) {
      MeshConfig config = mesh_config_default();
      config.budget.max_rank = cap;
      MeshContext *ctx = NULL;
      MeshValue *source = NULL;
      assert(mesh_context_create(&config, &ctx) == MESH_OK);
      assert(mesh_value_import(ctx, cases[i].format, cases[i].empty, cases[i].size, &source) == MESH_OK);
      const MeshValue *args[] = {source};
      MeshValue *result = source;
      const size_t live = mesh_context_usage(ctx).live_bytes;
      assert(mesh_value_import(ctx, cases[i].format, cases[i].data, cases[i].size, &result) == MESH_BUDGET);
      assert(result == source && mesh_context_usage(ctx).live_bytes == live);
      const MeshApiStatus status = mesh_call_specialist(ctx, cases[i].implementation, &cases[i].request,
                                                       args, 1, NULL, &result);
      if (cap == 0) {
        assert(status == MESH_BUDGET && result == source);
      } else {
        MeshValueInfo info;
        assert(status == MESH_OK && result != source);
        assert(mesh_value_describe(result, &info) == MESH_OK && info.rank_upper == 1);
        mesh_value_release(result);
      }
      assert(mesh_context_usage(ctx).live_bytes == live);
      mesh_value_release(source);
      assert(mesh_context_destroy(ctx) == MESH_OK);
    }
  }
  MeshContext *ctx = NULL;
  MeshValue *source = NULL;
  assert(mesh_context_create(NULL, &ctx) == MESH_OK);
  assert(mesh_value_import(ctx, "function.cp@1", &cp, sizeof cp, &source) == MESH_OK);
  const uint64_t huge = SIZE_MAX;
  const MeshCpI64Input overflow = {ids, &huge, 1, 2, entries, 2};
  MeshValue *unchanged = source;
  assert(mesh_value_import(ctx, "function.cp@1", &overflow, sizeof overflow, &unchanged) == MESH_RANGE);
  assert(unchanged == source);
  mesh_value_release(source);
  assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_rational_mpo_bridge(void) {
  enum { AXES = 6 };
  const uint32_t one = 1, two = 2, three = 3, five = 5;
  const MeshNumberInput block[] = {
      {.numerator = {1, 1, &one}, .denominator = {1, 1, &two}},
      {.numerator = {-1, 1, &one}, .denominator = {1, 1, &five}},
      {.numerator = {1, 1, &two}, .denominator = {1, 1, &five}},
      {.numerator = {1, 1, &one}, .denominator = {1, 1, &three}},
  };
  uint64_t ids[AXES], dims[AXES];
  MeshNumberInput entries[4 * AXES];
  for (size_t k = 0; k < AXES; ++k) {
    ids[k] = 2 * k + 1;
    dims[k] = 2;
    memcpy(entries + 4 * k, block, sizeof block);
  }
  MeshContext *ctx = NULL, *other = NULL;
  assert(mesh_context_create(NULL, &ctx) == MESH_OK);
  assert(mesh_context_create(NULL, &other) == MESH_OK);
  MeshValue *source = NULL, *mpo = NULL, *transposed = NULL;
  const MeshKroneckerInput schema = {MESH_DOMAIN_Q, ids, ids, dims, dims, AXES, 1, entries, 4 * AXES};
  const MeshRequest convert = {.operation_id = "convert.mpo"};
  const MeshRequest trace = {.operation_id = "linear.trace"};
  const MeshRequest transpose = {.operation_id = "linear.transpose"};
  assert(mesh_value_import(ctx, "linear.kronecker_sum@1", &schema, sizeof schema, &source) == MESH_OK);
  const MeshValue *in[] = {source};
  MeshValue *unchanged = source;
  assert(mesh_call_specialist(other, "S19", &convert, in, 1, NULL, &unchanged) == MESH_INVALID);
  assert(unchanged == source);
  assert(mesh_context_destroy(other) == MESH_OK);
  const MeshAttr invalid = {.key = "unknown", .kind = MESH_ATTR_U64, .as.u64 = 1};
  const MeshRequest bad_convert = {"convert.mpo", &invalid, 1};
  assert(mesh_call_specialist(ctx, "S19", &bad_convert, in, 1, NULL, &unchanged) == MESH_INVALID);
  assert(unchanged == source);
  assert(mesh_call_specialist(ctx, "B06.kronecker_to_mpo.v1", &convert, in, 1, NULL, &mpo) == MESH_OK);
  MeshValueInfo info;
  assert(mesh_value_describe(mpo, &info) == MESH_OK && info.rank_upper == 1 && info.coefficient_bits_upper == 3);
  in[0] = mpo;
  assert(mesh_call_specialist(ctx, "S19", &transpose, in, 1, NULL, &transposed) == MESH_OK);
  const MeshValue *operators[] = {source, mpo, transposed};
  for (size_t i = 0; i < 3; ++i) {
    in[0] = operators[i];
    MeshValue *out = NULL;
    assert(mesh_call_specialist(ctx, i ? "S19" : "S17", &trace, in, 1, NULL, &out) == MESH_OK);
    MeshBlob answer = {0};
    assert(mesh_value_export(ctx, out, "text/canonical", NULL, 0, &answer) == MESH_OK);
    /* Each diagonal contributes 1/2 or 1/3, hence (5/6)^6. */
    assert(!strcmp(answer.data, "15625/46656"));
    mesh_blob_release(ctx, &answer);
    mesh_value_release(out);
  }
  unary_oracle("B06.kronecker_to_mpo.v1", MESH_DOMAIN_Q, MESH_DOMAIN_Q, "six-axis-rational-bridge-trace", 1);
  mesh_value_release(transposed);
  mesh_value_release(mpo);
  mesh_value_release(source);

  const MeshKroneckerInput single_axis = {MESH_DOMAIN_Q, ids, ids, dims, dims, 1, 2, entries, 8};
  assert(mesh_value_import(ctx, "linear.kronecker_sum@1", &single_axis, sizeof single_axis, &source) == MESH_OK);
  in[0] = source;
  assert(mesh_call_specialist(ctx, "S19", &convert, in, 1, NULL, &mpo) == MESH_OK);
  assert(mesh_value_describe(mpo, &info) == MESH_OK && info.rank_upper == 1);
  in[0] = mpo;
  MeshValue *out = NULL;
  MeshBlob answer = {0};
  assert(mesh_call_specialist(ctx, "S19", &trace, in, 1, NULL, &out) == MESH_OK);
  assert(mesh_value_export(ctx, out, "text/canonical", NULL, 0, &answer) == MESH_OK);
  assert(!strcmp(answer.data, "5/3")); /* Two terms with trace 5/6 each. */
  mesh_blob_release(ctx, &answer);
  mesh_value_release(out);
  mesh_value_release(mpo);
  mesh_value_release(source);
  assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_rational_f02(void) {
  const uint64_t ids[] = {3}, dims[] = {2}, ranks[] = {1, 1};
  const uint32_t one = 1, two = 2, three = 3, five = 5, seven = 7;
  const MeshNumberInput entries[] = {
      {.numerator = {1, 1, &one}, .denominator = {1, 1, &two}},
      {.numerator = {1, 1, &one}, .denominator = {1, 1, &three}},
  };
  const MeshNumberInput diagonal[4] = {
      [0] = {.numerator = {1, 1, &one}, .denominator = {1, 1, &five}},
      [3] = {.numerator = {1, 1, &one}, .denominator = {1, 1, &seven}},
  };
  const MeshCpInput cp = {MESH_DOMAIN_Q, ids, dims, 1, 1, entries, 2};
  const MeshTtInput tt = {MESH_DOMAIN_Q, ids, dims, ranks, 1, entries, 2};
  const MeshKroneckerInput kron = {MESH_DOMAIN_Q, ids, ids, dims, dims, 1, 1, diagonal, 4};
  const MeshMpoInput mpo = {MESH_DOMAIN_Q, ids, ids, dims, dims, ranks, 1, diagonal, 4};
  const MeshRequest request = {.operation_id = "linear.contract_applied"};
  MeshContext *ctx = NULL;
  assert(mesh_context_create(NULL, &ctx) == MESH_OK);
  MeshValue *vectors[2] = {0}, *operators[2] = {0};
  assert(mesh_value_import(ctx, "function.cp@1", &cp, sizeof cp, &vectors[0]) == MESH_OK);
  assert(mesh_value_import(ctx, "function.tt@1", &tt, sizeof tt, &vectors[1]) == MESH_OK);
  assert(mesh_value_import(ctx, "linear.kronecker_sum@1", &kron, sizeof kron, &operators[0]) == MESH_OK);
  assert(mesh_value_import(ctx, "linear.mpo@1", &mpo, sizeof mpo, &operators[1]) == MESH_OK);
  const char *specialists[] = {"S17.kronecker.contract_applied.v1", "S19.mpo.contract_applied.v1"};
  for (size_t i = 0; i < 2; ++i) {
    const MeshValue *args[] = {vectors[i], operators[i], vectors[i]};
    MeshValue *result = NULL;
    MeshBlob answer = {0};
    assert(mesh_call_specialist(ctx, specialists[i], &request, args, 3, NULL, &result) == MESH_OK);
    assert(mesh_value_export(ctx, result, "text/canonical", NULL, 0, &answer) == MESH_OK);
    assert(!strcmp(answer.data, "83/1260")); /* (1/2)^2 / 5 + (1/3)^2 / 7 */
    transfer_oracle(specialists[i], MESH_DOMAIN_Q, "nonuniform-rational-transfer", 1);
    mesh_blob_release(ctx, &answer);
    mesh_value_release(result);
    mesh_value_release(operators[i]);
    mesh_value_release(vectors[i]);
  }
  assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_probability_bound(void) {
  const uint64_t ids[] = {3, 7}, dims[] = {2, 2}, ranks[] = {1, 1, 1};
  const uint32_t one = 1, denominators[] = {2, 3, 5, 7};
  MeshNumberInput coefficients[4] = {0};
  for (size_t i = 0; i < 4; ++i) {
    coefficients[i].numerator = (MeshIntegerInput){1, 1, &one};
    coefficients[i].denominator = (MeshIntegerInput){1, 1, &denominators[i]};
  }
  const MeshTtInput schema = {MESH_DOMAIN_Q, ids, dims, ranks, 2, coefficients, 4};
  const MeshRequest request = {.operation_id = "distribution.expectation"};
  for (size_t cap = 41; cap <= 42; ++cap) {
    MeshConfig config = mesh_config_default();
    config.budget.work_units = 5000000;
    config.budget.max_coefficient_bits = cap;
    MeshContext *ctx = NULL;
    MeshValue *value = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "function.tt@1", &schema, sizeof schema, &value) == MESH_OK);
    const MeshValue *args[] = {value, value};
    MeshValue *result = NULL;
    const char *pin = "S18.tt.expectation.v1";
    MeshApiStatus status = mesh_call_specialist(ctx, pin, &request, args, 2, NULL, &result);
    if (cap == 41) {
      assert(status == MESH_BUDGET && !result);
    } else {
      /* Independent two-axis enumeration gives sum 2/7 and sum of squares 481/22050. */
      assert(status == MESH_OK);
      MeshBlob blob = {0};
      assert(mesh_value_export(ctx, result, "text/canonical", NULL, 0, &blob) == MESH_OK);
      assert(!strcmp(blob.data, "481/6300"));
      binary_oracle(pin, MESH_DOMAIN_Q, MESH_DOMAIN_Q, MESH_DOMAIN_Q, "nonuniform-rational-expectation", 1);
      mesh_blob_release(ctx, &blob);
      mesh_value_release(result);
    }
    mesh_value_release(value);
    assert(mesh_context_destroy(ctx) == MESH_OK);
  }
}

static MeshInterval check_probability_range(MeshContext *ctx, MeshValue *value, MeshInterval expected) {
  MeshInterval actual;
  assert(mesh_value_get_interval(ctx, value, &actual) == MESH_OK);
  assert(isfinite(actual.lower) && isfinite(actual.upper));
  assert(actual.lower <= expected.lower && actual.upper >= expected.upper);
  mesh_value_release(value);
  return actual;
}

static void check_typed_probability(MeshDomain domain) {
  const uint64_t axis = 11, dim = 2, ranks[] = {1, 1};
  const uint32_t one = 1, two = 2, three = 3, five = 5, seven = 7;
  const MeshNumberInput rational_weights[] = {
      {.numerator = {1, 1, &one}, .denominator = {1, 1, &two}},
      {.numerator = {1, 1, &one}, .denominator = {1, 1, &three}},
  }, rational_observable[] = {
      {.numerator = {-1, 1, &two}, .denominator = {1, 1, &five}},
      {.numerator = {1, 1, &three}, .denominator = {1, 1, &seven}},
  };
  const MeshNumberInput interval_weights[] = {{.interval = {1, 2}}, {.interval = {2, 3}}},
                        interval_observable[] = {{.interval = {-2, -1}}, {.interval = {1, 3}}};
  const bool enclosed = domain == MESH_DOMAIN_INTERVAL;
  const MeshTtInput weights = {domain, &axis, &dim, ranks, 1, enclosed ? interval_weights : rational_weights, 2},
                    observed = {domain, &axis, &dim, ranks, 1, enclosed ? interval_observable : rational_observable, 2};
  MeshPolicy policy = mesh_policy_default();
  if (enclosed) policy.precision = MESH_PRECISION_ENCLOSED;
  MeshContext *ctx = NULL;
  assert(mesh_context_create(NULL, &ctx) == MESH_OK);
  MeshValue *w = NULL, *v = NULL, *unit = NULL, *value = NULL;
  assert(mesh_value_import(ctx, "function.tt@1", &weights, sizeof weights, &w) == MESH_OK);
  assert(mesh_value_import(ctx, "function.tt@1", &observed, sizeof observed, &v) == MESH_OK);
  const char *normalize_pin = "S18.tt.normalize.v1", *expectation_pin = "S18.tt.expectation.v1",
             *unit_pin = "S18.tt.expectation_unit_mass.v1";
  const MeshRequest normalize = {.operation_id = "distribution.normalize"},
                    expectation = {.operation_id = "distribution.expectation"},
                    unit_expectation = {.operation_id = "distribution.expectation_unit_mass"};
  const MeshValue *args[] = {w, v};
  assert(mesh_call_specialist(ctx, normalize_pin, &normalize, args, 1, &policy, &unit) == MESH_OK);
  assert(mesh_call_specialist(ctx, expectation_pin, &expectation, args, 2, &policy, &value) == MESH_OK);
  mesh_value_release(w);
  args[0] = unit;
  check_tensor_axis(unit, "domain", 0, axis, dim);

  MeshValue *weighted = NULL;
  assert(mesh_call_specialist(ctx, unit_pin, &unit_expectation, args, 2, &policy, &weighted) == MESH_OK);
  if (enclosed) {
    /* Across the positive weight box, the all-low and all-high observable
     * averages are monotone in each weight. The dyadic extreme values follow
     * at (2,2) with (-2,1), and at (1,3) with (-1,3), respectively. */
    const MeshInterval expected = {-0.5, 2}, mass[] = {{0.25, 0.5}, {0.5, 0.75}};
    check_probability_range(ctx, value, expected);
    check_probability_range(ctx, weighted, expected);
    MeshNumberInput boxes[2] = {0};
    for (uint64_t point = 0; point < 2; ++point)
      boxes[point].interval = check_probability_range(ctx, tensor_at(ctx, unit, &policy, &point, 1), mass[point]);
    MeshTtInput forged_schema = weights;
    forged_schema.coefficients = boxes;
    MeshValue *forged = NULL, *unchanged = unit;
    assert(mesh_value_import(ctx, "function.tt@1", &forged_schema, sizeof forged_schema, &forged) == MESH_OK);
    args[0] = forged;
    const MeshAccounting before = mesh_context_usage(ctx);
    assert(mesh_call_specialist(ctx, unit_pin, &unit_expectation, args, 2, &policy, &unchanged) == MESH_NO_ROUTE);
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(unchanged == unit && after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
    mesh_value_release(forged);
  } else {
    /* Weight 1/2 plus 1/3 gives mass 5/6, so E = (-1/5 + 1/7)/(5/6). */
    check_tensor_scalar(ctx, value, domain, -12, 175);
    check_tensor_scalar(ctx, weighted, domain, -12, 175);
    for (uint64_t point = 0; point < 2; ++point)
      check_tensor_scalar(ctx, tensor_at(ctx, unit, &policy, &point, 1), domain, 3 - (int64_t)point, 5);
  }
  unary_oracle(normalize_pin, domain, domain, "signed-observation-mass", 2);
  binary_oracle(expectation_pin, domain, domain, domain, "signed-observation-expectation", 1);
  binary_oracle(unit_pin, domain, domain, domain, "signed-observation-unit-mass", 1);
  mesh_value_release(unit);
  mesh_value_release(v);
  assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_fixed_tt_width(void) {
  const uint64_t id = 13, length = 2, ranks[] = {1, 1};
  const uint32_t one = 1;
  const MeshNumberInput values[] = {{.numerator = {1, 1, &one}}, {.numerator.sign = 0}};
  const MeshTtInput input = {MESH_DOMAIN_BOOL, &id, &length, ranks, 1, values, 2};
  const uint64_t coordinate = 0;
  const MeshAttr at = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {&coordinate, 1}};
  const MeshAttr select[] = {
      {.key = "axes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {&id, 1}},
      {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {&coordinate, 1}},
  };
  const MeshRequest requests[] = {
      {"function.evaluate", &at, 1}, {"function.sum", NULL, 0}, {"function.contract", NULL, 0},
      {"function.add", NULL, 0}, {"function.multiply", NULL, 0}, {"function.condition", select, 2},
  };
  const size_t arities[] = {1, 1, 2, 2, 2, 1};
  MeshConfig config = mesh_config_default();
  config.budget.max_coefficient_bits = 1;
  config.budget.max_rank = 1;
  MeshContext *ctx = NULL;
  MeshValue *v = NULL;
  assert(mesh_context_create(&config, &ctx) == MESH_OK);
  assert(mesh_value_import(ctx, "function.tt@1", &input, sizeof input, &v) == MESH_OK);
  const MeshValue *in[] = {v, v};
  const MeshRequest sum = {.operation_id = "function.sum"};
  for (size_t i = 0; i < sizeof requests / sizeof *requests; ++i) {
    MeshValue *out = NULL;
    const MeshApiStatus status = mesh_call_specialist(ctx, "S18", &requests[i], in, arities[i], NULL, &out);
    if (status != MESH_OK)
      fprintf(stderr, "%s at one Boolean bit and rank one: %s (%s)\n", requests[i].operation_id,
              mesh_status_string(status), mesh_context_diagnostic(ctx).message);
    assert(status == MESH_OK);
    if (i >= 3) {
      MeshValueInfo info;
      assert(mesh_value_describe(out, &info) == MESH_OK && info.rank_upper == 1 && info.coefficient_bits_upper == 1);
      const MeshValue *train[] = {out};
      MeshValue *scalar = NULL;
      assert(mesh_call_specialist(ctx, "S18", &sum, train, 1, NULL, &scalar) == MESH_OK);
      mesh_value_release(out);
      out = scalar;
    }
    check_tensor_scalar(ctx, out, MESH_DOMAIN_BOOL, 1, 1);
  }
  mesh_value_release(v);
  assert(mesh_context_destroy(ctx) == MESH_OK);
}

static const uint64_t operator_ends[] = {41, 7}, operator_middle[] = {9, 15};
static const uint64_t operator_short[] = {2, 1}, operator_wide[] = {2, 2};
static const uint64_t operator_ranks[] = {1, 2, 1};
static const int64_t operator_cores[][12] = {{1, 0, 2, -1, 0, 3, -1, 1, 1, 2, -2, 0},
                                             {1, 2, 0, -1, 2, 1, -1, 3, 1, -1, 2, 1}};

static MeshValue *operator_value(MeshContext *ctx, bool mpo, MeshDomain domain, size_t side, bool reorder) {
  const uint64_t reversed[] = {15, 9};
  const uint64_t *output = side ? (reorder ? reversed : operator_middle) : operator_ends;
  const uint64_t *input = side ? operator_ends : operator_middle;
  const uint64_t *rows = side ? operator_wide : operator_short;
  const uint64_t *columns = side ? operator_short : operator_wide;
  uint32_t magnitude[12];
  const uint32_t two = 2;
  MeshNumberInput entries[12] = {0};
  for (size_t i = 0; i < 12; ++i) {
    const size_t term = i / 6, cell = i % 6;
    const size_t mpo_cell = cell < 4 ? 2 * cell + term : 8 + 2 * term + (cell - 4);
    const int64_t value = operator_cores[side][mpo ? i : mpo_cell];
    magnitude[i] = (uint32_t)(value < 0 ? -value : value);
    if (domain == MESH_DOMAIN_INTERVAL) {
      const double endpoint = (double)value / 2;
      entries[i].interval = (MeshInterval){endpoint, endpoint};
    } else if (value) {
      entries[i].numerator = (MeshIntegerInput){value < 0 ? -1 : 1, 1, &magnitude[i]};
      if (domain == MESH_DOMAIN_Q) entries[i].denominator = (MeshIntegerInput){1, 1, &two};
    }
  }
  MeshValue *out = NULL;
  if (mpo) {
    const MeshMpoInput schema = {domain, output, input, rows, columns, operator_ranks, 2, entries, 12};
    assert(mesh_value_import(ctx, "linear.mpo@1", &schema, sizeof schema, &out) == MESH_OK);
  } else {
    const MeshKroneckerInput schema = {domain, output, input, rows, columns, 2, 2, entries, 12};
    assert(mesh_value_import(ctx, "linear.kronecker_sum@1", &schema, sizeof schema, &out) == MESH_OK);
  }
  return out;
}

static void dense_operator(size_t side, int64_t matrix[8]) {
  const size_t rows = side ? 4 : 2, cols = side ? 2 : 4;
  const size_t row_stride = side ? 2 : 1, col_stride = side ? 1 : 2;
  for (size_t row = 0; row < rows; ++row)
    for (size_t col = 0; col < cols; ++col) {
      const size_t first = 2 * (2 * (row / row_stride) + col / col_stride);
      const size_t second = (row % row_stride) * col_stride + col % col_stride;
      matrix[row * cols + col] = operator_cores[side][first] * operator_cores[side][8 + second] +
                                operator_cores[side][first + 1] * operator_cores[side][10 + second];
    }
}

static MeshValue *tensor_registration_call(MeshContext *ctx, const char *specialist, const MeshRequest *request,
                                            const MeshValue *const *in, size_t count, const MeshPolicy *policy) {
  MeshValue *out = NULL;
  const MeshApiStatus status = mesh_call_specialist(ctx, specialist, request, in, count, policy, &out);
  if (status != MESH_OK)
    fprintf(stderr, "%s %s: %s (%s)\n", specialist, request->operation_id, mesh_status_string(status),
            mesh_context_diagnostic(ctx).message);
  assert(status == MESH_OK);
  return out;
}

static void check_matrix_action(MeshContext *ctx, bool mpo, MeshDomain domain, const MeshPolicy *policy,
                                 const MeshValue *matrix, const int64_t *dense, int64_t denominator,
                                 const uint64_t *input, const uint64_t *input_dims,
                                 const uint64_t *output, const uint64_t *output_dims) {
  const uint32_t one = 1;
  const MeshNumberInput unit = domain == MESH_DOMAIN_INTERVAL ? (MeshNumberInput){.interval = {1, 1}}
        : (MeshNumberInput){.numerator = {1, 1, &one}};
  const uint64_t ranks[] = {1, 1, 1};
  const size_t rows = (size_t)(output_dims[0] * output_dims[1]);
  const size_t cols = (size_t)(input_dims[0] * input_dims[1]);
  const size_t cells = (size_t)(input_dims[0] + input_dims[1]);
  const MeshRequest apply = {.operation_id = "linear.apply"};
  for (uint64_t col = 0; col < cols; ++col) {
    MeshNumberInput factors[4] = {0};
    factors[col / input_dims[1]] = unit;
    factors[input_dims[0] + col % input_dims[1]] = unit;
    MeshValue *basis = NULL;
    if (mpo) {
      const MeshTtInput schema = {domain, input, input_dims, ranks, 2, factors, cells};
      assert(mesh_value_import(ctx, "function.tt@1", &schema, sizeof schema, &basis) == MESH_OK);
    } else {
      const MeshCpInput schema = {domain, input, input_dims, 2, 1, factors, cells};
      assert(mesh_value_import(ctx, "function.cp@1", &schema, sizeof schema, &basis) == MESH_OK);
    }
    const MeshValue *operands[] = {matrix, basis};
    MeshValue *result = tensor_registration_call(ctx, mpo ? "S19.mpo.apply.v1" : "S17.kronecker.apply.v1",
                                                &apply, operands, 2, policy);
    for (size_t k = 0; k < 2; ++k) check_tensor_axis(result, "domain", k, output[k], output_dims[k]);
    for (uint64_t row = 0; row < rows; ++row) {
      const uint64_t index[] = {row / output_dims[1], row % output_dims[1]};
      const MeshAttr at = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {index, 2}};
      const MeshRequest evaluate = {"function.evaluate", &at, 1};
      const MeshValue *arg[] = {result};
      MeshValue *entry = tensor_registration_call(ctx, mpo ? "S18" : "S15", &evaluate, arg, 1, policy);
      check_tensor_scalar(ctx, entry, domain, dense[row * cols + col], denominator);
    }
    mesh_value_release(result);
    mesh_value_release(basis);
  }
}

static void check_rectangular_transfer(MeshContext *ctx, bool mpo, MeshDomain domain, const MeshPolicy *policy,
                                       const MeshValue *operator, const int64_t dense[8], int64_t scale) {
  const uint32_t one = 1;
  const uint64_t ranks[] = {1, 1, 1};
  const MeshNumberInput unit = domain == MESH_DOMAIN_INTERVAL ?
      (MeshNumberInput){.interval = {1, 1}} : (MeshNumberInput){.numerator = {1, 1, &one}};
  const MeshNumberInput factors[] = {unit, unit, unit, unit};
  MeshValue *left = NULL, *right = NULL;
  if (mpo) {
    const MeshTtInput output = {domain, operator_ends, operator_short, ranks, 2, factors, 3};
    const MeshTtInput input = {domain, operator_middle, operator_wide, ranks, 2, factors, 4};
    assert(mesh_value_import(ctx, "function.tt@1", &output, sizeof output, &left) == MESH_OK);
    assert(mesh_value_import(ctx, "function.tt@1", &input, sizeof input, &right) == MESH_OK);
  } else {
    const MeshCpInput output = {domain, operator_ends, operator_short, 2, 1, factors, 3};
    const MeshCpInput input = {domain, operator_middle, operator_wide, 2, 1, factors, 4};
    assert(mesh_value_import(ctx, "function.cp@1", &output, sizeof output, &left) == MESH_OK);
    assert(mesh_value_import(ctx, "function.cp@1", &input, sizeof input, &right) == MESH_OK);
  }
  int64_t expected = 0;
  for (size_t i = 0; i < 8; ++i) expected += dense[i];
  const MeshRequest transfer = {.operation_id = "linear.contract_applied"};
  const MeshValue *operands[] = {left, operator, right};
  const char *pin = mpo ? "S19.mpo.contract_applied.v1" : "S17.kronecker.contract_applied.v1";
  check_tensor_scalar(ctx, tensor_registration_call(ctx, pin, &transfer, operands, 3, policy), domain, expected, scale);
  transfer_oracle(pin, domain, "rectangular-transfer", 1);
  mesh_value_release(right);
  mesh_value_release(left);
}

static void check_rectangular_operator(bool mpo, MeshDomain domain) {
  MeshConfig config = mesh_config_default();
  config.budget.work_units = SIZE_MAX;
  MeshContext *ctx = NULL, *foreign = NULL;
  assert(mesh_context_create(&config, &ctx) == MESH_OK);
  assert(mesh_context_create(&config, &foreign) == MESH_OK);
  MeshValue *left = operator_value(ctx, mpo, domain, 0, false);
  MeshValue *right = operator_value(ctx, mpo, domain, 1, false);
  MeshValue *wrong = operator_value(ctx, mpo, domain, 1, true);
  MeshValue *other = operator_value(foreign, mpo, domain, 1, false);
  MeshPolicy policy = mesh_policy_default();
  if (domain == MESH_DOMAIN_INTERVAL) policy.precision = MESH_PRECISION_ENCLOSED;
  const char *compose_pin = mpo ? "S19.mpo.compose.v1" : "S17.kronecker.compose.v1";
  const char *transpose_pin = mpo ? "S19.mpo.transpose.v1" : "S17.kronecker.transpose.v1";
  const char *trace_pin = mpo ? "S19.mpo.trace.v1" : "S17.kronecker.trace.v1";
  const MeshRequest compose = {.operation_id = "linear.compose"};
  const MeshRequest transpose = {.operation_id = "linear.transpose"};
  const MeshRequest trace = {.operation_id = "linear.trace"};
  const MeshValue *left_arg[] = {left};
  const MeshValue *right_arg[] = {right};
  const MeshValue *pair[] = {left, right}, *bad_axis[] = {left, wrong}, *bad_owner[] = {left, other};
  MeshValue *unchanged = left;
  assert(mesh_call_specialist(ctx, compose_pin, &compose, bad_axis, 2, &policy, &unchanged) == MESH_INVALID);
  assert(unchanged == left);
  assert(mesh_call_specialist(ctx, compose_pin, &compose, bad_owner, 2, &policy, &unchanged) == MESH_INVALID);
  assert(unchanged == left);
  assert(mesh_call_specialist(ctx, trace_pin, &trace, left_arg, 1, &policy, &unchanged) == MESH_INVALID);
  assert(unchanged == left);
  assert(mesh_call_specialist(ctx, trace_pin, &trace, right_arg, 1, &policy, &unchanged) == MESH_INVALID);
  assert(unchanged == left);
  mesh_value_release(other);
  mesh_value_release(wrong);
  assert(mesh_context_destroy(foreign) == MESH_OK);

  int64_t a[8], b[8], reversed[8], product[4] = {0};
  dense_operator(0, a);
  dense_operator(1, b);
  for (size_t row = 0; row < 2; ++row)
    for (size_t col = 0; col < 4; ++col)
      reversed[col * 2 + row] = a[row * 4 + col];
  for (size_t row = 0; row < 2; ++row)
    for (size_t col = 0; col < 2; ++col)
      for (size_t k = 0; k < 4; ++k)
        product[row * 2 + col] += a[row * 4 + k] * b[k * 2 + col];
  MeshValue *transposed = tensor_registration_call(ctx, transpose_pin, &transpose, left_arg, 1, &policy);
  MeshValue *composed = tensor_registration_call(ctx, compose_pin, &compose, pair, 2, &policy);
  MeshValueInfo info, payload;
  assert(mesh_value_describe(composed, &info) == MESH_OK && info.rank_upper == 4);
  assert(mesh_value_describe(left, &payload) == MESH_OK);
  const int64_t zeros[20] = {0};
  const uint64_t product_ranks[] = {1, 4, 1};
  MeshValue *reference = NULL;
  if (mpo) {
    const MeshMpoI64Input storage = {operator_ends, operator_ends, operator_short, operator_short, product_ranks, 2, zeros, 20};
    assert(mesh_value_import(ctx, "linear.mpo@1", &storage, sizeof storage, &reference) == MESH_OK);
  } else {
    const MeshKroneckerI64Input storage = {operator_ends, operator_ends, operator_short, operator_short, 2, 4, zeros, 20};
    assert(mesh_value_import(ctx, "linear.kronecker_sum@1", &storage, sizeof storage, &reference) == MESH_OK);
  }
  assert(mesh_value_describe(reference, &payload) == MESH_OK && info.stored_bytes == payload.stored_bytes);
  mesh_value_release(reference);
  const int64_t local_scale = domain == MESH_DOMAIN_Z ? 1 : 4;
  check_matrix_action(ctx, mpo, domain, &policy, left, a, local_scale,
                      operator_middle, operator_wide, operator_ends, operator_short);
  check_matrix_action(ctx, mpo, domain, &policy, right, b, local_scale,
                      operator_ends, operator_short, operator_middle, operator_wide);
  check_matrix_action(ctx, mpo, domain, &policy, transposed, reversed, local_scale,
                      operator_ends, operator_short, operator_middle, operator_wide);
  check_matrix_action(ctx, mpo, domain, &policy, composed, product, local_scale * local_scale,
                      operator_ends, operator_short, operator_ends, operator_short);
  binary_oracle(mpo ? "S19.mpo.apply.v1" : "S17.kronecker.apply.v1", domain, domain, domain, "rectangular-basis-action", 16);
  binary_oracle(compose_pin, domain, domain, domain, "rectangular-composition", 4);
  unary_oracle(transpose_pin, domain, domain, "rectangular-transpose", 8);
  const MeshValue *square[] = {composed};
  MeshValue *diagonal = tensor_registration_call(ctx, trace_pin, &trace, square, 1, &policy);
  check_tensor_scalar(ctx, diagonal, domain, product[0] + product[3], local_scale * local_scale);
  unary_oracle(trace_pin, domain, domain, "composed-diagonal", 1);
  check_rectangular_transfer(ctx, mpo, domain, &policy, left, a, local_scale);
  mesh_value_release(composed);
  mesh_value_release(transposed);
  mesh_value_release(right);
  mesh_value_release(left);
  assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_small_q_mpo_composition(void) {
  MeshContext *ctx = NULL;
  assert(mesh_context_create(NULL, &ctx) == MESH_OK);
  MeshValue *a = operator_value(ctx, true, MESH_DOMAIN_Q, 0, false);
  MeshValue *b = operator_value(ctx, true, MESH_DOMAIN_Q, 1, false);
  const MeshValue *in[] = {a, b};
  const MeshRequest compose = {.operation_id = "linear.compose"};
  MeshValue *out = tensor_registration_call(ctx, "S19", &compose, in, 2, NULL);
  mesh_value_release(out);
  mesh_value_release(b);
  mesh_value_release(a);
  assert(mesh_context_destroy(ctx) == MESH_OK);
}

enum { GROW_AXES = 3, GROW_INPUT = 4, GROW_SHARED = 6, GROW_OUTPUT = 4, GROW_CORNERS = 16 };
static const uint64_t grow_ids[][GROW_AXES] = {{41, 8, 19}, {22, 97, 3}, {56, 5, 37}};
static const uint64_t grow_dims[][GROW_AXES] = {{2, 1, 2}, {2, 3, 1}, {1, 2, 2}};
static const size_t grow_terms[] = {2, 3}, grow_counts[] = {20, 27};
static const int64_t grow_blocks[][27] = {
    {1, -2,  2, 1, 0, -1, 1, 3,  1, 2,
     2, 1,  -1, 2, 1, 1, -2, 1,  2, -1},
    {2, 1, -1, 3,  1, -2, 1,  1, 2,
     1, 0, 2, 1,  -1, 2, 2,  -2, 1,
     1, -1, 1, 2,  3, 1, -2,  2, -1},
};
static const int64_t grow_vector[] = {1, 2, 1, -2, 1, 2, -1, 2, 1, 3};

typedef struct { int64_t low, high; } GrowthRange;
typedef struct {
  GrowthRange matrix[GROW_OUTPUT * GROW_INPUT], mid[GROW_SHARED], action[GROW_OUTPUT];
} GrowthOracle;

static void growth_coordinates(size_t position, const uint64_t *dims, uint64_t *coords) {
  for (size_t i = GROW_AXES; i > 0; --i) {
    coords[i - 1] = position % dims[i - 1];
    position /= dims[i - 1];
  }
}

static void growth_dense_operator(const int64_t *blocks, size_t terms, const uint64_t *out_dims,
                                  const uint64_t *in_dims, size_t rows, size_t cols, int64_t *dense) {
  size_t term_width = 0;
  for (size_t k = 0; k < GROW_AXES; ++k) term_width += (size_t)(out_dims[k] * in_dims[k]);
  for (size_t i = 0; i < rows; ++i) {
    uint64_t x[GROW_AXES];
    growth_coordinates(i, out_dims, x);
    for (size_t j = 0; j < cols; ++j) {
      uint64_t y[GROW_AXES];
      growth_coordinates(j, in_dims, y);
      int64_t entry = 0;
      for (size_t r = 0; r < terms; ++r) {
        size_t off = r * term_width;
        int64_t term = 1;
        for (size_t k = 0; k < GROW_AXES; ++k) {
          term *= blocks[off + x[k] * in_dims[k] + y[k]];
          off += (size_t)(out_dims[k] * in_dims[k]);
        }
        entry += term;
      }
      dense[i * cols + j] = entry;
    }
  }
}

static void growth_range(GrowthRange *bounds, int64_t value, size_t corner) {
  if (!corner || value < bounds->low) bounds->low = value;
  if (!corner || value > bounds->high) bounds->high = value;
}

/* Evaluate the two operators and the input at every independent uncertainty
 * corner, then use ordinary dense matrix arithmetic on those realized values. */
static GrowthOracle growth_oracle(MeshDomain domain) {
  GrowthOracle oracle;
  const size_t corners = domain == MESH_DOMAIN_INTERVAL ? GROW_CORNERS : 1;
  for (size_t corner = 0; corner < corners; ++corner) {
    int64_t a_blocks[27], b_blocks[27], factors[10];
    memcpy(a_blocks, grow_blocks[0], sizeof a_blocks);
    memcpy(b_blocks, grow_blocks[1], sizeof b_blocks);
    memcpy(factors, grow_vector, sizeof factors);
    a_blocks[6] += (int64_t)(corner & 1);
    b_blocks[0] += (int64_t)((corner >> 1) & 1);
    b_blocks[23] += (int64_t)((corner >> 2) & 1);
    factors[3] += (int64_t)((corner >> 3) & 1);
    int64_t a[GROW_OUTPUT * GROW_SHARED], b[GROW_SHARED * GROW_INPUT], vec[GROW_INPUT];
    growth_dense_operator(a_blocks, 2, grow_dims[2], grow_dims[1], GROW_OUTPUT, GROW_SHARED, a);
    growth_dense_operator(b_blocks, 3, grow_dims[1], grow_dims[0], GROW_SHARED, GROW_INPUT, b);
    for (size_t col = 0; col < GROW_INPUT; ++col) {
      const size_t x = col / 2, z = col % 2;
      vec[col] = factors[x] * factors[2] * factors[3 + z] + factors[5 + x] * factors[7] * factors[8 + z];
    }
    int64_t mid[GROW_SHARED] = {0};
    for (size_t i = 0; i < GROW_SHARED; ++i) {
      for (size_t j = 0; j < GROW_INPUT; ++j) mid[i] += b[i * GROW_INPUT + j] * vec[j];
      growth_range(&oracle.mid[i], mid[i], corner);
    }
    for (size_t i = 0; i < GROW_OUTPUT; ++i) {
      int64_t action = 0;
      for (size_t j = 0; j < GROW_INPUT; ++j) {
        int64_t entry = 0;
        for (size_t k = 0; k < GROW_SHARED; ++k) entry += a[i * GROW_SHARED + k] * b[k * GROW_INPUT + j];
        growth_range(&oracle.matrix[i * GROW_INPUT + j], entry, corner);
        action += entry * vec[j];
      }
      growth_range(&oracle.action[i], action, corner);
    }
  }
  return oracle;
}

static MeshValue *growth_operator(MeshContext *ctx, MeshDomain domain, size_t side, const uint64_t *output_ids) {
  const size_t before = 1 - side, after = 2 - side;
  MeshValue *out = NULL;
  if (domain == MESH_DOMAIN_Z) {
    const MeshKroneckerI64Input input = {output_ids, grow_ids[before], grow_dims[after], grow_dims[before],
                                        GROW_AXES, grow_terms[side], grow_blocks[side], grow_counts[side]};
    assert(mesh_value_import(ctx, "linear.kronecker_sum@1", &input, sizeof input, &out) == MESH_OK);
  } else {
    MeshNumberInput entries[27] = {0};
    for (size_t i = 0; i < grow_counts[side]; ++i) {
      const double lower = (double)grow_blocks[side][i] / 2;
      const bool uncertain = side ? i == 0 || i == 23 : i == 6;
      entries[i].interval = (MeshInterval){lower, lower + (uncertain ? 0.5 : 0)};
    }
    const MeshKroneckerInput input = {domain, output_ids, grow_ids[before], grow_dims[after], grow_dims[before],
                                     GROW_AXES, grow_terms[side], entries, grow_counts[side]};
    assert(mesh_value_import(ctx, "linear.kronecker_sum@1", &input, sizeof input, &out) == MESH_OK);
  }
  return out;
}

static MeshValue *growth_cp(MeshContext *ctx, MeshDomain domain, size_t column) {
  const bool basis = column < GROW_INPUT;
  const size_t rank = basis ? 1 : 2, count = 5 * rank;
  int64_t unit[] = {0, 0, 1, 0, 0};
  if (basis) {
    unit[column / 2] = 1;
    unit[3 + column % 2] = 1;
  }
  const int64_t *values = basis ? unit : grow_vector;
  MeshValue *out = NULL;
  if (domain == MESH_DOMAIN_Z) {
    const MeshCpI64Input input = {grow_ids[0], grow_dims[0], GROW_AXES, rank, values, count};
    assert(mesh_value_import(ctx, "function.cp@1", &input, sizeof input, &out) == MESH_OK);
  } else {
    MeshNumberInput entries[10] = {0};
    for (size_t i = 0; i < count; ++i) {
      const double lower = (double)values[i] / (basis ? 1 : 2);
      entries[i].interval = (MeshInterval){lower, lower + (!basis && i == 3 ? 0.5 : 0)};
    }
    const MeshCpInput input = {domain, grow_ids[0], grow_dims[0], GROW_AXES, rank, entries, count};
    assert(mesh_value_import(ctx, "function.cp@1", &input, sizeof input, &out) == MESH_OK);
  }
  return out;
}

static MeshValue *growth_convert(MeshContext *ctx, const MeshValue *source, const MeshPolicy *policy, bool mpo) {
  const MeshRequest request = {.operation_id = mpo ? "convert.mpo" : "convert.tt"};
  const MeshValue *args[] = {source};
  return tensor_registration_call(ctx, mpo ? "B06.kronecker_to_mpo.v1" : "B05.cp_to_tt.v1", &request, args, 1, policy);
}

static MeshValue *growth_binary(MeshContext *ctx, const MeshValue *a, const MeshValue *b, const MeshPolicy *policy,
                               bool mpo, bool compose) {
  const MeshRequest request = {.operation_id = compose ? "linear.compose" : "linear.apply"};
  const MeshValue *args[] = {a, b};
  return tensor_registration_call(ctx, mpo ? "S19" : "S17", &request, args, 2, policy);
}

static void check_growth_values(MeshContext *ctx, const MeshValue *value, const MeshPolicy *policy, MeshDomain domain,
                                size_t space, size_t rank, const GrowthRange *expected, size_t rows, size_t stride,
                                size_t divisor) {
  MeshValueInfo info;
  assert(mesh_value_describe(value, &info) == MESH_OK && info.rank_upper == rank && info.domain == domain);
  for (size_t i = 0; i < GROW_AXES; ++i) check_tensor_axis(value, "domain", i, grow_ids[space][i], grow_dims[space][i]);
  for (size_t row = 0; row < rows; ++row) {
    uint64_t coordinate[GROW_AXES];
    growth_coordinates(row, grow_dims[space], coordinate);
    MeshValue *scalar = tensor_at(ctx, value, policy, coordinate, GROW_AXES);
    const GrowthRange match = expected[row * stride];
    if (domain == MESH_DOMAIN_INTERVAL) {
      MeshInterval enclosed;
      assert(mesh_value_get_interval(ctx, scalar, &enclosed) == MESH_OK);
      assert(isfinite(enclosed.lower) && isfinite(enclosed.upper));
      assert(enclosed.lower <= (double)match.low / divisor && (double)match.high / divisor <= enclosed.upper);
      mesh_value_release(scalar);
    } else {
      assert(match.low == match.high);
      check_tensor_scalar(ctx, scalar, domain, match.low, 1);
    }
  }
}

static void check_growth_operator(MeshContext *ctx, const MeshValue *operator, bool mpo, bool bridged) {
  for (size_t i = 0; i < GROW_AXES; ++i) {
    check_tensor_axis(operator, "input", i, grow_ids[0][i], grow_dims[0][i]);
    check_tensor_axis(operator, "output", i, grow_ids[2][i], grow_dims[2][i]);
  }
  MeshValue *layout = NULL;
  const uint64_t bonds[] = {1, 6, 6, 1};
  const int64_t zeros[108] = {0};
  if (mpo) {
    const MeshMpoI64Input input = {grow_ids[2], grow_ids[0], grow_dims[2], grow_dims[0], bonds, GROW_AXES, zeros, 108};
    assert(mesh_value_import(ctx, "linear.mpo@1", &input, sizeof input, &layout) == MESH_OK);
  } else {
    const MeshKroneckerI64Input input = {grow_ids[2], grow_ids[0], grow_dims[2], grow_dims[0], GROW_AXES, 6, zeros, 48};
    assert(mesh_value_import(ctx, "linear.kronecker_sum@1", &input, sizeof input, &layout) == MESH_OK);
  }
  MeshValueInfo info, expected;
  assert(mesh_value_describe(layout, &expected) == MESH_OK);
  assert(mesh_value_describe(operator, &info) == MESH_OK && info.rank_upper == 6);
  if (bridged) {
    /* The B06 admission layout can retain unused cells between the
     * exact 108-core-cell shape and its 228-cell conservative envelope. */
    assert(info.stored_bytes >= expected.stored_bytes && info.stored_bytes * 108 <= expected.stored_bytes * 228);
  } else {
    assert(info.stored_bytes == expected.stored_bytes);
  }
  mesh_value_release(layout);
}

typedef enum { GROW_KRON, GROW_CONVERT_PRODUCT, GROW_PRODUCT_CONVERTED, GROW_SEQUENTIAL } GrowthRoute;

static void check_growth_route(MeshDomain domain, GrowthRoute route, const GrowthOracle *oracle) {
  MeshContext *ctx = NULL;
  assert(mesh_context_create(NULL, &ctx) == MESH_OK);
  MeshPolicy policy = mesh_policy_default();
  if (domain == MESH_DOMAIN_INTERVAL) policy.precision = MESH_PRECISION_ENCLOSED;
  const bool mpo = route != GROW_KRON;
  MeshValue *a = growth_operator(ctx, domain, 0, grow_ids[2]), *b = growth_operator(ctx, domain, 1, grow_ids[1]);
  MeshValue *product = NULL;
  if (route == GROW_PRODUCT_CONVERTED || route == GROW_SEQUENTIAL) {
    MeshValue *ma = growth_convert(ctx, a, &policy, true), *mb = growth_convert(ctx, b, &policy, true);
    mesh_value_release(a);
    mesh_value_release(b);
    a = ma;
    b = mb;
  }
  if (route != GROW_SEQUENTIAL) {
    product = growth_binary(ctx, a, b, &policy, route == GROW_PRODUCT_CONVERTED, true);
    if (route == GROW_CONVERT_PRODUCT) {
      MeshValue *converted = growth_convert(ctx, product, &policy, true);
      mesh_value_release(product);
      product = converted;
    }
    check_growth_operator(ctx, product, mpo, route == GROW_CONVERT_PRODUCT);
    for (size_t col = 0; col < GROW_INPUT; ++col) {
      MeshValue *basis = growth_cp(ctx, domain, col);
      MeshValue *input = mpo ? growth_convert(ctx, basis, &policy, false) : basis;
      MeshValue *action = growth_binary(ctx, product, input, &policy, mpo, false);
      check_growth_values(ctx, action, &policy, domain, 2, 6, oracle->matrix + col, GROW_OUTPUT, GROW_INPUT, 64);
      mesh_value_release(action);
      if (mpo) mesh_value_release(input);
      mesh_value_release(basis);
    }
    if (route == GROW_CONVERT_PRODUCT)
      unary_oracle("B06.kronecker_to_mpo.v1", domain, domain, "mixed-arity-bridge-matrix", GROW_INPUT * GROW_OUTPUT);
  }
  MeshValue *cp = growth_cp(ctx, domain, GROW_INPUT);
  MeshValue *input = mpo ? growth_convert(ctx, cp, &policy, false) : cp;
  MeshValue *action;
  if (route == GROW_SEQUENTIAL) {
    MeshValue *intermediate = growth_binary(ctx, b, input, &policy, true, false);
    check_growth_values(ctx, intermediate, &policy, domain, 1, 6, oracle->mid, GROW_SHARED, 1, 64);
    action = growth_binary(ctx, a, intermediate, &policy, true, false);
    mesh_value_release(intermediate);
  } else {
    action = growth_binary(ctx, product, input, &policy, mpo, false);
  }
  check_growth_values(ctx, action, &policy, domain, 2, 12, oracle->action, GROW_OUTPUT, 1, 512);
  mesh_value_release(action);
  if (mpo) mesh_value_release(input);
  mesh_value_release(cp);
  mesh_value_release(product);
  mesh_value_release(b);
  mesh_value_release(a);
  assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_growth_caps(MeshDomain domain, const GrowthOracle *oracle) {
  const MeshRequest compose = {.operation_id = "linear.compose"};
  const MeshRequest apply = {.operation_id = "linear.apply"};
  MeshPolicy policy = mesh_policy_default();
  if (domain == MESH_DOMAIN_INTERVAL) policy.precision = MESH_PRECISION_ENCLOSED;
  const size_t caps[] = {5, 6, 11, 12};
  for (size_t i = 0; i < sizeof caps / sizeof *caps; ++i) {
    MeshConfig config = mesh_config_default();
    config.budget.max_rank = caps[i];
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *a = growth_operator(ctx, domain, 0, grow_ids[2]), *b = growth_operator(ctx, domain, 1, grow_ids[1]);
    MeshValue *ma = growth_convert(ctx, a, &policy, true), *mb = growth_convert(ctx, b, &policy, true);
    const MeshValue *operands[] = {ma, mb};
    MeshValue *product = ma;
    const MeshAccounting before = mesh_context_usage(ctx);
    const MeshApiStatus status = mesh_call_specialist(ctx, "S19.mpo.compose.v1", &compose, operands, 2, &policy, &product);
    if (caps[i] == 5) {
      assert(status == MESH_BUDGET && product == ma);
      assert(mesh_context_usage(ctx).live_bytes == before.live_bytes && mesh_context_usage(ctx).emitted_bytes == before.emitted_bytes);
    } else {
      assert(status == MESH_OK);
      check_growth_operator(ctx, product, true, false);
      if (caps[i] == 6) {
        const uint64_t reordered[] = {grow_ids[1][1], grow_ids[1][0], grow_ids[1][2]};
        MeshValue *wrong = growth_operator(ctx, domain, 1, reordered);
        MeshValue *converted = growth_convert(ctx, wrong, &policy, true);
        const MeshValue *mismatch[] = {ma, converted};
        MeshValue *unchanged = product;
        const MeshAccounting live = mesh_context_usage(ctx);
        assert(mesh_call_specialist(ctx, "S19.mpo.compose.v1", &compose, mismatch, 2, &policy, &unchanged) == MESH_INVALID);
        assert(unchanged == product);
        assert(mesh_context_usage(ctx).live_bytes == live.live_bytes && mesh_context_usage(ctx).emitted_bytes == live.emitted_bytes);
        mesh_value_release(converted);
        mesh_value_release(wrong);
        MeshValue *basis = growth_cp(ctx, domain, 0);
        MeshValue *tt = growth_convert(ctx, basis, &policy, false);
        MeshValue *action = growth_binary(ctx, product, tt, &policy, true, false);
        check_growth_values(ctx, action, &policy, domain, 2, 6, oracle->matrix, GROW_OUTPUT, GROW_INPUT, 64);
        mesh_value_release(action);
        mesh_value_release(tt);
        mesh_value_release(basis);
      } else {
        MeshValue *cp = growth_cp(ctx, domain, GROW_INPUT);
        MeshValue *tt = growth_convert(ctx, cp, &policy, false);
        const MeshValue *args[] = {product, tt};
        const MeshAccounting composed = mesh_context_usage(ctx);
        MeshValue *action = tt;
        const MeshApiStatus applied = mesh_call(ctx, &apply, args, 2, &policy, &action);
        if (caps[i] == 11) {
          assert(applied == MESH_BUDGET && action == tt);
          assert(mesh_context_usage(ctx).live_bytes == composed.live_bytes &&
                 mesh_context_usage(ctx).emitted_bytes == composed.emitted_bytes);
        } else {
          assert(applied == MESH_OK);
          const uint64_t rank[] = {1, 12, 12, 1};
          const int64_t zeros[324] = {0};
          const MeshTtI64Input size_oracle = {grow_ids[2], grow_dims[2], rank, GROW_AXES, zeros, 324};
          MeshValue *layout = NULL;
          assert(mesh_value_import(ctx, "function.tt@1", &size_oracle, sizeof size_oracle, &layout) == MESH_OK);
          MeshValueInfo result, expected;
          assert(mesh_value_describe(layout, &expected) == MESH_OK && mesh_value_describe(action, &result) == MESH_OK);
          assert(result.stored_bytes == expected.stored_bytes);
          check_growth_values(ctx, action, &policy, domain, 2, 12, oracle->action, GROW_OUTPUT, 1, 512);
          mesh_value_release(layout);
          mesh_value_release(action);
        }
        mesh_value_release(tt);
        mesh_value_release(cp);
      }
      mesh_value_release(product);
    }
    mesh_value_release(mb);
    mesh_value_release(ma);
    mesh_value_release(b);
    mesh_value_release(a);
    assert(mesh_context_destroy(ctx) == MESH_OK);
  }
}

static void check_mixed_arity_operator_growth(void) {
  const MeshDomain domains[] = {MESH_DOMAIN_Z, MESH_DOMAIN_INTERVAL};
  for (size_t d = 0; d < sizeof domains / sizeof *domains; ++d) {
    const GrowthOracle oracle = growth_oracle(domains[d]);
    if (domains[d] == MESH_DOMAIN_INTERVAL) assert(oracle.action[0].low < oracle.action[0].high);
    check_growth_route(domains[d], GROW_KRON, &oracle);
    check_growth_route(domains[d], GROW_CONVERT_PRODUCT, &oracle);
    check_growth_route(domains[d], GROW_PRODUCT_CONVERTED, &oracle);
    check_growth_route(domains[d], GROW_SEQUENTIAL, &oracle);
    check_growth_caps(domains[d], &oracle);
  }
}

static int64_t semiring_sum(MeshDomain domain, int64_t a, int64_t b) {
  return domain == MESH_DOMAIN_BOOL ? (a != 0 || b != 0) : a + b;
}

static void check_typed_tt(MeshDomain domain) {
  const uint64_t ids[] = {19, 3}, arities[] = {2, 3}, ranks[] = {1, 2, 1};
  const int64_t coefficients[][10] = {{1, -2, 0, 3, 1, 0, -1, 2, 1, 3}, {2, 1, -1, 0, 0, 1, 2, -1, 0, 1}};
  const uint32_t two = 2;
  MeshConfig config = mesh_config_default();
  config.budget.work_units = SIZE_MAX;
  MeshContext *ctx = NULL;
  MeshValue *trains[2] = {NULL, NULL};
  assert(mesh_context_create(&config, &ctx) == MESH_OK);
  const int64_t scale = domain == MESH_DOMAIN_INTERVAL || domain == MESH_DOMAIN_Q ? 4 : 1;
  int64_t dense[2][6] = {0};
  for (size_t side = 0; side < 2; ++side) {
    int64_t local[10];
    uint32_t magnitude[10];
    MeshNumberInput core[10] = {0};
    for (size_t i = 0; i < 10; ++i) {
      const int64_t z = coefficients[side][i];
      magnitude[i] = (uint32_t)(z < 0 ? -z : z);
      if (domain == MESH_DOMAIN_BOOL) magnitude[i] = magnitude[i] != 0;
      local[i] = domain == MESH_DOMAIN_BOOL || domain == MESH_DOMAIN_NAT ? (int64_t)magnitude[i] : z;
      if (domain == MESH_DOMAIN_INTERVAL) {
        const double endpoint = (double)z / 2;
        core[i].interval = (MeshInterval){endpoint, endpoint};
      } else if (local[i]) {
        core[i].numerator = (MeshIntegerInput){local[i] < 0 ? -1 : 1, 1, &magnitude[i]};
        if (domain == MESH_DOMAIN_Q) core[i].denominator = (MeshIntegerInput){1, 1, &two};
      }
    }
    const MeshTtInput schema = {domain, ids, arities, ranks, 2, core, 10};
    assert(mesh_value_import(ctx, "function.tt@1", &schema, sizeof schema, &trains[side]) == MESH_OK);
    for (size_t i = 0; i < 2; ++i)
      for (size_t j = 0; j < 3; ++j)
        for (size_t bond = 0; bond < 2; ++bond)
          dense[side][3 * i + j] = semiring_sum(domain, dense[side][3 * i + j], local[2 * i + bond] * local[4 + 3 * bond + j]);
  }
  MeshPolicy policy = mesh_policy_default();
  if (domain == MESH_DOMAIN_INTERVAL) policy.precision = MESH_PRECISION_ENCLOSED;
  const MeshValue *in[] = {trains[0], trains[1]};
  const char *sum_pin = "S18.tt.sum.v1", *contract_pin = "S18.tt.contract.v1",
             *add_pin = "S18.tt.add.v1", *multiply_pin = "S18.tt.multiply.v1",
             *evaluate_pin = "S18.tt.evaluate.v1", *condition_pin = "S18.tt.condition.v1",
             *slice_sum_pin = "S18.tt.sum_conditioned.v1";
  const MeshRequest sum = {.operation_id = "function.sum"};
  const MeshRequest contract = {.operation_id = "function.contract"};
  int64_t total = 0, inner = 0;
  for (size_t i = 0; i < 6; ++i) {
    total = semiring_sum(domain, total, dense[0][i]);
    inner = semiring_sum(domain, inner, dense[0][i] * dense[1][i]);
  }
  check_tensor_scalar(ctx, tensor_registration_call(ctx, sum_pin, &sum, in, 1, &policy), domain, total, scale);
  unary_oracle(sum_pin, domain, domain, "mixed-arity-train-sum", 1);
  check_tensor_scalar(ctx, tensor_registration_call(ctx, contract_pin, &contract, in, 2, &policy), domain, inner, scale * scale);
  binary_oracle(contract_pin, domain, domain, domain, "mixed-arity-train-contract", 1);
  const MeshRequest add = {.operation_id = "function.add"};
  const MeshRequest multiply = {.operation_id = "function.multiply"};
  MeshValue *added = tensor_registration_call(ctx, add_pin, &add, in, 2, &policy);
  MeshValue *multiplied = tensor_registration_call(ctx, multiply_pin, &multiply, in, 2, &policy);
  const MeshValue *fields[] = {trains[0], trains[1], added, multiplied};
  for (uint64_t i = 0; i < 6; ++i) {
    const uint64_t point[] = {i / 3, i % 3};
    const MeshAttr at = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {point, 2}};
    const MeshRequest evaluate = {"function.evaluate", &at, 1};
    const int64_t expected[] = {dense[0][i], dense[1][i], semiring_sum(domain, dense[0][i], dense[1][i]),
                                dense[0][i] * dense[1][i]};
    for (size_t k = 0; k < 4; ++k)
      check_tensor_scalar(ctx, tensor_registration_call(ctx, evaluate_pin, &evaluate, &fields[k], 1, &policy),
                          domain, expected[k], k == 3 ? scale * scale : scale);
  }
  unary_oracle(evaluate_pin, domain, domain, "mixed-arity-train-full-grid", 24);
  binary_oracle(add_pin, domain, domain, domain, "mixed-arity-train-add", 6);
  binary_oracle(multiply_pin, domain, domain, domain, "mixed-arity-train-product", 6);
  const uint64_t fixed = 1;
  const MeshAttr slice[] = {
      {.key = "axes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {ids, 1}},
      {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {&fixed, 1}},
  };
  const MeshRequest condition = {"function.condition", slice, 2};
  MeshValue *restricted = tensor_registration_call(ctx, condition_pin, &condition, in, 1, &policy);
  check_tensor_axis(restricted, "domain", 0, ids[1], arities[1]);
  const MeshValue *line[] = {restricted};
  int64_t slice_total = 0;
  for (uint64_t i = 0; i < 3; ++i) {
    const MeshAttr at = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {&i, 1}};
    const MeshRequest evaluate = {"function.evaluate", &at, 1};
    check_tensor_scalar(ctx, tensor_registration_call(ctx, evaluate_pin, &evaluate, line, 1, &policy), domain, dense[0][3 + i], scale);
    slice_total = semiring_sum(domain, slice_total, dense[0][3 + i]);
  }
  unary_oracle(condition_pin, domain, domain, "mixed-arity-train-slice", 3);
  const MeshRequest slice_sum = {"function.sum_conditioned", slice, 2};
  check_tensor_scalar(ctx, tensor_registration_call(ctx, slice_sum_pin, &slice_sum, in, 1, &policy),
                      domain, slice_total, scale);
  unary_oracle(slice_sum_pin, domain, domain, "mixed-arity-train-slice-sum", 1);
  mesh_value_release(restricted);
  mesh_value_release(multiplied);
  mesh_value_release(added);
  mesh_value_release(trains[1]);
  mesh_value_release(trains[0]);
  assert(mesh_context_destroy(ctx) == MESH_OK);
}

static MeshApiStatus operator_cap_case(bool mpo, const MeshConfig *config,
                                       MeshAccounting *imports, MeshAccounting *after)
{
  MeshContext *ctx = NULL;
  assert(mesh_context_create(config, &ctx) == MESH_OK);
  MeshValue *a = operator_value(ctx, mpo, MESH_DOMAIN_Q, 0, false);
  MeshValue *b = operator_value(ctx, mpo, MESH_DOMAIN_Q, 1, false);
  const MeshAccounting before = mesh_context_usage(ctx);
  if (imports) *imports = before;
  const MeshValue *in[] = {a, b};
  const MeshRequest compose = {.operation_id = "linear.compose"};
  MeshValue *out = a;
  const MeshApiStatus status = mesh_call_specialist(ctx, mpo ? "S19" : "S17", &compose, in, 2, NULL, &out);
  if (after) *after = mesh_context_usage(ctx);
  if (status == MESH_OK) mesh_value_release(out);
  else {
    assert(status == MESH_BUDGET && out == a);
    const MeshAccounting cleanup = mesh_context_usage(ctx);
    assert(cleanup.live_bytes == before.live_bytes && cleanup.emitted_bytes == before.emitted_bytes);
  }
  mesh_value_release(b);
  mesh_value_release(a);
  assert(mesh_context_destroy(ctx) == MESH_OK);
  return status;
}

static void check_rectangular_operator_caps(void)
{
  for (size_t kind = 0; kind < 2; ++kind) {
    MeshConfig config = mesh_config_default();
    MeshAccounting before, after;
    assert(operator_cap_case(kind != 0, &config, &before, &after) == MESH_OK);
    config.budget.work_units = after.charged_work;
    assert(operator_cap_case(kind != 0, &config, NULL, NULL) == MESH_OK);
    --config.budget.work_units;
    assert(operator_cap_case(kind != 0, &config, NULL, NULL) == MESH_BUDGET);
    config = mesh_config_default();
    size_t lo = before.peak_bytes, hi = config.budget.live_bytes;
    config.budget.live_bytes = lo;
    assert(operator_cap_case(kind != 0, &config, NULL, NULL) == MESH_BUDGET);
    while (hi - lo > 1) {
      config.budget.live_bytes = lo + (hi - lo) / 2;
      if (operator_cap_case(kind != 0, &config, NULL, NULL) == MESH_OK) hi = config.budget.live_bytes;
      else lo = config.budget.live_bytes;
    }
    config.budget.live_bytes = hi;
    assert(operator_cap_case(kind != 0, &config, NULL, NULL) == MESH_OK);
    config.budget.live_bytes = hi - 1;
    assert(operator_cap_case(kind != 0, &config, NULL, NULL) == MESH_BUDGET);
    config = mesh_config_default();
    config.budget.max_rank = 3;
    assert(operator_cap_case(kind != 0, &config, NULL, NULL) == MESH_BUDGET);
    config.budget.max_rank = 4;
    assert(operator_cap_case(kind != 0, &config, NULL, NULL) == MESH_OK);
  }
}

typedef struct { size_t calls, fail_at, live; } TensorAllocator;

static void *tensor_test_alloc(void *user, size_t bytes) {
  TensorAllocator *allocator = user;
  if (++allocator->calls == allocator->fail_at) return NULL;
  void *data = malloc(bytes);
  if (data) ++allocator->live;
  return data;
}

static void tensor_test_free(void *user, void *data) {
  TensorAllocator *allocator = user;
  if (data) {
    assert(allocator->live);
    --allocator->live;
    free(data);
  }
}

static void *tensor_test_realloc(void *user, void *data, size_t bytes) {
  TensorAllocator *allocator = user;
  if (!data) return tensor_test_alloc(user, bytes);
  if (++allocator->calls == allocator->fail_at) return NULL;
  if (bytes) return realloc(data, bytes);
  tensor_test_free(user, data);
  return NULL;
}

typedef enum {
  NO_TENSOR_OPERAND,
  TT_WEIGHT, TT_OBSERVATION, TT_UNIT_MASS,
  CP_WEIGHT, CP_OBSERVATION, KRONECKER_OPERATOR, MPO_OPERATOR,
  TENSOR_OPERAND_COUNT,
} TensorOperand;

typedef struct {
  const char *implementation;
  MeshRequest request;
  TensorOperand input[3];
} TensorFaultCase;

typedef struct {
  MeshAccounting before, after;
  size_t allocations;
} TensorTrial;

static MeshPolicy tensor_test_policy(MeshDomain domain) {
  MeshPolicy policy = mesh_policy_default();
  if (domain == MESH_DOMAIN_INTERVAL) policy.precision = MESH_PRECISION_ENCLOSED;
  return policy;
}

enum { DISCRETE_AXES = 3, DISCRETE_CELLS = 12, DISCRETE_TT_COEFFICIENTS = 20 };
static const uint64_t discrete_axes[] = {53, 19, 73}, discrete_shape[] = {2, 3, 2};
static const uint64_t discrete_ranks[] = {1, 2, 2, 1};
static const int64_t discrete_cores[][DISCRETE_TT_COEFFICIENTS] = {
    {1, 0, 0, 2,  1, 0, 0, 1, 2, 1,  0, 0, 1, 0, 0, 3,  1, 0, 0, 2},
    {0, -1, 2, 0,  1, 0, 0, -1, 1, 0,  2, 1, 0, 1, -1, 2,  1, 2, -1, 0},
};

static bool discrete_domain(MeshDomain domain) {
  return domain == MESH_DOMAIN_Z || domain == MESH_DOMAIN_NAT || domain == MESH_DOMAIN_BOOL;
}

static int64_t discrete_coefficient(MeshDomain domain, int64_t x) {
  if (domain == MESH_DOMAIN_BOOL) return x != 0;
  return domain == MESH_DOMAIN_NAT && x < 0 ? -x : x;
}

static MeshApiStatus tensor_discrete_operand(MeshContext *ctx, MeshDomain domain, TensorOperand kind,
                                             bool wide, const uint64_t *axis_ids, MeshValue **out) {
  enum { CP_COEFFICIENTS = 14, KRON_COEFFICIENTS = 34, MPO_COEFFICIENTS = 52 };
  const uint32_t large[] = {1, 0, 1};
  uint32_t magnitude[MPO_COEFFICIENTS];
  MeshNumberInput values[MPO_COEFFICIENTS];
  const bool cp = kind == CP_WEIGHT || kind == CP_OBSERVATION;
  const bool kron = kind == KRONECKER_OPERATOR, mpo = kind == MPO_OPERATOR;
  const bool second = kind == CP_OBSERVATION || kind == TT_OBSERVATION;
  const size_t count = mpo ? MPO_COEFFICIENTS : kron ? KRON_COEFFICIENTS : cp ? CP_COEFFICIENTS : DISCRETE_TT_COEFFICIENTS;
  for (size_t i = 0; i < count; ++i) {
    const int64_t x = cp || kron || mpo ? (int64_t)((i * 3 + 2 * second) % 7) - 3 : discrete_cores[second][i];
    const int64_t coefficient = discrete_coefficient(domain, x);
    magnitude[i] = (uint32_t)(coefficient < 0 ? -coefficient : coefficient);
    values[i] = (MeshNumberInput){.numerator = {(coefficient > 0) - (coefficient < 0), coefficient ? 1u : 0u,
                                                coefficient ? &magnitude[i] : NULL}};
  }
  if (wide && domain != MESH_DOMAIN_BOOL)
    values[0].numerator = (MeshIntegerInput){second && domain == MESH_DOMAIN_Z ? -1 : 1, 3, large};
  if (cp) {
    const MeshCpInput input = {domain, axis_ids, discrete_shape, DISCRETE_AXES, 2, values, count};
    return mesh_value_import(ctx, "function.cp@1", &input, sizeof input, out);
  }
  if (kron) {
    const MeshKroneckerInput input = {domain, axis_ids, axis_ids, discrete_shape, discrete_shape,
                                      DISCRETE_AXES, 2, values, count};
    return mesh_value_import(ctx, "linear.kronecker_sum@1", &input, sizeof input, out);
  }
  if (mpo) {
    const MeshMpoInput input = {domain, axis_ids, axis_ids, discrete_shape, discrete_shape,
                                discrete_ranks, DISCRETE_AXES, values, count};
    return mesh_value_import(ctx, "linear.mpo@1", &input, sizeof input, out);
  }
  assert(kind == TT_WEIGHT || kind == TT_OBSERVATION);
  const MeshTtInput input = {domain, axis_ids, discrete_shape, discrete_ranks, DISCRETE_AXES, values, count};
  return mesh_value_import(ctx, "function.tt@1", &input, sizeof input, out);
}

static bool tensor_distribution_case(const TensorFaultCase *test) {
  return !strncmp(test->request.operation_id, "distribution.", 13);
}

static bool tensor_fault_applicable(const TensorFaultCase *test, MeshDomain domain) {
  if (test->input[0] == TT_UNIT_MASS) return domain == MESH_DOMAIN_Q || domain == MESH_DOMAIN_INTERVAL;
  if (domain == MESH_DOMAIN_BOOL && tensor_distribution_case(test)) return false;
  if (domain == MESH_DOMAIN_BOOL || domain == MESH_DOMAIN_NAT) {
    for (size_t i = 0; i < 3; ++i)
      if (test->input[i] == KRONECKER_OPERATOR || test->input[i] == MPO_OPERATOR) return false;
  }
  return true;
}

static MeshRequest discrete_fault_request(const MeshRequest *request) {
  static const uint64_t point[] = {1, 2, 0}, axes[] = {73, 53}, coordinates[] = {0, 1};
  static const MeshAttr at = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {point, DISCRETE_AXES}};
  static const MeshAttr slice[] = {
      {.key = "axes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {axes, 2}},
      {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {coordinates, 2}},
  };
  MeshRequest output = *request;
  if (output.attr_count == 1) output.attrs = &at;
  if (output.attr_count == 2) output.attrs = slice;
  return output;
}

static void check_discrete_foreign_operands(MeshContext *ctx, const TensorFaultCase *test, MeshDomain domain,
                                            const MeshRequest *request, const MeshValue *const *good, size_t count) {
  MeshConfig cfg = mesh_config_default();
  cfg.budget.work_units = SIZE_MAX;
  MeshContext *foreign = NULL;
  assert(mesh_context_create(&cfg, &foreign) == MESH_OK);
  const MeshPolicy policy = tensor_test_policy(domain);
  for (size_t slot = 0; slot < count; ++slot) {
    MeshValue *other = NULL;
    assert(tensor_discrete_operand(foreign, domain, test->input[slot], !tensor_distribution_case(test), discrete_axes,
                                   &other) == MESH_OK);
    const MeshValue *bad[3];
    memcpy(bad, good, count * sizeof *good);
    bad[slot] = other;
    MeshValue *marker = (MeshValue *)good[0];
    const MeshAccounting before = mesh_context_usage(ctx);
    assert(mesh_call_specialist(ctx, test->implementation, request, bad, count, &policy, &marker) == MESH_INVALID);
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(marker == good[0] && after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
    mesh_value_release(other);
  }
  assert(mesh_context_destroy(foreign) == MESH_OK);
}

static MeshApiStatus tensor_fault_operand(MeshContext *ctx, MeshDomain domain, TensorOperand kind, MeshValue **out) {
  const uint64_t id = 53, length = 2, rank[] = {1, 1};
  const uint32_t one = 1, two = 2, three = 3, magnitude[] = {1, 0, 1};
  const MeshNumberInput wide = {.numerator = {1, 3, magnitude}, .denominator = {1, 1, &three}};
  const MeshNumberInput half = {.numerator = {1, 1, &one}, .denominator = {1, 1, &two}};
  const MeshNumberInput negative = {.numerator = {-1, 1, &one}, .denominator = {1, 1, &two}};
  const MeshNumberInput qweights[] = {wide, half}, qobservable[] = {half, negative},
                        qmatrix[] = {half, wide, negative, half};
  const MeshNumberInput iweights[] = {{.interval = {1, 1.25}}, {.interval = {2, 2.5}}};
  const MeshNumberInput iobservable[] = {{.interval = {-0.5, -0.25}}, {.interval = {1, 1.5}}};
  const MeshNumberInput imatrix[] = {
      {.interval = {0.5, 0.75}}, {.interval = {-0.5, 0.25}},
      {.interval = {-0.375, -0.25}}, {.interval = {1, 1.25}},
  };
  const bool enclosed = domain == MESH_DOMAIN_INTERVAL;
  const MeshNumberInput *weights = enclosed ? iweights : qweights;
  const MeshNumberInput *observable = enclosed ? iobservable : qobservable;
  const MeshNumberInput *matrix = enclosed ? imatrix : qmatrix;
  if (kind == CP_WEIGHT || kind == CP_OBSERVATION) {
    const MeshCpInput input = {domain, &id, &length, 1, 1, kind == CP_WEIGHT ? weights : observable, 2};
    return mesh_value_import(ctx, "function.cp@1", &input, sizeof input, out);
  }
  if (kind == KRONECKER_OPERATOR) {
    const MeshKroneckerInput input = {domain, &id, &id, &length, &length, 1, 1, matrix, 4};
    return mesh_value_import(ctx, "linear.kronecker_sum@1", &input, sizeof input, out);
  }
  if (kind == MPO_OPERATOR) {
    const MeshMpoInput input = {domain, &id, &id, &length, &length, rank, 1, matrix, 4};
    return mesh_value_import(ctx, "linear.mpo@1", &input, sizeof input, out);
  }
  const MeshTtInput input = {domain, &id, &length, rank, 1, kind == TT_OBSERVATION ? observable : weights, 2};
  if (kind != TT_UNIT_MASS) return mesh_value_import(ctx, "function.tt@1", &input, sizeof input, out);
  MeshValue *weight = NULL;
  MeshApiStatus status = mesh_value_import(ctx, "function.tt@1", &input, sizeof input, &weight);
  if (status == MESH_OK) {
    const MeshRequest normalize = {.operation_id = "distribution.normalize"};
    const MeshValue *in[] = {weight};
    const MeshPolicy policy = tensor_test_policy(domain);
    status = mesh_call_specialist(ctx, "S18.tt.normalize.v1", &normalize, in, 1, &policy, out);
  }
  mesh_value_release(weight);
  return status;
}

static MeshApiStatus run_tensor_trial(const TensorFaultCase *test, MeshDomain domain, MeshConfig config,
                                      size_t fail_offset, TensorTrial *trial) {
  TensorAllocator allocator = {0};
  config.allocator = (MeshAllocator){&allocator, tensor_test_alloc, tensor_test_realloc, tensor_test_free};
  MeshContext *ctx = NULL;
  MeshApiStatus status = mesh_context_create(&config, &ctx);
  if (status != MESH_OK) return status;
  MeshValue *operands[TENSOR_OPERAND_COUNT] = {0};
  const MeshValue *in[3];
  size_t count = 0;
  for (; count < 3 && test->input[count] != NO_TENSOR_OPERAND; ++count) {
    const TensorOperand slot = test->input[count];
    if (!operands[slot]) {
      status = discrete_domain(domain) ?
          tensor_discrete_operand(ctx, domain, slot, !tensor_distribution_case(test), discrete_axes, &operands[slot]) :
          tensor_fault_operand(ctx, domain, slot, &operands[slot]);
      if (status != MESH_OK) goto cleanup;
    }
    in[count] = operands[slot];
  }
  const size_t calls_before = allocator.calls, live_before = allocator.live;
  const MeshAccounting before = mesh_context_usage(ctx);
  if (fail_offset) allocator.fail_at = calls_before + fail_offset;
  MeshValue *out = operands[test->input[0]];
  const MeshPolicy policy = tensor_test_policy(domain);
  const MeshRequest request = discrete_domain(domain) ? discrete_fault_request(&test->request) : test->request;
  status = mesh_call_specialist(ctx, test->implementation, &request, in, count, &policy, &out);
  const MeshAccounting after = mesh_context_usage(ctx);
  if (trial) *trial = (TensorTrial){before, after, allocator.calls - calls_before};
  if (fail_offset && status != MESH_NOMEM)
    fprintf(stderr, "%s domain %d allocation %zu: %s (%s)\n", test->implementation, (int)domain, fail_offset,
            mesh_status_string(status), mesh_context_diagnostic(ctx).message);
  if (fail_offset) assert(status == MESH_NOMEM && allocator.calls >= allocator.fail_at);
  if (status == MESH_OK) {
    MeshValueInfo info;
    const MeshDomain expected = tensor_distribution_case(test) && domain != MESH_DOMAIN_INTERVAL ? MESH_DOMAIN_Q : domain;
    assert(mesh_value_describe(out, &info) == MESH_OK && info.domain == expected && info.guarantee == policy.precision);
    mesh_value_release(out);
    if (trial && discrete_domain(domain)) check_discrete_foreign_operands(ctx, test, domain, &request, in, count);
  } else {
    assert(out == in[0] && allocator.live == live_before);
    assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
  }
cleanup:
  allocator.fail_at = 0;
  for (size_t i = 1; i < TENSOR_OPERAND_COUNT; ++i) mesh_value_release(operands[i]);
  assert(mesh_context_destroy(ctx) == MESH_OK && allocator.live == 0);
  return status;
}

static void check_discrete_tensor_import_faults(void) {
  const MeshDomain domains[] = {MESH_DOMAIN_Z, MESH_DOMAIN_NAT, MESH_DOMAIN_BOOL};
  const TensorOperand fixtures[] = {TT_WEIGHT, CP_OBSERVATION, KRONECKER_OPERATOR, MPO_OPERATOR};
  size_t failures[3] = {0};
  for (size_t d = 0; d < 3; ++d) {
    const MeshDomain domain = domains[d];
    TensorAllocator allocator = {0};
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = SIZE_MAX;
    cfg.allocator = (MeshAllocator){&allocator, tensor_test_alloc, tensor_test_realloc, tensor_test_free};
    MeshContext *ctx = NULL;
    MeshValue *marker = NULL;
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    assert(tensor_discrete_operand(ctx, domain, TT_WEIGHT, false, discrete_axes, &marker) == MESH_OK);
    size_t count = domain == MESH_DOMAIN_Z ? 4 : 2;
    for (size_t i = 0; i < count; ++i) {
      const size_t initial = allocator.calls;
      MeshValue *output = NULL;
      assert(tensor_discrete_operand(ctx, domain, fixtures[i], true, discrete_axes, &output) == MESH_OK);
      const size_t allocations = allocator.calls - initial;
      mesh_value_release(output);
      assert(allocations >= 2);
      for (size_t position = 1; position <= allocations; ++position) {
        const MeshAccounting before = mesh_context_usage(ctx);
        const size_t live = allocator.live;
        allocator.fail_at = allocator.calls + position;
        output = marker;
        const MeshApiStatus status = tensor_discrete_operand(ctx, domain, fixtures[i], true, discrete_axes, &output);
        assert(status == MESH_NOMEM && allocator.calls >= allocator.fail_at);
        allocator.fail_at = 0;
        const MeshAccounting after = mesh_context_usage(ctx);
        assert(output == marker && allocator.live == live && after.live_bytes == before.live_bytes &&
               after.emitted_bytes == before.emitted_bytes && after.charged_work >= before.charged_work);
      }
      failures[d] += allocations;
    }
    mesh_value_release(marker);
    assert(mesh_context_destroy(ctx) == MESH_OK && allocator.live == 0);
  }
  printf("Tensor imports passed %zu integer, %zu natural and %zu Boolean allocation failures.\n",
         failures[0], failures[1], failures[2]);
}

static void check_tensor_trial_limit(const TensorFaultCase *test, MeshDomain domain, MeshConfig base,
                                     const TensorTrial *baseline, bool live) {
  size_t lo = live ? baseline->before.peak_bytes : baseline->before.charged_work;
  size_t hi = live ? base.budget.live_bytes : baseline->after.charged_work;
  size_t *limit = live ? &base.budget.live_bytes : &base.budget.work_units;
  *limit = hi;
  assert(run_tensor_trial(test, domain, base, 0, NULL) == MESH_OK);
  *limit = lo;
  assert(run_tensor_trial(test, domain, base, 0, NULL) == MESH_BUDGET);
  while (hi - lo > 1) {
    *limit = lo + (hi - lo) / 2;
    const MeshApiStatus status = run_tensor_trial(test, domain, base, 0, NULL);
    if (status == MESH_OK) hi = *limit;
    else {
      assert(status == MESH_BUDGET);
      lo = *limit;
    }
  }
  *limit = hi;
  assert(run_tensor_trial(test, domain, base, 0, NULL) == MESH_OK);
  *limit = hi - 1;
  assert(run_tensor_trial(test, domain, base, 0, NULL) == MESH_BUDGET);
}

static void check_tensor_registration_faults(void) {
  const uint64_t id = 53, index = 1;
  const MeshAttr at = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {&index, 1}};
  const MeshAttr slice[] = {
      {.key = "axes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {&id, 1}},
      {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {&index, 1}},
  };
#define TENSOR_CASE(PIN, OP, A, B, C) {PIN, {OP, NULL, 0}, {A, B, C}}
  const TensorFaultCase cases[] = {
      TENSOR_CASE("S17.kronecker.contract_applied.v1", "linear.contract_applied", CP_OBSERVATION, KRONECKER_OPERATOR, CP_WEIGHT),
      TENSOR_CASE("S17.kronecker.apply.v1", "linear.apply", KRONECKER_OPERATOR, CP_WEIGHT, 0),
      TENSOR_CASE("S17.kronecker.compose.v1", "linear.compose", KRONECKER_OPERATOR, KRONECKER_OPERATOR, 0),
      TENSOR_CASE("S17.kronecker.transpose.v1", "linear.transpose", KRONECKER_OPERATOR, 0, 0),
      TENSOR_CASE("S17.kronecker.trace.v1", "linear.trace", KRONECKER_OPERATOR, 0, 0),
      TENSOR_CASE("S18.tt.normalize.v1", "distribution.normalize", TT_WEIGHT, 0, 0),
      TENSOR_CASE("S18.tt.expectation.v1", "distribution.expectation", TT_WEIGHT, TT_OBSERVATION, 0),
      TENSOR_CASE("S18.tt.expectation_unit_mass.v1", "distribution.expectation_unit_mass", TT_UNIT_MASS, TT_OBSERVATION, 0),
      {"S18.tt.evaluate.v1", {"function.evaluate", &at, 1}, {TT_WEIGHT, 0, 0}},
      TENSOR_CASE("S18.tt.sum.v1", "function.sum", TT_WEIGHT, 0, 0),
      {"S18.tt.sum_conditioned.v1", {"function.sum_conditioned", slice, 2}, {TT_WEIGHT, 0, 0}},
      {"S18.tt.condition.v1", {"function.condition", slice, 2}, {TT_WEIGHT, 0, 0}},
      TENSOR_CASE("S18.tt.add.v1", "function.add", TT_WEIGHT, TT_OBSERVATION, 0),
      TENSOR_CASE("S18.tt.multiply.v1", "function.multiply", TT_WEIGHT, TT_OBSERVATION, 0),
      TENSOR_CASE("B05.cp_to_tt.v1", "convert.tt", CP_WEIGHT, 0, 0),
      TENSOR_CASE("S18.tt.contract.v1", "function.contract", TT_WEIGHT, TT_OBSERVATION, 0),
      TENSOR_CASE("S19.mpo.contract_applied.v1", "linear.contract_applied", TT_OBSERVATION, MPO_OPERATOR, TT_WEIGHT),
      TENSOR_CASE("B06.kronecker_to_mpo.v1", "convert.mpo", KRONECKER_OPERATOR, 0, 0),
      TENSOR_CASE("S19.mpo.apply.v1", "linear.apply", MPO_OPERATOR, TT_WEIGHT, 0),
      TENSOR_CASE("S19.mpo.compose.v1", "linear.compose", MPO_OPERATOR, MPO_OPERATOR, 0),
      TENSOR_CASE("S19.mpo.transpose.v1", "linear.transpose", MPO_OPERATOR, 0, 0),
      TENSOR_CASE("S19.mpo.trace.v1", "linear.trace", MPO_OPERATOR, 0, 0),
  };
#undef TENSOR_CASE
  MeshConfig config = mesh_config_default();
  config.budget.work_units = SIZE_MAX;
  const MeshDomain domains[] = {MESH_DOMAIN_Q, MESH_DOMAIN_INTERVAL, MESH_DOMAIN_Z, MESH_DOMAIN_NAT, MESH_DOMAIN_BOOL};
  const char *names[] = {"rational", "interval", "integer", "natural", "Boolean"};
  for (size_t d = 0; d < sizeof domains / sizeof *domains; ++d) {
    const MeshDomain domain = domains[d];
    size_t faults = 0, limits = 0;
    for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i) {
      const TensorFaultCase *test = &cases[i];
      if (!tensor_fault_applicable(test, domain)) {
        if (domain == MESH_DOMAIN_INTERVAL)
          assert(run_tensor_trial(test, domain, config, 0, NULL) == MESH_NO_ROUTE);
        continue;
      }
      TensorTrial baseline;
      const MeshApiStatus status = run_tensor_trial(test, domain, config, 0, &baseline);
      if (status != MESH_OK) fprintf(stderr, "%s domain %d: %s\n", test->implementation, (int)domain, mesh_status_string(status));
      assert(status == MESH_OK && baseline.allocations > 0);
      for (size_t fault = 1; fault <= baseline.allocations; ++fault) {
        TensorTrial failed;
        assert(run_tensor_trial(test, domain, config, fault, &failed) == MESH_NOMEM);
        assert(failed.after.charged_work >= failed.before.charged_work);
        if (fault == baseline.allocations) assert(failed.after.charged_work > failed.before.charged_work);
      }
      faults += baseline.allocations;
      check_tensor_trial_limit(test, domain, config, &baseline, false);
      check_tensor_trial_limit(test, domain, config, &baseline, true);
      ++limits;
    }
    printf("Tensor registrations passed %zu %s allocation failures and adjacent work and live limits for %zu routes.\n",
           faults, names[d], limits);
  }
}

typedef struct { size_t compile, run; } F02Allocations;

static F02Allocations f02_allocation_trial(bool mpo, bool observed, size_t compile_fault, size_t run_fault)
{
  TensorAllocator allocator = {0};
  MeshConfig config = mesh_config_default();
  config.allocator = (MeshAllocator){&allocator, tensor_test_alloc, tensor_test_realloc, tensor_test_free};
  config.budget.work_units = SIZE_MAX;
  MeshContext *ctx = NULL;
  MeshGraph *graph = NULL;
  MeshPlan *plan = NULL;
  MeshValue *u = NULL, *a = NULL, *v = NULL;
  assert(mesh_context_create(&config, &ctx) == MESH_OK);
  assert(tensor_fault_operand(ctx, MESH_DOMAIN_Q, mpo ? TT_OBSERVATION : CP_OBSERVATION, &u) == MESH_OK);
  assert(tensor_fault_operand(ctx, MESH_DOMAIN_Q, mpo ? MPO_OPERATOR : KRONECKER_OPERATOR, &a) == MESH_OK);
  assert(tensor_fault_operand(ctx, MESH_DOMAIN_Q, mpo ? TT_WEIGHT : CP_WEIGHT, &v) == MESH_OK);
  const MeshValue *in[] = {u, a, v};
  const MeshRequest sum = {.operation_id = "function.sum"};
  const MeshRequest apply = {.operation_id = "linear.apply"};
  const MeshRequest contract = {.operation_id = "function.contract"};
  MeshNodeId slots[3], roots[3];
  assert(mesh_graph_create(ctx, &graph) == MESH_OK);
  for (size_t i = 0; i < 3; ++i) assert(mesh_graph_input(graph, i, &slots[i]) == MESH_OK);
  assert(mesh_graph_add(graph, &sum, &slots[2], 1, &roots[0]) == MESH_OK);
  assert(mesh_graph_add(graph, &apply, slots + 1, 2, &roots[2]) == MESH_OK);
  const MeshNodeId product[] = {slots[0], roots[2]};
  assert(mesh_graph_add(graph, &contract, product, 2, &roots[1]) == MESH_OK);
  const size_t root_count = observed ? 3 : 2;
  assert(mesh_graph_set_outputs(graph, roots, root_count) == MESH_OK);

  size_t start = allocator.calls, live = allocator.live;
  MeshAccounting before = mesh_context_usage(ctx);
  if (compile_fault) allocator.fail_at = start + compile_fault;
  MeshApiStatus status = mesh_plan_compile(ctx, graph, in, 3, NULL, &plan);
  F02Allocations result = {.compile = allocator.calls - start};
  if (compile_fault) {
    assert(status == MESH_NOMEM && plan == NULL && allocator.calls >= allocator.fail_at);
    assert(allocator.live == live && mesh_context_usage(ctx).live_bytes == before.live_bytes);
    assert(mesh_context_usage(ctx).charged_work > before.charged_work);
  } else {
    assert(status == MESH_OK);
    if (!run_fault) {
      MeshBlob explanation = {0};
      assert(mesh_plan_explain(ctx, plan, &explanation) == MESH_OK);
      assert((strstr(explanation.data, "fusion=F02") != NULL) == !observed);
      if (observed) assert(strstr(explanation.data, "reason=intermediate_observed\n"));
      mesh_blob_release(ctx, &explanation);
    }
    start = allocator.calls;
    live = allocator.live;
    before = mesh_context_usage(ctx);
    if (run_fault) allocator.fail_at = start + run_fault;
    MeshValue *out[] = {u, a, v};
    status = mesh_plan_run(ctx, plan, in, 3, out, root_count);
    result.run = allocator.calls - start;
    if (run_fault) {
      assert(status == MESH_NOMEM && allocator.calls >= allocator.fail_at);
      assert(out[0] == u && out[1] == a && out[2] == v);
      assert(allocator.live == live && mesh_context_usage(ctx).live_bytes == before.live_bytes);
      assert(mesh_context_usage(ctx).emitted_bytes == before.emitted_bytes);
      assert(mesh_context_usage(ctx).charged_work > before.charged_work);
    } else {
      assert(status == MESH_OK);
      // With w=(2^64+1)/3, the two rows of Av are w and 1/4-w/2.
      const char *expected[] = {"36893488147419103237/6", "36893488147419103233/8"};
      for (size_t i = 0; i < 2; ++i) {
        MeshBlob text = {0};
        assert(mesh_value_export(ctx, out[i], "text/canonical", NULL, 0, &text) == MESH_OK);
        assert(!strcmp(text.data, expected[i]));
        mesh_blob_release(ctx, &text);
      }
      for (size_t i = 0; i < root_count; ++i) mesh_value_release(out[i]);
    }
  }
  allocator.fail_at = 0;
  mesh_plan_release(plan);
  mesh_graph_release(graph);
  mesh_value_release(v);
  mesh_value_release(a);
  mesh_value_release(u);
  assert(mesh_context_destroy(ctx) == MESH_OK && allocator.live == 0);
  return result;
}

static void check_f02_allocation_failures(void)
{
  size_t compile = 0, run = 0;
  for (size_t mpo = 0; mpo < 2; ++mpo) {
    for (size_t observed = 0; observed < 2; ++observed) {
      const F02Allocations counts = f02_allocation_trial(mpo != 0, observed != 0, 0, 0);
      assert(counts.compile && counts.run);
      for (size_t i = 1; i <= counts.compile; ++i) f02_allocation_trial(mpo != 0, observed != 0, i, 0);
      for (size_t i = 1; i <= counts.run; ++i) f02_allocation_trial(mpo != 0, observed != 0, 0, i);
      compile += counts.compile;
      run += counts.run;
    }
  }
  printf("F02 graph allocation failures passed (%zu compile, %zu run).\n", compile, run);
}

static void discrete_coordinates(size_t slot, uint64_t point[DISCRETE_AXES]) {
  point[0] = slot / 6;
  point[1] = slot / 2 % 3;
  point[2] = slot % 2;
}

static void discrete_dense_train(MeshDomain domain, size_t side, int64_t dense[DISCRETE_CELLS]) {
  int64_t coefficient[DISCRETE_TT_COEFFICIENTS];
  for (size_t i = 0; i < DISCRETE_TT_COEFFICIENTS; ++i)
    coefficient[i] = discrete_coefficient(domain, discrete_cores[side][i]);
  for (size_t pose = 0; pose < DISCRETE_CELLS; ++pose) {
    uint64_t point[DISCRETE_AXES];
    discrete_coordinates(pose, point);
    dense[pose] = 0;
    for (size_t first = 0; first < 2; ++first)
      for (size_t second = 0; second < 2; ++second) {
        const int64_t path = coefficient[2 * point[0] + first] * coefficient[4 + 6 * first + 2 * point[1] + second] *
                             coefficient[16 + 2 * second + point[2]];
        dense[pose] = semiring_sum(domain, dense[pose], path);
      }
  }
}

static void check_discrete_f01(MeshContext *ctx, MeshDomain domain, MeshValue *a, MeshValue *b, MeshValue *reordered,
                               const int64_t left[DISCRETE_CELLS], const int64_t right[DISCRETE_CELLS], bool tight_rank) {
  const MeshValue *in[] = {a, b};
  int64_t dense[DISCRETE_CELLS], expected = 0;
  for (size_t i = 0; i < DISCRETE_CELLS; ++i) {
    dense[i] = left[i] * right[i];
    expected = semiring_sum(domain, expected, dense[i]);
  }
  MeshNodeId roots[2];
  MeshGraph *graph = f01_graph(ctx, roots);
  for (size_t mode = 0; mode < 3; ++mode) {
    const size_t count = mode == 2 ? 2 : 1;
    MeshPolicy policy = mesh_policy_default();
    policy.disable_fusion = mode == 1;
    MeshPlan *plan = NULL;
    assert(mesh_graph_set_outputs(graph, roots, count) == MESH_OK);
    const MeshApiStatus status = mesh_plan_compile(ctx, graph, in, 2, &policy, &plan);
    if (tight_rank && mode) {
      assert(status == MESH_BUDGET && plan == NULL);
      continue;
    }
    assert(status == MESH_OK);
    MeshBlob explain = {0};
    assert(mesh_plan_explain(ctx, plan, &explain) == MESH_OK);
    const bool prefer_fusion = mode == 0;
    assert((strstr(explain.data, "fusion=F01") != NULL) == prefer_fusion);
    if (mode) assert(strstr(explain.data, mode == 1 ? "reason=disabled_by_policy\n" : "reason=intermediate_observed\n"));
    mesh_blob_release(ctx, &explain);
    MeshValue *result[] = {a, b};
    const MeshValue *incompatible[] = {a, reordered};
    const MeshAccounting before = mesh_context_usage(ctx);
    assert(mesh_plan_run(ctx, plan, incompatible, 2, result, count) == MESH_STALE_PLAN && result[0] == a && result[1] == b);
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
    assert(mesh_plan_run(ctx, plan, in, 2, result, count) == MESH_OK);
    check_tensor_scalar(ctx, result[0], domain, expected, 1);
    if (count == 2) {
      for (size_t slot = 0; slot < DISCRETE_CELLS; ++slot) {
        uint64_t point[DISCRETE_AXES];
        discrete_coordinates(slot, point);
        check_tensor_scalar(ctx, tensor_at(ctx, result[1], NULL, point, DISCRETE_AXES), domain, dense[slot], 1);
      }
      mesh_value_release(result[1]);
    }
    mesh_plan_release(plan);
  }
  mesh_graph_release(graph);
}

static void check_discrete_f03(MeshContext *ctx, MeshDomain domain, MeshValue *a, const int64_t dense[DISCRETE_CELLS]) {
  const MeshValue *in[] = {a};
  uint64_t axes[] = {73, 53}, indices[] = {0, 1};
  const MeshAttr attrs[] = {
      {.key = "axes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {axes, 2}},
      {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {indices, 2}},
  };
  const MeshRequest condition = {"function.condition", attrs, 2}, sum = {.operation_id = "function.sum"};
  const MeshRequest direct = {"function.sum_conditioned", attrs, 2};
  int64_t expected = 0;
  for (size_t y = 0; y < 3; ++y) expected = semiring_sum(domain, expected, dense[6 + 2 * y]);
  check_tensor_scalar(ctx, tensor_registration_call(ctx, "S18.tt.sum_conditioned.v1", &direct, in, 1, NULL),
                      domain, expected, 1);
  MeshGraph *graph = NULL;
  MeshNodeId slot, roots[2];
  assert(mesh_graph_create(ctx, &graph) == MESH_OK);
  assert(mesh_graph_input(graph, 0, &slot) == MESH_OK);
  assert(mesh_graph_add(graph, &condition, &slot, 1, &roots[1]) == MESH_OK);
  assert(mesh_graph_add(graph, &sum, &roots[1], 1, &roots[0]) == MESH_OK);
  for (size_t mode = 0; mode < 3; ++mode) {
    const size_t count = mode == 2 ? 2 : 1;
    MeshPolicy policy = mesh_policy_default();
    policy.disable_fusion = mode == 1;
    assert(mesh_graph_set_outputs(graph, roots, count) == MESH_OK);
    MeshPlan *plan = NULL;
    assert(mesh_plan_compile(ctx, graph, in, 1, &policy, &plan) == MESH_OK);
    MeshBlob explanation = {0};
    assert(mesh_plan_explain(ctx, plan, &explanation) == MESH_OK);
    assert((strstr(explanation.data, "fusion=F03") != NULL) == (mode == 0));
    if (mode)
      assert(strstr(explanation.data, mode == 1 ? "reason=disabled_by_policy\n" : "reason=intermediate_observed\n"));
    mesh_blob_release(ctx, &explanation);
    MeshValue *output[2] = {NULL, NULL};
    assert(mesh_plan_run(ctx, plan, in, 1, output, count) == MESH_OK);
    check_tensor_scalar(ctx, output[0], domain, expected, 1);
    if (count == 2) {
      check_tensor_axis(output[1], "domain", 0, discrete_axes[1], discrete_shape[1]);
      for (uint64_t y = 0; y < 3; ++y)
        check_tensor_scalar(ctx, tensor_at(ctx, output[1], NULL, &y, 1), domain, dense[6 + 2 * y], 1);
      mesh_value_release(output[1]);
    }
    mesh_plan_release(plan);
  }
  mesh_graph_release(graph);
  for (size_t bad = 0; bad < 3; ++bad) {
    axes[1] = bad == 0 ? 73 : bad == 1 ? 7 : 53;
    indices[1] = bad == 2 ? 2 : 1;
    MeshValue *unchanged = a;
    assert(mesh_call_specialist(ctx, "S18.tt.sum_conditioned.v1", &direct, in, 1, NULL, &unchanged) == MESH_INVALID &&
           unchanged == a);
  }
}

static void check_discrete_probabilities(MeshContext *ctx, MeshDomain domain, MeshValue *weight,
                                         const int64_t dense[DISCRETE_CELLS]) {
  const MeshRequest normalize = {.operation_id = "distribution.normalize"},
                    expectation = {.operation_id = "distribution.expectation"};
  const MeshValue *in[] = {weight, NULL};
  if (domain == MESH_DOMAIN_BOOL) {
    MeshValue *marker = weight;
    assert(mesh_call_specialist(ctx, "S18.tt.normalize.v1", &normalize, in, 1, NULL, &marker) == MESH_NO_ROUTE &&
           marker == weight);
    return;
  }
  int64_t mass = 0;
  for (size_t i = 0; i < DISCRETE_CELLS; ++i) mass += dense[i];
  assert(mass > 0);
  MeshValue *normalized = tensor_registration_call(ctx, "S18.tt.normalize.v1", &normalize, in, 1, NULL);
  for (size_t slot = 0; slot < DISCRETE_CELLS; ++slot) {
    uint64_t point[DISCRETE_AXES];
    discrete_coordinates(slot, point);
    check_tensor_scalar(ctx, tensor_at(ctx, normalized, NULL, point, DISCRETE_AXES), MESH_DOMAIN_Q, dense[slot], mass);
  }
  unary_oracle("S18.tt.normalize.v1", domain, MESH_DOMAIN_Q, "discrete-weight-full-grid", DISCRETE_CELLS);
  mesh_value_release(normalized);
  const MeshDomain observation_domains[] = {MESH_DOMAIN_Z, MESH_DOMAIN_NAT};
  for (size_t i = 0; i < sizeof observation_domains / sizeof *observation_domains; ++i) {
    MeshValue *observable = NULL;
    int64_t observed[DISCRETE_CELLS], numerator = 0;
    discrete_dense_train(observation_domains[i], 1, observed);
    for (size_t j = 0; j < DISCRETE_CELLS; ++j) numerator += dense[j] * observed[j];
    assert(tensor_discrete_operand(ctx, observation_domains[i], TT_OBSERVATION, false, discrete_axes, &observable) == MESH_OK);
    in[1] = observable;
    check_tensor_scalar(ctx, tensor_registration_call(ctx, "S18.tt.expectation.v1", &expectation, in, 2, NULL),
                        MESH_DOMAIN_Q, numerator, mass);
    binary_oracle("S18.tt.expectation.v1", domain, observation_domains[i], MESH_DOMAIN_Q, "discrete-weight-expectation", 1);
    mesh_value_release(observable);
  }
}

static void check_discrete_tensor_fusions(void) {
  const MeshDomain domains[] = {MESH_DOMAIN_Z, MESH_DOMAIN_NAT, MESH_DOMAIN_BOOL};
  const uint64_t reversed[] = {73, 19, 53};
  for (size_t d = 0; d < sizeof domains / sizeof *domains; ++d) {
    const MeshDomain domain = domains[d];
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    MeshValue *weight = NULL, *observation = NULL, *reordered = NULL;
    int64_t left[DISCRETE_CELLS], right[DISCRETE_CELLS];
    discrete_dense_train(domain, 0, left);
    discrete_dense_train(domain, 1, right);
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    assert(tensor_discrete_operand(ctx, domain, TT_WEIGHT, false, discrete_axes, &weight) == MESH_OK);
    assert(tensor_discrete_operand(ctx, domain, TT_OBSERVATION, false, discrete_axes, &observation) == MESH_OK);
    assert(tensor_discrete_operand(ctx, domain, TT_OBSERVATION, false, reversed, &reordered) == MESH_OK);
    check_discrete_f01(ctx, domain, weight, observation, reordered, left, right, false);
    check_discrete_f03(ctx, domain, weight, left);
    check_discrete_probabilities(ctx, domain, weight, left);
    mesh_value_release(reordered);
    mesh_value_release(observation);
    mesh_value_release(weight);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    if (domain == MESH_DOMAIN_BOOL) {
      cfg.budget.max_rank = 3;
      assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
      assert(tensor_discrete_operand(ctx, domain, TT_WEIGHT, false, discrete_axes, &weight) == MESH_OK);
      assert(tensor_discrete_operand(ctx, domain, TT_OBSERVATION, false, discrete_axes, &observation) == MESH_OK);
      assert(tensor_discrete_operand(ctx, domain, TT_OBSERVATION, false, reversed, &reordered) == MESH_OK);
      check_discrete_f01(ctx, domain, weight, observation, reordered, left, right, true);
      mesh_value_release(reordered);
      mesh_value_release(observation);
      mesh_value_release(weight);
      assert(mesh_context_destroy(ctx) == MESH_OK);
    }
  }
}

enum { TT_Q_AXES = 12 };
static const uint32_t tt_q_primes[TT_Q_AXES] = {5, 7, 11, 13, 17, 19, 23, 29, 31, 37, 41, 43};
static const MeshRequest tt_q_contract = {"function.contract", NULL, 0};

typedef enum { TT_Q_ORIGINAL, TT_Q_NARROWER, TT_Q_WIDER, TT_Q_REORDERED } TtQInput;
typedef enum { TT_Q_PIN, TT_Q_ROUTER, TT_Q_FUSED, TT_Q_UNFUSED, TT_Q_OBSERVED } TtQRoute;

static MeshValue *tt_q_fraction_train(MeshContext *ctx, size_t n, bool rhs, TtQInput variant) {
  uint64_t ids[TT_Q_AXES], dims[TT_Q_AXES], ranks[TT_Q_AXES + 1];
  uint32_t small[TT_Q_AXES], large[TT_Q_AXES], previous[TT_Q_AXES];
  const uint32_t one = 1;
  MeshNumberInput numbers[2 * TT_Q_AXES];
  ranks[n] = 1;
  for (size_t k = 0; k < n; ++k) {
    const uint32_t p = tt_q_primes[k];
    ids[k] = 301 - 3 * k;
    dims[k] = 2;
    ranks[k] = 1;
    small[k] = p + (!k && variant == TT_Q_WIDER);
    large[k] = !k && variant == TT_Q_NARROWER ? p : p * p;
    previous[k] = p - 1;
    numbers[2 * k] = (MeshNumberInput){.numerator = {1, 1, &one}, .denominator = {1, 1, &small[k]}};
    numbers[2 * k + 1] = (MeshNumberInput){
        .numerator = {rhs ? 1 : -1, 1, rhs ? &previous[k] : &one},
        .denominator = {1, 1, rhs ? &small[k] : &large[k]}};
  }
  if (variant == TT_Q_REORDERED) {
    const uint64_t first = ids[0];
    ids[0] = ids[1];
    ids[1] = first;
  }
  const MeshTtInput schema = {MESH_DOMAIN_Q, ids, dims, ranks, n, numbers, 2 * n};
  MeshValue *out = NULL;
  assert(mesh_value_import(ctx, "function.tt@1", &schema, sizeof schema, &out) == MESH_OK);
  return out;
}

/* Two local products cancel to 1/p^3. A narrower first core changes
 * that factor to -3/5^2. Observing the product at all zeros gives 1/p^2
 * per axis. Build the independent denominators using decimal digits. */
static void tt_q_expected(char *text, size_t n, bool narrower, bool sample) {
  unsigned digits[96] = {1};
  size_t count = 1;
  for (size_t k = 0; k < n; ++k) {
    const size_t powers = sample || (narrower && !k) ? 2 : 3;
    for (size_t e = 0; e < powers; ++e) {
      unsigned carry = 0;
      for (size_t i = 0; i < count; ++i) {
        const unsigned p = digits[i] * tt_q_primes[k] + carry;
        digits[i] = p % 10;
        carry = p / 10;
      }
      while (carry) {
        assert(count < sizeof digits / sizeof *digits);
        digits[count++] = carry % 10;
        carry /= 10;
      }
    }
  }
  if (narrower) *text++ = '-';
  *text++ = narrower ? '3' : '1';
  *text++ = '/';
  while (count) *text++ = (char)('0' + digits[--count]);
  *text = 0;
}

static void tt_q_check_text(MeshContext *ctx, MeshValue *value, const char *expected) {
  MeshBlob text = {0};
  MeshValueInfo info;
  assert(mesh_value_describe(value, &info) == MESH_OK);
  assert(info.domain == MESH_DOMAIN_Q && info.guarantee == MESH_PRECISION_EXACT);
  assert(mesh_value_export(ctx, value, "text/canonical", NULL, 0, &text) == MESH_OK);
  assert(!strcmp(text.data, expected));
  mesh_blob_release(ctx, &text);
}

typedef struct {
  MeshAccounting before, after;
  size_t allocations;
  bool ran;
} TtQTrial;

static MeshApiStatus tt_q_growth_trial(MeshConfig config, size_t n, TtQRoute route, size_t fault, bool check_result,
                                      TtQTrial *trial) {
  TensorAllocator allocator = {0};
  config.allocator = (MeshAllocator){&allocator, tensor_test_alloc, tensor_test_realloc, tensor_test_free};
  MeshContext *ctx = NULL;
  assert(mesh_context_create(&config, &ctx) == MESH_OK);
  MeshValue *lhs = tt_q_fraction_train(ctx, n, false, TT_Q_ORIGINAL);
  MeshValue *rhs = tt_q_fraction_train(ctx, n, true, TT_Q_ORIGINAL);
  const MeshValue *inputs[] = {lhs, rhs};
  MeshValue *outputs[] = {lhs, rhs};
  const size_t count = route == TT_Q_OBSERVED ? 2 : 1;
  MeshGraph *graph = NULL;
  MeshPlan *plan = NULL;
  MeshApiStatus s = MESH_OK;
  MeshPolicy policy = mesh_policy_default();
  policy.disable_fusion = route == TT_Q_UNFUSED;
  policy.prefer_memory = route == TT_Q_FUSED;
  if (route >= TT_Q_FUSED) {
    MeshNodeId roots[2];
    graph = f01_graph(ctx, roots);
    assert(mesh_graph_set_outputs(graph, roots, count) == MESH_OK);
    s = mesh_plan_compile(ctx, graph, inputs, 2, &policy, &plan);
    if (s == MESH_OK && check_result) {
      MeshBlob explain = {0};
      assert(mesh_plan_explain(ctx, plan, &explain) == MESH_OK);
      assert((strstr(explain.data, "fusion=F01") != NULL) == (route == TT_Q_FUSED));
      mesh_blob_release(ctx, &explain);
    }
  }
  const MeshAccounting before = mesh_context_usage(ctx);
  const size_t calls = allocator.calls, live = allocator.live;
  const bool ran = s == MESH_OK;
  if (ran) {
    if (fault) allocator.fail_at = calls + fault;
    if (route >= TT_Q_FUSED)
      s = mesh_plan_run(ctx, plan, inputs, 2, outputs, count);
    else if (route == TT_Q_ROUTER)
      s = mesh_call(ctx, &tt_q_contract, inputs, 2, &policy, outputs);
    else
      s = mesh_call_specialist(ctx, "S18.tt.contract.v1", &tt_q_contract, inputs, 2, &policy, outputs);
  }
  const MeshAccounting after = mesh_context_usage(ctx);
  if (trial) *trial = (TtQTrial){before, after, allocator.calls - calls, ran};
  if (fault) {
    assert(ran && s == MESH_NOMEM && allocator.calls >= allocator.fail_at);
    allocator.fail_at = 0;
  }
  if (s == MESH_OK) {
    if (check_result) {
      char expected[100];
      tt_q_expected(expected, n, false, false);
      tt_q_check_text(ctx, outputs[0], expected);
      if (n == TT_Q_AXES) {
        MeshValueInfo info;
        assert(mesh_value_describe(outputs[0], &info) == MESH_OK && info.coefficient_bits_upper == 153);
      }
      if (count == 2) {
        const uint64_t point[TT_Q_AXES] = {0};
        MeshValue *sample = tensor_at(ctx, outputs[1], NULL, point, n);
        tt_q_expected(expected, n, false, true);
        tt_q_check_text(ctx, sample, expected);
        mesh_value_release(sample);
      }
    }
    for (size_t i = 0; i < count; ++i) mesh_value_release(outputs[i]);
  } else {
    assert(outputs[0] == lhs && outputs[1] == rhs);
    assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
    assert(allocator.live == live && after.charged_work >= before.charged_work);
  }
  mesh_plan_release(plan);
  mesh_graph_release(graph);
  mesh_value_release(rhs);
  mesh_value_release(lhs);
  assert(mesh_context_destroy(ctx) == MESH_OK && !allocator.live);
  return s;
}

static size_t tt_q_growth_cap(TtQRoute route, size_t upper, bool width, bool *ran) {
  MeshConfig config = mesh_config_default();
  size_t low = width ? 152 : 0;
  size_t *cap = width ? &config.budget.max_coefficient_bits : &config.budget.work_units;
  /* Keep the search above the import budget so every attempt measures
   * the operation. The wider successful baseline includes both imports. */
  if (!width) {
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *left = tt_q_fraction_train(ctx, TT_Q_AXES, false, TT_Q_ORIGINAL);
    MeshValue *right = tt_q_fraction_train(ctx, TT_Q_AXES, true, TT_Q_ORIGINAL);
    low = mesh_context_usage(ctx).charged_work + 1000000;
    mesh_value_release(right);
    mesh_value_release(left);
    assert(mesh_context_destroy(ctx) == MESH_OK);
  }
  *cap = upper;
  assert(tt_q_growth_trial(config, TT_Q_AXES, route, 0, false, NULL) == MESH_OK);
  *cap = low;
  assert(tt_q_growth_trial(config, TT_Q_AXES, route, 0, false, NULL) == MESH_BUDGET);
  while (upper - low > 1) {
    *cap = low + (upper - low) / 2;
    const MeshApiStatus s = tt_q_growth_trial(config, TT_Q_AXES, route, 0, false, NULL);
    assert(s == MESH_OK || s == MESH_BUDGET);
    if (s == MESH_OK) upper = *cap;
    else low = *cap;
  }
  *cap = upper;
  assert(tt_q_growth_trial(config, TT_Q_AXES, route, 0, false, NULL) == MESH_OK);
  *cap = upper - 1;
  TtQTrial refused;
  assert(tt_q_growth_trial(config, TT_Q_AXES, route, 0, false, &refused) == MESH_BUDGET);
  *ran = refused.ran;
  return upper;
}

static void check_tt_q_replay(void) {
  const size_t n = 8;
  MeshContext *ctx = NULL;
  assert(mesh_context_create(NULL, &ctx) == MESH_OK);
  MeshValue *left = tt_q_fraction_train(ctx, n, false, TT_Q_ORIGINAL);
  MeshValue *right = tt_q_fraction_train(ctx, n, true, TT_Q_ORIGINAL);
  MeshValue *narrow = tt_q_fraction_train(ctx, n, false, TT_Q_NARROWER);
  MeshValue *wide = tt_q_fraction_train(ctx, n, false, TT_Q_WIDER);
  MeshValue *reordered = tt_q_fraction_train(ctx, n, false, TT_Q_REORDERED);
  const MeshValue *inputs[] = {left, right};
  MeshValueInfo a, b;
  assert(mesh_value_describe(left, &a) == MESH_OK && mesh_value_describe(wide, &b) == MESH_OK);
  assert(a.coefficient_bits_upper == b.coefficient_bits_upper && a.stored_bytes == b.stored_bytes);
  MeshNodeId roots[2];
  MeshGraph *graph = f01_graph(ctx, roots);
  assert(mesh_graph_set_outputs(graph, roots, 1) == MESH_OK);
  MeshPlan *plan = NULL;
  MeshPolicy policy = mesh_policy_default();
  policy.prefer_memory = true;
  assert(mesh_plan_compile(ctx, graph, inputs, 2, &policy, &plan) == MESH_OK);
  const MeshValue *rejected[] = {wide, reordered};
  for (size_t i = 0; i < sizeof rejected / sizeof *rejected; ++i) {
    const MeshValue *bad[] = {rejected[i], right};
    MeshValue *unchanged = left;
    const MeshAccounting before = mesh_context_usage(ctx);
    assert(mesh_plan_run(ctx, plan, bad, 2, &unchanged, 1) == MESH_STALE_PLAN && unchanged == left);
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(before.live_bytes == after.live_bytes && before.emitted_bytes == after.emitted_bytes);
  }
  const MeshValue *alternatives[] = {narrow, left};
  for (size_t i = 0; i < sizeof alternatives / sizeof *alternatives; ++i) {
    const MeshValue *args[] = {alternatives[i], right};
    MeshValue *result = NULL;
    assert(mesh_plan_run(ctx, plan, args, 2, &result, 1) == MESH_OK);
    char expected[100];
    tt_q_expected(expected, n, !i, false);
    tt_q_check_text(ctx, result, expected);
    mesh_value_release(result);
  }
  mesh_plan_release(plan);
  mesh_graph_release(graph);
  mesh_value_release(reordered);
  mesh_value_release(wide);
  mesh_value_release(narrow);
  mesh_value_release(right);
  mesh_value_release(left);
  assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_tt_q_wide_input(void) {
  const uint64_t ids[] = {19, 4}, dims[] = {2, 2}, ranks[] = {1, 1, 1};
  const uint32_t one = 1, three = 3, five = 5, seven = 7, wide[] = {13, 0, 1};
  const MeshNumberInput left[] = {
      {.numerator = {1, 1, &one}, .denominator = {1, 3, wide}},
      {.numerator = {1, 1, &one}, .denominator = {1, 1, &three}},
      {.numerator = {1, 1, &one}, .denominator = {1, 1, &five}},
      {.numerator = {1, 1, &one}, .denominator = {1, 1, &seven}},
  };
  const MeshNumberInput right[4] = {[0] = {.numerator = {1, 1, &one}}, [2] = {.numerator = {1, 1, &one}}};
  const MeshTtInput a = {MESH_DOMAIN_Q, ids, dims, ranks, 2, left, 4}, b = {MESH_DOMAIN_Q, ids, dims, ranks, 2, right, 4};
  MeshContext *ctx = NULL;
  assert(mesh_context_create(NULL, &ctx) == MESH_OK);
  MeshValue *lhs = NULL, *rhs = NULL, *out = NULL;
  assert(mesh_value_import(ctx, "function.tt@1", &a, sizeof a, &lhs) == MESH_OK);
  assert(mesh_value_import(ctx, "function.tt@1", &b, sizeof b, &rhs) == MESH_OK);
  const MeshValue *args[] = {lhs, rhs};
  assert(mesh_call_specialist(ctx, "S18.tt.contract.v1", &tt_q_contract, args, 2, NULL, &out) == MESH_OK);
  tt_q_check_text(ctx, out, "1/92233720368547758145");
  mesh_value_release(out);
  mesh_value_release(rhs);
  mesh_value_release(lhs);
  assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_tt_q_mixed_rank(void) {
  const uint32_t primes[DISCRETE_AXES] = {11, 13, 17};
  uint32_t denominators[2][DISCRETE_AXES], magnitudes[2][DISCRETE_TT_COEFFICIENTS];
  MeshNumberInput numbers[2][DISCRETE_TT_COEFFICIENTS];
  int64_t lifted[2][DISCRETE_TT_COEFFICIENTS];
  int64_t scale = 1;
  for (size_t side = 0; side < 2; ++side) {
    for (size_t a = 0; a < DISCRETE_AXES; ++a) {
      const uint32_t p = primes[a];
      denominators[side][a] = side ? p : p * p;
      scale *= denominators[side][a];
    }
    for (size_t i = 0; i < DISCRETE_TT_COEFFICIENTS; ++i) {
      const size_t axis = i < 4 ? 0 : i < 16 ? 1 : 2;
      const int64_t value = discrete_cores[side][i] * (i % 2 ? primes[axis] : 1);
      lifted[side][i] = value;
      magnitudes[side][i] = (uint32_t)(value < 0 ? -value : value);
      numbers[side][i] = (MeshNumberInput){
          .numerator = {(value > 0) - (value < 0), value ? 1u : 0u, value ? &magnitudes[side][i] : NULL},
          .denominator = {1, 1, &denominators[side][axis]},
      };
    }
  }
  int64_t entries[DISCRETE_CELLS], total = 0;
  for (size_t slot = 0; slot < DISCRETE_CELLS; ++slot) {
    uint64_t point[DISCRETE_AXES];
    discrete_coordinates(slot, point);
    int64_t values[2] = {0};
    for (size_t side = 0; side < 2; ++side)
      for (size_t r = 0; r < 2; ++r)
        for (size_t s = 0; s < 2; ++s)
          values[side] += lifted[side][2 * point[0] + r] * lifted[side][4 + 6 * r + 2 * point[1] + s] *
                          lifted[side][16 + 2 * s + point[2]];
    entries[slot] = values[0] * values[1];
    total += entries[slot];
  }
  for (size_t observed = 0; observed < 2; ++observed) {
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = 500000000;
    cfg.budget.max_rank = observed ? 4 : 2;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    MeshValue *train[2] = {NULL, NULL};
    for (size_t side = 0; side < 2; ++side) {
      const MeshTtInput schema = {MESH_DOMAIN_Q, discrete_axes, discrete_shape, discrete_ranks, DISCRETE_AXES,
                                  numbers[side], DISCRETE_TT_COEFFICIENTS};
      assert(mesh_value_import(ctx, "function.tt@1", &schema, sizeof schema, &train[side]) == MESH_OK);
    }
    const MeshValue *in[] = {train[0], train[1]};
    if (!observed) {
      MeshValue *out = NULL;
      assert(mesh_call_specialist(ctx, "S18.tt.contract.v1", &tt_q_contract, in, 2, NULL, &out) == MESH_OK);
      check_tensor_scalar(ctx, out, MESH_DOMAIN_Q, total, scale);
      out = NULL;
      assert(mesh_call(ctx, &tt_q_contract, in, 2, NULL, &out) == MESH_OK);
      check_tensor_scalar(ctx, out, MESH_DOMAIN_Q, total, scale);
    }
    MeshNodeId roots[2];
    MeshGraph *graph = f01_graph(ctx, roots);
    const size_t noutputs = observed + 1;
    assert(mesh_graph_set_outputs(graph, roots, noutputs) == MESH_OK);
    MeshPlan *plan = NULL;
    assert(mesh_plan_compile(ctx, graph, in, 2, NULL, &plan) == MESH_OK);
    MeshBlob explain = {0};
    assert(mesh_plan_explain(ctx, plan, &explain) == MESH_OK);
    assert((strstr(explain.data, "fusion=F01") != NULL) == !observed);
    mesh_blob_release(ctx, &explain);
    MeshValue *out[2] = {NULL, NULL};
    assert(mesh_plan_run(ctx, plan, in, 2, out, noutputs) == MESH_OK);
    check_tensor_scalar(ctx, out[0], MESH_DOMAIN_Q, total, scale);
    mesh_plan_release(plan);
    if (observed) {
      for (size_t slot = 0; slot < DISCRETE_CELLS; ++slot) {
        uint64_t point[DISCRETE_AXES];
        discrete_coordinates(slot, point);
        check_tensor_scalar(ctx, tensor_at(ctx, out[1], NULL, point, DISCRETE_AXES), MESH_DOMAIN_Q,
                            entries[slot], scale);
      }
      mesh_value_release(out[1]);
    } else {
      plan = NULL;
      MeshPolicy policy = mesh_policy_default();
      policy.disable_fusion = true;
      assert(mesh_plan_compile(ctx, graph, in, 2, &policy, &plan) == MESH_BUDGET && !plan);
    }
    mesh_graph_release(graph);
    mesh_value_release(train[1]);
    mesh_value_release(train[0]);
    assert(mesh_context_destroy(ctx) == MESH_OK);
  }
}

static void check_tt_q_growth(void) {
  const MeshConfig config = mesh_config_default();
  const size_t lengths[] = {4, 8, TT_Q_AXES};
  TtQTrial largest[3];
  for (size_t i = 0; i < sizeof lengths / sizeof *lengths; ++i) {
    for (TtQRoute route = TT_Q_PIN; route <= TT_Q_FUSED; ++route) {
      TtQTrial measured;
      assert(tt_q_growth_trial(config, lengths[i], route, 0, true, &measured) == MESH_OK);
      if (lengths[i] == TT_Q_AXES) largest[route] = measured;
    }
  }
  assert(tt_q_growth_trial(config, TT_Q_AXES, TT_Q_UNFUSED, 0, true, NULL) == MESH_OK);
  assert(tt_q_growth_trial(config, TT_Q_AXES, TT_Q_OBSERVED, 0, true, NULL) == MESH_OK);
  size_t failures = 0;
  for (TtQRoute route = TT_Q_PIN; route <= TT_Q_FUSED; route += 2) {
    TtQTrial measured;
    assert(tt_q_growth_trial(config, 8, route, 0, false, &measured) == MESH_OK && measured.allocations > 0);
    for (size_t i = 1; i <= measured.allocations; ++i)
      tt_q_growth_trial(config, 8, route, i, false, NULL);
    failures += measured.allocations;
  }
  for (TtQRoute route = TT_Q_PIN; route <= TT_Q_FUSED; ++route) {
    bool work_ran, width_ran;
    const size_t min_work = tt_q_growth_cap(route, largest[route].after.charged_work, false, &work_ran);
    const size_t min_width = tt_q_growth_cap(route, 256, true, &width_ran);
    printf("12-axis Q TT contraction method %d accepted %zu work, %zu bits; refused adjacent caps at %s/%s.\n",
           (int)route, min_work, min_width, work_ran ? "call" : "compile", width_ran ? "call" : "compile");
  }
  printf("Q TT denominator growth passed %zu allocation failures across pinned and fused routes.\n", failures);
  check_tt_q_replay();
  check_tt_q_wide_input();
  check_tt_q_mixed_rank();
}

enum { FILL_AXES = 4, FILL_N = 8, FILL_SHARED = 12, FILL_CORES = 128, FILL_PRODUCT_CORES = 360 };
static const uint64_t fill_ids[][FILL_AXES] = {{91, 13, 28, 52}, {77, 26, 2, 99}, {14, 37, 65, 7}};
static const uint64_t fill_dims[][FILL_AXES] = {{2, 1, 2, 2}, {2, 2, 3, 1}, {2, 2, 1, 2}};
static const uint64_t fill_a_ranks[] = {1, 3, 2, 3, 1};
static const uint64_t fill_b_ranks[][FILL_AXES + 1] = {{1, 2, 4, 4, 1}, {1, 4, 2, 4, 1}};
static const uint32_t fill_divisors[][FILL_AXES] = {{2, 3, 2, 3}, {3, 2, 3, 2}};
static const MeshRequest fill_compose = {"linear.compose", NULL, 0};
static const MeshRequest fill_apply = {"linear.apply", NULL, 0};
static const MeshRequest fill_contract = {"function.contract", NULL, 0};

typedef struct {
  const uint64_t *ranks[2];
  size_t offsets[2][FILL_AXES], counts[2];
  int64_t cores[2][FILL_CORES];
  uint64_t product_ranks[FILL_AXES + 1];
  int64_t matrix[FILL_N][FILL_N];
} FillFixture;

static void fill_coordinates(size_t ordinal, const uint64_t *shape, uint64_t *coordinate) {
  for (size_t a = FILL_AXES; a-- > 0;) {
    coordinate[a] = ordinal % shape[a];
    ordinal /= shape[a];
  }
}

/* Enumerate all paths through the original uneven-rank cores. Apply the
 * ordinary dense matrix product only after both operators are expanded. */
static int64_t fill_mpo_entry(const uint64_t *r, const uint64_t *rows, const uint64_t *cols, const size_t *offsets,
                              const int64_t *cores, size_t row, size_t column) {
  uint64_t x[FILL_AXES], y[FILL_AXES];
  fill_coordinates(row, rows, x);
  fill_coordinates(column, cols, y);
  int64_t total = 0;
  for (size_t a = 0; a < r[1]; ++a)
    for (size_t b = 0; b < r[2]; ++b)
      for (size_t c = 0; c < r[3]; ++c) {
        const size_t p[] = {0, a, b, c, 0};
        int64_t path = 1;
        for (size_t k = 0; k < FILL_AXES; ++k) {
          const size_t entry = ((p[k] * rows[k] + x[k]) * cols[k] + y[k]) * r[k + 1] + p[k + 1];
          path *= cores[offsets[k] + entry];
        }
        total += path;
      }
  return total;
}

static void fill_dense_product(FillFixture *f) {
  int64_t a[FILL_N][FILL_SHARED], b[FILL_SHARED][FILL_N];
  for (size_t i = 0; i < FILL_N; ++i)
    for (size_t j = 0; j < FILL_SHARED; ++j)
      a[i][j] = fill_mpo_entry(f->ranks[0], fill_dims[2], fill_dims[1], f->offsets[0], f->cores[0], i, j);
  for (size_t i = 0; i < FILL_SHARED; ++i)
    for (size_t j = 0; j < FILL_N; ++j)
      b[i][j] = fill_mpo_entry(f->ranks[1], fill_dims[1], fill_dims[0], f->offsets[1], f->cores[1], i, j);
  for (size_t i = 0; i < FILL_N; ++i)
    for (size_t j = 0; j < FILL_N; ++j) {
      f->matrix[i][j] = 0;
      for (size_t k = 0; k < FILL_SHARED; ++k)
        f->matrix[i][j] += a[i][k] * b[k][j];
    }
}

static FillFixture fill_fixture(size_t variant) {
  FillFixture f = {.ranks = {fill_a_ranks, fill_b_ranks[variant]}};
  for (size_t k = 0; k <= FILL_AXES; ++k)
    f.product_ranks[k] = f.ranks[0][k] * f.ranks[1][k];
  for (size_t side = 0; side < 2; ++side) {
    for (size_t k = 0; k < FILL_AXES; ++k) {
      f.offsets[side][k] = f.counts[side];
      const size_t n = (size_t)(fill_dims[2 - side][k] * fill_dims[1 - side][k] * f.ranks[side][k] * f.ranks[side][k + 1]);
      assert(n <= FILL_CORES - f.counts[side]);
      for (size_t i = 0; i < n; ++i) {
        const size_t j = f.counts[side]++;
        f.cores[side][j] = (int64_t)((13 * j + i / 4 + 7 * side + 3 * variant) % 5) - 2;
      }
    }
  }
  fill_dense_product(&f);
  return f;
}

static MeshValue *fill_mpo(MeshContext *ctx, const FillFixture *f, MeshDomain domain, size_t side) {
  MeshValue *value = NULL;
  const size_t out = 2 - side, in = 1 - side;
  if (domain == MESH_DOMAIN_Z) {
    const MeshMpoI64Input input = {fill_ids[out], fill_ids[in], fill_dims[out], fill_dims[in], f->ranks[side],
                                   FILL_AXES, f->cores[side], f->counts[side]};
    assert(mesh_value_import(ctx, "linear.mpo@1", &input, sizeof input, &value) == MESH_OK);
  } else {
    const uint32_t magnitudes[] = {1, 2};
    MeshNumberInput entries[FILL_CORES];
    for (size_t k = 0; k < FILL_AXES; ++k) {
      const size_t end = k + 1 == FILL_AXES ? f->counts[side] : f->offsets[side][k + 1];
      for (size_t i = f->offsets[side][k]; i < end; ++i) {
        const int64_t v = f->cores[side][i];
        const size_t m = (size_t)(v < 0 ? -v : v);
        entries[i] = (MeshNumberInput){.numerator = {(v > 0) - (v < 0), m ? 1u : 0u, m ? &magnitudes[m - 1] : NULL},
                                       .denominator = {1, 1, &fill_divisors[side][k]}};
      }
    }
    const MeshMpoInput input = {domain, fill_ids[out], fill_ids[in], fill_dims[out], fill_dims[in], f->ranks[side],
                                FILL_AXES, entries, f->counts[side]};
    assert(mesh_value_import(ctx, "linear.mpo@1", &input, sizeof input, &value) == MESH_OK);
  }
  return value;
}

static MeshApiStatus fill_compose_call(MeshContext *ctx, const MeshValue *const *in, bool routed, MeshValue **out) {
  return routed ? mesh_call(ctx, &fill_compose, in, 2, NULL, out) :
                  mesh_call_specialist(ctx, "S19.mpo.compose.v1", &fill_compose, in, 2, NULL, out);
}

static void fill_check_layout(MeshContext *ctx, const FillFixture *f, const MeshValue *product) {
  const int64_t zeros[FILL_PRODUCT_CORES] = {0};
  size_t count = 0;
  for (size_t i = 0; i < FILL_AXES; ++i) {
    count += (size_t)(fill_dims[2][i] * fill_dims[0][i] * f->product_ranks[i] * f->product_ranks[i + 1]);
    check_tensor_axis(product, "input", i, fill_ids[0][i], fill_dims[0][i]);
    check_tensor_axis(product, "output", i, fill_ids[2][i], fill_dims[2][i]);
  }
  assert(count == 288 || count == FILL_PRODUCT_CORES);
  MeshValue *layout = NULL;
  const MeshMpoI64Input schema = {fill_ids[2], fill_ids[0], fill_dims[2], fill_dims[0], f->product_ranks,
                                  FILL_AXES, zeros, count};
  assert(mesh_value_import(ctx, "linear.mpo@1", &schema, sizeof schema, &layout) == MESH_OK);
  MeshValueInfo actual, expected;
  assert(mesh_value_describe(product, &actual) == MESH_OK && mesh_value_describe(layout, &expected) == MESH_OK);
  assert(actual.rank_upper == 12 && actual.stored_bytes == expected.stored_bytes);
  mesh_value_release(layout);
}

static MeshValue *fill_basis(MeshContext *ctx, MeshDomain domain, size_t ordinal) {
  const uint64_t ranks[] = {1, 1, 1, 1, 1};
  uint64_t at[FILL_AXES];
  int64_t local[7] = {0};
  const uint32_t one = 1;
  MeshNumberInput entries[7] = {0};
  fill_coordinates(ordinal, fill_dims[0], at);
  for (size_t a = 0, offset = 0; a < FILL_AXES; ++a) {
    const size_t i = offset + (size_t)at[a];
    local[i] = 1;
    entries[i].numerator = (MeshIntegerInput){1, 1, &one};
    entries[i].interval = (MeshInterval){1, 1};
    offset += (size_t)fill_dims[0][a];
  }
  MeshValue *basis = NULL;
  if (domain == MESH_DOMAIN_Z) {
    const MeshTtI64Input input = {fill_ids[0], fill_dims[0], ranks, FILL_AXES, local, 7};
    assert(mesh_value_import(ctx, "function.tt@1", &input, sizeof input, &basis) == MESH_OK);
  } else {
    const MeshTtInput input = {domain, fill_ids[0], fill_dims[0], ranks, FILL_AXES, entries, 7};
    assert(mesh_value_import(ctx, "function.tt@1", &input, sizeof input, &basis) == MESH_OK);
  }
  return basis;
}

static void fill_check_matrix(const FillFixture *f, MeshDomain domain, bool routed) {
  /* Rational evaluation reserves generic width work for the observed train.
   * Give each rational observation its own work budget on 32-bit hosts. */
  const bool rational = domain == MESH_DOMAIN_Q;
  const size_t batches = rational ? FILL_N * FILL_N : 1;
  MeshConfig config = mesh_config_default();
  config.budget.work_units = UINT32_C(4000000000);
  config.budget.max_rank = 12;
  for (size_t batch = 0; batch < batches; ++batch) {
    const size_t first_row = rational ? batch % FILL_N : 0;
    const size_t last_row = rational ? first_row + 1 : FILL_N;
    const size_t first_col = rational ? batch / FILL_N : 0;
    const size_t last_col = rational ? first_col + 1 : FILL_N;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *left = fill_mpo(ctx, f, domain, 0), *right = fill_mpo(ctx, f, domain, 1);
    const MeshValue *operands[] = {left, right};
    MeshValue *product = NULL;
    assert(fill_compose_call(ctx, operands, routed, &product) == MESH_OK);
    fill_check_layout(ctx, f, product);
    mesh_value_release(right);
    mesh_value_release(left);
    for (size_t column = first_col; column < last_col; ++column) {
      MeshValue *basis = fill_basis(ctx, domain, column);
      const MeshValue *args[] = {product, basis};
      MeshValue *action = tensor_registration_call(ctx, "S19.mpo.apply.v1", &fill_apply, args, 2, NULL);
      mesh_value_release(basis);
      for (size_t row = first_row; row < last_row; ++row) {
        uint64_t point[FILL_AXES];
        fill_coordinates(row, fill_dims[2], point);
        check_tensor_scalar(ctx, tensor_at(ctx, action, NULL, point, FILL_AXES), domain,
                            f->matrix[row][column], domain == MESH_DOMAIN_Q ? 1296 : 1);
      }
      mesh_value_release(action);
    }
    mesh_value_release(product);
    assert(mesh_context_destroy(ctx) == MESH_OK);
  }
}

static MeshApiStatus fill_cap_trial(const FillFixture *f, const MeshConfig *config, bool routed,
                                    MeshAccounting *imported, MeshAccounting *after) {
  MeshContext *ctx = NULL;
  assert(mesh_context_create(config, &ctx) == MESH_OK);
  MeshValue *a = fill_mpo(ctx, f, MESH_DOMAIN_Q, 0), *b = fill_mpo(ctx, f, MESH_DOMAIN_Q, 1);
  const MeshValue *args[] = {a, b};
  const MeshAccounting before = mesh_context_usage(ctx);
  MeshValue *out = a;
  const MeshApiStatus status = fill_compose_call(ctx, args, routed, &out);
  const MeshAccounting end = mesh_context_usage(ctx);
  if (imported) *imported = before;
  if (after) *after = end;
  if (status == MESH_OK) {
    assert(out != a);
    mesh_value_release(out);
  } else {
    assert(status == MESH_BUDGET && out == a);
    assert(end.live_bytes == before.live_bytes && end.emitted_bytes == before.emitted_bytes);
    assert(end.charged_work >= before.charged_work);
  }
  mesh_value_release(b);
  mesh_value_release(a);
  assert(mesh_context_destroy(ctx) == MESH_OK);
  return status;
}

static void fill_check_caps(const FillFixture *f, size_t variant, bool routed) {
  MeshConfig config = mesh_config_default();
  MeshAccounting before, after;
  config.budget.max_rank = 11;
  assert(fill_cap_trial(f, &config, routed, NULL, NULL) == MESH_BUDGET);
  config.budget.max_rank = 12;
  assert(fill_cap_trial(f, &config, routed, &before, &after) == MESH_OK);
  config.budget.work_units = after.charged_work;
  assert(fill_cap_trial(f, &config, routed, NULL, NULL) == MESH_OK);
  --config.budget.work_units;
  assert(fill_cap_trial(f, &config, routed, NULL, NULL) == MESH_BUDGET);
  config.budget.work_units = mesh_config_default().budget.work_units;
  size_t lo = before.peak_bytes, hi = config.budget.live_bytes;
  config.budget.live_bytes = lo;
  assert(fill_cap_trial(f, &config, routed, NULL, NULL) == MESH_BUDGET);
  while (hi - lo > 1) {
    config.budget.live_bytes = lo + (hi - lo) / 2;
    if (fill_cap_trial(f, &config, routed, NULL, NULL) == MESH_OK)
      hi = config.budget.live_bytes;
    else
      lo = config.budget.live_bytes;
  }
  config.budget.live_bytes = hi;
  assert(fill_cap_trial(f, &config, routed, NULL, NULL) == MESH_OK);
  --config.budget.live_bytes;
  assert(fill_cap_trial(f, &config, routed, NULL, NULL) == MESH_BUDGET);
  printf("Uneven MPO composition %zu %s passed adjacent caps at %zu work and %zu live bytes.\n",
         variant, routed ? "router" : "pin", after.charged_work, hi);
}

static void fill_train_dense(const uint64_t *shape, const uint64_t *r, const int64_t *cells, int64_t *dense,
                            size_t entries) {
  size_t offsets[FILL_AXES] = {0};
  for (size_t a = 1; a < FILL_AXES; ++a)
    offsets[a] = offsets[a - 1] + (size_t)(r[a - 1] * shape[a - 1] * r[a]);
  for (size_t i = 0; i < entries; ++i) {
    uint64_t coordinate[FILL_AXES];
    fill_coordinates(i, shape, coordinate);
    dense[i] = 0;
    for (size_t a = 0; a < r[1]; ++a)
      for (size_t b = 0; b < r[2]; ++b)
        for (size_t c = 0; c < r[3]; ++c) {
          const size_t lane[] = {0, a, b, c, 0};
          int64_t product = 1;
          for (size_t k = 0; k < FILL_AXES; ++k)
            product *= cells[offsets[k] + (lane[k] * shape[k] + coordinate[k]) * r[k + 1] + lane[k + 1]];
          dense[i] += product;
        }
  }
}

static void fill_check_f02(const FillFixture *f, bool observed) {
  const uint64_t signal_ranks[] = {1, 2, 1, 2, 1}, observer_ranks[] = {1, 2, 2, 1, 1};
  const int64_t signal[] = {1, 0, -2, 1, 1, 2, 1, -1, 2, 0, 1, 1, -1, 2};
  const int64_t observer[] = {2, 1, 1, -1, 1, 2, -1, 1, 1, 0, 2, -2, 1, -1, 1, 2};
  int64_t input[FILL_N], u[FILL_N], expected[FILL_N] = {0}, total = 0;
  fill_train_dense(fill_dims[0], signal_ranks, signal, input, FILL_N);
  fill_train_dense(fill_dims[2], observer_ranks, observer, u, FILL_N);
  for (size_t row = 0; row < FILL_N; ++row) {
    for (size_t col = 0; col < FILL_N; ++col)
      expected[row] += f->matrix[row][col] * input[col];
    total += u[row] * expected[row];
  }

  MeshConfig config = mesh_config_default();
  config.budget.work_units = UINT32_C(1000000000);
  config.budget.max_rank = observed ? 24 : 23;
  MeshContext *ctx = NULL;
  assert(mesh_context_create(&config, &ctx) == MESH_OK);
  MeshValue *left = fill_mpo(ctx, f, MESH_DOMAIN_Z, 0), *right = fill_mpo(ctx, f, MESH_DOMAIN_Z, 1);
  const MeshValue *matrices[] = {left, right};
  MeshValue *product = tensor_registration_call(ctx, "S19.mpo.compose.v1", &fill_compose, matrices, 2, NULL);
  mesh_value_release(right);
  mesh_value_release(left);

  const MeshTtI64Input x = {fill_ids[0], fill_dims[0], signal_ranks, FILL_AXES, signal, sizeof signal / sizeof *signal};
  const MeshTtI64Input y = {fill_ids[2], fill_dims[2], observer_ranks, FILL_AXES, observer, sizeof observer / sizeof *observer};
  MeshValue *v = NULL, *w = NULL, *wrong = NULL;
  assert(mesh_value_import(ctx, "function.tt@1", &x, sizeof x, &v) == MESH_OK);
  assert(mesh_value_import(ctx, "function.tt@1", &y, sizeof y, &w) == MESH_OK);
  const uint64_t reordered[] = {fill_ids[0][2], fill_ids[0][1], fill_ids[0][0], fill_ids[0][3]};
  MeshTtI64Input invalid = x;
  invalid.axis_ids = reordered;
  assert(mesh_value_import(ctx, "function.tt@1", &invalid, sizeof invalid, &wrong) == MESH_OK);
  const MeshValue *in[] = {w, product, v};
  MeshGraph *graph = NULL;
  MeshPlan *plan = NULL;
  MeshNodeId slots[3], roots[2];
  assert(mesh_graph_create(ctx, &graph) == MESH_OK);
  for (size_t i = 0; i < 3; ++i) assert(mesh_graph_input(graph, i, &slots[i]) == MESH_OK);
  assert(mesh_graph_add(graph, &fill_apply, slots + 1, 2, &roots[1]) == MESH_OK);
  const MeshNodeId args[] = {slots[0], roots[1]};
  assert(mesh_graph_add(graph, &fill_contract, args, 2, &roots[0]) == MESH_OK);
  const size_t count = observed ? 2 : 1;
  assert(mesh_graph_set_outputs(graph, roots, count) == MESH_OK);
  assert(mesh_plan_compile(ctx, graph, in, 3, NULL, &plan) == MESH_OK);
  MeshBlob explain = {0};
  assert(mesh_plan_explain(ctx, plan, &explain) == MESH_OK);
  assert((strstr(explain.data, "fusion=F02") != NULL) == !observed);
  mesh_blob_release(ctx, &explain);

  const MeshValue *stale[] = {w, product, wrong};
  MeshValue *out[] = {w, v};
  const MeshAccounting before = mesh_context_usage(ctx);
  assert(mesh_plan_run(ctx, plan, stale, 3, out, count) == MESH_STALE_PLAN && out[0] == w && out[1] == v);
  assert(mesh_context_usage(ctx).live_bytes == before.live_bytes && mesh_context_usage(ctx).emitted_bytes == before.emitted_bytes);
  assert(mesh_plan_run(ctx, plan, in, 3, out, count) == MESH_OK);
  check_tensor_scalar(ctx, out[0], MESH_DOMAIN_Z, total, 1);
  if (observed) {
    MeshValueInfo info;
    assert(mesh_value_describe(out[1], &info) == MESH_OK && info.rank_upper == 24);
    for (size_t i = 0; i < FILL_N; ++i) {
      uint64_t point[FILL_AXES];
      fill_coordinates(i, fill_dims[2], point);
      check_tensor_scalar(ctx, tensor_at(ctx, out[1], NULL, point, FILL_AXES), MESH_DOMAIN_Z, expected[i], 1);
    }
    mesh_value_release(out[1]);
  } else {
    const MeshValue *apply_args[] = {product, v};
    MeshValue *unchanged = v;
    const MeshAccounting limits = mesh_context_usage(ctx);
    assert(mesh_call(ctx, &fill_apply, apply_args, 2, NULL, &unchanged) == MESH_BUDGET && unchanged == v);
    assert(mesh_context_usage(ctx).live_bytes == limits.live_bytes && mesh_context_usage(ctx).emitted_bytes == limits.emitted_bytes);
    MeshPlan *absent = NULL;
    MeshPolicy policy = mesh_policy_default();
    policy.disable_fusion = true;
    assert(mesh_plan_compile(ctx, graph, in, 3, &policy, &absent) == MESH_BUDGET && absent == NULL);
    assert(mesh_graph_set_outputs(graph, roots, 2) == MESH_OK);
    assert(mesh_plan_compile(ctx, graph, in, 3, NULL, &absent) == MESH_BUDGET && absent == NULL);
  }

  mesh_plan_release(plan);
  mesh_graph_release(graph);
  mesh_value_release(wrong);
  mesh_value_release(w);
  mesh_value_release(v);
  mesh_value_release(product);
  assert(mesh_context_destroy(ctx) == MESH_OK);
}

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

int main(void) {
  check_malformed_mpo_imports();
  check_rectangular_operator_caps();
  check_tensor_registration_faults();
  check_discrete_tensor_import_faults();
  check_discrete_tensor_fusions();
  check_f02_allocation_failures();
  check_small_q_mpo_composition();
  check_mixed_arity_operator_growth();
  check_uneven_mpo_fill();
  check_enclosed_uneven_mpo();
  check_f02_growth();
  check_fixed_tt_width();
  const MeshDomain operator_domains[] = {MESH_DOMAIN_Z, MESH_DOMAIN_Q, MESH_DOMAIN_INTERVAL};
  for (size_t d = 0; d < sizeof operator_domains / sizeof *operator_domains; ++d) {
    check_rectangular_operator(false, operator_domains[d]);
    check_rectangular_operator(true, operator_domains[d]);
  }
  const MeshDomain train_domains[] = {MESH_DOMAIN_Z, MESH_DOMAIN_BOOL, MESH_DOMAIN_NAT, MESH_DOMAIN_Q, MESH_DOMAIN_INTERVAL};
  for (size_t d = 0; d < sizeof train_domains / sizeof *train_domains; ++d) check_typed_tt(train_domains[d]);
  check_f01();
  check_long_enclosed_contraction();
  check_tt_q_growth();
  check_f03();
  check_rational_f02();
  check_cp_bridge_domains();
  check_small_rational_cp_bridge();
  check_rectangular_mpo_bridge();
  check_interval_mpo_bridge();
  check_tensor_bridge_limits();
  check_rational_mpo_bridge();
  check_probability_bound();
  check_typed_probability(MESH_DOMAIN_Q);
  check_typed_probability(MESH_DOMAIN_INTERVAL);
  MeshContext *ctx = NULL;
  MeshValue *v = NULL, *scalar = NULL;
  const uint64_t ids[] = {3, 7}, dims[] = {2, 2}, ranks[] = {1, 2, 1};
  const int64_t cores[] = {1, 0, 0, 1, 2, 3, 5, 7};
  MeshTtI64Input tt = {ids, dims, ranks, 2, cores, 8};
  MeshConfig config = mesh_config_default();
  /* The unfused probability graph propagates conservative rational widths. */
  config.budget.work_units = SIZE_MAX / 16;
  assert(mesh_context_create(&config, &ctx) == MESH_OK);
  assert(mesh_value_import(ctx, "function.tt@1", &tt, sizeof tt, &v) ==
         MESH_OK);
  const MeshValue *args[] = {v};
  MeshRequest sum = {"function.sum", NULL, 0};
  int64_t got;
  assert(mesh_call(ctx, &sum, args, 1, NULL, &scalar) == MESH_OK);
  assert(mesh_value_get_i64(ctx, scalar, &got) == MESH_OK && got == 17);
  mesh_value_release(scalar);
  const int64_t oracle[] = {2, 3, 5, 7};
  for (uint64_t i = 0; i < 2; i++)
    for (uint64_t j = 0; j < 2; j++) {
      uint64_t idx[] = {i, j};
      MeshAttr a = {.key = "indices",
                    .kind = MESH_ATTR_U64_LIST,
                    .as.u64_list = {idx, 2}};
      MeshRequest req = {"function.evaluate", &a, 1};
      scalar = NULL;
      assert(mesh_call(ctx, &req, args, 1, NULL, &scalar) == MESH_OK);
      assert(mesh_value_get_i64(ctx, scalar, &got) == MESH_OK &&
             got == oracle[2 * i + j]);
      mesh_value_release(scalar);
    }
  const MeshValue *pair[] = {v, v};
  MeshRequest contract = {"function.contract", NULL, 0};
  scalar = NULL;
  assert(mesh_call(ctx, &contract, pair, 2, NULL, &scalar) == MESH_OK);
  assert(mesh_value_get_i64(ctx, scalar, &got) == MESH_OK && got == 87);
  mesh_value_release(scalar);
  MeshValue *transformed = NULL;
  MeshRequest add = {"function.add", NULL, 0},
              mul = {"function.multiply", NULL, 0};
  assert(mesh_call(ctx, &add, pair, 2, NULL, &transformed) == MESH_OK);
  const MeshValue *tr[] = {transformed};
  scalar = NULL;
  assert(mesh_call(ctx, &sum, tr, 1, NULL, &scalar) == MESH_OK);
  assert(mesh_value_get_i64(ctx, scalar, &got) == MESH_OK && got == 34);
  mesh_value_release(scalar);
  mesh_value_release(transformed);
  assert(mesh_call(ctx, &mul, pair, 2, NULL, &transformed) == MESH_OK);
  tr[0] = transformed;
  scalar = NULL;
  assert(mesh_call(ctx, &sum, tr, 1, NULL, &scalar) == MESH_OK);
  assert(mesh_value_get_i64(ctx, scalar, &got) == MESH_OK && got == 87);
  mesh_value_release(scalar);
  mesh_value_release(transformed);
  uint64_t sel_axis[] = {3}, sel_index[] = {1};
  MeshAttr sel[] = {
      {.key = "axes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {sel_axis, 1}},
      {.key = "indices",
       .kind = MESH_ATTR_U64_LIST,
       .as.u64_list = {sel_index, 1}}};
  MeshRequest cond = {"function.condition", sel, 2};
  MeshValue *conditioned = NULL;
  assert(mesh_call(ctx, &cond, args, 1, NULL, &conditioned) == MESH_OK);
  const MeshValue *condargs[] = {conditioned};
  scalar = NULL;
  assert(mesh_call(ctx, &sum, condargs, 1, NULL, &scalar) == MESH_OK);
  assert(mesh_value_get_i64(ctx, scalar, &got) == MESH_OK && got == 12);
  mesh_value_release(scalar);
  mesh_value_release(conditioned);
  sel_axis[0] = 7;
  sel_index[0] = 0;
  conditioned = NULL;
  assert(mesh_call(ctx, &cond, args, 1, NULL, &conditioned) == MESH_OK);
  condargs[0] = conditioned;
  scalar = NULL;
  assert(mesh_call(ctx, &sum, condargs, 1, NULL, &scalar) == MESH_OK);
  assert(mesh_value_get_i64(ctx, scalar, &got) == MESH_OK && got == 7);
  mesh_value_release(scalar);
  mesh_value_release(conditioned);
  const uint64_t ids3[] = {3, 7, 9}, dims3[] = {2, 2, 2},
                 ranks3[] = {1, 1, 1, 1};
  const int64_t core3[] = {2, 3, 5, 7, 11, 13};
  MeshTtI64Input tt3 = {ids3, dims3, ranks3, 3, core3, 6};
  MeshValue *v3 = NULL;
  assert(mesh_value_import(ctx, "function.tt@1", &tt3, sizeof tt3, &v3) ==
         MESH_OK);
  uint64_t sel3[] = {3, 9}, idx3[] = {0, 1};
  MeshAttr attrs3[] = {
      {.key = "axes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {sel3, 2}},
      {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {idx3, 2}}};
  MeshRequest c3 = {"function.condition", attrs3, 2};
  const MeshValue *arg3[] = {v3};
  conditioned = NULL;
  assert(mesh_call(ctx, &c3, arg3, 1, NULL, &conditioned) == MESH_OK);
  condargs[0] = conditioned;
  scalar = NULL;
  assert(mesh_call(ctx, &sum, condargs, 1, NULL, &scalar) == MESH_OK);
  assert(mesh_value_get_i64(ctx, scalar, &got) == MESH_OK && got == 312);
  mesh_value_release(scalar);
  mesh_value_release(conditioned);
  uint64_t all_axes[] = {9, 3, 7}, all_indices[] = {1, 1, 0};
  MeshAttr all_attrs[] = {
      {.key = "axes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {all_axes, 3}},
      {.key = "indices",
       .kind = MESH_ATTR_U64_LIST,
       .as.u64_list = {all_indices, 3}}};
  MeshRequest all_cond = {"function.condition", all_attrs, 2};
  conditioned = NULL;
  assert(mesh_call(ctx, &all_cond, arg3, 1, NULL, &conditioned) == MESH_OK);
  MeshValueInfo scalar_info;
  assert(mesh_value_describe(conditioned, &scalar_info) == MESH_OK &&
         scalar_info.logical_axis_count == 0);
  condargs[0] = conditioned;
  scalar = NULL;
  assert(mesh_call(ctx, &sum, condargs, 1, NULL, &scalar) == MESH_OK);
  assert(mesh_value_get_i64(ctx, scalar, &got) == MESH_OK && got == 195);
  mesh_value_release(scalar);
  MeshAttr no_indices = {
      .key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {NULL, 0}};
  MeshRequest scalar_eval = {"function.evaluate", &no_indices, 1};
  scalar = NULL;
  assert(mesh_call(ctx, &scalar_eval, condargs, 1, NULL, &scalar) == MESH_OK);
  assert(mesh_value_get_i64(ctx, scalar, &got) == MESH_OK && got == 195);
  mesh_value_release(scalar);
  const uint64_t scalar_rank[] = {1};
  const int64_t scalar_value = 3;
  MeshTtI64Input scalar_input = {NULL, NULL, scalar_rank, 0, &scalar_value, 1};
  MeshValue *imported_scalar = NULL;
  assert(mesh_value_import(ctx, "function.tt@1", &scalar_input,
                           sizeof scalar_input, &imported_scalar) == MESH_OK);
  const MeshValue *scalar_pair[] = {conditioned, imported_scalar};
  MeshValue *scalar_tt = NULL;
  assert(mesh_call(ctx, &mul, scalar_pair, 2, NULL, &scalar_tt) == MESH_OK);
  const MeshValue *scalar_tt_arg[] = {scalar_tt};
  scalar = NULL;
  assert(mesh_call(ctx, &sum, scalar_tt_arg, 1, NULL, &scalar) == MESH_OK);
  assert(mesh_value_get_i64(ctx, scalar, &got) == MESH_OK && got == 585);
  mesh_value_release(scalar);
  mesh_value_release(scalar_tt);
  scalar = NULL;
  assert(mesh_call(ctx, &contract, scalar_pair, 2, NULL, &scalar) == MESH_OK);
  assert(mesh_value_get_i64(ctx, scalar, &got) == MESH_OK && got == 585);
  mesh_value_release(scalar);
  scalar_tt = NULL;
  assert(mesh_call(ctx, &add, scalar_pair, 2, NULL, &scalar_tt) == MESH_OK);
  scalar_tt_arg[0] = scalar_tt;
  scalar = NULL;
  assert(mesh_call(ctx, &sum, scalar_tt_arg, 1, NULL, &scalar) == MESH_OK);
  assert(mesh_value_get_i64(ctx, scalar, &got) == MESH_OK && got == 198);
  mesh_value_release(scalar);
  mesh_value_release(scalar_tt);
  const int64_t cp_scalar_coeffs[] = {4, -2};
  MeshCpI64Input cp_scalar = {NULL, NULL, 0, 2, cp_scalar_coeffs, 2};
  MeshValue *cp_scalar_value = NULL, *cp_scalar_tt = NULL;
  assert(mesh_value_import(ctx, "function.cp@1", &cp_scalar, sizeof cp_scalar,
                           &cp_scalar_value) == MESH_OK);
  const MeshValue *cp_scalar_arg[] = {cp_scalar_value};
  MeshRequest scalar_convert = {"convert.tt", NULL, 0};
  assert(mesh_call(ctx, &scalar_convert, cp_scalar_arg, 1, NULL,
                   &cp_scalar_tt) == MESH_OK);
  scalar_tt_arg[0] = cp_scalar_tt;
  scalar = NULL;
  assert(mesh_call(ctx, &sum, scalar_tt_arg, 1, NULL, &scalar) == MESH_OK);
  assert(mesh_value_get_i64(ctx, scalar, &got) == MESH_OK && got == 2);
  mesh_value_release(scalar);
  mesh_value_release(cp_scalar_tt);
  mesh_value_release(cp_scalar_value);
  mesh_value_release(imported_scalar);
  mesh_value_release(conditioned);
  mesh_value_release(v3);
  uint64_t badr[] = {2, 2, 1};
  MeshTtI64Input bad = {ids, dims, badr, 2, cores, 8};
  MeshValue *unchanged = v;
  assert(mesh_value_import(ctx, "function.tt@1", &bad, sizeof bad,
                           &unchanged) == MESH_INVALID &&
         unchanged == v);
  mesh_value_release(v);
  const int64_t factors[] = {1, 2, 3, 4, 2, 0, 1, 1};
  MeshCpI64Input cp = {ids, dims, 2, 2, factors, 8};
  MeshValue *cv = NULL, *converted = NULL;
  assert(mesh_value_import(ctx, "function.cp@1", &cp, sizeof cp, &cv) ==
         MESH_OK);
  const MeshValue *cp_arg[] = {cv};
  MeshRequest convert = {"convert.tt", NULL, 0};
  assert(mesh_call(ctx, &convert, cp_arg, 1, NULL, &converted) == MESH_OK);
  const MeshValue *tt_arg[] = {converted};
  scalar = NULL;
  assert(mesh_call(ctx, &sum, tt_arg, 1, NULL, &scalar) == MESH_OK);
  assert(mesh_value_get_i64(ctx, scalar, &got) == MESH_OK && got == 25);
  mesh_value_release(scalar);
  const int64_t cp_oracle[] = {5, 6, 6, 8};
  for (uint64_t i = 0; i < 2; i++)
    for (uint64_t j = 0; j < 2; j++) {
      uint64_t idx[] = {i, j};
      MeshAttr a = {.key = "indices",
                    .kind = MESH_ATTR_U64_LIST,
                    .as.u64_list = {idx, 2}};
      MeshRequest req = {"function.evaluate", &a, 1};
      scalar = NULL;
      assert(mesh_call(ctx, &req, tt_arg, 1, NULL, &scalar) == MESH_OK);
      assert(mesh_value_get_i64(ctx, scalar, &got) == MESH_OK &&
             got == cp_oracle[2 * i + j]);
      mesh_value_release(scalar);
    }
  mesh_value_release(converted);
  mesh_value_release(cv);
  const uint64_t oneid[] = {3}, onedim[] = {2}, onerank[] = {1, 1};
  MeshNumberInput icore[] = {{.interval = {0.1, 0.1}},
                             {.interval = {0.2, 0.2}}};
  MeshTtInput interval = {
      MESH_DOMAIN_INTERVAL, oneid, onedim, onerank, 1, icore, 2};
  MeshValue *iv = NULL;
  assert(mesh_value_import(ctx, "function.tt@1", &interval, sizeof interval,
                           &iv) == MESH_OK);
  const MeshValue *ia[] = {iv};
  MeshPolicy policy = mesh_policy_default();
  policy.precision = MESH_PRECISION_ENCLOSED;
  scalar = NULL;
  assert(mesh_call(ctx, &sum, ia, 1, &policy, &scalar) == MESH_OK);
  MeshInterval enclosure;
  assert(mesh_value_get_interval(ctx, scalar, &enclosure) == MESH_OK);
  assert(enclosure.lower <= 0.3 && enclosure.upper >= 0.3);
  mesh_value_release(scalar);
  mesh_value_release(iv);
  check_enclosed_f01(ctx);
  const uint32_t one_limb = 1, two_limb = 2, three_limb = 3;
  MeshNumberInput qcore[] = {
      {.numerator = {1, 1, &one_limb}, .denominator = {1, 1, &two_limb}},
      {.numerator = {1, 1, &one_limb}, .denominator = {1, 1, &three_limb}}};
  MeshTtInput rational = {MESH_DOMAIN_Q, oneid, onedim, onerank, 1, qcore, 2};
  MeshValue *qv = NULL;
  assert(mesh_value_import(ctx, "function.tt@1", &rational, sizeof rational,
                           &qv) == MESH_OK);
  const MeshValue *qa[] = {qv};
  scalar = NULL;
  assert(mesh_call(ctx, &sum, qa, 1, NULL, &scalar) == MESH_OK);
  MeshBlob rational_text = {0};
  assert(mesh_value_export(ctx, scalar, "text/canonical", NULL, 0,
                           &rational_text) == MESH_OK);
  assert(strcmp(rational_text.data, "5/6") == 0);
  mesh_blob_release(ctx, &rational_text);
  mesh_value_release(scalar);
  mesh_value_release(qv);
  const uint64_t prob_ranks[] = {1, 1, 1};
  const int64_t weight_cores[] = {1, 3, 2, 1},
                observable_cores[] = {0, 1, 1, 1};
  MeshTtI64Input weights = {ids, dims, prob_ranks, 2, weight_cores, 4};
  MeshTtI64Input observable = {ids, dims, prob_ranks, 2, observable_cores, 4};
  MeshValue *weight = NULL, *obs = NULL, *normal = NULL, *expect = NULL;
  assert(mesh_value_import(ctx, "function.tt@1", &weights, sizeof weights,
                           &weight) == MESH_OK);
  assert(mesh_value_import(ctx, "function.tt@1", &observable, sizeof observable,
                           &obs) == MESH_OK);
  const MeshValue *prob_args[] = {weight, obs};
  MeshRequest expectation = {"distribution.expectation", NULL, 0},
              normalize = {"distribution.normalize", NULL, 0};
  assert(mesh_call(ctx, &expectation, prob_args, 2, NULL, &expect) == MESH_OK);
  MeshBlob expectation_text = {0};
  assert(mesh_value_export(ctx, expect, "text/canonical", NULL, 0,
                           &expectation_text) == MESH_OK);
  assert(strcmp(expectation_text.data, "3/4") == 0);
  mesh_blob_release(ctx, &expectation_text);
  mesh_value_release(expect);

  MeshGraph *probability_graph = NULL;
  assert(mesh_graph_create(ctx, &probability_graph) == MESH_OK);
  MeshNodeId probability_inputs[2], normalized, average;
  assert(mesh_graph_input(probability_graph, 0, &probability_inputs[0]) == MESH_OK);
  assert(mesh_graph_input(probability_graph, 1, &probability_inputs[1]) == MESH_OK);
  assert(mesh_graph_add(probability_graph, &normalize, probability_inputs, 1, &normalized) == MESH_OK);
  const MeshNodeId average_inputs[] = {normalized, probability_inputs[1]};
  assert(mesh_graph_add(probability_graph, &expectation, average_inputs, 2, &average) == MESH_OK);
  assert(mesh_graph_set_outputs(probability_graph, &average, 1) == MESH_OK);
  for (size_t i = 0; i < 2; ++i) {
    MeshPolicy policy = mesh_policy_default();
    policy.disable_fusion = i != 0;
    MeshPlan *plan = NULL;
    MeshApiStatus compile_status = mesh_plan_compile(ctx, probability_graph, prob_args, 2, &policy, &plan);
    if (compile_status != MESH_OK)
      fprintf(stderr, "TT probability graph %zu: %s (%s)\n", i, mesh_status_string(compile_status),
              mesh_context_diagnostic(ctx).message);
    assert(compile_status == MESH_OK);
    MeshBlob explanation = {0};
    assert(mesh_plan_explain(ctx, plan, &explanation) == MESH_OK);
    assert((strstr(explanation.data, "fusion=F05") != NULL) == (i == 0));
    mesh_blob_release(ctx, &explanation);
    assert(mesh_plan_run(ctx, plan, prob_args, 2, &expect, 1) == MESH_OK);
    assert(mesh_value_export(ctx, expect, "text/canonical", NULL, 0, &expectation_text) == MESH_OK);
    assert(strcmp(expectation_text.data, "3/4") == 0);
    mesh_blob_release(ctx, &expectation_text);
    mesh_value_release(expect);
    mesh_plan_release(plan);
  }
  mesh_graph_release(probability_graph);

  assert(mesh_call(ctx, &normalize, prob_args, 1, NULL, &normal) == MESH_OK);
  const MeshValue *normal_args[] = {normal};
  scalar = NULL;
  assert(mesh_call(ctx, &sum, normal_args, 1, NULL, &scalar) == MESH_OK);
  MeshBlob normal_text = {0};
  assert(mesh_value_export(ctx, scalar, "text/canonical", NULL, 0,
                           &normal_text) == MESH_OK);
  assert(strcmp(normal_text.data, "1") == 0 ||
         strcmp(normal_text.data, "1/1") == 0);
  mesh_blob_release(ctx, &normal_text);
  mesh_value_release(scalar);
  mesh_value_release(normal);
  const int64_t signed_cores[] = {-1, 3, 2, 1}, zero_cores[] = {0, 0, 2, 1};
  MeshTtI64Input signed_weights = {ids, dims, prob_ranks, 2, signed_cores, 4},
                 zero_weights = {ids, dims, prob_ranks, 2, zero_cores, 4};
  MeshValue *bad_weight = NULL;
  assert(mesh_value_import(ctx, "function.tt@1", &signed_weights,
                           sizeof signed_weights, &bad_weight) == MESH_OK);
  const MeshValue *bad_args[] = {bad_weight};
  MeshValue *untouched = bad_weight;
  assert(mesh_call(ctx, &normalize, bad_args, 1, NULL, &untouched) ==
             MESH_GUARANTEE &&
         untouched == bad_weight);
  mesh_value_release(bad_weight);
  assert(mesh_value_import(ctx, "function.tt@1", &zero_weights,
                           sizeof zero_weights, &bad_weight) == MESH_OK);
  bad_args[0] = bad_weight;
  untouched = bad_weight;
  assert(mesh_call(ctx, &normalize, bad_args, 1, NULL, &untouched) ==
             MESH_GUARANTEE &&
         untouched == bad_weight);
  mesh_value_release(bad_weight);
  const int64_t rational_obs_values[] = {0, 1};
  MeshTtI64Input rational_obs = {oneid, onedim, onerank, 1, rational_obs_values,
                                 2};
  MeshValue *rq = NULL, *ro = NULL;
  assert(mesh_value_import(ctx, "function.tt@1", &rational, sizeof rational,
                           &rq) == MESH_OK);
  assert(mesh_value_import(ctx, "function.tt@1", &rational_obs,
                           sizeof rational_obs, &ro) == MESH_OK);
  const MeshValue *rational_args[] = {rq, ro};
  expect = NULL;
  assert(mesh_call(ctx, &expectation, rational_args, 2, NULL, &expect) ==
         MESH_OK);
  MeshBlob rat_exp = {0};
  assert(mesh_value_export(ctx, expect, "text/canonical", NULL, 0, &rat_exp) ==
         MESH_OK);
  assert(strcmp(rat_exp.data, "2/5") == 0);
  mesh_blob_release(ctx, &rat_exp);
  mesh_value_release(expect);
  mesh_value_release(ro);
  mesh_value_release(rq);
  const int64_t one_weights[] = {1, 3};
  MeshTtI64Input zi = {oneid, onedim, onerank, 1, one_weights, 2};
  const MeshNumberInput q_observable[] = {
      {.numerator = {.sign = 0}},
      {.numerator = {1, 1, &one_limb}, .denominator = {1, 1, &two_limb}}};
  MeshTtInput qi = {MESH_DOMAIN_Q, oneid, onedim, onerank, 1, q_observable, 2};
  MeshValue *ziv = NULL, *qiv = NULL;
  assert(mesh_value_import(ctx, "function.tt@1", &zi, sizeof zi, &ziv) ==
         MESH_OK);
  assert(mesh_value_import(ctx, "function.tt@1", &qi, sizeof qi, &qiv) ==
         MESH_OK);
  const MeshValue *mixed_args[] = {ziv, qiv};
  expect = NULL;
  assert(mesh_call(ctx, &expectation, mixed_args, 2, NULL, &expect) == MESH_OK);
  MeshBlob mixed_text = {0};
  assert(mesh_value_export(ctx, expect, "text/canonical", NULL, 0,
                           &mixed_text) == MESH_OK);
  assert(strcmp(mixed_text.data, "3/8") == 0);
  mesh_blob_release(ctx, &mixed_text);
  mesh_value_release(expect);
  mesh_value_release(qiv);
  mesh_value_release(ziv);
  const MeshNumberInput interval_weights[] = {{.interval = {1, 1}},
                                              {.interval = {3, 3}}};
  const MeshNumberInput interval_observable[] = {{.interval = {0, 0}},
                                                 {.interval = {1, 1}}};
  MeshTtInput wi = {MESH_DOMAIN_INTERVAL, oneid, onedim, onerank, 1,
                    interval_weights,     2};
  MeshTtInput oi = {MESH_DOMAIN_INTERVAL, oneid, onedim, onerank, 1,
                    interval_observable,  2};
  MeshValue *wiv = NULL, *oiv = NULL;
  assert(mesh_value_import(ctx, "function.tt@1", &wi, sizeof wi, &wiv) ==
         MESH_OK);
  assert(mesh_value_import(ctx, "function.tt@1", &oi, sizeof oi, &oiv) ==
         MESH_OK);
  const MeshValue *interval_args[] = {wiv, oiv};
  expect = NULL;
  assert(mesh_call(ctx, &expectation, interval_args, 2, &policy, &expect) ==
         MESH_OK);
  assert(mesh_value_get_interval(ctx, expect, &enclosure) == MESH_OK &&
         enclosure.lower <= 0.75 && enclosure.upper >= 0.75);
  mesh_value_release(expect);
  normal = NULL;
  assert(mesh_call(ctx, &normalize, interval_args, 1, &policy, &normal) ==
         MESH_OK);
  const MeshValue *interval_normal_args[] = {normal};
  scalar = NULL;
  assert(mesh_call(ctx, &sum, interval_normal_args, 1, &policy, &scalar) ==
         MESH_OK);
  assert(mesh_value_get_interval(ctx, scalar, &enclosure) == MESH_OK &&
         enclosure.lower <= 1 && enclosure.upper >= 1);
  mesh_value_release(scalar);
  mesh_value_release(normal);
  mesh_value_release(oiv);
  mesh_value_release(wiv);
  const MeshNumberInput ambiguous_weights[] = {{.interval = {0, 1}},
                                               {.interval = {0, 1}}};
  MeshTtInput ambiguous = {MESH_DOMAIN_INTERVAL, oneid, onedim, onerank, 1,
                           ambiguous_weights,    2};
  MeshValue *ambiguous_value = NULL;
  assert(mesh_value_import(ctx, "function.tt@1", &ambiguous, sizeof ambiguous,
                           &ambiguous_value) == MESH_OK);
  const MeshValue *ambiguous_args[] = {ambiguous_value};
  untouched = ambiguous_value;
  assert(mesh_call(ctx, &normalize, ambiguous_args, 1, &policy, &untouched) ==
             MESH_GUARANTEE &&
         untouched == ambiguous_value);
  mesh_value_release(ambiguous_value);
  mesh_value_release(obs);
  mesh_value_release(weight);
  const int64_t matrices[] = {1, 0, 0, 2, 3, 0, 0, 4};
  MeshKroneckerI64Input ki = {ids, ids, dims, dims, 2, 1, matrices, 8};
  MeshValue *kv = NULL, *kt = NULL;
  assert(mesh_value_import(ctx, "linear.kronecker_sum@1", &ki, sizeof ki,
                           &kv) == MESH_OK);
  const MeshValue *ka[] = {kv};
  MeshRequest trace = {"linear.trace", NULL, 0},
              transpose = {"linear.transpose", NULL, 0};
  scalar = NULL;
  assert(mesh_call(ctx, &trace, ka, 1, NULL, &scalar) == MESH_OK);
  assert(mesh_value_get_i64(ctx, scalar, &got) == MESH_OK && got == 21);
  mesh_value_release(scalar);
  const int64_t ones[] = {1, 1, 1, 1};
  MeshCpI64Input onecp = {ids, dims, 2, 1, ones, 4};
  MeshValue *onesv = NULL, *applied = NULL;
  assert(mesh_value_import(ctx, "function.cp@1", &onecp, sizeof onecp,
                           &onesv) == MESH_OK);
  const int64_t diagonal_action[] = {3, 4, 6, 8};
  check_f02(ctx, onesv, kv, onesv, 21, dims, 2, diagonal_action, 4);
  const MeshValue *direct_args[] = {onesv, kv, onesv};
  MeshRequest direct = {"linear.contract_applied", NULL, 0};
  scalar = NULL;
  assert(mesh_call(ctx, &direct, direct_args, 3, NULL, &scalar) == MESH_OK);
  assert(mesh_value_get_i64(ctx, scalar, &got) == MESH_OK && got == 21);
  mesh_value_release(scalar);
  const MeshValue *apply_args[] = {kv, onesv};
  MeshRequest apply = {"linear.apply", NULL, 0};
  assert(mesh_call(ctx, &apply, apply_args, 2, NULL, &applied) == MESH_OK);
  const MeshValue *applied_arg[] = {applied};
  scalar = NULL;
  assert(mesh_call(ctx, &sum, applied_arg, 1, NULL, &scalar) == MESH_OK);
  assert(mesh_value_get_i64(ctx, scalar, &got) == MESH_OK && got == 21);
  mesh_value_release(scalar);
  const MeshValue *contract_args[] = {onesv, applied};
  scalar = NULL;
  assert(mesh_call(ctx, &contract, contract_args, 2, NULL, &scalar) == MESH_OK);
  assert(mesh_value_get_i64(ctx, scalar, &got) == MESH_OK && got == 21);
  mesh_value_release(scalar);
  mesh_value_release(applied);
  mesh_value_release(onesv);
  const MeshValue *compose_args[] = {kv, kv};
  MeshRequest compose = {"linear.compose", NULL, 0};
  MeshValue *composed = NULL;
  assert(mesh_call(ctx, &compose, compose_args, 2, NULL, &composed) == MESH_OK);
  const MeshValue *ca[] = {composed};
  scalar = NULL;
  assert(mesh_call(ctx, &trace, ca, 1, NULL, &scalar) == MESH_OK);
  assert(mesh_value_get_i64(ctx, scalar, &got) == MESH_OK && got == 125);
  mesh_value_release(scalar);
  mesh_value_release(composed);
  MeshRequest tompo = {"convert.mpo", NULL, 0};
  MeshValue *bridge = NULL;
  assert(mesh_call(ctx, &tompo, ka, 1, NULL, &bridge) == MESH_OK);
  const MeshValue *ba[] = {bridge};
  scalar = NULL;
  assert(mesh_call(ctx, &trace, ba, 1, NULL, &scalar) == MESH_OK);
  assert(mesh_value_get_i64(ctx, scalar, &got) == MESH_OK && got == 21);
  mesh_value_release(scalar);
  mesh_value_release(bridge);
  assert(mesh_call(ctx, &transpose, ka, 1, NULL, &kt) == MESH_OK);
  const MeshValue *kta[] = {kt};
  scalar = NULL;
  assert(mesh_call(ctx, &trace, kta, 1, NULL, &scalar) == MESH_OK);
  assert(mesh_value_get_i64(ctx, scalar, &got) == MESH_OK && got == 21);
  mesh_value_release(scalar);
  mesh_value_release(kt);
  mesh_value_release(kv);
  const uint64_t mranks[] = {1, 1, 1};
  const int64_t identity[] = {1, 0, 0, 1, 1, 0, 0, 1};
  MeshMpoI64Input mpo = {ids, ids, dims, dims, mranks, 2, identity, 8};
  MeshValue *mv = NULL, *mt = NULL, *mc = NULL, *tv = NULL, *av = NULL;
  assert(mesh_value_import(ctx, "linear.mpo@1", &mpo, sizeof mpo, &mv) ==
         MESH_OK);
  assert(mesh_value_import(ctx, "function.tt@1", &tt, sizeof tt, &tv) ==
         MESH_OK);
  const MeshValue *ma[] = {mv};
  scalar = NULL;
  assert(mesh_call(ctx, &trace, ma, 1, NULL, &scalar) == MESH_OK);
  assert(mesh_value_get_i64(ctx, scalar, &got) == MESH_OK && got == 4);
  mesh_value_release(scalar);
  assert(mesh_call(ctx, &transpose, ma, 1, NULL, &mt) == MESH_OK);
  mesh_value_release(mt);
  const MeshValue *mmargs[] = {mv, mv};
  assert(mesh_call(ctx, &compose, mmargs, 2, NULL, &mc) == MESH_OK);
  mesh_value_release(mc);
  const int64_t identity_action[] = {2, 3, 5, 7};
  check_f02(ctx, tv, mv, tv, 87, dims, 2, identity_action, 4);
  const MeshValue *mdirect[] = {tv, mv, tv};
  scalar = NULL;
  assert(mesh_call(ctx, &direct, mdirect, 3, NULL, &scalar) == MESH_OK);
  assert(mesh_value_get_i64(ctx, scalar, &got) == MESH_OK && got == 87);
  mesh_value_release(scalar);
  const MeshValue *margs[] = {mv, tv};
  assert(mesh_call(ctx, &apply, margs, 2, NULL, &av) == MESH_OK);
  const MeshValue *aa[] = {av};
  scalar = NULL;
  assert(mesh_call(ctx, &sum, aa, 1, NULL, &scalar) == MESH_OK);
  assert(mesh_value_get_i64(ctx, scalar, &got) == MESH_OK && got == 17);
  mesh_value_release(scalar);
  mesh_value_release(av);
  mesh_value_release(tv);
  mesh_value_release(mv);
  const int64_t matrix_one[] = {1, 2, 3, 4}, vec_one[] = {5, 7};
  MeshMpoI64Input one_mpo = {oneid,   oneid, onedim,     onedim,
                             onerank, 1,     matrix_one, 4};
  MeshTtI64Input one_tt = {oneid, onedim, onerank, 1, vec_one, 2};
  assert(mesh_value_import(ctx, "linear.mpo@1", &one_mpo, sizeof one_mpo,
                           &mv) == MESH_OK);
  assert(mesh_value_import(ctx, "function.tt@1", &one_tt, sizeof one_tt, &tv) ==
         MESH_OK);
  const MeshValue *one_ma[] = {mv};
  mt = NULL;
  assert(mesh_call(ctx, &transpose, one_ma, 1, NULL, &mt) == MESH_OK);
  const MeshValue *one_apply[] = {mt, tv};
  av = NULL;
  assert(mesh_call(ctx, &apply, one_apply, 2, NULL, &av) == MESH_OK);
  const MeshValue *one_out[] = {av};
  uint64_t x0[] = {0};
  MeshAttr index0 = {
      .key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {x0, 1}};
  MeshRequest evaluate = {"function.evaluate", &index0, 1};
  scalar = NULL;
  assert(mesh_call(ctx, &evaluate, one_out, 1, NULL, &scalar) == MESH_OK);
  assert(mesh_value_get_i64(ctx, scalar, &got) == MESH_OK && got == 26);
  mesh_value_release(scalar);
  mesh_value_release(av);
  mesh_value_release(mt);
  mesh_value_release(tv);
  mesh_value_release(mv);
  assert(mesh_context_destroy(ctx) == MESH_OK);
  config = mesh_config_default();
  config.budget.work_units = 20000;
  ctx = NULL;
  v = NULL;
  assert(mesh_context_create(&config, &ctx) == MESH_OK);
  assert(mesh_value_import(ctx, "function.tt@1", &tt, sizeof tt, &v) ==
         MESH_OK);
  const MeshValue *limited_args[] = {v};
  MeshValue *unchanged_result = v;
  assert(mesh_call(ctx, &sum, limited_args, 1, NULL, &unchanged_result) ==
             MESH_BUDGET &&
         unchanged_result == v);
  mesh_value_release(v);
  assert(mesh_context_destroy(ctx) == MESH_OK);
  return 0;
}
