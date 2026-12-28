typedef struct {
    size_t calls, stop, live;
} SymbolicFault;

static void *fault_alloc(void *user, size_t bytes)
{
    SymbolicFault *fault = user;
    if (++fault->calls == fault->stop)
        return NULL;
    void *ptr = malloc(bytes);
    assert(ptr != NULL);
    ++fault->live;
    return ptr;
}

static void *fault_realloc(void *user, void *ptr, size_t bytes)
{
    if (!ptr)
        return fault_alloc(user, bytes);
    SymbolicFault *fault = user;
    if (++fault->calls == fault->stop)
        return NULL;
    void *updated = realloc(ptr, bytes);
    assert(updated != NULL);
    return updated;
}

static void fault_free(void *user, void *ptr)
{
    SymbolicFault *fault = user;
    assert(ptr && fault->live);
    --fault->live;
    free(ptr);
}

static size_t fault_route(const char *implementation, const MeshRequest *request, const char *format,
                          const MeshSymbolicInput *input, size_t count)
{
    SymbolicFault fault = {0};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    config.allocator = (MeshAllocator){&fault, fault_alloc, fault_realloc, fault_free};
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *source = import_symbolic(ctx, format, input);
    const MeshValue *args[] = {source, source};
    const size_t start = fault.calls, live = fault.live;
    MeshValue *result = invoke(ctx, implementation, request, args, count, NULL);
    const size_t allocations = fault.calls - start;
    mesh_value_release(result);
    assert(fault.live == live && allocations > 0);
    for (size_t fault_index = 1; fault_index <= allocations; ++fault_index) {
        fault.stop = fault.calls + fault_index;
        const size_t work = mesh_context_usage(ctx).charged_work;
        rejected(ctx, implementation, request, args, count, NULL, source, MESH_NOMEM);
        assert(fault.calls >= fault.stop && fault.live == live && mesh_context_usage(ctx).charged_work > work);
        fault.stop = 0;
    }
    mesh_value_release(source);
    assert(mesh_context_destroy(ctx) == MESH_OK && fault.live == 0);
    return allocations;
}

static void symbolic_fault_sweeps(void)
{
    const uint64_t axes[] = {17, 19, 31}, supports[] = {1, 7};
    const uint32_t three = 3, five = 5, wide[] = {5, 7, 1};
    const MeshNumberInput coefficients[] = {
        {.numerator = {1, 1, &three}, .denominator = {1, 1, &five}},
        {.numerator = {-1, 3, wide}, .denominator = {1, 1, &three}},
    };
    const MeshSymbolicInput input = {3, 2, axes, supports, coefficients, MESH_DOMAIN_Q};
    const char *poly = "polynomial.boolean_sparse@1", *walsh = "function.walsh@1";
    const MeshRequest forward = {.operation_id = "convert.walsh"};
    const MeshRequest reverse = {.operation_id = "convert.polynomial_boolean"};
    const MeshRequest cp = {.operation_id = "convert.cp"};
    const uint64_t pn[] = {1, 1, 1}, pd[] = {2, 3, 4};
    const MeshAttr attrs[] = {
        {.key = "numerators", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {pn, 3}},
        {.key = "denominators", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {pd, 3}},
    };
    const MeshRequest expectation = {"distribution.expectation", attrs, 2};
    const MeshRequest inner = {.operation_id = "function.inner_mean"};
    size_t faults = fault_route("B07.boolean.walsh.v1", &forward, poly, &input, 1);
    faults += fault_route("B08.walsh.boolean.v1", &reverse, walsh, &input, 1);
    faults += fault_route("B09.boolean.cp.v1", &cp, poly, &input, 1);
    faults += fault_route("S23.boolean.expectation.v1", &expectation, poly, &input, 1);
    faults += fault_route("S24.walsh.inner_mean.v1", &inner, walsh, &input, 2);
    printf("Boolean and Walsh allocation faults passed (%zu across five routes).\n", faults);
}

