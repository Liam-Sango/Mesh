static void piecewise_tests(void)
{
    uint32_t one = 1, two = 2;
    MeshNumberInput z = {0}, a = {.numerator = {1, 1, &one}}, b = {.numerator = {1, 1, &two}};
    MeshNumberInput breaks[] = {z, a, b};
    MeshPolynomialTermInput p0[] = {{0, a}}, p1[] = {{0, b}};
    MeshUnivariateInput polys[] = {{MESH_DOMAIN_Q, 1, p0}, {MESH_DOMAIN_Q, 1, p1}};
    MeshPiecewisePolynomialInput spec = {MESH_DOMAIN_Q, 2, breaks, polys};
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = SIZE_MAX;
    MeshContext *c = NULL;
    MeshValue *f = NULL, *lo = NULL, *mid = NULL, *hi = NULL, *result = NULL, *derivative = NULL;
    assert(mesh_context_create(&cfg, &c) == MESH_OK);
    assert(mesh_value_import(c, "field.piecewise_polynomial@1", &spec, sizeof spec, &f) == MESH_OK);
    assert(mesh_value_import(c, "scalar.rational@1", &z, sizeof z, &lo) == MESH_OK);
    assert(mesh_value_import(c, "scalar.rational@1", &a, sizeof a, &mid) == MESH_OK);
    assert(mesh_value_import(c, "scalar.rational@1", &b, sizeof b, &hi) == MESH_OK);
    MeshRequest ev = {"function.evaluate", NULL, 0};
    const MeshValue *eargs[] = {f, mid};
    assert(mesh_call(c, &ev, eargs, 2, NULL, &result) == MESH_OK);
    int64_t v;
    assert(mesh_value_get_i64(c, result, &v) == MESH_OK && v == 2);
    mesh_value_release(result);
    MeshRequest integral = {"calculus.definite_integral", NULL, 0};
    const MeshValue *iargs[] = {f, lo, hi};
    assert(mesh_call(c, &integral, iargs, 3, NULL, &result) == MESH_OK);
    assert(mesh_value_get_i64(c, result, &v) == MESH_OK && v == 3);
    mesh_value_release(result);
    MeshRequest part = {"calculus.partial", NULL, 0};
    const MeshValue *pargs[] = {f};
    assert(mesh_call(c, &part, pargs, 1, NULL, &derivative) == MESH_OK);
    const MeshValue *dargs[] = {derivative, mid};
    result = NULL;
    assert(mesh_call(c, &ev, dargs, 2, NULL, &result) != MESH_OK && result == NULL);
    const MeshValue *d0[] = {derivative, lo};
    assert(mesh_call(c, &ev, d0, 2, NULL, &result) == MESH_OK);
    assert(mesh_value_get_i64(c, result, &v) == MESH_OK && v == 0);
    mesh_value_release(result);
    mesh_value_release(derivative);
    MeshPolynomialTermInput linear[] = {{1, a}};
    MeshUnivariateInput smooth[] = {{MESH_DOMAIN_Q, 1, linear}, {MESH_DOMAIN_Q, 1, linear}};
    spec.cells = smooth;
    MeshValue *sf = NULL, *sd = NULL;
    assert(mesh_value_import(c, "field.piecewise_polynomial@1", &spec, sizeof spec, &sf) == MESH_OK);
    const MeshValue *spa[] = {sf};
    assert(mesh_call(c, &part, spa, 1, NULL, &sd) == MESH_OK);
    const MeshValue *sda[] = {sd, mid};
    result = NULL;
    assert(mesh_call(c, &ev, sda, 2, NULL, &result) == MESH_OK);
    assert(mesh_value_get_i64(c, result, &v) == MESH_OK && v == 1);
    mesh_value_release(result);
    mesh_value_release(sd);
    mesh_value_release(sf);
    mesh_value_release(hi);
    mesh_value_release(mid);
    mesh_value_release(lo);
    mesh_value_release(f);
    assert(mesh_context_destroy(c) == MESH_OK);
}

