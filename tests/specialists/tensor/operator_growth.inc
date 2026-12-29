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
          MeshValueInfo result = {0}, expected;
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