static void check_signed_conversions(void)
{
    const uint64_t ids[] = {2, 8, 41}, masks[] = {0, 1, 2, 3, 6, 7};
    const int64_t signed_coefficients[] = {-3, 4, -2, 2, 4, -4};
    const uint32_t magnitude[] = {3, 4, 2, 2, 4, 4};
    MeshNumberInput coefficients[6] = {0};
    for (size_t i = 0; i < 6; ++i)
        coefficients[i].numerator = (MeshIntegerInput){signed_coefficients[i] < 0 ? -1 : 1, 1, &magnitude[i]};
    const MeshSymbolicInput input = {3, 6, ids, masks, coefficients, MESH_DOMAIN_Z};
    MeshContext *ctx = NULL;
    MeshValue *polynomial = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "polynomial.boolean_sparse@1", &input, sizeof input, &polynomial) == MESH_OK);
    MeshValue *walsh = call_unary(ctx, polynomial, "B07.boolean.walsh.v1", "convert.walsh");
    MeshValue *roundtrip = call_unary(ctx, walsh, "B08.walsh.boolean.v1", "convert.polynomial_boolean");
    MeshValue *cp = call_unary(ctx, polynomial, "B09.boolean.cp.v1", "convert.cp");
    MeshValueInfo info;
    assert(mesh_value_describe(walsh, &info) == MESH_OK);
    assert(info.domain == MESH_DOMAIN_Q && info.guarantee == MESH_PRECISION_EXACT && info.terms_upper == 6);
    assert(mesh_value_describe(roundtrip, &info) == MESH_OK && info.terms_upper == 6);
    assert(mesh_value_describe(cp, &info) == MESH_OK && info.rank_upper == 6);
    int64_t dense_total = 0;
    for (uint64_t x = 0; x < 8; ++x) {
        int64_t expected = 0;
        for (size_t i = 0; i < 6; ++i)
            if ((x & masks[i]) == masks[i]) expected += signed_coefficients[i];
        const uint64_t point[] = {x & 1u, (x >> 1) & 1u, x >> 2};
        assert(eval_point(ctx, walsh, point, 3) == expected);
        assert(eval_point(ctx, roundtrip, point, 3) == expected);
        assert(eval_point(ctx, cp, point, 3) == expected);
        dense_total += expected;
    }
    assert(dense_total == -8);
    MeshValue *sum = call_unary(ctx, cp, "S15", "function.sum");
    int64_t got;
    assert(mesh_value_get_i64(ctx, sum, &got) == MESH_OK && got == dense_total);
    mesh_value_release(sum);
    mesh_value_release(cp);
    mesh_value_release(roundtrip);
    mesh_value_release(walsh);
    mesh_value_release(polynomial);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_zero_axis_conversions(void)
{
    const uint32_t five = 5, three = 3;
    const MeshNumberInput coefficient = {.numerator = {-1, 1, &five}, .denominator = {1, 1, &three}};
    const MeshSymbolicInput input = {0, 1, NULL, NULL, &coefficient, MESH_DOMAIN_Q};
    MeshContext *ctx = NULL;
    MeshValue *polynomial = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "polynomial.boolean_sparse@1", &input, sizeof input, &polynomial) == MESH_OK);
    MeshValue *walsh = call_unary(ctx, polynomial, "B07.boolean.walsh.v1", "convert.walsh");
    MeshValue *roundtrip = call_unary(ctx, walsh, "B08.walsh.boolean.v1", "convert.polynomial_boolean");
    MeshValue *cp = call_unary(ctx, roundtrip, "B09.boolean.cp.v1", "convert.cp");
    const MeshAttr indices = {.key = "indices", .kind = MESH_ATTR_U64_LIST};
    const MeshRequest evaluate = {"function.evaluate", &indices, 1};
    const MeshValue *inputs[] = {cp};
    MeshValue *value = NULL;
    assert(mesh_call_specialist(ctx, "S15", &evaluate, inputs, 1, NULL, &value) == MESH_OK);
    expect_canonical(ctx, value, "-5/3");
    MeshValue *sum = call_unary(ctx, cp, "S15", "function.sum");
    expect_canonical(ctx, sum, "-5/3");
    mesh_value_release(sum);
    mesh_value_release(value);
    mesh_value_release(cp);
    mesh_value_release(roundtrip);
    mesh_value_release(walsh);
    mesh_value_release(polynomial);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_expansion_caps(void)
{
    const uint64_t ids[] = {2, 8, 41}, full_support = 7;
    const uint32_t three = 3;
    const MeshNumberInput coefficient = {.numerator = {-1, 1, &three}};
    const MeshSymbolicInput input = {3, 1, ids, &full_support, &coefficient, MESH_DOMAIN_Z};
    for (size_t reverse = 0; reverse < 2; ++reverse) {
        const char *format = reverse ? "function.walsh@1" : "polynomial.boolean_sparse@1";
        const char *bridge = reverse ? "B08.walsh.boolean.v1" : "B07.boolean.walsh.v1";
        const MeshRequest request = {.operation_id = reverse ? "convert.polynomial_boolean" : "convert.walsh"};
        for (size_t bits = 0; bits < 2; ++bits) {
            for (size_t admitted = 0; admitted < 2; ++admitted) {
                MeshConfig config = mesh_config_default();
                if (bits) {
                    /* Both bridges reserve two input bits and three shift bits.
                     * B07's exact denominator eight uses four bits. */
                    config.budget.max_coefficient_bits = admitted ? 5 : 4;
                } else {
                    config.budget.max_terms = admitted ? 8 : 7;
                }
                MeshContext *ctx = NULL;
                MeshValue *source = NULL;
                assert(mesh_context_create(&config, &ctx) == MESH_OK);
                assert(mesh_value_import(ctx, format, &input, sizeof input, &source) == MESH_OK);
                const MeshValue *inputs[] = {source};
                const size_t before = mesh_context_usage(ctx).live_bytes;
                MeshValue *out = source;
                const MeshApiStatus status = mesh_call_specialist(ctx, bridge, &request, inputs, 1, NULL, &out);
                if (admitted) {
                    assert(status == MESH_OK && out != source);
                    MeshValueInfo info;
                    assert(mesh_value_describe(out, &info) == MESH_OK);
                    assert(info.terms_upper == 8 && info.coefficient_bits_upper == (reverse ? 5u : 4u));
                    mesh_value_release(out);
                } else {
                    assert(status == MESH_BUDGET && out == source);
                    assert(mesh_context_usage(ctx).live_bytes == before);
                }
                mesh_value_release(source);
                assert(mesh_context_destroy(ctx) == MESH_OK);
            }
        }
    }
    const uint64_t masks[] = {0, 7};
    const MeshNumberInput coefficients[] = {coefficient, {.numerator = {1, 1, &three}}};
    const MeshSymbolicInput polynomial = {3, 2, ids, masks, coefficients, MESH_DOMAIN_Z};
    const MeshRequest to_cp = {.operation_id = "convert.cp"};
    for (size_t cap = 1; cap <= 2; ++cap) {
        MeshConfig config = mesh_config_default();
        config.budget.max_rank = cap;
        MeshContext *ctx = NULL;
        MeshValue *source = NULL;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        assert(mesh_value_import(ctx, "polynomial.boolean_sparse@1", &polynomial, sizeof polynomial, &source) == MESH_OK);
        const MeshValue *inputs[] = {source};
        const size_t before = mesh_context_usage(ctx).live_bytes;
        MeshValue *out = source;
        const MeshApiStatus status = mesh_call_specialist(ctx, "B09.boolean.cp.v1", &to_cp, inputs, 1, NULL, &out);
        if (cap == 2) {
            MeshValueInfo info;
            assert(status == MESH_OK && out != source);
            assert(mesh_value_describe(out, &info) == MESH_OK && info.rank_upper == 2);
            mesh_value_release(out);
        } else {
            assert(status == MESH_BUDGET && out == source);
            assert(mesh_context_usage(ctx).live_bytes == before);
        }
        mesh_value_release(source);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
}

static void check_rectangular_walsh_pullback(void)
{
    const uint64_t input_ids[] = {10, 20, 30}, output_ids[] = {40, 50}, wrong_order[] = {50, 40};
    const uint64_t rows[] = {5, 5}, bias = 1, invalid_bias = 4, masks[] = {0, 1, 2, 3};
    const uint32_t three = 3, two = 2, five = 5, seven = 7;
    MeshNumberInput coeff[] = {{.numerator = {1, 1, &three}}, {.numerator = {1, 1, &two}},
                               {.numerator = {1, 1, &five}}, {.numerator = {1, 1, &seven}}};
    const MeshSymbolicInput spectrum = {2, 4, output_ids, masks, coeff, MESH_DOMAIN_Z};
    MeshAffineGF2Input affine = {2, 3, input_ids, output_ids, rows, &bias};
    const MeshRequest pullback = {.operation_id = "function.pullback"};
    MeshContext *ctx = NULL;
    MeshValue *map = NULL, *source = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "bool.affine@1", &affine, sizeof affine, &map) == MESH_OK);
    for (size_t variant = 0; variant < 2; ++variant) {
        const int64_t weight = variant ? 2 : 5;
        if (variant) coeff[2].numerator.limbs = &two;
        assert(mesh_value_import(ctx, "function.walsh@1", &spectrum, sizeof spectrum, &source) == MESH_OK);
        const MeshValue *inputs[] = {source, map};
        MeshValue *pinned = NULL, *routed = NULL;
        assert(mesh_call_specialist(ctx, "S24", &pullback, inputs, 2, NULL, &pinned) == MESH_OK);
        assert(mesh_call(ctx, &pullback, inputs, 2, NULL, &routed) == MESH_OK);
        MeshValueInfo info;
        assert(mesh_value_describe(routed, &info) == MESH_OK && info.terms_upper == (variant ? 1u : 2u));
        for (uint64_t t = 0; t < 8; ++t) {
            const uint64_t x[] = {t & 1u, (t >> 1) & 1u, t >> 2};
            const uint64_t y1 = x[0] ^ x[2], y0 = y1 ^ 1u;
            const int64_t chi0 = y0 ? -1 : 1, chi1 = y1 ? -1 : 1;
            const int64_t expected = 3 + 2 * chi0 + weight * chi1 + 7 * chi0 * chi1;
            assert(eval_point(ctx, pinned, x, 3) == expected);
            assert(eval_point(ctx, routed, x, 3) == expected);
        }
        mesh_value_release(routed);
        mesh_value_release(pinned);
        mesh_value_release(source);
    }
    assert(mesh_value_import(ctx, "function.walsh@1", &spectrum, sizeof spectrum, &source) == MESH_OK);
    MeshValue *wrong = NULL, *unchanged = source;
    affine.output_ids = wrong_order;
    assert(mesh_value_import(ctx, "bool.affine@1", &affine, sizeof affine, &wrong) == MESH_OK);
    const MeshValue *inputs[] = {source, wrong};
    assert(mesh_call_specialist(ctx, "S24", &pullback, inputs, 2, NULL, &unchanged) == MESH_INVALID);
    assert(unchanged == source);
    affine.bias = &invalid_bias;
    assert(mesh_value_import(ctx, "bool.affine@1", &affine, sizeof affine, &unchanged) == MESH_INVALID);
    assert(unchanged == source);
    mesh_value_release(wrong);
    mesh_value_release(source);
    mesh_value_release(map);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_multiword_walsh_pullback(void)
{
    /* y = (x[0], x[64], 1 XOR x[0]). The constant cancels against
     * character 5. Characters 1 and 4 collide across character 2. */
    uint64_t axes[65], point[65] = {0};
    for (size_t i = 0; i < 65; ++i)
        axes[i] = i;
    const uint64_t ids[] = {71, 72, 73}, matrix[] = {1, 0, 0, 1, 1, 0}, bias = 4;
    const MeshAffineGF2Input affine = {3, 65, axes, ids, matrix, &bias};
    const uint64_t masks[] = {0, 1, 2, 4, 5};
    const uint32_t one = 1, denominators[] = {3, 5, 7, 3, 3};
    MeshNumberInput coefficients[5] = {0};
    for (size_t i = 0; i < 5; ++i) {
        coefficients[i].numerator = (MeshIntegerInput){1, 1, &one};
        coefficients[i].denominator = (MeshIntegerInput){1, 1, &denominators[i]};
    }
    const MeshSymbolicInput spectrum = {3, 5, ids, masks, coefficients, MESH_DOMAIN_Q};
    MeshContext *ctx = NULL;
    MeshValue *map = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "bool.affine@1", &affine, sizeof affine, &map) == MESH_OK);
    MeshValue *source = import_symbolic(ctx, "function.walsh@1", &spectrum);
    const MeshValue *args[] = {source, map};
    const MeshRequest pull = {.operation_id = "function.pullback"};
    MeshValue *result = invoke(ctx, "S24.walsh.pullback.v1", &pull, args, 2, NULL);
    MeshValueInfo info;
    assert(mesh_value_describe(result, &info) == MESH_OK && info.terms_upper == 2);
    for (unsigned i = 0; i < 4; ++i) {
        point[0] = i & 1;
        point[64] = i >> 1;
        const int numerator = (point[0] ? 14 : -14) + (point[64] ? -15 : 15);
        expect_fraction(ctx, pinned_point(ctx, "S24.walsh.evaluate.v1", result, point, 65, NULL), numerator, 105);
    }
    /* A sorted merge must find the second-word character first. */
    const uint64_t singleton[] = {0, 1};
    const MeshSymbolicInput probe = {65, 1, axes, singleton, coefficients + 2, MESH_DOMAIN_Q};
    MeshValue *other = import_symbolic(ctx, "function.walsh@1", &probe);
    const MeshValue *pair[] = {result, other};
    const MeshRequest inner = {.operation_id = "function.inner_mean"};
    expect_fraction(ctx, invoke(ctx, "S24.walsh.inner_mean.v1", &inner, pair, 2, NULL), 1, 49);
    mesh_value_release(other);
    mesh_value_release(result);
    mesh_value_release(source);
    mesh_value_release(map);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_walsh_merge_width(void)
{
    /* A sum of 32 singleton characters has polynomial constant 32,
     * wider than any individual expansion coefficient. */
    const uint32_t one = 1;
    uint64_t ids[32], masks[32];
    MeshNumberInput coefficients[32];
    for (size_t i = 0; i < 32; ++i) {
        ids[i] = i;
        masks[i] = UINT64_C(1) << i;
        coefficients[i] = (MeshNumberInput){.numerator = {1, 1, &one}};
    }
    const MeshSymbolicInput input = {32, 32, ids, masks, coefficients, MESH_DOMAIN_Z};
    MeshContext *ctx = NULL;
    MeshValue *walsh = NULL, *cp = NULL;
    MeshConfig config = mesh_config_default();
    config.budget.work_units = UINT32_MAX;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "function.walsh@1", &input, sizeof input, &walsh) == MESH_OK);
    const MeshValue *inputs[] = {walsh};
    MeshGraph *graph = NULL;
    MeshNodeId input_slot, polynomial, product;
    const MeshRequest to_poly = {.operation_id = "convert.polynomial_boolean"};
    const MeshRequest to_cp = {.operation_id = "convert.cp"};
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    assert(mesh_graph_input(graph, 0, &input_slot) == MESH_OK);
    assert(mesh_graph_add(graph, &to_poly, &input_slot, 1, &polynomial) == MESH_OK);
    assert(mesh_graph_add(graph, &to_cp, &polynomial, 1, &product) == MESH_OK);
    assert(mesh_graph_set_outputs(graph, &product, 1) == MESH_OK);
    MeshPlan *plan = NULL;
    assert(mesh_plan_compile(ctx, graph, inputs, 1, NULL, &plan) == MESH_OK);
    const MeshApiStatus status = mesh_plan_run(ctx, plan, inputs, 1, &cp, 1);
    if (status != MESH_OK)
        fprintf(stderr, "Walsh merge width: %s\n", mesh_status_string(status));
    assert(status == MESH_OK);
    MeshAttr range[] = {
        {.key = "offset", .kind = MESH_ATTR_U64},
        {.key = "length", .kind = MESH_ATTR_U64, .as.u64 = 1},
    };
    for (size_t i = 0; i < 2; ++i) {
        range[0].as.u64 = i ? UINT32_MAX : 0;
        MeshBlob result = {0};
        assert(mesh_value_export(ctx, cp, "array/row-major-i64", range, 2, &result) == MESH_OK);
        assert(result.size == sizeof(int64_t) && *(const int64_t *)result.data == (i ? -32 : 32));
        mesh_blob_release(ctx, &result);
    }
    mesh_value_release(cp);
    mesh_plan_release(plan);
    mesh_graph_release(graph);
    mesh_value_release(walsh);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_fixed_width_symbolic(void)
{
    const uint64_t axes[] = {4, 8}, supports[] = {0, 1, 3}, point[] = {0, 0};
    const uint32_t one = 1;
    const MeshNumberInput bit_coefficients[] = {{.numerator = {1, 1, &one}}, {.numerator = {1, 1, &one}}};
    const MeshNumberInput boxes[] = {{.interval = {3, 3}}, {.interval = {-2, -2}}, {.interval = {1, 1}}};
    const MeshSymbolicInput bool_model = {2, 2, axes, supports + 1, bit_coefficients, MESH_DOMAIN_GF2},
                            walsh_model = {2, 3, axes, supports, boxes, MESH_DOMAIN_INTERVAL};
    MeshConfig config = mesh_config_default();
    config.budget.max_coefficient_bits = 1;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *bits = import_symbolic(ctx, "polynomial.boolean_sparse@1", &bool_model);
    const uint64_t active[] = {1, 0};
    expect_fraction(ctx, pinned_point(ctx, "S23.boolean.evaluate.v1", bits, active, 2, NULL), 1, 1);
    expect_fraction(ctx, pinned_point(ctx, "S23.boolean.evaluate.v1", bits, point, 2, NULL), 0, 1);
    mesh_value_release(bits);
    assert(mesh_context_destroy(ctx) == MESH_OK);

    config.budget.max_coefficient_bits = 64;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *spectrum = import_symbolic(ctx, "function.walsh@1", &walsh_model);
    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_ENCLOSED;
    MeshValue *scalar = pinned_point(ctx, "S24.walsh.evaluate.v1", spectrum, point, 2, &policy);
    encloses(ctx, scalar, 2);
    mesh_value_release(scalar);
    const MeshAttr rho[] = {{.key = "numerator", .kind = MESH_ATTR_I64, .as.i64 = -1},
                            {.key = "denominator", .kind = MESH_ATTR_U64, .as.u64 = 2}};
    const MeshRequest total = {"function.sum", NULL, 0}, inner = {"function.inner_mean", NULL, 0},
                      noise = {"spectral.noise", rho, 2}, laplacian = {"spectral.hypercube_laplacian", NULL, 0},
                      product = {"function.multiply", NULL, 0}, pullback = {"function.pullback", NULL, 0};
    const MeshValue *args[] = {spectrum, spectrum};
    scalar = invoke(ctx, "S24.walsh.sum.v1", &total, args, 1, &policy);
    encloses(ctx, scalar, 12);
    mesh_value_release(scalar);
    scalar = invoke(ctx, "S24.walsh.inner_mean.v1", &inner, args, 2, &policy);
    encloses(ctx, scalar, 14);
    mesh_value_release(scalar);
    assert(mesh_call(ctx, &total, args, 1, &policy, &scalar) == MESH_OK);
    encloses(ctx, scalar, 12);
    mesh_value_release(scalar);
    assert(mesh_call(ctx, &inner, args, 2, &policy, &scalar) == MESH_OK);
    encloses(ctx, scalar, 14);
    mesh_value_release(scalar);
    const uint64_t matrix[] = {1, 1}, bias = 1;
    const MeshAffineGF2Input affine = {2, 2, axes, axes, matrix, &bias};
    MeshValue *map = NULL;
    assert(mesh_value_import(ctx, "bool.affine@1", &affine, sizeof affine, &map) == MESH_OK);
    const MeshValue *map_args[] = {spectrum, map};
    MeshValue *results[] = {
        invoke(ctx, "S24.walsh.noise.v1", &noise, args, 1, &policy),
        invoke(ctx, "S24.walsh.laplacian.v1", &laplacian, args, 1, &policy),
        invoke(ctx, "S24.walsh.multiply.v1", &product, args, 2, &policy),
        invoke(ctx, "S24.walsh.pullback.v1", &pullback, map_args, 2, &policy),
    };
    const double exact[] = {17.0 / 4, 0, 4, 4};
    const MeshRequest *operations[] = {&noise, &laplacian, &product, &pullback};
    const MeshAttr indices = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {point, 2}};
    const MeshRequest evaluate = {"function.evaluate", &indices, 1};
    assert(mesh_call(ctx, &evaluate, args, 1, &policy, &scalar) == MESH_OK);
    encloses(ctx, scalar, 2);
    mesh_value_release(scalar);
    for (size_t i = 0; i < sizeof results / sizeof results[0]; ++i) {
        scalar = pinned_point(ctx, "S24.walsh.evaluate.v1", results[i], point, 2, &policy);
        encloses(ctx, scalar, exact[i]);
        mesh_value_release(scalar);
        mesh_value_release(results[i]);
        MeshValue *routed = NULL;
        assert(mesh_call(ctx, operations[i], i == 3 ? map_args : args, i >= 2 ? 2 : 1, &policy, &routed) == MESH_OK);
        const MeshValue *sample[] = {routed};
        assert(mesh_call(ctx, &evaluate, sample, 1, &policy, &scalar) == MESH_OK);
        encloses(ctx, scalar, exact[i]);
        mesh_value_release(scalar);
        mesh_value_release(routed);
    }
    mesh_value_release(map);
    mesh_value_release(spectrum);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}
