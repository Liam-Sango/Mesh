enum { IG_NODES = 8, IG_CASE_BYTES = 4 * 1024 * 1024 };

typedef struct { int64_t numerator, denominator; } IgFraction;

typedef struct {
    size_t count;
    IgFraction nodes[IG_NODES], values[IG_NODES], coefficients[IG_NODES];
} IgFixture;

typedef struct {
    MeshNumberInput atoms[2][IG_NODES];
    uint32_t numerators[2][IG_NODES][2], denominators[2][IG_NODES][2];
} IgEncoding;

static int64_t ig_magnitude(int64_t value)
{
    if (value == INT64_MIN) exit(2);
    return value < 0 ? -value : value;
}

static int64_t ig_product(int64_t a, int64_t b)
{
    if (a && ig_magnitude(b) > INT64_MAX / ig_magnitude(a)) exit(2);
    return a * b;
}

static int64_t ig_sum(int64_t a, int64_t b)
{
    if ((b > 0 && a > INT64_MAX - b) || (b < 0 && a < -INT64_MAX - b)) exit(2);
    return a + b;
}

static int64_t ig_gcd(int64_t a, int64_t b)
{
    while (b) {
        const int64_t next = a % b;
        a = b;
        b = next;
    }
    return a;
}

static IgFraction ig_fraction(int64_t numerator, int64_t denominator)
{
    if (!denominator || denominator == INT64_MIN) exit(2);
    if (denominator < 0) {
        denominator = -denominator;
        if (numerator == INT64_MIN) exit(2);
        numerator = -numerator;
    }
    const int64_t gcd = ig_gcd(ig_magnitude(numerator), denominator);
    return (IgFraction){numerator / gcd, denominator / gcd};
}

static IgFraction ig_add(IgFraction a, IgFraction b, size_t *operations)
{
    ++*operations;
    const int64_t common = ig_gcd(a.denominator, b.denominator);
    const int64_t left = a.denominator / common, right = b.denominator / common;
    return ig_fraction(ig_sum(ig_product(a.numerator, right), ig_product(b.numerator, left)),
                       ig_product(left, b.denominator));
}

static IgFraction ig_subtract(IgFraction a, IgFraction b, size_t *operations)
{
    b.numerator = -b.numerator;
    return ig_add(a, b, operations);
}

static IgFraction ig_multiply(IgFraction a, IgFraction b, size_t *operations)
{
    ++*operations;
    const int64_t left = ig_gcd(ig_magnitude(a.numerator), b.denominator);
    const int64_t right = ig_gcd(ig_magnitude(b.numerator), a.denominator);
    return (IgFraction){ig_product(a.numerator / left, b.numerator / right),
                        ig_product(a.denominator / right, b.denominator / left)};
}

static IgFraction ig_divide(IgFraction a, IgFraction b, size_t *operations)
{
    return ig_multiply(a, ig_fraction(b.denominator, b.numerator), operations);
}

static IgFraction ig_evaluate(const IgFraction *coefficients, size_t count, IgFraction x, size_t *operations)
{
    IgFraction result = coefficients[count - 1];
    for (size_t i = count - 1; i > 0; --i)
        result = ig_add(ig_multiply(result, x, operations), coefficients[i - 1], operations);
    return result;
}

/* Build P(x)=product_j(x-x_j) once. Synthetic division gives each Lagrange
 * numerator in linear work, and evaluation at its own node normalizes it.
 * This recovers every monomial coefficient in quadratic rational work. */
static size_t ig_lagrange(const IgFixture *fixture, IgFraction *out)
{
    const size_t n = fixture->count;
    IgFraction basis[IG_NODES + 1] = {{1, 1}}, quotient[IG_NODES];
    size_t operations = 0;
    for (size_t i = 0; i < n; ++i) {
        const IgFraction x = fixture->nodes[i];
        basis[i + 1] = basis[i];
        for (size_t j = i; j > 0; --j)
            basis[j] = ig_subtract(basis[j - 1], ig_multiply(x, basis[j], &operations), &operations);
        basis[0] = ig_multiply((IgFraction){-x.numerator, x.denominator}, basis[0], &operations);
        out[i] = (IgFraction){0, 1};
    }
    for (size_t i = 0; i < n; ++i) {
        const IgFraction x = fixture->nodes[i];
        quotient[n - 1] = basis[n];
        for (size_t j = n - 1; j > 0; --j)
            quotient[j - 1] = ig_add(basis[j], ig_multiply(x, quotient[j], &operations), &operations);
        const IgFraction denominator = ig_evaluate(quotient, n, x, &operations);
        const IgFraction weight = ig_divide(fixture->values[i], denominator, &operations);
        for (size_t j = 0; j < n; ++j)
            out[j] = ig_add(out[j], ig_multiply(weight, quotient[j], &operations), &operations);
    }
    return operations;
}