static MeshNumberInput piecewise_value(MeshDomain domain, uint32_t *magnitude,
                                       int numerator, const uint32_t *denominator)
{
    *magnitude = (uint32_t)(numerator < 0 ? -numerator : numerator);
    MeshNumberInput value = {0};
    if (domain == MESH_DOMAIN_INTERVAL) {
        double point = (double)numerator / *denominator;
        value.interval = (MeshInterval){point, point};
    } else if (numerator) {
        value.numerator = (MeshIntegerInput){numerator < 0 ? -1 : 1, 1, magnitude};
        value.denominator = (MeshIntegerInput){1, 1, denominator};
    }
    return value;
}

static MeshValue *import_piecewise_point(MeshContext *ctx, MeshDomain domain, const MeshNumberInput *input)
{
    MeshValue *value = NULL;
    if (domain == MESH_DOMAIN_INTERVAL)
        assert(mesh_value_import(ctx, "scalar.interval@1", &input->interval, sizeof input->interval, &value) == MESH_OK);
    else
        assert(mesh_value_import(ctx, "scalar.rational@1", input, sizeof *input, &value) == MESH_OK);
    return value;
}

static void check_piecewise_result(MeshContext *ctx, MeshValue *value, MeshDomain domain,
                                    const char *exact, double expected)
{
    if (domain == MESH_DOMAIN_INTERVAL) {
        MeshInterval bounds;
        assert(mesh_value_get_interval(ctx, value, &bounds) == MESH_OK);
        assert(isfinite(bounds.lower) && isfinite(bounds.upper));
        assert(bounds.lower <= expected && bounds.upper >= expected && bounds.upper - bounds.lower < 1e-11);
    } else {
        MeshBlob text = {0};
        assert(mesh_value_export(ctx, value, "text/canonical", NULL, 0, &text) == MESH_OK);
        assert(!strcmp(text.data, exact));
        mesh_blob_release(ctx, &text);
    }
    mesh_value_release(value);
}

#ifndef MESH_BENCH_PROBE
static void check_integral_endpoint_denominators(MeshWorkPolicy policy)
{
    MeshContextConfigV2 config = {
        .version = MESH_CONTEXT_CONFIG_V2_VERSION, .config = mesh_config_default(),
        .work_model = MESH_WORK_MODEL_V2, .work_policy = policy, .work_limit = SIZE_MAX,
    };
    MeshContext *ctx = NULL;
    assert(mesh_context_create_v2(&config, &ctx) == MESH_OK);
    const uint32_t one = 1, two = 2, three = 3, five = 5;
    const MeshNumberInput a = {.numerator = {1, 1, &one}};
    const MeshNumberInput b = {.numerator = {1, 1, &two}};
    const MeshNumberInput breaks[] = {{.numerator = {0}}, a, b};
    const MeshPolynomialTermInput first = {2, a}, second = {1, b};
    const MeshUnivariateInput cells[] = {{MESH_DOMAIN_Q, 1, &first}, {MESH_DOMAIN_Q, 1, &second}};
    const MeshPiecewisePolynomialInput input = {MESH_DOMAIN_Q, 2, breaks, cells};
    MeshValue *field = NULL;
    assert(mesh_value_import(ctx, "field.piecewise_polynomial@1", &input, sizeof input, &field) == MESH_OK);
    const MeshNumberInput lower = {.numerator = {1, 1, &one}, .denominator = {1, 1, &three}};
    const MeshNumberInput upper = {.numerator = {1, 1, &five}, .denominator = {1, 1, &three}};
    MeshValue *lo = import_piecewise_point(ctx, MESH_DOMAIN_Q, &lower);
    MeshValue *hi = import_piecewise_point(ctx, MESH_DOMAIN_Q, &upper);
    const MeshRequest integrate = {"calculus.definite_integral", NULL, 0};
    const MeshValue *args[] = {field, hi, lo};
    MeshValue *result = NULL;
    assert(mesh_call_specialist(ctx, "S42.piecewise.integral.q.v1", &integrate, args, 3, NULL, &result) == MESH_OK);
    /* -(integral of x^2 on [1/3,1] + integral of 2x on [1,5/3]). */
    check_piecewise_result(ctx, result, MESH_DOMAIN_Q, "-170/81", 0);
    mesh_value_release(hi);
    mesh_value_release(lo);
    mesh_value_release(field);
    /* Unit endpoints need no degree-dependent power width. The factorial
     * envelope may overflow even when the actual integral is small. */
    const MeshPolynomialTermInput high_term = {UINT64_C(4294967296), a};
    const MeshUnivariateInput high_cell = {MESH_DOMAIN_Q, 1, &high_term};
    const MeshPiecewisePolynomialInput high_input = {MESH_DOMAIN_Q, 1, breaks, &high_cell};
    field = NULL;
    assert(mesh_value_import(ctx, "field.piecewise_polynomial@1", &high_input, sizeof high_input,
                             &field) == MESH_OK);
    lo = import_piecewise_point(ctx, MESH_DOMAIN_Q, &breaks[0]);
    hi = import_piecewise_point(ctx, MESH_DOMAIN_Q, &breaks[1]);
    const MeshValue *high_args[] = {field, lo, hi};
    result = NULL;
    assert(mesh_call_specialist(ctx, "S42.piecewise.integral.q.v1", &integrate, high_args, 3, NULL,
                                &result) == MESH_OK);
    check_piecewise_result(ctx, result, MESH_DOMAIN_Q, "1/4294967297", 0);
    mesh_value_release(hi);
    mesh_value_release(lo);
    mesh_value_release(field);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}
