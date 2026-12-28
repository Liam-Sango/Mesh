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