static size_t ig_vandermonde(const IgFixture *fixture, IgFraction *matrix)
{
    const size_t n = fixture->count, stride = n + 1;
    size_t operations = 0;
    for (size_t i = 0; i < n; ++i) {
        IgFraction *row = matrix + i * stride;
        row[0] = (IgFraction){1, 1};
        for (size_t j = 1; j < n; ++j) row[j] = ig_multiply(row[j - 1], fixture->nodes[i], &operations);
        row[n] = fixture->values[i];
    }
    return operations;
}

/* Distinct nodes make every leading square Vandermonde block nonsingular,
 * so elimination in source order needs no pivot permutation. */
static size_t ig_dense_solve(IgFraction *matrix, size_t n, IgFraction *out)
{
    const size_t stride = n + 1;
    size_t operations = 0;
    for (size_t i = 0; i < n; ++i) {
        const IgFraction *pivot = matrix + i * stride;
        if (!pivot[i].numerator) exit(2);
        for (size_t j = i + 1; j < n; ++j) {
            IgFraction *row = matrix + j * stride;
            const IgFraction scale = ig_divide(row[i], pivot[i], &operations);
            for (size_t k = i + 1; k <= n; ++k)
                row[k] = ig_subtract(row[k], ig_multiply(scale, pivot[k], &operations), &operations);
            row[i] = (IgFraction){0, 1};
        }
    }
    for (size_t i = n; i-- > 0;) {
        const IgFraction *row = matrix + i * stride;
        IgFraction rhs = row[n];
        for (size_t j = i + 1; j < n; ++j)
            rhs = ig_subtract(rhs, ig_multiply(row[j], out[j], &operations), &operations);
        out[i] = ig_divide(rhs, row[i], &operations);
    }
    return operations;
}

static void ig_fixture(IgFixture *fixture, size_t count, unsigned width, unsigned node_profile, uint32_t seed)
{
    const IgFraction mixed[] = {{0, 1}, {1, 2}, {-2, 3}, {2, 5}, {-3, 4}, {1, 3}, {-1, 5}, {3, 5}};
    uint32_t random = seed;
    const uint32_t leading = UINT32_C(1) << (width - 1);
    fixture->count = count;
    for (size_t i = 0; i < count; ++i) {
        const int64_t index = (int64_t)((i + 1) / 2);
        fixture->nodes[i] = node_profile ? mixed[i] : ig_fraction(i % 2 ? index : -index, 2);
        uint32_t magnitude = leading + ((matrix_word(&random) >> 8) & (leading - 1));
        if (magnitude % 17 == 0) {
            if (magnitude == 2 * leading - 1) --magnitude;
            else ++magnitude;
        }
        const int sign = (i + seed) % 2 ? 1 : -1;
        fixture->coefficients[i] = ig_fraction(sign * (int64_t)magnitude, 17);
    }
    size_t preparation = 0;
    for (size_t i = 0; i < count; ++i)
        fixture->values[i] = ig_evaluate(fixture->coefficients, count, fixture->nodes[i], &preparation);
}

static MeshIntegerInput ig_integer_input(int64_t number, uint32_t limbs[2])
{
    const uint64_t magnitude = (uint64_t)ig_magnitude(number);
    limbs[0] = (uint32_t)magnitude;
    limbs[1] = (uint32_t)(magnitude >> 32);
    return (MeshIntegerInput){number < 0 ? -1 : number > 0, limbs[1] ? 2u : number != 0, limbs};
}

static void ig_encode(const IgFixture *fixture, IgEncoding *encoding)
{
    const IgFraction *arrays[] = {fixture->nodes, fixture->values};
    for (size_t k = 0; k < sizeof arrays / sizeof *arrays; ++k)
        for (size_t i = 0; i < fixture->count; ++i) {
            const IgFraction value = arrays[k][i];
            encoding->atoms[k][i] = (MeshNumberInput){
                .numerator = ig_integer_input(value.numerator, encoding->numerators[k][i]),
                .denominator = ig_integer_input(value.denominator, encoding->denominators[k][i]),
            };
        }
}