#endif

static MeshValue *cubic_join_field(MeshContext *ctx, MeshDomain domain)
{
    const uint32_t one = 1;
    uint32_t values[4];
    /* x^3 on [-1,0), x^3+x^4 on [0,1]. The two jets agree through order 3. */
    const MeshNumberInput unit = piecewise_value(domain, &values[0], 1, &one);
    const MeshPolynomialTermInput terms[] = {{3, unit}, {4, unit}};
    const MeshUnivariateInput cells[] = {{domain, 1, terms}, {domain, 2, terms}};
    const MeshNumberInput breaks[] = {
        piecewise_value(domain, &values[1], -1, &one),
        piecewise_value(domain, &values[2], 0, &one),
        piecewise_value(domain, &values[3], 1, &one),
    };
    const MeshPiecewisePolynomialInput data = {domain, 2, breaks, cells};
    MeshValue *field = NULL;
    assert(mesh_value_import(ctx, "field.piecewise_polynomial@1", &data, sizeof data, &field) == MESH_OK);
    return field;
}

static void check_repeated_piecewise_partial(MeshDomain domain, bool pinned)
{
    const char *pin = domain == MESH_DOMAIN_Q ? "S42.piecewise.evaluate.q.v1" : "S42.piecewise.evaluate.interval.v1";
    const MeshRequest partial = {.operation_id = "calculus.partial"}, evaluate = {.operation_id = "function.evaluate"};
    const MeshRequest integral = {.operation_id = "calculus.definite_integral"};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    MeshPolicy policy = mesh_policy_default();
    if (domain == MESH_DOMAIN_INTERVAL)
        policy.precision = MESH_PRECISION_ENCLOSED;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *field = cubic_join_field(ctx, domain);
    const uint32_t two = 2;
    uint32_t magnitudes[3];
    MeshValue *point[3] = {0};
    for (size_t i = 0; i < 3; ++i) {
        const MeshNumberInput coordinate = piecewise_value(domain, &magnitudes[i], (int64_t)i - 1, &two);
        point[i] = import_piecewise_point(ctx, domain, &coordinate);
    }
    const char *third_exact[] = {"6", "6", "18"};
    const int third_expected[] = {6, 6, 18};
    const size_t retained_origin = mesh_context_usage(ctx).live_bytes;
    size_t third_live = 0;
    for (size_t order = 1; order <= 6; ++order) {
        const MeshValue *input[] = {field};
        MeshValue *next = NULL;
        const MeshApiStatus status = pinned
            ? mesh_call_specialist(ctx, "S42.piecewise.partial.v1", &partial, input, 1, &policy, &next)
            : mesh_call(ctx, &partial, input, 1, &policy, &next);
        if (status != MESH_OK)
            fprintf(stderr, "Piecewise derivative order %zu: %s\n", order, mesh_status_string(status));
        assert(status == MESH_OK);
        mesh_value_release(field);
        field = next;
        if (order == 2 || order == 6) {
            const MeshValue *inside[] = {field, point[2]};
            MeshValue *value = NULL;
            assert(mesh_call_specialist(ctx, pin, &evaluate, inside, 2, &policy, &value) == MESH_OK);
            check_piecewise_result(ctx, value, domain, order == 2 ? "6" : "0", order == 2 ? 6 : 0);
        }
        if (order == 3) {
            third_live = mesh_context_usage(ctx).live_bytes;
            for (size_t i = 0; i < 3; ++i) {
                const MeshValue *at[] = {field, point[i]};
                MeshValue *value = NULL;
                const MeshApiStatus evaluated = pinned
                    ? mesh_call_specialist(ctx, pin, &evaluate, at, 2, &policy, &value)
                    : mesh_call(ctx, &evaluate, at, 2, &policy, &value);
                if (evaluated != MESH_OK)
                    fprintf(stderr, "Third derivative, domain %d, point %zu: %s (%s)\n", (int)domain, i,
                            mesh_status_string(evaluated), mesh_context_diagnostic(ctx).message);
                assert(evaluated == MESH_OK);
                check_piecewise_result(ctx, value, domain, third_exact[i], third_expected[i]);
            }
            const MeshValue *range[] = {field, point[0], point[2]};
            MeshValue *value = NULL;
            assert(mesh_call(ctx, &integral, range, 3, &policy, &value) == MESH_OK);
            check_piecewise_result(ctx, value, domain, "9", 9);
        }
        if (order == 4 || order == 6) {
            const MeshValue *at_join[] = {field, point[1]};
            const MeshAccounting before = mesh_context_usage(ctx);
            MeshValue *unchanged = point[1];
            assert(mesh_call_specialist(ctx, pin, &evaluate, at_join, 2, &policy, &unchanged) == MESH_GUARANTEE);
            const MeshAccounting after = mesh_context_usage(ctx);
            assert(unchanged == point[1] && after.live_bytes == before.live_bytes);
            assert(after.emitted_bytes == before.emitted_bytes && after.charged_work > before.charged_work);
        }
    }
    /* The intermediate derivatives have all been released. Only the root, the
     * current cells, and the preexisting scalar queries are still live. */
    assert(mesh_context_usage(ctx).live_bytes > retained_origin);
    assert(mesh_context_usage(ctx).live_bytes < third_live);
    mesh_value_release(field);
    for (size_t i = 0; i < 3; ++i)
        mesh_value_release(point[i]);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    if (pinned) {
        const int d = domain;
        printf("registration_oracle S42.piecewise.partial.v1 inputs=%d domain=%d case=repeated-cubic-jet checks=5\n", d, d);
        printf("registration_oracle %s inputs=%d,%d domain=%d case=repeated-cubic-evaluation checks=5\n", pin, d, d, d);
    }
}

