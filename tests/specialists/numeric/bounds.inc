static void interpolation_shape_guards(void)
{
    const uint64_t labels[] = {11, 8}, wrong_order[] = {8, 11};
    const uint32_t one = 1, two = 2;
    const MeshNumberInput zero = {0}, unit = {.numerator = {1, 1, &one}}, next = {.numerator = {1, 1, &two}};
    const MeshNumberInput nodes[] = {zero, next}, values[] = {unit, next}, repeated[] = {zero, zero};
    const MeshNumericVectorInput x = {MESH_DOMAIN_Q, 2, labels, nodes}, y = {MESH_DOMAIN_Q, 2, labels, values};
    const MeshNumericVectorInput reversed = {MESH_DOMAIN_Q, 2, wrong_order, values};
    const MeshNumericVectorInput short_y = {MESH_DOMAIN_Q, 1, labels, values};
    const MeshNumericVectorInput duplicate = {MESH_DOMAIN_Q, 2, labels, repeated};
    const MeshNumericVectorInput empty = {MESH_DOMAIN_Q, 0, NULL, NULL};
    const MeshNumericVectorInput integer = {MESH_DOMAIN_Z, 2, labels, nodes};
    const MeshNumberInput touching[] = {{.interval = {0, 1}}, {.interval = {1, 2}}};
    const MeshNumberInput enclosed_values[] = {{.interval = {1, 2}}, {.interval = {2, 3}}};
    const MeshNumericVectorInput ix = {MESH_DOMAIN_INTERVAL, 2, labels, touching},
                                 iy = {MESH_DOMAIN_INTERVAL, 2, labels, enclosed_values};
    const MeshRequest make = {.operation_id = "polynomial.interpolate"};
    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_ENCLOSED;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    MeshValue *source = numeric_value(ctx, "vector.number@1", &x, sizeof x);
    MeshValue *target = numeric_value(ctx, "vector.number@1", &y, sizeof y);
    const MeshNumericVectorInput bad_shapes[] = {reversed, short_y, duplicate, empty, integer};
    for (size_t i = 0; i < sizeof bad_shapes / sizeof bad_shapes[0]; ++i) {
        MeshValue *other = numeric_value(ctx, "vector.number@1", &bad_shapes[i], sizeof bad_shapes[i]);
        const MeshValue *args[] = {i == 2 || i == 3 ? other : source, i == 2 || i == 3 ? target : other};
        numeric_rejected(ctx, "S40.interpolate.v1", &make, args, 2, NULL, source, MESH_INVALID);
        mesh_value_release(other);
    }
    MeshValue *a = numeric_value(ctx, "vector.number@1", &ix, sizeof ix);
    MeshValue *b = numeric_value(ctx, "vector.number@1", &iy, sizeof iy);
    const MeshValue *uncertain[] = {a, b};
    numeric_rejected(ctx, "S40.interpolate.v1", &make, uncertain, 2, &policy, source, MESH_GUARANTEE);
    const MeshNewtonPolynomialInput invalid = {MESH_DOMAIN_Q, 2, repeated, values};
    const MeshNewtonPolynomialInput overlap = {MESH_DOMAIN_INTERVAL, 2, touching, enclosed_values};
    const MeshNewtonPolynomialInput impossible = {MESH_DOMAIN_Q, SIZE_MAX, nodes, values};
    const MeshNewtonPolynomialInput wrong_domain = {MESH_DOMAIN_MODULAR, 2, nodes, values};
    numeric_bad_import(ctx, "polynomial.newton@1", &invalid, sizeof invalid, source, MESH_INVALID);
    numeric_bad_import(ctx, "polynomial.newton@1", &overlap, sizeof overlap, source, MESH_GUARANTEE);
    numeric_bad_import(ctx, "polynomial.newton@1", &impossible, sizeof impossible, source, MESH_BUDGET);
    numeric_bad_import(ctx, "polynomial.newton@1", &wrong_domain, sizeof wrong_domain, source, MESH_UNSUPPORTED);
    MeshContext *other_ctx = NULL;
    assert(mesh_context_create(NULL, &other_ctx) == MESH_OK);
    MeshValue *foreign = numeric_value(other_ctx, "vector.number@1", &y, sizeof y);
    const MeshValue *both[] = {source, foreign};
    numeric_rejected(ctx, "S40.interpolate.v1", &make, both, 2, NULL, source, MESH_INVALID);
    mesh_value_release(foreign);
    assert(mesh_context_destroy(other_ctx) == MESH_OK);

    const MeshNumberInput separated[] = {{.interval = {0.125, 0.125}}, {.interval = {2.25, 2.25}}};
    const MeshNewtonPolynomialInput supported = {MESH_DOMAIN_INTERVAL, 2, separated, enclosed_values};
    MeshValue *enclosed_model = numeric_value(ctx, "polynomial.newton@1", &supported, sizeof supported);
    const MeshRequest evaluate = {.operation_id = "polynomial.evaluate"};
    const MeshInterval point_value = {1, 1};
    MeshValue *point = numeric_value(ctx, "scalar.interval@1", &point_value, sizeof point_value);
    const MeshValue *valid[] = {enclosed_model, point};
    const int normal_rounding = fegetround();
    if (normal_rounding != -1 && fesetround(FE_UPWARD) == 0) {
        MeshValue *sentinel = enclosed_model;
        const MeshApiStatus status =
            mesh_call_specialist(ctx, "S40.evaluate.interval.v1", &evaluate, valid, 2, &policy, &sentinel);
        assert(fesetround(normal_rounding) == 0);
        assert((status == MESH_GUARANTEE || status == MESH_NO_ROUTE) && sentinel == enclosed_model);
    }
    mesh_value_release(point);
    mesh_value_release(enclosed_model);
    mesh_value_release(b);
    mesh_value_release(a);
    mesh_value_release(target);
    mesh_value_release(source);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void interpolation_adjacent_caps(void)
{
    const uint32_t one = 1, two = 2, three = 3;
    const MeshNumberInput zero = {0}, unit = {.numerator = {1, 1, &one}}, second = {.numerator = {1, 1, &two}},
                          end = {.numerator = {1, 1, &three}};
    const MeshNumberInput nodes[] = {zero, second}, values[] = {unit, end}, coeffs[] = {unit, unit};
    const MeshNumericVectorInput nx = {MESH_DOMAIN_Q, 2, NULL, nodes}, vy = {MESH_DOMAIN_Q, 2, NULL, values};
    const MeshNewtonPolynomialInput model = {MESH_DOMAIN_Q, 2, nodes, coeffs};
    const MeshRequest request[] = {
        {.operation_id = "polynomial.interpolate"},
        {.operation_id = "polynomial.evaluate"},
        {.operation_id = "polynomial.to_monomial"},
    };
    const char *implementation[] = {"S40.interpolate.v1", "S40.evaluate.v1", "S40.monomial.v1"};
    const size_t threshold[] = {11, 10, 8};
    for (size_t i = 0; i < sizeof request / sizeof request[0]; ++i) {
        for (size_t cap = threshold[i] - 1; cap <= threshold[i]; ++cap) {
            MeshConfig config = mesh_config_default();
            config.budget.max_coefficient_bits = cap;
            MeshContext *ctx = NULL;
            assert(mesh_context_create(&config, &ctx) == MESH_OK);
            MeshValue *a = i == 0 ? numeric_value(ctx, "vector.number@1", &nx, sizeof nx)
                                  : numeric_value(ctx, "polynomial.newton@1", &model, sizeof model);
            MeshValue *b = i == 0 ? numeric_value(ctx, "vector.number@1", &vy, sizeof vy)
                                  : numeric_value(ctx, "scalar.rational@1", &second, sizeof second);
            const MeshValue *args[] = {a, b};
            const size_t count = i == 2 ? 1 : 2;
            if (cap < threshold[i]) {
                numeric_rejected(ctx, implementation[i], &request[i], args, count, NULL, a, MESH_BUDGET);
            } else {
                MeshValue *out = numeric_call(ctx, implementation[i], &request[i], args, count, NULL);
                if (i == 1)
                    check_rational_text(ctx, out, "3");
                else {
                    MeshValueInfo info;
                    assert(mesh_value_describe(out, &info) == MESH_OK && info.terms_upper == 2);
                }
                mesh_value_release(out);
            }
            mesh_value_release(b);
            mesh_value_release(a);
            assert(mesh_context_destroy(ctx) == MESH_OK);
        }
    }
}

static void spectral_output_caps(void)
{
    const MeshRequest requests[] = {{.operation_id = "spectral.ntt"}, {.operation_id = "signal.convolve"}};
    const char *ids[] = {"S41.ntt.v1", "S41.convolve.v1"};
    const uint32_t values[] = {1, 2, 3, 4};
    for (size_t i = 0; i < 2; ++i) {
        const size_t output_count = i ? 3 : 4;
        const size_t bytes = output_count * sizeof(uint32_t);
        for (size_t cap = bytes - 1; cap <= bytes; ++cap) {
            MeshConfig config = mesh_config_default();
            config.budget.output_bytes = cap;
            MeshContext *ctx = NULL;
            assert(mesh_context_create(&config, &ctx) == MESH_OK);
            MeshValue *a = import_modular_signal(ctx, values, i ? 2 : 4);
            const MeshValue *args[] = {a, a};
            MeshValue *result = numeric_call(ctx, ids[i], &requests[i], args, i + 1, NULL);
            MeshBlob blob = {0};
            const size_t previous = mesh_context_usage(ctx).emitted_bytes;
            MeshApiStatus status = mesh_value_export(ctx, result, "array/u32", NULL, 0, &blob);
            if (cap < bytes)
                assert(status == MESH_BUDGET && !blob.data && !blob.size && mesh_context_usage(ctx).emitted_bytes == previous);
            else {
                assert(status == MESH_OK && blob.size == bytes && mesh_context_usage(ctx).emitted_bytes - previous == bytes);
                mesh_blob_release(ctx, &blob);
            }
            mesh_value_release(result);
            mesh_value_release(a);
            assert(mesh_context_destroy(ctx) == MESH_OK);
        }
    }
}

static void convolution_padding_and_output_caps(void)
{
    enum { HALF = 128 };
    const MeshRequest convolve = {.operation_id = "signal.convolve"};
    for (size_t right_length = HALF; right_length <= HALF + 1; ++right_length) {
        uint32_t a[HALF + 1], b[HALF + 1], expected[2 * HALF + 1] = {0};
        for (size_t i = 0; i <= HALF; ++i) {
            a[i] = ntt_prime - 1 - (uint32_t)(i * i + 7 * i);
            b[i] = i % 5 == 3 && i != HALF ? 0 : ntt_prime - 1 - (uint32_t)(2 * i * i + 5);
        }
        for (size_t i = 0; i <= HALF; ++i)
            for (size_t j = 0; j < right_length; ++j)
                expected[i + j] = (uint32_t)(((uint64_t)a[i] * b[j] + expected[i + j]) % ntt_prime);
        const size_t length = HALF + right_length, bytes = length * sizeof(uint32_t);
        assert(expected[length - 1] != 0);
        for (unsigned routed = 0; routed < 2; ++routed)
            for (size_t cap = bytes - 1; cap <= bytes; ++cap) {
                MeshContext *ctx = NULL;
                MeshConfig config = mesh_config_default();
                config.budget.output_bytes = cap;
                assert(mesh_context_create(&config, &ctx) == MESH_OK);
                MeshValue *left = import_modular_signal(ctx, a, HALF + 1), *right = import_modular_signal(ctx, b, right_length);
                const MeshValue *args[] = {left, right};
                MeshValue *result = numeric_call(ctx, routed ? NULL : "S41.convolve.v1", &convolve, args, 2, NULL);
                mesh_value_release(right);
                mesh_value_release(left);
                MeshValueInfo info;
                assert(mesh_value_describe(result, &info) == MESH_OK && info.stored_bytes == bytes);
                assert(!strcmp(info.format_id, "signal.modular@1") && info.domain == MESH_DOMAIN_MODULAR &&
                       info.guarantee == MESH_PRECISION_EXACT);
                const MeshAccounting before = mesh_context_usage(ctx);
                assert(before.emitted_bytes == 0);
                if (cap == bytes) {
                    check(ctx, result, expected, length);
                    assert(mesh_context_usage(ctx).emitted_bytes == bytes);
                } else {
                    MeshBlob unchanged = {0};
                    assert(mesh_value_export(ctx, result, "array/u32", NULL, 0, &unchanged) == MESH_BUDGET);
                    assert(!unchanged.data && !unchanged.size && !unchanged._owned);
                    assert(mesh_context_usage(ctx).emitted_bytes == before.emitted_bytes);
                }
                assert(mesh_context_usage(ctx).live_bytes == before.live_bytes);
                mesh_value_release(result);
                assert(mesh_context_destroy(ctx) == MESH_OK);
            }
    }
}

static void convolution_maximum_degree(void)
{
    /* Three fully budgeted transforms at 2^23 require more work than a
     * 32-bit size_t can represent. Verify the previous padding boundary
     * there, including the refusal when crossed, and the full limit on
     * wider platforms. */
    const size_t stages = SIZE_MAX <= UINT32_MAX ? 22 : 23;
    const size_t limit = (size_t)1 << stages;
    const size_t left_length = limit - 2, positions[] = {0, 1, limit / 2, left_length - 1};
    const uint32_t impulses[] = {ntt_prime - 1, ntt_prime - 7, ntt_prime - 11, ntt_prime - 17};
    const uint32_t short_values[] = {ntt_prime - 3, 5, ntt_prime - 1};
    uint32_t *samples = calloc(left_length + 1, sizeof *samples);
    assert(samples);
    for (size_t i = 0; i < sizeof positions / sizeof *positions; ++i) samples[positions[i]] = impulses[i];
    samples[left_length] = ntt_prime - 2;
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    config.budget.output_bytes = limit * sizeof(uint32_t);
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *left = import_modular_signal(ctx, samples, left_length), *right = import_modular_signal(ctx, short_values, 3),
              *over = import_modular_signal(ctx, samples, left_length + 1);
    free(samples);
    const MeshRequest convolve = {.operation_id = "signal.convolve"};
    const MeshValue *bad[] = {over, right};
    const MeshApiStatus status = stages == 23 ? MESH_NO_ROUTE : MESH_BUDGET;
    numeric_rejected(ctx, "S41.convolve.v1", &convolve, bad, 2, NULL, left, status);
    numeric_rejected(ctx, NULL, &convolve, bad, 2, NULL, left, status);
    mesh_value_release(over);

    const MeshValue *args[] = {left, right};
    const size_t before = mesh_context_usage(ctx).charged_work;
    MeshValue *product = numeric_call(ctx, NULL, &convolve, args, 2, NULL);
    /* Three transforms, two modular-product passes, padded initialization,
     * input and output copies, and initialization of the retained result. */
    assert(mesh_context_usage(ctx).charged_work - before >= limit * (12 * stages + 24));
    mesh_value_release(right);
    mesh_value_release(left);
    MeshBlob blob = {0};
    assert(mesh_context_usage(ctx).emitted_bytes == 0);
    assert(mesh_value_export(ctx, product, "array/u32", NULL, 0, &blob) == MESH_OK);
    assert(blob.size == config.budget.output_bytes);
    const uint32_t *actual = blob.data;
    for (size_t k = 0; k < limit; ++k) {
        uint64_t expected = 0;
        for (size_t i = 0; i < sizeof positions / sizeof *positions; ++i)
            if (k >= positions[i] && k - positions[i] < 3)
                expected += (uint64_t)impulses[i] * short_values[k - positions[i]];
        assert(actual[k] == expected % ntt_prime);
    }
    assert(actual[limit - 1] == 17);
    assert(mesh_context_usage(ctx).emitted_bytes == config.budget.output_bytes);
    mesh_blob_release(ctx, &blob);
    mesh_value_release(product);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void spectral_typed_refusals(void)
{
    uint32_t values[] = {0, 17, 2, ntt_prime - 1};
    const MeshModularSignalInput data = {4, values};
    MeshContext *ctx = NULL, *other = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK && mesh_context_create(NULL, &other) == MESH_OK);
    MeshValue *owned = import_modular_signal(ctx, values, 4), *foreign = import_modular_signal(other, values, 4);
    numeric_bad_import(ctx, "signal.modular@1", &data, sizeof data - 1, owned, MESH_INVALID);
    numeric_bad_import(ctx, "signal.modular@1", NULL, sizeof data, owned, MESH_INVALID);
    values[3] = ntt_prime;
    numeric_bad_import(ctx, "signal.modular@1", &data, sizeof data, owned, MESH_INVALID);
    values[3] = UINT32_MAX;
    numeric_bad_import(ctx, "signal.modular@1", &data, sizeof data, owned, MESH_INVALID);

    const MeshAttr overrides[] = {{"inverse", MESH_ATTR_BOOL, {.boolean = false}},
                                  {"root", MESH_ATTR_U64, {.u64 = 3}}};
    const MeshAttr modulus = {"modulus", MESH_ATTR_U64, {.u64 = ntt_prime}},
                   duplicate[] = {overrides[0], overrides[0]};
    const MeshRequest malformed[] = {{"spectral.ntt", overrides, 2}, {"spectral.ntt", &modulus, 1},
                                     {"spectral.ntt", duplicate, 2}};
    const MeshRequest transform = {.operation_id = "spectral.ntt"}, convolve = {.operation_id = "signal.convolve"};
    const MeshValue *local_args[] = {owned}, *unary[] = {foreign}, *left[] = {foreign, owned}, *right[] = {owned, foreign};
    for (unsigned routed = 0; routed < 2; ++routed) {
        const char *ntt_pin = routed ? NULL : "S41.ntt.v1", *convolution_pin = routed ? NULL : "S41.convolve.v1";
        for (size_t i = 0; i < sizeof malformed / sizeof *malformed; ++i)
            numeric_rejected(ctx, ntt_pin, &malformed[i], local_args, 1, NULL, owned, MESH_INVALID);
        numeric_rejected(ctx, ntt_pin, &transform, unary, 1, NULL, owned, MESH_INVALID);
        numeric_rejected(ctx, convolution_pin, &convolve, left, 2, NULL, owned, MESH_INVALID);
        numeric_rejected(ctx, convolution_pin, &convolve, right, 2, NULL, owned, MESH_INVALID);
    }
    MeshBlob blob = {0};
    const MeshAccounting before = mesh_context_usage(ctx);
    assert(mesh_value_export(ctx, foreign, "array/u32", NULL, 0, &blob) == MESH_INVALID);
    assert(!blob.data && !blob.size && !blob._owned);
    assert(mesh_context_usage(ctx).live_bytes == before.live_bytes && mesh_context_usage(ctx).emitted_bytes == before.emitted_bytes);
    values[3] = ntt_prime - 1;
    check(ctx, owned, values, 4);
    check(other, foreign, values, 4);
    mesh_value_release(foreign);
    mesh_value_release(owned);
    assert(mesh_context_destroy(other) == MESH_OK && mesh_context_destroy(ctx) == MESH_OK);
}

static void interpolation_evaluation_bounds(void)
{
    enum { n_max = 32 };
    const MeshRequest request = {.operation_id = "polynomial.evaluate"};
    const uint32_t one = 1, two = 2, six = 6;
    const uint32_t magnitudes[] = {0, 1, 2, 3, 4, 5};
    const MeshNumberInput half = {.numerator = {1, 1, &one}, .denominator = {1, 1, &two}};
    const MeshNumberInput point = {.numerator = {1, 1, &six}};
    MeshNumberInput exact_nodes[6] = {0}, exact_coefficients[6] = {half, half};
    for (size_t i = 1; i < 6; ++i)
        exact_nodes[i].numerator = (MeshIntegerInput){1, 1, magnitudes + i};
    const MeshNewtonPolynomialInput exact = {MESH_DOMAIN_Q, 6, exact_nodes, exact_coefficients};
    MeshContext *ctx = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    MeshValue *f = numeric_value(ctx, "polynomial.newton@1", &exact, sizeof exact);
    MeshValue *x = numeric_value(ctx, "scalar.rational@1", &point, sizeof point);
    const MeshValue *args[] = {f, x};
    MeshValue *answer = numeric_call(ctx, "S40.evaluate.v1", &request, args, 2, NULL);
    check_rational_text(ctx, answer, "7/2");
    mesh_value_release(answer);
    mesh_value_release(x);
    mesh_value_release(f);
    assert(mesh_context_destroy(ctx) == MESH_OK);

    MeshNumberInput nodes[n_max] = {0}, coeffs[n_max] = {0};
    for (size_t i = 0; i < n_max; ++i)
        nodes[i].interval = (MeshInterval){(double)i, (double)i};
    coeffs[0].interval = (MeshInterval){2, 2};
    coeffs[1].interval = (MeshInterval){1, 1};
    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_ENCLOSED;
    const MeshInterval at = {0.5, 0.5};
    size_t first = 0;
    for (size_t n = 4; n <= n_max; n *= 2) {
        const MeshNewtonPolynomialInput input = {MESH_DOMAIN_INTERVAL, n, nodes, coeffs};
        assert(mesh_context_create(NULL, &ctx) == MESH_OK);
        f = numeric_value(ctx, "polynomial.newton@1", &input, sizeof input);
        x = numeric_value(ctx, "scalar.interval@1", &at, sizeof at);
        const MeshValue *enclosed_args[] = {f, x};
        const size_t before = mesh_context_usage(ctx).charged_work;
        answer = numeric_call(ctx, "S40.evaluate.interval.v1", &request, enclosed_args, 2, &policy);
        const size_t charged = mesh_context_usage(ctx).charged_work - before;
        if (n == 4)
            first = charged;
        assert(charged <= first * (n / 4 + 1));
        MeshInterval interval;
        assert(mesh_value_get_interval(ctx, answer, &interval) == MESH_OK && interval.lower <= 2.5 && interval.upper >= 2.5);
        mesh_value_release(answer);
        mesh_value_release(x);
        mesh_value_release(f);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
}

static void rational_newton_live_bound(void)
{
    enum { MAX_NODES = 256 };
    const size_t n = SIZE_MAX > UINT32_MAX ? MAX_NODES : 32;
    uint32_t magnitudes[MAX_NODES];
    MeshNumberInput nodes[MAX_NODES], coefficients[MAX_NODES] = {0};
    const uint32_t one = 1, two = 2, three = 3;
    for (size_t i = 0; i < n; ++i) {
        magnitudes[i] = (uint32_t)(i + 1);
        nodes[i] = (MeshNumberInput){.numerator = {1, 1, &magnitudes[i]}};
    }
    coefficients[0].numerator = (MeshIntegerInput){1, 1, &three};
    coefficients[1].numerator = (MeshIntegerInput){1, 1, &one};
    const MeshNewtonPolynomialInput code = {MESH_DOMAIN_Q, n, nodes, coefficients};
    const MeshNumberInput point = {.numerator = {1, 1, &three}, .denominator = {1, 1, &two}};
    const MeshRequest evaluate = {.operation_id = "polynomial.evaluate"};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    config.budget.live_bytes = SIZE_MAX > UINT32_MAX ? 4 * 1024 * 1024 : 256 * 1024;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *p = numeric_value(ctx, "polynomial.newton@1", &code, sizeof code);
    MeshValue *x = numeric_value(ctx, "scalar.rational@1", &point, sizeof point);
    const MeshValue *args[] = {p, x};
    MeshValue *out = NULL;
    assert(mesh_call(ctx, &evaluate, args, 2, NULL, &out) == MESH_OK);
    check_rational_text(ctx, out, "7/2");
    assert(mesh_context_usage(ctx).peak_bytes < config.budget.live_bytes);
    mesh_value_release(out);
    mesh_value_release(x);
    mesh_value_release(p);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}
