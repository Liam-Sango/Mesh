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
    for (size_t i = 0; i < count; ++i)
      bad[i] = good[i];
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
