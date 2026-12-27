static void check_legacy_routes(MeshContext *ctx)
{
    MeshValue *value = NULL;
    const MeshIntegerAffine left = {9, 1}, right = {5, 5};
    int64_t same = 0;
    for (int64_t x = 0; x < 256; x++) {
        int64_t a = (left.scale * x + left.offset) & 255, b = (right.scale * x + right.offset) & 255;
        same += a == b;
    }
    assert(example_legacy_affine_compare(ctx, &left, &right, 8, NULL, &value) == MESH_OK);
    assert(tuple_i64(ctx, value, 0) == same);
    assert(tuple_i64(ctx, value, 1) == 256 - same);
    const int64_t counterexample = tuple_i64(ctx, value, 2);
    assert(counterexample >= 0 && counterexample < 256);
    assert(((left.scale * counterexample + left.offset) & 255) !=
           ((right.scale * counterexample + right.offset) & 255));
    mesh_value_release(value);

    const MeshGroupedBernoulli group = {3, 2, 0.25};
    const MeshGroupedBernoulliInput biased = {1, &group, 1};
    double mean = 0, second = 0, odds = 0;
    for (unsigned x = 0; x < 8; x++) {
        double p = 1.0;
        unsigned successes = 0;
        for (unsigned i = 0; i < 3; i++) {
            const unsigned truth = (x >> i) & 1;
            successes += truth;
            p *= truth ? 0.25 : 0.75;
        }
        const double result = 1.0 + 2.0 * successes;
        mean += p * result;
        second += p * result * result;
        if (successes & 1)
            odds += p;
    }
    assert(example_grouped_bernoulli_moments(ctx, &biased, NULL, &value) == MESH_OK);
    MeshValue *child = NULL;
    assert(mesh_tuple_get(ctx, value, 0, &child) == MESH_OK);
    expect_enclosed(ctx, child, mean);
    mesh_value_release(child);
    assert(mesh_tuple_get(ctx, value, 1, &child) == MESH_OK);
    expect_enclosed(ctx, child, second - mean * mean);
    mesh_value_release(child);
    mesh_value_release(value);

    const MeshLinearAxisGroup local = {2, {1, 2}, {8, 2}, 1};
    const MeshLinearModel linear = {&local, 1};
    const int operator[2][2] = {{8, 1}, {1, 2}}, factor[] = {1, 2};
    int quadratic = 0, norm = 0;
    for (unsigned i = 0; i < 4; i++) {
        const int vi = factor[i / 2] * factor[i % 2];
        norm += vi * vi;
        for (unsigned j = 0; j < 4; j++) {
            const int vj = factor[j / 2] * factor[j % 2];
            int a = 0;
            if (i % 2 == j % 2)
                a += operator[i / 2][j / 2];
            if (i / 2 == j / 2)
                a += operator[i % 2][j % 2];
            quadratic += vi * a * vj;
        }
    }
    assert(example_product_rayleigh(ctx, &linear, NULL, &value) == MESH_OK);
    expect_enclosed(ctx, value, (double)quadratic / norm);
    mesh_value_release(value);

    MeshNonlinearMap identity = {{0}}, with_flip = {{0}};
    for (unsigned i = 0; i < 16; i++) {
        if ((i & 3) == 3)
            with_flip.mask[i] = 4;
    }
    same = 0;
    for (uint64_t x = 0; x < 256; x++)
        same += apply_parity_map(&identity, x, 8) == apply_parity_map(&with_flip, x, 8);
    assert(example_legacy_xor_compare(ctx, &identity, &with_flip, 8, NULL, &value) == MESH_OK);
    assert(tuple_i64(ctx, value, 0) == same);
    assert(tuple_i64(ctx, value, 1) == 256 - same);
    const uint64_t pivot_witness = (uint64_t)tuple_i64(ctx, value, 2);
    assert(pivot_witness < 256);
    assert(apply_parity_map(&identity, pivot_witness, 8) != apply_parity_map(&with_flip, pivot_witness, 8));
    mesh_value_release(value);

    const MeshProbabilityGroup probability = {3, 0.25};
    const MeshProbabilityModel parity = {&probability, 1};
    assert(example_independent_odd_probability(ctx, &parity, NULL, &value) == MESH_OK);
    expect_enclosed(ctx, value, odds);
    mesh_value_release(value);

    const MeshDynamicsInput dynamics = {5, {1, 2, 3, 4, 4, 7, 7, 7}, 1u << 4};
    assert(example_dynamics_first_hits(ctx, &dynamics, NULL, &value) == MESH_OK);
    for (uint64_t horizon = 0; horizon <= 9; horizon++) {
        int64_t hits = 0;
        for (unsigned initial = 0; initial < 8; initial++) {
            unsigned current = initial;
            for (uint64_t t = 0; t < horizon; t++) {
                current = dynamics.next[current];
                if (((dynamics.events >> current) & 1u) != 0) {
                    hits += INT64_C(1) << dynamics.free_bits;
                    break;
                }
            }
        }
        const MeshAttr request = {.key = "horizon", .kind = MESH_ATTR_U64, .as.u64 = horizon};
        MeshValue *number = run_pinned(ctx, "S06", "dynamics.event_count", value, &request, 1);
        expect_integer(ctx, number, hits);
        mesh_value_release(number);
    }
    mesh_value_release(value);

    const MeshCalculusGroup groups[] = {{2, 2, 4}, {3, 3, -3}};
    const MeshCalculusModel product = {groups, 2};
    double product_at_zero = 1, derivative_at_zero = 0;
    for (size_t g = 0; g < 2; g++) {
        for (uint64_t r = 0; r < groups[g].count; r++) {
            derivative_at_zero = derivative_at_zero * groups[g].base + product_at_zero * groups[g].slope;
            product_at_zero *= groups[g].base;
        }
    }
    assert(example_product_log_derivative(ctx, &product, NULL, &value) == MESH_OK);
    expect_enclosed(ctx, value, derivative_at_zero / product_at_zero);
    mesh_value_release(value);
}

static void check_bounds_endpoint(MeshContext *ctx, const MeshValue *box, uint64_t axis, bool upper, int64_t expected)
{
    const MeshAttr attrs[] = {
        {.key = "axis", .kind = MESH_ATTR_U64, .as.u64 = axis},
        {.key = "upper", .kind = MESH_ATTR_BOOL, .as.boolean = upper}
    };
    MeshValue *number = run_pinned(ctx, "S43", "bounds.endpoint", box, attrs, 2);
    expect_integer(ctx, number, expected);
    mesh_value_release(number);
}
