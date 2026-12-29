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
          expected += (int64_t)f[index[0]] * f[2 + index[1]] * f[4 + index[2]];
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
      MeshValueInfo info = {0};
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