static size_t ig_format_coefficients(const IgFraction *coefficients, size_t count, char (*text)[CANONICAL_BYTES])
{
    int64_t factorial = 1;
    size_t bytes = 0;
    for (size_t i = 0; i < count; ++i) {
        fraction_text(text[i], ig_product(coefficients[i].numerator, factorial), (uint64_t)coefficients[i].denominator);
        bytes += strlen(text[i]);
        factorial *= (int64_t)(i + 1);
    }
    return bytes;
}

static void ig_validate_reference(const IgFixture *fixture, const IgFraction *coefficients)
{
    for (size_t i = 0; i < fixture->count; ++i)
        if (coefficients[i].numerator != fixture->coefficients[i].numerator ||
            coefficients[i].denominator != fixture->coefficients[i].denominator) exit(2);
}

/* The public polynomial handle has no coefficient-array exporter. The
 * ordered jet of derivatives at zero multiplies coefficient i by i! and
 * is an exact bijection. Both references format the same signed rationals. */
static void ig_decode_mesh(MeshContext *ctx, MeshValue *polynomial, const MeshValue *zero, size_t count,
                           char (*expected)[CANONICAL_BYTES], size_t expected_bytes)
{
    const MeshRequest evaluate = {.operation_id = "polynomial.evaluate"}, derivative = {.operation_id = "calculus.partial"};
    MeshValueInfo info;
    CHECK(mesh_value_describe(polynomial, &info));
    if (info.terms_upper != count || info.domain != MESH_DOMAIN_Q || info.guarantee != MESH_PRECISION_EXACT ||
        strcmp(info.format_id, "polynomial.univariate@1")) exit(2);
    const size_t before = mesh_context_usage(ctx).emitted_bytes;
    MeshValue *current = polynomial;
    for (size_t i = 0; i < count; ++i) {
        const MeshValue *args[] = {current, zero};
        MeshValue *value = NULL;
        MeshBlob blob = {0};
        CHECK(mesh_call_specialist(ctx, "S25.poly.evaluate.v1", &evaluate, args, 2, NULL, &value));
        CHECK(mesh_value_export(ctx, value, "text/canonical", NULL, 0, &blob));
        if (blob.size != strlen(expected[i]) || memcmp(blob.data, expected[i], blob.size)) {
            fprintf(stderr, "S40 coefficient %zu/%zu expected %s, got %s\n", i, count, expected[i], (const char *)blob.data);
            exit(2);
        }
        mesh_blob_release(ctx, &blob);
        mesh_value_release(value);
        if (i + 1 < count) {
            MeshValue *next = NULL;
            CHECK(mesh_call_specialist(ctx, "S25.poly.derivative.v1", &derivative, args, 1, NULL, &next));
            mesh_value_release(current);
            current = next;
        }
    }
    mesh_value_release(current);
    if (mesh_context_usage(ctx).emitted_bytes - before != expected_bytes) exit(2);
}

