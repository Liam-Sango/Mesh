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
