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
  /* Each train needs 1 + ceil(log2(6)) + ceil(log2(35)) + 2 = 12 bits.
   * The paired numerator and single mass together need 36 bits. */
  for (size_t cap = 35; cap <= 36; ++cap) {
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
    if (cap == 35) {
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
