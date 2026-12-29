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
  MeshValueInfo a, b = {0};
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
  MeshValueInfo actual, expected = {0};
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