static void ig_case(size_t count, unsigned width, unsigned profile, uint32_t seed)
{
    const MeshRequest interpolate = {.operation_id = "polynomial.interpolate"},
                      monomial = {.operation_id = "polynomial.to_monomial"};
    IgFixture fixture;
    IgEncoding encoding;
    double started = now();
    ig_fixture(&fixture, count, width, profile, seed);
    const double construction = now() - started;
    started = now();
    ig_encode(&fixture, &encoding);
    const MeshNumericVectorInput nodes = {MESH_DOMAIN_Q, count, NULL, encoding.atoms[0]},
                                 values = {MESH_DOMAIN_Q, count, NULL, encoding.atoms[1]};
    const MeshNumberInput zero = {0};
    const double input_encoding = now() - started;

    char expected[IG_NODES][CANONICAL_BYTES];
    const size_t expected_bytes = ig_format_coefficients(fixture.coefficients, count, expected);
    const size_t structured_payload = sizeof fixture + (3 * IG_NODES + 1) * sizeof(IgFraction) + 2 * sizeof expected;
    const size_t matrix_bytes = count * (count + 1) * sizeof(IgFraction);
    const size_t explicit_payload = sizeof fixture + matrix_bytes + IG_NODES * sizeof(IgFraction) + 2 * sizeof expected;
    const size_t resident = sizeof fixture + sizeof encoding + sizeof nodes + sizeof values + sizeof zero + sizeof expected;
    if (structured_payload > IG_CASE_BYTES || explicit_payload > IG_CASE_BYTES || resident > IG_CASE_BYTES) exit(2);

    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    config.budget.live_bytes = IG_CASE_BYTES;
    config.budget.resident_bytes = resident;
    config.budget.output_bytes = 32768;
    MeshContext *ctx = NULL;
    CHECK(mesh_context_create(&config, &ctx));
    MeshValue *x = NULL, *y = NULL, *origin = NULL;
    started = now();
    CHECK(mesh_value_import(ctx, "vector.number@1", &nodes, sizeof nodes, &x));
    CHECK(mesh_value_import(ctx, "vector.number@1", &values, sizeof values, &y));
    CHECK(mesh_value_import(ctx, "scalar.rational@1", &zero, sizeof zero, &origin));
    const double importing = now() - started;
    const size_t import_work = mesh_context_usage(ctx).charged_work;

    MeshGraph *graph = NULL;
    MeshPlan *plan = NULL;
    MeshNodeId inputs[2], intermediate, output;
    const MeshValue *args[] = {x, y};
    started = now();
    CHECK(mesh_graph_create(ctx, &graph));
    CHECK(mesh_graph_input(graph, 0, &inputs[0]));
    CHECK(mesh_graph_input(graph, 1, &inputs[1]));
    CHECK(mesh_graph_add(graph, &interpolate, inputs, 2, &intermediate));
    CHECK(mesh_graph_add(graph, &monomial, &intermediate, 1, &output));
    CHECK(mesh_graph_set_outputs(graph, &output, 1));
    CHECK(mesh_plan_compile(ctx, graph, args, 2, NULL, &plan));
    const double planning = now() - started;
    const size_t plan_work = mesh_context_usage(ctx).charged_work - import_work;
    MeshBlob explain = {0};
    CHECK(mesh_plan_explain(ctx, plan, &explain));
    printf("route=%s\n", (const char *)explain.data);
    mesh_blob_release(ctx, &explain);

    double structured[REPS], dense_construction[REPS], dense[REPS], reference_decode[2][REPS];
    double calls[3][REPS], mesh_decode[3][REPS], interpolating[2][REPS], converting[2][REPS];
    size_t work[3] = {0}, decode_work[3] = {0}, structured_ops = 0, dense_build_ops = 0, dense_solve_ops = 0;
    size_t stored_inputs = 0, stored_newton = 0, stored_monomial = 0;
    size_t input_bits[2], newton_bits = 0, monomial_bits = 0;
    for (size_t i = 0; i < 2; ++i) {
        MeshValueInfo info;
        CHECK(mesh_value_describe(args[i], &info));
        stored_inputs += info.stored_bytes;
        input_bits[i] = info.coefficient_bits_upper;
    }
    for (size_t repetition = 0; repetition < REPS; ++repetition) {
        IgFraction coefficients[IG_NODES];
        char text[IG_NODES][CANONICAL_BYTES];
        started = now();
        structured_ops = ig_lagrange(&fixture, coefficients);
        structured[repetition] = now() - started;
        started = now();
        const size_t structured_bytes = ig_format_coefficients(coefficients, count, text);
        reference_decode[0][repetition] = now() - started;
        if (structured_bytes != expected_bytes) exit(2);
        ig_validate_reference(&fixture, coefficients);
        for (size_t i = 0; i < count; ++i) if (strcmp(text[i], expected[i])) exit(2);

        started = now();
        IgFraction *matrix = malloc(matrix_bytes);
        if (!matrix) exit(1);
        dense_build_ops = ig_vandermonde(&fixture, matrix);
        dense_construction[repetition] = now() - started;
        started = now();
        dense_solve_ops = ig_dense_solve(matrix, count, coefficients);
        dense[repetition] = now() - started;
        free(matrix);
        started = now();
        const size_t dense_bytes = ig_format_coefficients(coefficients, count, text);
        reference_decode[1][repetition] = now() - started;
        if (dense_bytes != expected_bytes) exit(2);
        ig_validate_reference(&fixture, coefficients);
        for (size_t i = 0; i < count; ++i) if (strcmp(text[i], expected[i])) exit(2);

        for (size_t method = 0; method < 3; ++method) {
            MeshValue *polynomial = NULL;
            const size_t before = mesh_context_usage(ctx).charged_work;
            started = now();
            if (method == 2) {
                CHECK(mesh_plan_run(ctx, plan, args, 2, &polynomial, 1));
            } else {
                MeshValue *newton = NULL;
                CHECK(method == 0 ? mesh_call_specialist(ctx, "S40.interpolate.v1", &interpolate, args, 2, NULL, &newton)
                                  : mesh_call(ctx, &interpolate, args, 2, NULL, &newton));
                const double middle = now();
                const MeshValue *operand[] = {newton};
                CHECK(method == 0 ? mesh_call_specialist(ctx, "S40.monomial.v1", &monomial, operand, 1, NULL, &polynomial)
                                  : mesh_call(ctx, &monomial, operand, 1, NULL, &polynomial));
                interpolating[method][repetition] = middle - started;
                converting[method][repetition] = now() - middle;
                if (method == 0 && repetition == 0) {
                    MeshValueInfo info;
                    CHECK(mesh_value_describe(newton, &info));
                    stored_newton = info.stored_bytes;
                    newton_bits = info.coefficient_bits_upper;
                }
                mesh_value_release(newton);
            }
            calls[method][repetition] = now() - started;
            const size_t completed = mesh_context_usage(ctx).charged_work;
            work[method] = completed - before;
            MeshValueInfo info;
            CHECK(mesh_value_describe(polynomial, &info));
            stored_monomial = info.stored_bytes;
            monomial_bits = info.coefficient_bits_upper;
            started = now();
            ig_decode_mesh(ctx, polynomial, origin, count, expected, expected_bytes);
            mesh_decode[method][repetition] = now() - started;
            decode_work[method] = mesh_context_usage(ctx).charged_work - completed;
        }
    }
    const MeshAccounting usage = mesh_context_usage(ctx);
    if (usage.peak_bytes > config.budget.live_bytes) exit(2);
    /* The two Mesh kernels perform 3n(n−1)/2 divided-difference operations
     * and n(n−1) conversion operations. These are rational operation counts,
     * as in the two references. Charged work also counts bit, storage, plan,
     * and other costs, and has a separate work model. */
    printf("interpolation_growth nodes=%zu degree=%zu width=%u profile=%s seed=%u result=verified "
           "input_bytes=%zu stored_bytes=%zu newton_bytes=%zu monomial_bytes=%zu peak_bytes=%zu cap_bytes=%zu "
           "node_bits=%zu sample_bits=%zu newton_bits=%zu monomial_bits=%zu "
           "structured_payload_bytes=%zu explicit_payload_bytes=%zu output=exact_zero_jet:%zu:%zu "
           "construction_us=%.3f encode_us=%.3f import_us=%.3f plan_us=%.3f "
           "structured_rational_ops=%zu explicit_build_rational_ops=%zu explicit_solve_rational_ops=%zu "
           "mesh_kernel_rational_ops_analytic=%zu import_work=%zu plan_work=%zu "
           "direct_work=%zu routed_work=%zu reuse_work=%zu direct_decode_work=%zu routed_decode_work=%zu reuse_decode_work=%zu",
           count, count - 1, width, profile ? "mixed_denominators" : "dyadic", (unsigned)seed,
           resident, stored_inputs, stored_newton, stored_monomial, usage.peak_bytes, (size_t)IG_CASE_BYTES,
           input_bits[0], input_bits[1], newton_bits, monomial_bits,
           structured_payload, explicit_payload, count, expected_bytes, construction * 1e6, input_encoding * 1e6,
           importing * 1e6, planning * 1e6, structured_ops, dense_build_ops, dense_solve_ops,
           5 * count * (count - 1) / 2, import_work, plan_work, work[0], work[1], work[2],
           decode_work[0], decode_work[1], decode_work[2]);
    report("structured", structured);
    report("structured_decode", reference_decode[0]);
    report("explicit_construct", dense_construction);
    report("explicit_solve", dense);
    report("explicit_decode", reference_decode[1]);
    report("direct_interpolate", interpolating[0]);
    report("direct_monomial", converting[0]);
    report("routed_interpolate", interpolating[1]);
    report("routed_monomial", converting[1]);
    const char *names[] = {"direct", "routed", "reuse"}, *decodes[] = {"direct_decode", "routed_decode", "reuse_decode"};
    for (size_t method = 0; method < 3; ++method) {
        report(names[method], calls[method]);
        report(decodes[method], mesh_decode[method]);
    }
    puts("");
    mesh_plan_release(plan);
    mesh_graph_release(graph);
    mesh_value_release(origin);
    mesh_value_release(y);
    mesh_value_release(x);
    CHECK(mesh_context_destroy(ctx));
}

static void run_interpolation_growth_comparisons(void)
{
    for (uint32_t seed = 1; seed <= 3; ++seed) {
        const size_t max_nodes = SIZE_MAX <= UINT32_MAX ? 4 : IG_NODES;
        for (size_t count = 3; count <= max_nodes; ++count) ig_case(count, 4, 0, seed);
        ig_case(4, 2, 0, seed);
        ig_case(4, 8, 0, seed);
        ig_case(4, 4, 1, seed);
        if (SIZE_MAX > UINT32_MAX) {
            ig_case(6, 4, 1, seed);
            ig_case(8, 4, 1, seed);
        }
    }
}
