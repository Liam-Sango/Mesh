static uint32_t test_mod_pow(uint32_t base, uint32_t exponent)
{
    if (!exponent)
        return 1;
    const uint64_t half = test_mod_pow(base, exponent / 2);
    const uint64_t square = half * half % ntt_prime;
    return (uint32_t)((exponent & 1) ? square * base % ntt_prime : square);
}

static void direct_transform(const uint32_t *coefficients, uint32_t *answer, size_t n, bool inverse)
{
    uint32_t powers[32] = {1};
    assert(n <= sizeof powers / sizeof powers[0]);
    const uint32_t root = test_mod_pow(3, (ntt_prime - 1) / (uint32_t)n);
    assert(test_mod_pow(root, (uint32_t)n) == 1);
    assert(n == 1 || test_mod_pow(root, (uint32_t)n / 2) == ntt_prime - 1);
    for (size_t i = 1; i < n; ++i)
        powers[i] = (uint32_t)((uint64_t)powers[i - 1] * root % ntt_prime);
    const uint32_t scale = inverse ? test_mod_pow((uint32_t)n, ntt_prime - 2) : 1;
    for (size_t k = 0; k < n; ++k) {
        uint64_t total = 0;
        for (size_t j = 0; j < n; ++j) {
            size_t index = k * j % n;
            if (inverse && index)
                index = n - index;
            total = (total + (uint64_t)coefficients[j] * powers[index]) % ntt_prime;
        }
        answer[k] = (uint32_t)(total * scale % ntt_prime);
    }
}