static void check_uncertain_piecewise_join(void)
{
    const MeshDomain domain = MESH_DOMAIN_INTERVAL;
    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_ENCLOSED;
    const MeshNumberInput breaks[] = {{.interval = {-1, -1}}, {.interval = {0, 0}}, {.interval = {1, 1}}};
    const MeshPolynomialTermInput uncertain_square = {2, {.interval = {1, 2}}};
    const MeshUnivariateInput cells[] = {{domain, 1, &uncertain_square}, {domain, 1, &uncertain_square}};
    const MeshPiecewisePolynomialInput data = {domain, 2, breaks, cells};
    MeshContext *ctx = NULL;
    MeshValue *field = NULL, *first = NULL, *second = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "field.piecewise_polynomial@1", &data, sizeof data, &field) == MESH_OK);
    const MeshRequest partial = {.operation_id = "calculus.partial"};
    const MeshRequest evaluate = {.operation_id = "function.evaluate"};
    const MeshValue *input[] = {field};
    assert(mesh_call(ctx, &partial, input, 1, &policy, &first) == MESH_OK);
    input[0] = first;
    assert(mesh_call(ctx, &partial, input, 1, &policy, &second) == MESH_OK);
    mesh_value_release(field);
    MeshValue *knot = import_piecewise_point(ctx, domain, &breaks[1]);
    const MeshNumberInput half = {.interval = {0.5, 0.5}};
    MeshValue *inside = import_piecewise_point(ctx, domain, &half);
    const MeshValue *at_first[] = {first, knot}, *at_second[] = {second, knot};
    MeshValue *value = NULL;
    assert(mesh_call(ctx, &evaluate, at_first, 2, &policy, &value) == MESH_OK);
    check_piecewise_result(ctx, value, domain, "0", 0);
    value = knot;
    assert(mesh_call(ctx, &evaluate, at_second, 2, &policy, &value) == MESH_GUARANTEE && value == knot);
    at_second[1] = inside;
    assert(mesh_call(ctx, &evaluate, at_second, 2, &policy, &value) == MESH_OK);
    MeshInterval result;
    assert(mesh_value_get_interval(ctx, value, &result) == MESH_OK);
    assert(result.lower <= 2 && result.upper >= 4);
    assert(result.lower > 1.999999999999 && result.upper < 4.000000000001);
    mesh_value_release(value);
    mesh_value_release(inside);
    mesh_value_release(knot);
    mesh_value_release(second);
    mesh_value_release(first);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_piecewise_partial_plan(void)
{
    const MeshDomain domain = MESH_DOMAIN_INTERVAL;
    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_ENCLOSED;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    MeshValue *field = cubic_join_field(ctx, domain);
    const MeshNumberInput zero = {.interval = {0, 0}}, half = {.interval = {0.5, 0.5}};
    MeshValue *knot = import_piecewise_point(ctx, domain, &zero);
    MeshValue *interior = import_piecewise_point(ctx, domain, &half);
    const MeshRequest partial = {.operation_id = "calculus.partial"}, evaluate = {.operation_id = "function.evaluate"};
    MeshGraph *graph = NULL;
    MeshNodeId node, point, first, value;
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    assert(mesh_graph_input(graph, 0, &node) == MESH_OK);
    assert(mesh_graph_input(graph, 1, &point) == MESH_OK);
    assert(mesh_graph_add(graph, &partial, &node, 1, &first) == MESH_OK);
    node = first;
    for (size_t order = 2; order <= 4; ++order) {
        MeshNodeId next;
        assert(mesh_graph_add(graph, &partial, &node, 1, &next) == MESH_OK);
        node = next;
    }
    const MeshNodeId evaluate_args[] = {node, point};
    assert(mesh_graph_add(graph, &evaluate, evaluate_args, 2, &value) == MESH_OK);
    const MeshNodeId outputs[] = {first, value};
    assert(mesh_graph_set_outputs(graph, outputs, 2) == MESH_OK);
    const MeshValue *inputs[] = {field, knot};
    MeshPlan *plan = NULL;
    assert(mesh_plan_compile(ctx, graph, inputs, 2, &policy, &plan) == MESH_OK);
    mesh_graph_release(graph);
    MeshValue *results[] = {field, interior};
    const MeshAccounting before = mesh_context_usage(ctx);
    assert(mesh_plan_run(ctx, plan, inputs, 2, results, 2) == MESH_GUARANTEE);
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(results[0] == field && results[1] == interior);
    assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
    assert(after.charged_work > before.charged_work);
    inputs[1] = interior;
    assert(mesh_plan_run(ctx, plan, inputs, 2, results, 2) == MESH_OK);
    check_piecewise_result(ctx, results[1], domain, "24", 24);
    mesh_value_release(results[0]);
    mesh_plan_release(plan);
    mesh_value_release(interior);
    mesh_value_release(knot);
    mesh_value_release(field);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_piecewise_lookup_scale(void)
{
    size_t first_work = 0;
    const size_t counts[] = {8, 4096};
    for (size_t j = 0; j < sizeof counts / sizeof *counts; ++j) {
        const size_t n = counts[j];
        MeshNumberInput *knots = calloc(n + 1, sizeof *knots);
        MeshPolynomialTermInput *terms = calloc(n, sizeof *terms);
        MeshUnivariateInput *cells = malloc(n * sizeof *cells);
        assert(knots && terms && cells);
        for (size_t i = 0; i <= n; ++i)
            knots[i].interval = (MeshInterval){(double)i, (double)i};
        for (size_t i = 0; i < n; ++i) {
            const double value = (double)(i + 1);
            terms[i].coefficient.interval = (MeshInterval){value, value};
            cells[i] = (MeshUnivariateInput){MESH_DOMAIN_INTERVAL, 1, terms + i};
        }
        const MeshPiecewisePolynomialInput model = {MESH_DOMAIN_INTERVAL, n, knots, cells};
        MeshConfig config = mesh_config_default();
        config.budget.work_units = SIZE_MAX;
        MeshContext *ctx = NULL;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        MeshValue *field = NULL;
        assert(mesh_value_import(ctx, "field.piecewise_polynomial@1", &model, sizeof model, &field) == MESH_OK);
        free(cells);
        free(terms);
        free(knots);
        const double start = (double)n - 1.5, end = (double)n - 0.5;
        const MeshNumberInput lower = {.interval = {start, start}}, upper = {.interval = {end, end}};
        MeshValue *lo = import_piecewise_point(ctx, MESH_DOMAIN_INTERVAL, &lower);
        MeshValue *hi = import_piecewise_point(ctx, MESH_DOMAIN_INTERVAL, &upper);
        MeshPolicy policy = mesh_policy_default();
        policy.precision = MESH_PRECISION_ENCLOSED;
        const MeshRequest evaluate = {.operation_id = "function.evaluate"};
        const MeshRequest integral = {.operation_id = "calculus.definite_integral"};
        const MeshValue *args[] = {field, lo, hi};
        MeshValue *out = NULL;
        const size_t before = mesh_context_usage(ctx).charged_work;
        assert(mesh_call_specialist(ctx, "S42.piecewise.evaluate.interval.v1", &evaluate,
                                    args, 2, &policy, &out) == MESH_OK);
        const size_t work = mesh_context_usage(ctx).charged_work - before;
        if (j == 0)
            first_work = work;
        else
            assert(work <= 2 * first_work);
        MeshInterval enclosure;
        assert(mesh_value_get_interval(ctx, out, &enclosure) == MESH_OK &&
               enclosure.lower <= (double)n - 1 && enclosure.upper >= (double)n - 1);
        mesh_value_release(out);
        out = NULL;
        assert(mesh_call(ctx, &integral, args, 3, &policy, &out) == MESH_OK);
        assert(mesh_value_get_interval(ctx, out, &enclosure) == MESH_OK &&
               enclosure.lower <= end && enclosure.upper >= end);
        mesh_value_release(out);
        out = NULL;
        args[2] = lo;
        assert(mesh_call(ctx, &integral, args, 3, &policy, &out) == MESH_OK);
        assert(mesh_value_get_interval(ctx, out, &enclosure) == MESH_OK && enclosure.lower == 0 && enclosure.upper == 0);
        mesh_value_release(out);
        mesh_value_release(hi);
        mesh_value_release(lo);
        mesh_value_release(field);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
    printf("registration_oracle S42.piecewise.evaluate.interval.v1 inputs=7,7 domain=7 case=large-indexed-breakpoints checks=%zu\n",
           sizeof counts / sizeof *counts);
}

static void check_piecewise_domains(MeshDomain domain)
{
    const uint32_t one = 1, two = 2;
    uint32_t coefficient[4], knots[4], magnitudes[8];
    const MeshNumberInput positive_one = piecewise_value(domain, &coefficient[0], 1, &one),
                          two_times = piecewise_value(domain, &coefficient[1], 2, &one),
                          three = piecewise_value(domain, &coefficient[2], 3, &one),
                          negative = piecewise_value(domain, &coefficient[3], -1, &one);
    /* x^2+2x on [-1,0), 2x on [0,1), 3-x on [1,3]. */
    const MeshPolynomialTermInput a[] = {{1, two_times}, {2, positive_one}},
                                    b[] = {{1, two_times}}, c[] = {{0, three}, {1, negative}};
    MeshUnivariateInput cells[] = {{domain, 2, a}, {domain, 1, b}, {domain, 2, c}};
    MeshNumberInput breaks[] = {piecewise_value(domain, &knots[0], -1, &one),
                                piecewise_value(domain, &knots[1], 0, &one),
                                piecewise_value(domain, &knots[2], 1, &one),
                                piecewise_value(domain, &knots[3], 3, &one)};
    const MeshPiecewisePolynomialInput field = {domain, 3, breaks, cells};
    const struct {
        int numerator;
        const char *value, *derivative;
        double expected, slope;
    } points[] = {
        {-2, "-1", "0", -1, 0}, {-1, "-3/4", "1", -0.75, 1}, {0, "0", "2", 0, 2},
        {1, "1", "2", 1, 2}, {2, "2", NULL, 2, 0},
        {5, "1/2", "-1", 0.5, -1}, {6, "0", "-1", 0, -1}, {7, NULL, NULL, 0, 0},
    };
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    if (domain == MESH_DOMAIN_INTERVAL) config.budget.max_coefficient_bits = 64;
    MeshPolicy policy = mesh_policy_default();
    if (domain == MESH_DOMAIN_INTERVAL) policy.precision = MESH_PRECISION_ENCLOSED;
    MeshContext *ctx = NULL;
    MeshValue *source = NULL, *derivative = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "field.piecewise_polynomial@1", &field, sizeof field, &source) == MESH_OK);
    const MeshValue *input[] = {source};
    const MeshRequest differentiate = {.operation_id = "calculus.partial"};
    const MeshApiStatus differentiated =
        mesh_call_specialist(ctx, "S42.piecewise.partial.v1", &differentiate, input, 1, &policy, &derivative);
    if (differentiated != MESH_OK)
        fprintf(stderr, "S42 partial in domain %d returned %s (%s)\n", (int)domain,
                mesh_status_string(differentiated), mesh_context_diagnostic(ctx).message);
    assert(differentiated == MESH_OK);
    MeshValue *unchanged = source;
    const MeshPiecewisePolynomialInput huge = {domain, SIZE_MAX, breaks, cells};
    assert(mesh_value_import(ctx, "field.piecewise_polynomial@1", &huge, sizeof huge, &unchanged) == MESH_RANGE);
    const MeshNumberInput saved = breaks[1];
    breaks[1] = breaks[0];
    assert(mesh_value_import(ctx, "field.piecewise_polynomial@1", &field, sizeof field, &unchanged) == MESH_INVALID);
    breaks[1] = saved;
    if (domain == MESH_DOMAIN_INTERVAL) {
        breaks[1].interval.upper = 0.125;
        assert(mesh_value_import(ctx, "field.piecewise_polynomial@1", &field, sizeof field, &unchanged) == MESH_INVALID);
        breaks[1] = saved;
    }
    cells[1].domain = MESH_DOMAIN_BOOL;
    assert(mesh_value_import(ctx, "field.piecewise_polynomial@1", &field, sizeof field, &unchanged) == MESH_INVALID);
    cells[1].domain = domain;
    assert(unchanged == source);
    const MeshValue *again[] = {derivative};
    MeshValue *second = NULL;
    assert(mesh_call_specialist(ctx, "S42.piecewise.partial.v1", &differentiate, again, 1, &policy, &second) == MESH_OK);
    mesh_value_release(second);

    const char *evaluate_pin = domain == MESH_DOMAIN_Q ? "S42.piecewise.evaluate.q.v1" : "S42.piecewise.evaluate.interval.v1";
    const MeshRequest evaluate = {.operation_id = "function.evaluate"};
    MeshValue *queries[8];
    size_t evaluated_checks = 0, derivative_checks = 0;
    for (size_t i = 0; i < sizeof points / sizeof *points; ++i) {
        const MeshNumberInput point = piecewise_value(domain, &magnitudes[i], points[i].numerator, &two);
        queries[i] = import_piecewise_point(ctx, domain, &point);
        const MeshValue *args[] = {source, queries[i]};
        MeshValue *value = source;
        const MeshApiStatus status = i % 2 ? mesh_call(ctx, &evaluate, args, 2, &policy, &value) :
            mesh_call_specialist(ctx, evaluate_pin, &evaluate, args, 2, &policy, &value);
        if (points[i].value) {
            assert(status == MESH_OK);
            check_piecewise_result(ctx, value, domain, points[i].value, points[i].expected);
            if (i % 2 == 0) ++evaluated_checks;
        } else {
            assert(status == MESH_RANGE && value == source);
        }
    }
    if (domain == MESH_DOMAIN_INTERVAL) {
        const MeshNumberInput uncertain = {.interval = {-0.25, 0.25}};
        MeshValue *point = import_piecewise_point(ctx, domain, &uncertain);
        const MeshValue *args[] = {source, point};
        assert(mesh_call_specialist(ctx, evaluate_pin, &evaluate, args, 2, &policy, &unchanged) == MESH_GUARANTEE);
        assert(unchanged == source);
        mesh_value_release(point);
    }
    mesh_value_release(source);
    for (size_t i = 0; i < sizeof points / sizeof *points; ++i) {
        const MeshValue *args[] = {derivative, queries[i]};
        MeshValue *value = derivative;
        const MeshApiStatus status = mesh_call_specialist(ctx, evaluate_pin, &evaluate, args, 2, &policy, &value);
        if (points[i].derivative) {
            assert(status == MESH_OK);
            check_piecewise_result(ctx, value, domain, points[i].derivative, points[i].slope);
            ++derivative_checks;
        } else {
            assert(status == (points[i].value ? MESH_GUARANTEE : MESH_RANGE) && value == derivative);
        }
        mesh_value_release(queries[i]);
    }
    mesh_value_release(derivative);
    assert(mesh_context_destroy(ctx) == MESH_OK);

    const MeshRequest integral = {.operation_id = "calculus.definite_integral"};
    const char *integral_pin = domain == MESH_DOMAIN_Q ? "S42.piecewise.integral.q.v1" : "S42.piecewise.integral.interval.v1";
    /* Exact contributions are -5/24, 1, and 15/8 for [-1/2, 5/2]. */
    const char *answers[] = {"8/3", "-8/3", "0"};
    const double integrals[] = {8.0 / 3, -8.0 / 3, 0};
    size_t integral_checks = 0;
    for (size_t i = 0; i < sizeof answers / sizeof *answers; ++i) {
        /* A fresh context isolates each query's full conservative Q work bound. */
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        source = NULL;
        assert(mesh_value_import(ctx, "field.piecewise_polynomial@1", &field, sizeof field, &source) == MESH_OK);
        const MeshNumberInput lower = piecewise_value(domain, &magnitudes[0], -1, &two),
                              upper = piecewise_value(domain, &magnitudes[1], 5, &two);
        MeshValue *lo = import_piecewise_point(ctx, domain, &lower), *hi = import_piecewise_point(ctx, domain, &upper);
        const MeshValue *args[] = {source, i == 1 ? hi : lo, i == 0 ? hi : lo};
        MeshValue *result = NULL;
        const MeshApiStatus status = i % 2 ? mesh_call(ctx, &integral, args, 3, &policy, &result) :
            mesh_call_specialist(ctx, integral_pin, &integral, args, 3, &policy, &result);
        assert(status == MESH_OK);
        if (domain == MESH_DOMAIN_INTERVAL && i < 2) {
            MeshInterval bounds;
            const double numerator = i == 0 ? 8 : -8;
            assert(mesh_value_get_interval(ctx, result, &bounds) == MESH_OK);
            assert(fma(bounds.lower, 3, -numerator) <= 0 && fma(bounds.upper, 3, -numerator) >= 0);
        }
        check_piecewise_result(ctx, result, domain, answers[i], integrals[i]);
        if (i % 2 == 0) ++integral_checks;
        mesh_value_release(hi);
        mesh_value_release(lo);
        mesh_value_release(source);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
    const int d = domain;
    printf("registration_oracle %s inputs=%d,%d domain=%d case=piecewise-points-and-slopes checks=%zu\n",
           evaluate_pin, d, d, d, evaluated_checks + derivative_checks);
    printf("registration_oracle S42.piecewise.partial.v1 inputs=%d domain=%d case=piecewise-analytic-slopes checks=%zu\n",
           d, d, derivative_checks);
    printf("registration_oracle %s inputs=%d,%d,%d domain=%d case=piecewise-analytic-antiderivatives checks=%zu\n",
           integral_pin, d, d, d, d, integral_checks);
}
