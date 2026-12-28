static void check_newton_interpolation(MeshContext *ctx)
{
    const MeshNumberInput zero = {0};
    const uint32_t one = 1, two = 2, three = 3, four = 4, nine = 9;
    const MeshNumberInput node[] = {zero, NUMBER(one), NUMBER(two)};
    const MeshNumberInput val[] = {NUMBER(one), NUMBER(four), NUMBER(nine)};
    const MeshNumericVectorInput nodes = {MESH_DOMAIN_Q, 3, NULL, node};
    const MeshNumericVectorInput values = {MESH_DOMAIN_Q, 3, NULL, val};
    MeshValue *result = NULL;
    assert(example_newton_interpolate(ctx, &nodes, &values, NULL, &result) == MESH_OK);
    const MeshNumberInput eval_at = NUMBER(three);
    MeshValue *point = NULL, *answer = NULL;
    assert(mesh_value_import(ctx, "scalar.rational@1", &eval_at, sizeof eval_at, &point) == MESH_OK);
    const MeshRequest evaluate = {.operation_id = "polynomial.evaluate"};
    const MeshValue *args[] = {result, point};
    assert(mesh_call_specialist(ctx, "S40", &evaluate, args, 2, NULL, &answer) == MESH_OK);
    expect_integer(ctx, answer, (3 + 1) * (3 + 1));
    mesh_value_release(answer);
    mesh_value_release(point);
    mesh_value_release(result);
}

static void check_modular_convolution(MeshContext *ctx)
{
    const uint32_t modulus = 998244353;
    const uint32_t left[] = {modulus - 1, 2, 3}, right[] = {modulus - 2, 5};
    const MeshModularSignalInput a = {3, left}, b = {2, right};
    uint32_t convolution[4] = {0};
    for (size_t i = 0; i < 3; i++) {
        for (size_t j = 0; j < 2; j++)
            convolution[i + j] = (uint32_t)((convolution[i + j] + (uint64_t)left[i] * right[j]) % modulus);
    }
    MeshValue *result = NULL;
    assert(example_modular_convolution(ctx, &a, &b, NULL, &result) == MESH_OK);
    MeshBlob array = {0};
    assert(mesh_value_export(ctx, result, "array/u32", NULL, 0, &array) == MESH_OK);
    assert(array.size == sizeof convolution && memcmp(array.data, convolution, sizeof convolution) == 0);
    mesh_blob_release(ctx, &array);
    mesh_value_release(result);
}

static void check_piecewise_integral(MeshContext *ctx)
{
    const MeshNumberInput zero = {0};
    const uint32_t one = 1, two = 2, three = 3;
    const MeshNumberInput node[] = {zero, NUMBER(one), NUMBER(two)};
    const MeshPolynomialTermInput c0[] = {{0, NUMBER(one)}, {1, NUMBER(two)}},
                                  c1[] = {{0, NUMBER(three)}};
    const MeshUnivariateInput cells[] = {{MESH_DOMAIN_Q, 2, c0}, {MESH_DOMAIN_Q, 1, c1}};
    const MeshPiecewisePolynomialInput piecewise = {MESH_DOMAIN_Q, 2, node, cells};
    MeshValue *result = NULL;
    assert(example_piecewise_integral(ctx, &piecewise, &zero, &node[2], NULL, &result) == MESH_OK);
    expect_integer(ctx, result, (1 + 2 / 2) + 3);
    mesh_value_release(result);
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

static void check_affine_box_hull(MeshContext *ctx)
{
    const MeshNumberInput zero = {0};
    const uint32_t one = 1, two = 2, three = 3;
    const MeshNumberInput negone = {.numerator = {-1, 1, &one}};
    const MeshNumberInput lows[] = {negone, zero}, highs[] = {NUMBER(two), NUMBER(three)};
    const MeshBoxInput bbox = {MESH_DOMAIN_Q, 2, lows, highs};
    const MeshNumberInput coefficients[] = {NUMBER(two), negone}, bias = NUMBER(one);
    const MeshAffineBoundsInput map = {MESH_DOMAIN_Q, 1, 2, coefficients, &bias, 2, 1};
    int lo = 100, hi = -100;
    const int x[] = {-1, 2}, y[] = {0, 3};
    for (size_t i = 0; i < 2; i++) {
        for (size_t j = 0; j < 2; j++) {
            const int out = 2 * x[i] - y[j] + 1;
            if (out < lo)
                lo = out;
            if (out > hi)
                hi = out;
        }
    }
    MeshValue *result = NULL;
    assert(example_affine_box_hull(ctx, &map, &bbox, NULL, &result) == MESH_OK);
    check_bounds_endpoint(ctx, result, 0, false, lo);
    check_bounds_endpoint(ctx, result, 0, true, hi);
    mesh_value_release(result);
}

static void check_affine3_aabb(MeshContext *ctx)
{
    const MeshNumberInput zero = {0};
    const uint32_t one = 1, two = 2, three = 3;
    const MeshNumberInput negone = {.numerator = {-1, 1, &one}};
    const MeshNumberInput corner0[] = {zero, zero, zero},
                          corner1[] = {NUMBER(one), NUMBER(two), NUMBER(three)};
    const MeshBoxInput box3 = {MESH_DOMAIN_Q, 3, corner0, corner1};
    const MeshAffine3Input geometry = {MESH_DOMAIN_Q,
        {NUMBER(two), negone, zero, zero, NUMBER(one), NUMBER(one), negone, zero, NUMBER(one)},
        {NUMBER(one), zero, negone}};
    int64_t range_lo[] = {100, 100, 100}, range_hi[] = {-100, -100, -100};
    for (int i = 0; i < 8; i++) {
        const int64_t xx = i & 1, yy = i & 2, zz = ((i >> 2) & 1) * 3;
        const int64_t out[] = {2 * xx - yy + 1, yy + zz, -xx + zz - 1};
        for (size_t j = 0; j < 3; j++) {
            if (out[j] < range_lo[j])
                range_lo[j] = out[j];
            if (out[j] > range_hi[j])
                range_hi[j] = out[j];
        }
    }
    MeshValue *result = NULL;
    assert(example_affine3_aabb(ctx, &geometry, &box3, NULL, &result) == MESH_OK);
    for (uint64_t j = 0; j < 3; j++) {
        check_bounds_endpoint(ctx, result, j, false, range_lo[j]);
        check_bounds_endpoint(ctx, result, j, true, range_hi[j]);
    }
    mesh_value_release(result);
}
