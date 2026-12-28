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