static void spectral_oracle_and_guards(void)
{
    /* Trial division checks the field prime independently of the radix-2 kernel. */
    assert((ntt_prime - 1) == (UINT32_C(1) << 23) * 7 * 17);
    for (uint32_t factor = 2; factor <= ntt_prime / factor; ++factor)
        assert(ntt_prime % factor);
    const uint32_t factors[] = {2, 7, 17};
    for (size_t i = 0; i < sizeof factors / sizeof factors[0]; ++i)
        assert(test_mod_pow(3, (ntt_prime - 1) / factors[i]) != 1);

    const MeshRequest transform = {.operation_id = "spectral.ntt"};
    const MeshAttr inverse = {.key = "inverse", .kind = MESH_ATTR_BOOL, .as.boolean = true};
    const MeshRequest untransform = {"spectral.ntt", &inverse, 1};
    const MeshRequest convolution = {.operation_id = "signal.convolve"};
    MeshContext *ctx = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    for (size_t n = 1; n <= 32; n *= 2) {
        uint32_t input[32], original[32], forward[32], backward[32];
        for (size_t i = 0; i < n; ++i)
            input[i] = (uint32_t)((ntt_prime - 1 - i * i * 723) % ntt_prime);
        memcpy(original, input, n * sizeof *input);
        MeshValue *source = import_modular_signal(ctx, input, n);
        input[0] = 0;
        direct_transform(original, forward, n, false);
        direct_transform(original, backward, n, true);
        const MeshValue *args[] = {source};
        MeshValue *t = numeric_call(ctx, "S41.ntt.v1", &transform, args, 1, NULL);
        MeshValue *u = numeric_call(ctx, "S41.ntt.v1", &untransform, args, 1, NULL);
        check(ctx, source, original, n);
        mesh_value_release(source);
        check(ctx, t, forward, n);
        check(ctx, u, backward, n);
        mesh_value_release(u);
        mesh_value_release(t);
    }

    const size_t left_sizes[] = {8, 5, 0}, right_sizes[] = {8, 13, 7};
    for (size_t c = 0; c < sizeof left_sizes / sizeof left_sizes[0]; ++c) {
        const size_t n = left_sizes[c], m = right_sizes[c];
        uint32_t a[8], b[13], product[20] = {0};
        for (size_t i = 0; i < n; ++i)
            a[i] = ntt_prime - 1 - (uint32_t)(17 * i);
        for (size_t j = 0; j < m; ++j)
            b[j] = ntt_prime - 1 - (uint32_t)(j * j);
        for (size_t i = 0; i < n; ++i)
            for (size_t j = 0; j < m; ++j)
                product[i + j] = (uint32_t)(((uint64_t)a[i] * b[j] + product[i + j]) % ntt_prime);
        MeshValue *left = import_modular_signal(ctx, n ? a : NULL, n), *right = import_modular_signal(ctx, b, m);
        const MeshValue *args[] = {left, right};
        MeshValue *output = numeric_call(ctx, "S41.convolve.v1", &convolution, args, 2, NULL);
        mesh_value_release(right);
        mesh_value_release(left);
        check(ctx, output, product, n ? n + m - 1 : 0);
        mesh_value_release(output);
    }
    puts("registration_oracle S41.ntt.v1 inputs=5 domain=5 case=direct-forward-and-inverse-dft checks=126");
    puts("registration_oracle S41.convolve.v1 inputs=5,5 domain=5 case=schoolbook-convolution checks=32");
    const uint32_t coefficients[] = {1, 0, 2}, outside[] = {998244353};
    MeshValue *odd = import_modular_signal(ctx, coefficients, 3), *empty = import_modular_signal(ctx, NULL, 0);
    const MeshValue *only[] = {odd};
    numeric_rejected(ctx, "S41.ntt.v1", &transform, only, 1, NULL, odd, MESH_INVALID);
    only[0] = empty;
    numeric_rejected(ctx, "S41.ntt.v1", &transform, only, 1, NULL, empty, MESH_INVALID);
    MeshValue *even = import_modular_signal(ctx, coefficients, 2);
    only[0] = even;
    const MeshAttr unsupported[] = {
        {.key = "modulus", .kind = MESH_ATTR_U64, .as.u64 = 17},
        {.key = "root", .kind = MESH_ATTR_U64, .as.u64 = 1},
        {.key = "inverse", .kind = MESH_ATTR_U64, .as.u64 = 1},
    };
    for (size_t i = 0; i < sizeof unsupported / sizeof unsupported[0]; ++i) {
        const MeshRequest query = {"spectral.ntt", &unsupported[i], 1};
        numeric_rejected(ctx, "S41.ntt.v1", &query, only, 1, NULL, even, MESH_INVALID);
    }
    const MeshModularSignalInput out_of_field = {1, outside}, missing = {1, NULL},
                                 impossible = {SIZE_MAX / sizeof(uint32_t) + 1, coefficients};
    numeric_bad_import(ctx, "signal.modular@1", &out_of_field, sizeof out_of_field, even, MESH_INVALID);
    numeric_bad_import(ctx, "signal.modular@1", &missing, sizeof missing, even, MESH_INVALID);
    numeric_bad_import(ctx, "signal.modular@1", &impossible, sizeof impossible, even, MESH_BUDGET);
    numeric_bad_import(ctx, "signal.modular@17", &out_of_field, sizeof out_of_field, even, MESH_UNSUPPORTED);
    MeshContext *external = NULL;
    assert(mesh_context_create(NULL, &external) == MESH_OK);
    MeshValue *foreign = import_modular_signal(external, coefficients, 2);
    const MeshValue *mixed[] = {even, foreign};
    numeric_rejected(ctx, "S41.convolve.v1", &convolution, mixed, 2, NULL, even, MESH_INVALID);
    mesh_value_release(foreign);
    assert(mesh_context_destroy(external) == MESH_OK);
    mesh_value_release(even);
    mesh_value_release(empty);
    mesh_value_release(odd);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void spectral_size_limits(void)
{
    const size_t max_length = (size_t)1 << 23;
    uint32_t *samples = calloc(max_length + 1, sizeof *samples);
    assert(samples != NULL);
    MeshContext *ctx = NULL;
    MeshConfig config = mesh_config_default();
    /* Permit two complete input validations and copies without admitting
     * the maximal transform. */
    config.budget.work_units = (size_t)1 << 28;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *long_signal = import_modular_signal(ctx, samples, max_length + 1);
    const MeshRequest transform = {.operation_id = "spectral.ntt"};
    const MeshRequest convolution = {.operation_id = "signal.convolve"};
    const MeshValue *args[] = {long_signal};
    numeric_rejected(ctx, "S41.ntt.v1", &transform, args, 1, NULL, long_signal, MESH_INVALID);
    mesh_value_release(long_signal);
    samples[0] = 2;
    samples[1] = ntt_prime - 1;
    samples[max_length / 2] = 3;
    long_signal = import_modular_signal(ctx, samples, max_length);
    args[0] = long_signal;
    numeric_rejected(ctx, "S41.ntt.v1", &transform, args, 1, NULL, long_signal, MESH_BUDGET);
    const uint32_t pair[] = {1, 2};
    MeshValue *short_signal = import_modular_signal(ctx, pair, 2);
    const MeshValue *too_long[] = {long_signal, short_signal};
    numeric_rejected(ctx, "S41.convolve.v1", &convolution, too_long, 2, NULL, long_signal, MESH_NO_ROUTE);
    mesh_value_release(short_signal);
    mesh_value_release(long_signal);
    assert(mesh_context_destroy(ctx) == MESH_OK);

    config.budget.work_units = SIZE_MAX;
    config.budget.output_bytes = max_length * sizeof *samples;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    long_signal = import_modular_signal(ctx, samples, max_length);
    assert(mesh_context_usage(ctx).charged_work >= 14 * max_length);
    free(samples);
    args[0] = long_signal;
    size_t before = mesh_context_usage(ctx).charged_work;
    MeshValue *spectrum = numeric_call(ctx, "S41.ntt.v1", &transform, args, 1, NULL);
    /* Two modular products, two comparisons and two arithmetic updates
     * per butterfly, plus the input copy and initialized output buffer. */
    const size_t forward_minimum = max_length * (4 * 23 + 2 * sizeof(uint32_t));
    assert(mesh_context_usage(ctx).charged_work - before >= forward_minimum);
    mesh_value_release(long_signal);
    MeshBlob values = {0};
    assert(mesh_value_export(ctx, spectrum, "array/u32", NULL, 0, &values) == MESH_OK);
    assert(values.size == max_length * sizeof(uint32_t));
    const uint32_t *coefficients = values.data;
    const uint32_t root = test_mod_pow(3, (ntt_prime - 1) / (uint32_t)max_length);
    uint32_t power = 1;
    for (size_t k = 0; k < max_length; ++k) {
        /* The three impulses give 2 - root^k + 3(-1)^k. */
        const uint32_t base = k & 1 ? ntt_prime - 1 : 5;
        assert(coefficients[k] == (base + ntt_prime - power) % ntt_prime);
        power = (uint32_t)((uint64_t)power * root % ntt_prime);
    }
    /* On 32-bit size_t the two individually representable transforms can
     * exceed one context's cumulative work allowance. */
    MeshContext *inverse_ctx = NULL;
    assert(mesh_context_create(&config, &inverse_ctx) == MESH_OK);
    MeshValue *inverse_input = import_modular_signal(inverse_ctx, coefficients, max_length);
    mesh_blob_release(ctx, &values);
    mesh_value_release(spectrum);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    ctx = inverse_ctx;
    const MeshAttr inverse = {.key = "inverse", .kind = MESH_ATTR_BOOL, .as.boolean = true};
    const MeshRequest untransform = {"spectral.ntt", &inverse, 1};
    args[0] = inverse_input;
    before = mesh_context_usage(ctx).charged_work;
    MeshValue *recovered = numeric_call(ctx, "S41.ntt.v1", &untransform, args, 1, NULL);
    assert(mesh_context_usage(ctx).charged_work - before >= forward_minimum + 2 * max_length);
    mesh_value_release(inverse_input);
    assert(mesh_value_export(ctx, recovered, "array/u32", NULL, 0, &values) == MESH_OK);
    assert(values.size == max_length * sizeof(uint32_t));
    coefficients = values.data;
    for (size_t j = 0; j < max_length; ++j) {
        const uint32_t expected = j == 0 ? 2 : j == 1 ? ntt_prime - 1 : j == max_length / 2 ? 3 : 0;
        assert(coefficients[j] == expected);
    }
    printf("registration_oracle S41.ntt.v1 inputs=5 domain=5 case=maximum-transform-length checks=%zu\n",
           2 * max_length);
    assert(mesh_context_usage(ctx).emitted_bytes == config.budget.output_bytes);
    mesh_blob_release(ctx, &values);
    mesh_value_release(recovered);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void spectral_work_caps(void)
{
    uint32_t a[16], b[5];
    for (size_t j = 0; j < 16; ++j)
        a[j] = ntt_prime - 1 - (uint32_t)(j * j);
    for (size_t j = 0; j < 5; ++j)
        b[j] = ntt_prime - 1 - (uint32_t)(31 * j);
    const MeshAttr inverse = {.key = "inverse", .kind = MESH_ATTR_BOOL, .as.boolean = true};
    const MeshRequest queries[] = {{.operation_id = "spectral.ntt"}, {"spectral.ntt", &inverse, 1},
                                   {.operation_id = "signal.convolve"}, {.operation_id = "signal.convolve"}};
    for (size_t k = 0; k < sizeof queries / sizeof queries[0]; ++k) {
        const size_t n = 16, m = k < 2 ? 0 : k + 2;
        const size_t count = m ? 2 : 1, length = m ? n + m - 1 : n;
        uint32_t expected[20] = {0};
        if (m) {
            for (size_t i = 0; i < n; ++i)
                for (size_t j = 0; j < m; ++j)
                    expected[i + j] = (uint32_t)(((uint64_t)a[i] * b[j] + expected[i + j]) % ntt_prime);
        } else {
            direct_transform(a, expected, n, k == 1);
        }
        for (unsigned routed = 0; routed < 2; ++routed) {
            const char *pin = routed ? NULL : m ? "S41.convolve.v1" : "S41.ntt.v1";
            size_t work = 0;
            for (unsigned trial = 0; trial < 3; ++trial) {
                MeshConfig config = mesh_config_default();
                config.budget.work_units = trial == 0 ? SIZE_MAX : work - (trial == 2);
                MeshContext *ctx = NULL;
                assert(mesh_context_create(&config, &ctx) == MESH_OK);
                MeshValue *first = import_modular_signal(ctx, a, n), *second = m ? import_modular_signal(ctx, b, m) : NULL;
                const MeshValue *inputs[] = {first, second};
                if (trial == 2) {
                    numeric_rejected(ctx, pin, &queries[k], inputs, count, NULL, first, MESH_BUDGET);
                } else {
                    MeshValue *result = numeric_call(ctx, pin, &queries[k], inputs, count, NULL);
                    const size_t charged = mesh_context_usage(ctx).charged_work;
                    if (trial == 0) {
                        assert(charged > 0);
                        work = charged;
                        check(ctx, result, expected, length);
                    } else {
                        assert(charged == work);
                    }
                    mesh_value_release(result);
                }
                mesh_value_release(second);
                mesh_value_release(first);
                assert(mesh_context_destroy(ctx) == MESH_OK);
            }
        }
    }
}
