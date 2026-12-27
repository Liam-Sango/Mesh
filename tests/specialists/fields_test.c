#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <inttypes.h>
#include <math.h>
#include <mesh/formats/bounds.h>
#include <mesh/formats/separated.h>
#include <mesh/formats/structured_fields.h>
#include <mesh/formats/tensor.h>
#include <mesh/formats/vector.h>
#include <mesh/mesh.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static MeshValue *call(MeshContext *c, const char *op, MeshValue *a, MeshValue *b)
{
    MeshRequest r = {op, NULL, 0};
    const MeshValue *args[] = {a, b};
    MeshValue *out = NULL;
    assert(mesh_call(c, &r, args, 2, NULL, &out) == MESH_OK);
    return out;
}
static int64_t entry(MeshContext *c, MeshValue *v, uint64_t i)
{
    MeshAttr attr = {.key = "index", .kind = MESH_ATTR_U64, .as.u64 = i};
    MeshRequest req = {"vector.entry", &attr, 1};
    const MeshValue *args[] = {v};
    MeshValue *x = NULL;
    int64_t n = 0;
    assert(mesh_call(c, &req, args, 1, NULL, &x) == MESH_OK);
    assert(mesh_value_get_i64(c, x, &n) == MESH_OK);
    mesh_value_release(x);
    return n;
}
static int64_t endpoint(MeshContext *c, MeshValue *v, uint64_t axis, bool upper)
{
    MeshAttr a[] = {{.key = "axis", .kind = MESH_ATTR_U64, .as.u64 = axis},
                    {.key = "upper", .kind = MESH_ATTR_BOOL, .as.boolean = upper}};
    MeshRequest r = {"bounds.endpoint", a, 2};
    const MeshValue *args[] = {v};
    MeshValue *x = NULL;
    int64_t n;
    MeshApiStatus st = mesh_call(c, &r, args, 1, NULL, &x);
    if (st != MESH_OK)
        fprintf(stderr, "endpoint %d %s\n", st, mesh_context_diagnostic(c).message);
    assert(st == MESH_OK);
    assert(mesh_value_get_i64(c, x, &n) == MESH_OK);
    mesh_value_release(x);
    return n;
}

enum { FIELD_VALUES = 12 };
static const uint64_t field_axes[] = {103, 5, 71}, field_arities[] = {2, 3, 2};
static const uint64_t field_ranks[] = {1, 2, 2, 1};
static const int64_t field_cp[] = {1, 2, 0, 3, -1, 2, -1, -2, 1, 1, 3, 2, 1, 2};
static const int64_t field_tt[] = {1, 0, -1, 2, 1, 0, 3, 2, -2, 5, 0, 1, 2, -1, 3, 0, 1, -2, 2, 1};

static MeshValue *field_component(MeshContext *ctx, bool tensor, const uint64_t *axes,
                                  const uint64_t *arities, const int64_t *coefficients)
{
    MeshValue *value = NULL;
    if (tensor) {
        const size_t count = 2 * (size_t)arities[0] + 4 * (size_t)arities[1] + 2 * (size_t)arities[2];
        const MeshTtI64Input input = {axes, arities, field_ranks, 3, coefficients, count};
        assert(mesh_value_import(ctx, "function.tt@1", &input, sizeof input, &value) == MESH_OK);
    } else {
        const MeshCpI64Input input = {axes, arities, 3, 2, coefficients, 14};
        assert(mesh_value_import(ctx, "function.cp@1", &input, sizeof input, &value) == MESH_OK);
    }
    return value;
}

static MeshValue *enclosed_component(MeshContext *ctx, bool tensor, const int64_t *coefficients)
{
    MeshNumberInput entries[20] = {0};
    const size_t count = tensor ? 20 : 14;
    for (size_t i = 0; i < count; ++i)
        entries[i].interval = (MeshInterval){(double)coefficients[i], (double)coefficients[i]};
    MeshValue *value = NULL;
    if (tensor) {
        const MeshTtInput input = {MESH_DOMAIN_INTERVAL, field_axes, field_arities, field_ranks, 3, entries, count};
        assert(mesh_value_import(ctx, "function.tt@1", &input, sizeof input, &value) == MESH_OK);
    } else {
        const MeshCpInput input = {MESH_DOMAIN_INTERVAL, field_axes, field_arities, 3, 2, entries, count};
        assert(mesh_value_import(ctx, "function.cp@1", &input, sizeof input, &value) == MESH_OK);
    }
    return value;
}

static void dense_field(bool tensor, int64_t dense[FIELD_VALUES])
{
    for (size_t x = 0; x < 2; ++x)
        for (size_t y = 0; y < 3; ++y)
            for (size_t z = 0; z < 2; ++z) {
                int64_t value = 0;
                if (tensor) {
                    for (size_t r = 0; r < 2; ++r)
                        for (size_t s = 0; s < 2; ++s)
                            value += field_tt[2 * x + r] * field_tt[4 + 6 * r + 2 * y + s] * field_tt[16 + 2 * s + z];
                } else {
                    for (size_t r = 0; r < 2; ++r)
                        value += field_cp[7 * r + x] * field_cp[7 * r + 2 + y] * field_cp[7 * r + 5 + z];
                }
                dense[6 * x + 2 * y + z] = value;
            }
}

static int64_t field_evaluate(MeshContext *ctx, const MeshValue *input, const char *specialist,
                              const uint64_t *indices, size_t count)
{
    const MeshAttr at = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {indices, count}};
    const MeshRequest evaluate = {"function.evaluate", &at, 1};
    const MeshValue *in[] = {input};
    MeshValue *out = NULL;
    assert(mesh_call_specialist(ctx, specialist, &evaluate, in, 1, NULL, &out) == MESH_OK);
    int64_t scalar;
    assert(mesh_value_get_i64(ctx, out, &scalar) == MESH_OK);
    mesh_value_release(out);
    return scalar;
}

static void check_enclosed_field_alias(MeshContext *ctx, MeshValue *component, const char *specialist, int64_t expected)
{
    const MeshStructuredFieldInput data = {11, component};
    MeshValue *field = NULL;
    assert(mesh_value_import(ctx, "field.cp_or_tt@1", &data, sizeof data, &field) == MESH_OK);
    const MeshValue *in[] = {field};
    const MeshAttr label = {.key = "component", .kind = MESH_ATTR_U64, .as.u64 = 11};
    const MeshRequest convert = {"convert.function", &label, 1};
    MeshValue *alias = field;
    assert(mesh_call_specialist(ctx, "S49", &convert, in, 1, NULL, &alias) == MESH_GUARANTEE && alias == field);
    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_ENCLOSED;
    assert(mesh_call_specialist(ctx, "S49", &convert, in, 1, &policy, &alias) == MESH_OK && alias == component);
    mesh_value_release(field);
    const uint64_t coordinate[] = {1, 2, 1};
    const MeshAttr at = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {coordinate, 3}};
    const MeshRequest evaluate = {"function.evaluate", &at, 1};
    const MeshValue *values[] = {alias};
    MeshValue *point = NULL;
    MeshInterval interval;
    assert(mesh_call_specialist(ctx, specialist, &evaluate, values, 1, &policy, &point) == MESH_OK);
    assert(mesh_value_get_interval(ctx, point, &interval) == MESH_OK);
    assert(interval.lower <= (double)expected && interval.upper >= (double)expected);
    mesh_value_release(point);
    mesh_value_release(alias);
}

static void check_field_bridge(bool tensor)
{
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL, *foreign = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_context_create(&config, &foreign) == MESH_OK);
    const int64_t *coefficients = tensor ? field_tt : field_cp;
    const char *function_specialist = tensor ? "S18" : "S15";
    const int64_t zeros[20] = {0};
    MeshValue *selected = field_component(ctx, tensor, field_axes, field_arities, coefficients);
    MeshValue *zero = field_component(ctx, tensor, field_axes, field_arities, zeros);
    MeshValue *enclosed = enclosed_component(ctx, tensor, coefficients);
    const uint64_t reordered[] = {71, 5, 103}, wrong_arities[] = {2, 2, 3};
    MeshValue *other_context = field_component(foreign, tensor, field_axes, field_arities, coefficients);
    MeshValue *invalid[] = {
        field_component(ctx, tensor, reordered, field_arities, coefficients),
        field_component(ctx, tensor, field_axes, wrong_arities, coefficients),
        field_component(ctx, !tensor, field_axes, field_arities, zeros),
        enclosed,
        other_context,
    };
    uint64_t labels[] = {1, UINT64_MAX};
    const MeshValue *components[] = {zero, selected};
    MeshStructuredVectorFieldInput data = {2, labels, components};
    MeshValue *field = NULL;
    assert(mesh_value_import(ctx, "field.cp_or_tt@1/vector-input", &data, sizeof data, &field) == MESH_OK);
    MeshValue *unchanged = field;
    for (size_t i = 0; i < sizeof invalid / sizeof *invalid; ++i) {
        components[1] = invalid[i];
        assert(mesh_value_import(ctx, "field.cp_or_tt@1/vector-input", &data, sizeof data, &unchanged) == MESH_INVALID);
        assert(unchanged == field);
        if (invalid[i] != enclosed) mesh_value_release(invalid[i]);
    }
    components[1] = selected;
    labels[1] = labels[0];
    assert(mesh_value_import(ctx, "field.cp_or_tt@1/vector-input", &data, sizeof data, &unchanged) == MESH_INVALID);
    assert(unchanged == field);
    const MeshStructuredFieldInput scalar_field = {8, selected};
    other_context = field_component(foreign, tensor, field_axes, field_arities, coefficients);
    MeshValue *foreign_out = other_context;
    assert(mesh_value_import(foreign, "field.cp_or_tt@1", &scalar_field, sizeof scalar_field, &foreign_out) == MESH_INVALID);
    assert(foreign_out == other_context);
    mesh_value_release(other_context);

    MeshAttr component = {.key = "component", .kind = MESH_ATTR_U64, .as.u64 = UINT64_MAX};
    const MeshRequest unwrap = {"convert.function", &component, 1};
    const MeshValue *wrapped[] = {field};
    assert(mesh_call_specialist(foreign, "S49", &unwrap, wrapped, 1, NULL, &unchanged) == MESH_INVALID && unchanged == field);
    assert(mesh_context_destroy(foreign) == MESH_OK);
    component.as.u64 = 0;
    assert(mesh_call_specialist(ctx, "S49", &unwrap, wrapped, 1, NULL, &unchanged) == MESH_INVALID && unchanged == field);
    component.kind = MESH_ATTR_I64;
    component.as.i64 = 1;
    assert(mesh_call_specialist(ctx, "S49", &unwrap, wrapped, 1, NULL, &unchanged) == MESH_INVALID && unchanged == field);
    component.kind = MESH_ATTR_U64;
    component.as.u64 = UINT64_MAX;
    mesh_value_release(zero);
    mesh_value_release(selected);
    MeshValue *alias = NULL;
    assert(mesh_call_specialist(ctx, "S49", &unwrap, wrapped, 1, NULL, &alias) == MESH_OK && alias == selected);
    for (size_t i = 0; i < 3; ++i) {
        MeshAxisGroup axis;
        assert(mesh_value_axis_group(alias, "domain", i, &axis) == MESH_OK);
        assert(axis.id_base == field_axes[i] && axis.arity == field_arities[i]);
    }
    const MeshAttr axes[] = {
        component, {.key = "axes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {field_axes + 1, 1}},
    };
    const MeshRequest project = {"field.project", axes, 2};
    MeshValue *projection = NULL;
    assert(mesh_call_specialist(ctx, "S49", &project, wrapped, 1, NULL, &projection) == MESH_OK);
    mesh_value_release(field);
    int64_t dense[FIELD_VALUES];
    dense_field(tensor, dense);
    check_enclosed_field_alias(ctx, enclosed, function_specialist, dense[FIELD_VALUES - 1]);
    mesh_value_release(enclosed);
    for (uint64_t x = 0; x < 2; ++x)
        for (uint64_t y = 0; y < 3; ++y)
            for (uint64_t z = 0; z < 2; ++z) {
                const uint64_t point[] = {x, y, z};
                assert(field_evaluate(ctx, alias, function_specialist, point, 3) == dense[6 * x + 2 * y + z]);
            }
    const uint64_t fixed = 1;
    const MeshAttr select[] = {
        {.key = "axes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {field_axes + 2, 1}},
        {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {&fixed, 1}},
    };
    const MeshRequest slice = {"field.slice", select, 2};
    const MeshValue *projected[] = {projection};
    MeshValue *line = NULL;
    assert(mesh_call_specialist(ctx, "S49", &slice, projected, 1, NULL, &line) == MESH_OK);
    MeshAxisGroup last;
    assert(mesh_value_axis_group(line, "domain", 0, &last) == MESH_OK && last.id_base == field_axes[0]);
    for (uint64_t x = 0; x < 2; ++x)
        assert(field_evaluate(ctx, line, function_specialist, &x, 1) == dense[6 * x + 1] + dense[6 * x + 3] + dense[6 * x + 5]);
    mesh_value_release(line);
    mesh_value_release(projection);
    mesh_value_release(alias);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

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

static void projection_tests(void)
{
    uint64_t ids[] = {10, 11, 12}, dims[] = {2, 2, 2};
    int64_t factors[] = {1, 2, 3, 4, 5, 6};
    MeshCpI64Input spec = {ids, dims, 3, 1, factors, 6};
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = SIZE_MAX;
    MeshContext *c = NULL;
    MeshValue *f = NULL, *projected = NULL, *result = NULL;
    assert(mesh_context_create(&cfg, &c) == MESH_OK);
    assert(mesh_value_import(c, "function.cp@1", &spec, sizeof spec, &f) == MESH_OK);
    MeshAttr component = {.key = "component", .kind = MESH_ATTR_U64, .as.u64 = 7};
    MeshRequest wrap = {"convert.field", &component, 1};
    const MeshValue *wrap_args[] = {f};
    MeshValue *field = NULL, *alias = NULL;
    assert(mesh_call(c, &wrap, wrap_args, 1, NULL, &field) == MESH_OK);
    MeshAxisGroup group;
    assert(mesh_value_axis_group(field, "domain", 2, &group) == MESH_OK && group.id_base == 12 &&
           group.arity == 2);
    MeshRequest unwrap = {"convert.function", &component, 1};
    const MeshValue *unwrap_args[] = {field};
    assert(mesh_call(c, &unwrap, unwrap_args, 1, NULL, &alias) == MESH_OK);
    assert(alias == f);
    mesh_value_release(alias);
    mesh_value_release(field);
    uint64_t component_ids[] = {7, 8};
    const MeshValue *components[] = {f, f};
    MeshStructuredVectorFieldInput vector_field = {2, component_ids, components};
    MeshValue *vf = NULL;
    assert(mesh_value_import(c, "field.cp_or_tt@1/vector-input", &vector_field, sizeof vector_field - 1, &vf) ==
           MESH_INVALID && !vf);
    assert(mesh_value_import(c, "field.cp_or_tt@1/vector-input", &vector_field, sizeof vector_field, &vf) == MESH_OK);
    MeshValueInfo field_info;
    assert(mesh_value_describe(vf, &field_info) == MESH_OK && !strcmp(field_info.format_id, "field.cp_or_tt@1"));
    if (sizeof(MeshStructuredFieldInput) != sizeof vector_field) {
        MeshValue *legacy = NULL;
        assert(mesh_value_import(c, "field.cp_or_tt@1", &vector_field, sizeof vector_field, &legacy) == MESH_OK);
        mesh_value_release(legacy);
    }
    component.as.u64 = 8;
    const MeshValue *vfa[] = {vf};
    assert(mesh_call(c, &unwrap, vfa, 1, NULL, &alias) == MESH_OK && alias == f);
    mesh_value_release(alias);
    uint64_t wp[] = {0, 0, 0, 1, 1, 1};
    MeshAttr wattr[] = {{.key = "component", .kind = MESH_ATTR_U64, .as.u64 = 8},
                        {.key = "points", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {wp, 6}},
                        {.key = "count", .kind = MESH_ATTR_U64, .as.u64 = 2}};
    MeshRequest wsample = {"field.sample_points", wattr, 3};
    MeshValue *ws = NULL;
    assert(mesh_call(c, &wsample, vfa, 1, NULL, &ws) == MESH_OK);
    assert(entry(c, ws, 0) == 15 && entry(c, ws, 1) == 48);
    mesh_value_release(ws);
    uint64_t ranks[] = {1, 1, 1, 1};
    MeshTtI64Input tts = {ids, dims, ranks, 3, factors, 6};
    MeshValue *tt = NULL, *tf = NULL;
    assert(mesh_value_import(c, "function.tt@1", &tts, sizeof tts, &tt) == MESH_OK);
    MeshStructuredFieldInput tfi = {8, tt};
    assert(mesh_value_import(c, "field.cp_or_tt@1", &tfi, sizeof tfi, &tf) == MESH_OK);
    const MeshValue *tfa[] = {tf};
    assert(mesh_call(c, &wsample, tfa, 1, NULL, &ws) == MESH_OK);
    assert(entry(c, ws, 0) == 15 && entry(c, ws, 1) == 48);
    mesh_value_release(ws);
    uint64_t tz[] = {12}, ts[] = {0, 0}, tl[] = {2, 2};
    MeshAttr tattrs[] = {{.key = "component", .kind = MESH_ATTR_U64, .as.u64 = 8},
                         {.key = "axes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {tz, 1}},
                         {.key = "starts", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {ts, 2}},
                         {.key = "sizes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {tl, 2}}};
    MeshRequest tpr = {"field.materialize_projected_tile", tattrs, 4};
    assert(mesh_call(c, &tpr, tfa, 1, NULL, &ws) == MESH_OK);
    assert(entry(c, ws, 0) == 33 && entry(c, ws, 1) == 44 && entry(c, ws, 2) == 66 &&
           entry(c, ws, 3) == 88);
    mesh_value_release(ws);
    mesh_value_release(tf);
    mesh_value_release(tt);
    MeshGraph *graph = NULL;
    MeshPlan *plan = NULL;
    MeshNodeId source, pr, tn;
    assert(mesh_graph_create(c, &graph) == MESH_OK);
    assert(mesh_graph_input(graph, 0, &source) == MESH_OK);
    uint64_t za[] = {12}, starts0[] = {0, 0}, sizes0[] = {2, 2};
    MeshAttr ga[] = {{.key = "component", .kind = MESH_ATTR_U64, .as.u64 = 8},
                     {.key = "axes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {za, 1}}};
    MeshRequest gp = {"field.project", ga, 2};
    assert(mesh_graph_add(graph, &gp, &source, 1, &pr) == MESH_OK);
    MeshAttr window[] = {{.key = "starts", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {starts0, 2}},
                         {.key = "sizes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {sizes0, 2}}};
    MeshRequest gt = {"field.materialize_tile", window, 2};
    assert(mesh_graph_add(graph, &gt, &pr, 1, &tn) == MESH_OK);
    assert(mesh_graph_set_outputs(graph, &tn, 1) == MESH_OK);
    MeshPolicy policy = mesh_policy_default();
    policy.compact_only = false;
    policy.allow_dense = true;
    assert(mesh_plan_compile(c, graph, vfa, 1, &policy, &plan) == MESH_OK);
    MeshBlob explanation = {0};
    assert(mesh_plan_explain(c, plan, &explanation) == MESH_OK);
    assert(strstr(explanation.data, "operation=field.project") && !strstr(explanation.data, "fusion=F06"));
    mesh_blob_release(c, &explanation);
    MeshValue *gpixels = NULL;
    assert(mesh_plan_run(c, plan, vfa, 1, &gpixels, 1) == MESH_OK);
    assert(entry(c, gpixels, 0) == 33 && entry(c, gpixels, 3) == 88);
    mesh_value_release(gpixels);
    assert(mesh_call(c, &tpr, vfa, 1, &policy, &gpixels) == MESH_OK);
    assert(entry(c, gpixels, 0) == 33 && entry(c, gpixels, 1) == 44 && entry(c, gpixels, 2) == 66 &&
           entry(c, gpixels, 3) == 88);
    mesh_value_release(gpixels);
    mesh_plan_release(plan);
    mesh_graph_release(graph);
    mesh_value_release(vf);
    component.as.u64 = 7;
    uint64_t axis[] = {12};
    MeshAttr a = {.key = "axes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {axis, 1}};
    MeshRequest p = {"field.project", &a, 1};
    const MeshValue *pa[] = {f};
    assert(mesh_call(c, &p, pa, 1, NULL, &projected) == MESH_OK);
    uint64_t idx[] = {1, 1};
    MeshAttr i = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {idx, 2}};
    MeshRequest ev = {"function.evaluate", &i, 1};
    const MeshValue *ea[] = {projected};
    assert(mesh_call(c, &ev, ea, 1, NULL, &result) == MESH_OK);
    int64_t v;
    assert(mesh_value_get_i64(c, result, &v) == MESH_OK && v == 88);
    mesh_value_release(result);
    uint64_t start[] = {0, 0}, sizes[] = {2, 2};
    MeshAttr ta[] = {{.key = "axes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {axis, 1}},
                     {.key = "starts", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {start, 2}},
                     {.key = "sizes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {sizes, 2}}};
    uint64_t chosen[] = {1};
    MeshAttr sa[] = {{.key = "axes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {axis, 1}},
                     {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {chosen, 1}}};
    MeshRequest sr = {"field.slice", sa, 2};
    MeshValue *slice = NULL, *sample = NULL;
    assert(mesh_call(c, &sr, pa, 1, NULL, &slice) == MESH_OK);
    const MeshValue *slice_args[] = {slice};
    assert(mesh_call(c, &ev, slice_args, 1, NULL, &sample) == MESH_OK);
    assert(mesh_value_get_i64(c, sample, &v) == MESH_OK && v == 48);
    mesh_value_release(sample);
    mesh_value_release(slice);
    MeshRequest tr = {"field.materialize_projected_tile", ta, 3};
    MeshValue *tile = NULL;
    assert(mesh_call(c, &tr, pa, 1, NULL, &tile) == MESH_OK);
    assert(entry(c, tile, 0) == 33 && entry(c, tile, 1) == 44 && entry(c, tile, 2) == 66 &&
           entry(c, tile, 3) == 88);
    uint64_t pt[] = {0, 0, 0, 1, 1, 1};
    MeshAttr pta[] = {{.key = "points", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {pt, 6}},
                      {.key = "count", .kind = MESH_ATTR_U64, .as.u64 = 2}};
    MeshRequest ptr = {"field.sample_points", pta, 2};
    MeshValue *samples = NULL;
    assert(mesh_call(c, &ptr, pa, 1, NULL, &samples) == MESH_OK);
    assert(entry(c, samples, 0) == 15 && entry(c, samples, 1) == 48);
    mesh_value_release(samples);
    mesh_value_release(tile);
    mesh_value_release(projected);
    mesh_value_release(f);
    assert(mesh_context_destroy(c) == MESH_OK);
    cfg.budget.output_bytes = 1;
    c = NULL;
    f = NULL;
    result = NULL;
    assert(mesh_context_create(&cfg, &c) == MESH_OK);
    assert(mesh_value_import(c, "function.cp@1", &spec, sizeof spec, &f) == MESH_OK);
    const MeshValue *limited_args[] = {f};
    assert(mesh_call(c, &ptr, limited_args, 1, NULL, &result) == MESH_BUDGET && result == NULL);
    assert(mesh_context_usage(c).emitted_bytes == 0);
    mesh_value_release(f);
    assert(mesh_context_destroy(c) == MESH_OK);
}
static MeshAccounting instance_repeat_run(uint64_t repeats)
{
    uint32_t one = 1;
    MeshNumberInput z = {0}, o = {.numerator = {1, 1, &one}};
    MeshAffine3Input transform = {
        .domain = MESH_DOMAIN_Q, .matrix = {o, z, z, z, o, z, z, z, o}, .bias = {o, z, z}};
    MeshNumberInput lower[] = {z, z, z}, upper[] = {o, o, o};
    MeshBoxInput bs = {MESH_DOMAIN_Q, 3, lower, upper};
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = SIZE_MAX;
    MeshContext *c = NULL;
    MeshValue *a = NULL, *box = NULL, *instances = NULL, *hull = NULL;
    assert(mesh_context_create(&cfg, &c) == MESH_OK);
    assert(mesh_value_import(c, "geometry.affine3@1", &transform, sizeof transform, &a) == MESH_OK);
    assert(mesh_value_import(c, "bounds.box@1", &bs, sizeof bs, &box) == MESH_OK);
    MeshAffine3InstanceGroup group = {a, box, repeats};
    MeshAffine3InstancesInput is = {1, &group};
    assert(mesh_value_import(c, "geometry.affine3_instances@1", &is, sizeof is, &instances) == MESH_OK);
    MeshRequest req = {"geometry.instance_bounds", NULL, 0};
    const MeshValue *inputs[] = {instances};
    assert(mesh_call(c, &req, inputs, 1, NULL, &hull) == MESH_OK);
    assert(endpoint(c, hull, 0, false) == 1 && endpoint(c, hull, 0, true) == 2);
    MeshAccounting usage = mesh_context_usage(c);
    mesh_value_release(hull);
    mesh_value_release(instances);
    mesh_value_release(box);
    mesh_value_release(a);
    assert(mesh_context_destroy(c) == MESH_OK);
    return usage;
}
static void instance_repeat_test(void)
{
    const uint64_t counts[] = {8, UINT64_C(1000000000000), UINT64_MAX};
    const MeshAccounting first = instance_repeat_run(1);
    for (size_t i = 0; i < sizeof counts / sizeof counts[0]; ++i) {
        const MeshAccounting usage = instance_repeat_run(counts[i]);
        assert(usage.charged_work == first.charged_work && usage.peak_bytes == first.peak_bytes);
    }
    printf("Grouped instance hull sweep: %zu work, %zu peak bytes through UINT64_MAX repeats.\n",
           first.charged_work, first.peak_bytes);
}

static void check_affine_axes(MeshValue *map)
{
    const char *spaces[] = {"input", "output", "domain"};
    for (size_t space = 0; space < sizeof spaces / sizeof *spaces; ++space) {
        for (size_t i = 0; i < 3; ++i) {
            MeshAxisGroup group;
            assert(mesh_value_axis_group(map, spaces[space], i, &group) == MESH_OK);
            assert(group.id_base == i && group.count == 1 && group.arity == 0);
        }
    }
    MeshAxisGroup group;
    assert(mesh_value_axis_group(map, "input", 3, &group) == MESH_INVALID);
    assert(mesh_value_axis_group(map, "unknown", 0, &group) == MESH_INVALID);
}

static void check_repeated_affine(void)
{
    const uint32_t one = 1;
    const MeshNumberInput plus = {.numerator = {1, 1, &one}}, minus = {.numerator = {-1, 1, &one}}, zero = {0};
    const MeshAffine3Input turn = {.domain = MESH_DOMAIN_Q,
                                  .matrix = {zero, minus, zero, plus, zero, zero, zero, zero, plus}};
    const MeshNumberInput coordinates[] = {minus, zero, plus};
    const MeshNumericVectorInput input = {MESH_DOMAIN_Q, 3, NULL, coordinates};
    MeshConfig cfg = mesh_config_default();
    cfg.budget.max_coefficient_bits = 128;
    MeshContext *ctx = NULL;
    MeshValue *map = NULL, *point = NULL;
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "geometry.affine3@1", &turn, sizeof turn, &map) == MESH_OK);
    assert(mesh_value_import(ctx, "vector.number@1", &input, sizeof input, &point) == MESH_OK);
    check_affine_axes(map);
    const MeshRequest compose = {.operation_id = "map.compose"};
    const MeshValue *ins[] = {map, map};
    MeshValue *square = NULL, *identity = NULL;
    assert(mesh_call_specialist(ctx, "S44.affine3.compose.v1", &compose, ins, 2, NULL, &square) == MESH_OK);
    ins[0] = ins[1] = square;
    assert(mesh_call_specialist(ctx, "S44.affine3.compose.v1", &compose, ins, 2, NULL, &identity) == MESH_OK);
    MeshValueInfo info;
    assert(mesh_value_describe(identity, &info) == MESH_OK && info.coefficient_bits_upper == 1);
    check_affine_axes(identity);
    MeshValue *result = call(ctx, "map.evaluate", identity, point);
    assert(entry(ctx, result, 0) == -1 && entry(ctx, result, 1) == 0 && entry(ctx, result, 2) == 1);
    mesh_value_release(result);
    mesh_value_release(identity);
    mesh_value_release(square);
    mesh_value_release(point);
    mesh_value_release(map);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    printf("registration_oracle S44.affine3.compose.v1 inputs=4,4 domain=4 case=repeated-quarter-turn-identity checks=3\n");
}

enum { GEOMETRY_GROUPS = 3, GEOMETRY_DIM = 3, GEOMETRY_COEFFICIENTS = 12 };
static const int geometry_maps[GEOMETRY_GROUPS][GEOMETRY_COEFFICIENTS] = {
    {4, -6, 2, 0, 2, -8, -4, 0, 6, 5, -3, 2},
    {-2, 4, 0, 6, 0, 2, 2, -6, 4, -9, 7, -2},
    {0, 2, -4, -4, -2, 0, 8, 0, 2, 2, 8, 12},
};
static const int geometry_boxes[GEOMETRY_GROUPS][6] = {
    {-8, -1, 2, 4, 6, 2}, {0, -4, -2, 7, 2, 3}, {-3, -5, 0, 3, -5, 4},
};
static const int geometry_point[] = {-5, 3, 7};

typedef struct {
    MeshValue *map[GEOMETRY_GROUPS], *box[GEOMETRY_GROUPS], *point, *instances;
} GeometryValues;

static MeshApiStatus geometry_import(MeshContext *ctx, MeshDomain domain, const uint64_t *repeats, GeometryValues *v)
{
    const uint32_t four = 4;
    MeshAffine3InstanceGroup groups[GEOMETRY_GROUPS];
    MeshApiStatus status = MESH_OK;
    for (size_t g = 0; status == MESH_OK && g < GEOMETRY_GROUPS; ++g) {
        MeshAffine3Input map = {.domain = domain};
        uint32_t magnitudes[GEOMETRY_COEFFICIENTS];
        for (size_t i = 0; i < GEOMETRY_COEFFICIENTS; ++i) {
            MeshNumberInput *out = i < 9 ? &map.matrix[i] : &map.bias[i - 9];
            *out = piecewise_value(domain, &magnitudes[i], geometry_maps[g][i], &four);
        }
        if (domain == MESH_DOMAIN_INTERVAL) {
            map.matrix[0].interval.upper += 0.5;
            map.bias[1].interval.lower -= 0.25;
        }
        status = mesh_value_import(ctx, "geometry.affine3@1", &map, sizeof map, &v->map[g]);
        MeshNumberInput ends[6];
        uint32_t end_magnitudes[6];
        for (size_t i = 0; i < 6; ++i)
            ends[i] = piecewise_value(domain, &end_magnitudes[i], geometry_boxes[g][i], &four);
        const MeshBoxInput box = {domain, GEOMETRY_DIM, ends, ends + GEOMETRY_DIM};
        if (status == MESH_OK) status = mesh_value_import(ctx, "bounds.box@1", &box, sizeof box, &v->box[g]);
        groups[g] = (MeshAffine3InstanceGroup){v->map[g], v->box[g], repeats[g]};
    }
    if (status == MESH_OK) {
        MeshNumberInput entries[GEOMETRY_DIM];
        uint32_t magnitudes[GEOMETRY_DIM];
        for (size_t i = 0; i < GEOMETRY_DIM; ++i) {
            entries[i] = piecewise_value(domain, &magnitudes[i], geometry_point[i], &four);
            if (domain == MESH_DOMAIN_INTERVAL) entries[i].interval.upper += (double)(i + 1) / 4;
        }
        const MeshNumericVectorInput point = {domain, GEOMETRY_DIM, NULL, entries};
        status = mesh_value_import(ctx, "vector.number@1", &point, sizeof point, &v->point);
    }
    const MeshAffine3InstancesInput instances = {GEOMETRY_GROUPS, groups};
    if (status == MESH_OK)
        status = mesh_value_import(ctx, "geometry.affine3_instances@1", &instances, sizeof instances, &v->instances);
    return status;
}

static void geometry_release(GeometryValues *v)
{
    for (size_t i = 0; i < GEOMETRY_GROUPS; ++i) {
        mesh_value_release(v->map[i]);
        mesh_value_release(v->box[i]);
    }
    mesh_value_release(v->point);
    mesh_value_release(v->instances);
    *v = (GeometryValues){0};
}

static void dense_geometry(size_t group, size_t corner, const double in[3], double out[3])
{
    const int *a = geometry_maps[group];
    for (size_t i = 0; i < 3; ++i) {
        double y = a[9 + i] / 4.0;
        if (i == 1 && (corner & 2)) y -= 0.25;
        for (size_t j = 0; j < 3; ++j) {
            const size_t k = 3 * i + j;
            const double weight = a[k] / 4.0 + (!k && (corner & 1) ? 0.5 : 0.0);
            y += weight * in[j];
        }
        out[i] = y;
    }
}

static void extend_geometry_range(MeshInterval bounds[3], const double point[3])
{
    for (size_t i = 0; i < 3; ++i) {
        if (point[i] < bounds[i].lower) bounds[i].lower = point[i];
        if (point[i] > bounds[i].upper) bounds[i].upper = point[i];
    }
}

static void geometry_oracle(bool interval, MeshInterval vectors[2][3], MeshInterval hulls[GEOMETRY_GROUPS + 1][3])
{
    for (size_t i = 0; i < GEOMETRY_DIM; ++i) {
        vectors[0][i] = vectors[1][i] = (MeshInterval){INFINITY, -INFINITY};
        for (size_t g = 0; g <= GEOMETRY_GROUPS; ++g) hulls[g][i] = (MeshInterval){INFINITY, -INFINITY};
    }
    for (size_t c = 0; c < (interval ? 4u : 1u); ++c) {
        for (size_t p = 0; p < (interval ? 8u : 1u); ++p) {
            double point[3], middle[3], mapped[3];
            for (size_t i = 0; i < 3; ++i)
                point[i] = (geometry_point[i] + ((p >> i) & 1 ? (int)i + 1 : 0)) / 4.0;
            dense_geometry(0, c, point, mapped);
            extend_geometry_range(vectors[0], mapped);
            for (size_t h = 0; h < (interval ? 4u : 1u); ++h) {
                dense_geometry(1, h, point, middle);
                dense_geometry(0, c, middle, mapped);
                extend_geometry_range(vectors[1], mapped);
            }
        }
        for (size_t g = 0; g < GEOMETRY_GROUPS; ++g) {
            for (size_t p = 0; p < 8; ++p) {
                double point[3], mapped[3];
                for (size_t i = 0; i < 3; ++i)
                    point[i] = geometry_boxes[g][i + (((p >> i) & 1u) ? 3 : 0)] / 4.0;
                dense_geometry(g, c, point, mapped);
                extend_geometry_range(hulls[g], mapped);
                extend_geometry_range(hulls[GEOMETRY_GROUPS], mapped);
            }
        }
    }
}

static MeshApiStatus geometry_call(MeshContext *ctx, const char *pin, const MeshRequest *request,
                                   const MeshValue *const *in, size_t n, const MeshPolicy *policy, MeshValue **out)
{
    return pin ? mesh_call_specialist(ctx, pin, request, in, n, policy, out)
               : mesh_call(ctx, request, in, n, policy, out);
}

static const MeshRequest geometry_operations[] = {{.operation_id = "map.compose"}, {.operation_id = "map.evaluate"},
                                                  {.operation_id = "geometry.aabb_transform"},
                                                  {.operation_id = "geometry.instance_bounds"}};
static const char *geometry_pins[] = {"S44.affine3.compose.v1", "S44.affine3.evaluate.v1", "S44.affine3.aabb.v1",
                                     "S44.affine3.instance_bounds.v1"};

static void check_geometry_number(MeshContext *ctx, MeshValue *value, MeshDomain domain, MeshInterval expected)
{
    if (domain == MESH_DOMAIN_INTERVAL) {
        MeshInterval actual;
        assert(mesh_value_get_interval(ctx, value, &actual) == MESH_OK);
        assert(isfinite(actual.lower) && isfinite(actual.upper) && actual.lower <= expected.lower &&
               actual.upper >= expected.upper);
    } else {
        int64_t numerator = (int64_t)(expected.lower * 64), denominator = 64;
        assert(expected.lower == expected.upper && (double)numerator / (double)denominator == expected.lower);
        while (denominator > 1 && numerator % 2 == 0) {
            numerator /= 2;
            denominator /= 2;
        }
        char exact[48];
        if (denominator == 1) snprintf(exact, sizeof exact, "%" PRId64, numerator);
        else snprintf(exact, sizeof exact, "%" PRId64 "/%" PRId64, numerator, denominator);
        MeshBlob text = {0};
        assert(mesh_value_export(ctx, value, "text/canonical", NULL, 0, &text) == MESH_OK);
        assert(!strcmp(text.data, exact));
        mesh_blob_release(ctx, &text);
    }
    mesh_value_release(value);
}

static void check_geometry_vector(MeshContext *ctx, const MeshValue *v, MeshDomain domain, const MeshPolicy *policy,
                                  const MeshInterval expected[3])
{
    const MeshValue *in[] = {v};
    for (uint64_t i = 0; i < GEOMETRY_DIM; ++i) {
        const MeshAttr index = {.key = "index", .kind = MESH_ATTR_U64, .as.u64 = i};
        const MeshRequest entry = {"vector.entry", &index, 1};
        MeshValue *value = NULL;
        assert(mesh_call(ctx, &entry, in, 1, policy, &value) == MESH_OK);
        check_geometry_number(ctx, value, domain, expected[i]);
    }
}

static void check_geometry_hull(MeshContext *ctx, const MeshValue *v, MeshDomain domain, const MeshPolicy *policy,
                                const MeshInterval expected[3])
{
    const MeshValue *in[] = {v};
    for (uint64_t i = 0; i < GEOMETRY_DIM; ++i) {
        for (size_t upper = 0; upper < 2; ++upper) {
            const MeshAttr attrs[] = {{.key = "axis", .kind = MESH_ATTR_U64, .as.u64 = i},
                                     {.key = "upper", .kind = MESH_ATTR_BOOL, .as.boolean = upper != 0}};
            const MeshRequest endpoint = {"bounds.endpoint", attrs, 2};
            MeshValue *value = NULL;
            assert(mesh_call(ctx, &endpoint, in, 1, policy, &value) == MESH_OK);
            const double want = upper ? expected[i].upper : expected[i].lower;
            if (domain == MESH_DOMAIN_INTERVAL) {
                MeshInterval actual;
                assert(mesh_value_get_interval(ctx, value, &actual) == MESH_OK);
                assert(isfinite(actual.lower) && isfinite(actual.upper));
                const double found = upper ? actual.upper : actual.lower;
                assert((upper ? found >= want : found <= want) && fabs(found - want) < 1e-10);
                mesh_value_release(value);
            } else {
                check_geometry_number(ctx, value, domain, (MeshInterval){want, want});
            }
        }
    }
}

static void check_geometry_oracles(MeshDomain domain, bool pinned)
{
    const uint64_t repeats[] = {7, UINT64_MAX, 1};
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    GeometryValues data = {0};
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    assert(geometry_import(ctx, domain, repeats, &data) == MESH_OK);
    const bool interval = domain == MESH_DOMAIN_INTERVAL;
    MeshPolicy policy = mesh_policy_default();
    if (interval) policy.precision = MESH_PRECISION_ENCLOSED;
    MeshInterval vectors[2][3], hulls[GEOMETRY_GROUPS + 1][3];
    geometry_oracle(interval, vectors, hulls);
    MeshValue *composition = NULL, *result = NULL;
    const MeshValue *in[] = {data.map[0], data.map[1]};
    assert(geometry_call(ctx, pinned ? geometry_pins[0] : NULL, &geometry_operations[0], in, 2, &policy,
                         &composition) == MESH_OK);
    check_affine_axes(composition);
    in[1] = data.point;
    for (size_t i = 0; i < 2; ++i) {
        assert(geometry_call(ctx, pinned ? geometry_pins[1] : NULL, &geometry_operations[1], in, 2, &policy,
                             &result) == MESH_OK);
        check_geometry_vector(ctx, result, domain, &policy, vectors[i]);
        mesh_value_release(result);
        in[0] = composition;
    }
    mesh_value_release(composition);
    for (size_t i = 0; i < GEOMETRY_GROUPS; ++i) {
        in[0] = data.map[i];
        in[1] = data.box[i];
        assert(geometry_call(ctx, pinned ? geometry_pins[2] : NULL, &geometry_operations[2], in, 2, &policy,
                             &result) == MESH_OK);
        check_geometry_hull(ctx, result, domain, &policy, hulls[i]);
        mesh_value_release(result);
    }
    MeshValue *instances = data.instances;
    data.instances = NULL;
    geometry_release(&data);
    assert(mesh_context_destroy(ctx) == MESH_INVALID);
    in[0] = instances;
    assert(geometry_call(ctx, pinned ? geometry_pins[3] : NULL, &geometry_operations[3], in, 1, &policy,
                         &result) == MESH_OK);
    check_geometry_hull(ctx, result, domain, &policy, hulls[GEOMETRY_GROUPS]);
    mesh_value_release(result);
    mesh_value_release(instances);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    if (pinned) {
        const int d = domain;
        printf("registration_oracle %s inputs=%d,%d domain=%d case=dense-composed-affine-point checks=%d\n",
               geometry_pins[0], d, d, d, GEOMETRY_DIM);
        printf("registration_oracle %s inputs=%d,%d domain=%d case=dense-affine-point-values checks=%d\n",
               geometry_pins[1], d, d, d, 2 * GEOMETRY_DIM);
        printf("registration_oracle %s inputs=%d,%d domain=%d case=corner-transformed-boxes checks=%d\n",
               geometry_pins[2], d, d, d, 2 * GEOMETRY_DIM * GEOMETRY_GROUPS);
        printf("registration_oracle %s inputs=%d domain=%d case=corner-repeated-instance-union checks=%d\n",
               geometry_pins[3], d, d, 2 * GEOMETRY_DIM);
    }
}

static void check_geometry_group_cap(void)
{
    const uint64_t repeated[] = {1, 4, UINT64_MAX};
    for (size_t cap = 4; cap <= 5; ++cap) {
        MeshConfig cfg = mesh_config_default();
        cfg.budget.max_terms = cap;
        MeshContext *ctx = NULL;
        GeometryValues v = {0};
        assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
        assert(geometry_import(ctx, MESH_DOMAIN_Q, repeated, &v) == MESH_OK);
        const MeshAffine3InstanceGroup groups[] = {
            {v.map[0], v.box[0], 1}, {v.map[1], v.box[1], 1}, {v.map[2], v.box[2], 1},
            {v.map[1], v.box[0], UINT64_MAX}, {v.map[0], v.box[2], 1},
        };
        const MeshAffine3InstancesInput schema = {5, groups};
        MeshValue *result = v.instances;
        const MeshAccounting before = mesh_context_usage(ctx);
        const MeshApiStatus status = mesh_value_import(ctx, "geometry.affine3_instances@1", &schema, sizeof schema, &result);
        if (cap == 4) {
            const MeshAccounting after = mesh_context_usage(ctx);
            assert(status == MESH_BUDGET && result == v.instances && after.live_bytes == before.live_bytes);
        } else {
            MeshValueInfo info;
            assert(status == MESH_OK && mesh_value_describe(result, &info) == MESH_OK && info.terms_upper == 5);
            mesh_value_release(result);
        }
        geometry_release(&v);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
}

static void check_geometry_guards(void)
{
    const uint64_t repeated[] = {1, 4, UINT64_MAX};
    MeshContext *ctx = NULL, *foreign = NULL;
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = SIZE_MAX;
    GeometryValues q = {0}, interval = {0}, outside = {0};
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    assert(mesh_context_create(&cfg, &foreign) == MESH_OK);
    assert(geometry_import(ctx, MESH_DOMAIN_Q, repeated, &q) == MESH_OK);
    assert(geometry_import(ctx, MESH_DOMAIN_INTERVAL, repeated, &interval) == MESH_OK);
    assert(geometry_import(foreign, MESH_DOMAIN_Q, repeated, &outside) == MESH_OK);
    const MeshValue *args[] = {q.map[0], outside.map[0]};
    MeshValue *result = q.map[0];
    assert(geometry_call(ctx, geometry_pins[0], &geometry_operations[0], args, 2, NULL, &result) == MESH_INVALID &&
           result == q.map[0]);
    args[1] = interval.map[0];
    assert(geometry_call(ctx, geometry_pins[0], &geometry_operations[0], args, 2, NULL, &result) == MESH_INVALID &&
           result == q.map[0]);
    args[0] = interval.map[0];
    args[1] = interval.point;
    assert(geometry_call(ctx, geometry_pins[1], &geometry_operations[1], args, 2, NULL, &result) == MESH_GUARANTEE &&
           result == q.map[0]);
    const MeshNumberInput zeros[3] = {{.numerator = {0}}, {.numerator = {0}}, {.numerator = {0}}};
    const uint64_t wrong_labels[] = {0, 2, 1};
    MeshNumericVectorInput point = {MESH_DOMAIN_Q, 3, wrong_labels, zeros};
    args[0] = q.map[0];
    for (size_t length = 3; length >= 2; --length) {
        point.length = length;
        MeshValue *bad_point = NULL;
        assert(mesh_value_import(ctx, "vector.number@1", &point, sizeof point, &bad_point) == MESH_OK);
        args[1] = bad_point;
        assert(geometry_call(ctx, geometry_pins[1], &geometry_operations[1], args, 2, NULL, &result) == MESH_INVALID &&
               result == q.map[0]);
        mesh_value_release(bad_point);
    }
    const MeshBoxInput fewer_axes = {MESH_DOMAIN_Q, 2, zeros, zeros};
    MeshValue *not_three = NULL;
    assert(mesh_value_import(ctx, "bounds.box@1", &fewer_axes, sizeof fewer_axes, &not_three) == MESH_OK);
    args[1] = not_three;
    assert(geometry_call(ctx, geometry_pins[2], &geometry_operations[2], args, 2, NULL, &result) == MESH_INVALID &&
           result == q.map[0]);
    MeshAffine3Input nonfinite = {.domain = MESH_DOMAIN_INTERVAL};
    nonfinite.bias[2].interval = (MeshInterval){0, INFINITY};
    assert(mesh_value_import(ctx, "geometry.affine3@1", &nonfinite, sizeof nonfinite, &result) == MESH_INVALID &&
           result == q.map[0]);
    const MeshAffine3InstanceGroup invalid[] = {
        {q.map[1], q.box[1], 0}, {outside.map[1], q.box[1], 1}, {q.map[1], outside.box[1], 1},
        {interval.map[1], interval.box[1], 1}, {q.map[1], not_three, 1},
    };
    for (size_t i = 0; i < sizeof invalid / sizeof *invalid; ++i) {
        const MeshAffine3InstanceGroup groups[] = {{q.map[0], q.box[0], 3}, invalid[i]};
        const MeshAffine3InstancesInput data = {2, groups};
        const MeshAccounting before = mesh_context_usage(ctx);
        assert(mesh_value_import(ctx, "geometry.affine3_instances@1", &data, sizeof data, &result) == MESH_INVALID &&
               result == q.map[0]);
        const MeshAccounting after = mesh_context_usage(ctx);
        assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
    }
    mesh_value_release(not_three);
    geometry_release(&outside);
    geometry_release(&interval);
    geometry_release(&q);
    assert(mesh_context_destroy(foreign) == MESH_OK);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static size_t geometry_arguments(const GeometryValues *v, size_t op, const MeshValue **arguments)
{
    arguments[0] = op == 3 ? v->instances : v->map[0];
    const MeshValue *seconds[] = {v->map[1], v->point, v->box[0], NULL};
    arguments[1] = seconds[op];
    return op == 3 ? 1 : 2;
}

static void check_geometry_plan_bound(MeshDomain domain)
{
    const uint64_t repeated[] = {5, UINT64_MAX, 1};
    GeometryValues value = {0};
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    assert(geometry_import(ctx, domain, repeated, &value) == MESH_OK);
    MeshPolicy policy = mesh_policy_default();
    if (domain == MESH_DOMAIN_INTERVAL) policy.precision = MESH_PRECISION_ENCLOSED;
    for (size_t operation = 2; operation < 4; ++operation) {
        const MeshValue *in[2];
        const size_t n = geometry_arguments(&value, operation, in);
        MeshGraph *graph = NULL;
        MeshNodeId nodes[2], result;
        assert(mesh_graph_create(ctx, &graph) == MESH_OK);
        for (size_t i = 0; i < n; ++i) assert(mesh_graph_input(graph, i, &nodes[i]) == MESH_OK);
        assert(mesh_graph_add(graph, &geometry_operations[operation], nodes, n, &result) == MESH_OK);
        assert(mesh_graph_set_outputs(graph, &result, 1) == MESH_OK);
        MeshPlan *plan = NULL;
        assert(mesh_plan_compile(ctx, graph, in, n, &policy, &plan) == MESH_OK);
        MeshBlob explain = {0};
        assert(mesh_plan_explain(ctx, plan, &explain) == MESH_OK);
        const char *bound = strstr(explain.data, "work_upper=");
        size_t admitted = 0;
        assert(bound && sscanf(bound, "work_upper=%zu", &admitted) == 1);
        mesh_blob_release(ctx, &explain);
        mesh_graph_release(graph);
        const MeshAccounting before = mesh_context_usage(ctx);
        MeshValue *hull = NULL;
        assert(mesh_plan_run(ctx, plan, in, n, &hull, 1) == MESH_OK);
        const MeshAccounting after = mesh_context_usage(ctx);
        assert(after.charged_work - before.charged_work <= admitted);
        mesh_value_release(hull);
        mesh_plan_release(plan);
    }
    geometry_release(&value);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static MeshApiStatus geometry_budget_trial(const MeshConfig *cfg, MeshDomain domain, size_t operation)
{
    const uint64_t repeated[] = {5, UINT64_MAX, 1};
    GeometryValues v = {0};
    MeshContext *ctx = NULL;
    MeshApiStatus status = mesh_context_create(cfg, &ctx);
    if (status != MESH_OK) return status;
    status = geometry_import(ctx, domain, repeated, &v);
    if (status == MESH_OK) {
        const MeshValue *args[2];
        const size_t n = geometry_arguments(&v, operation, args);
        MeshPolicy policy = mesh_policy_default();
        if (domain == MESH_DOMAIN_INTERVAL) policy.precision = MESH_PRECISION_ENCLOSED;
        const MeshAccounting before = mesh_context_usage(ctx);
        MeshValue *result = v.map[0];
        status = geometry_call(ctx, geometry_pins[operation], &geometry_operations[operation], args, n, &policy, &result);
        if (status == MESH_OK) {
            mesh_value_release(result);
        } else {
            const MeshAccounting after = mesh_context_usage(ctx);
            assert(status == MESH_BUDGET && result == v.map[0] && after.live_bytes == before.live_bytes &&
                   after.emitted_bytes == before.emitted_bytes);
        }
    }
    geometry_release(&v);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    return status;
}

static void check_geometry_budgets(MeshDomain domain)
{
    for (size_t operation = 0; operation < sizeof geometry_operations / sizeof *geometry_operations; ++operation) {
        for (size_t live = 0; live < 2; ++live) {
            MeshConfig cfg = mesh_config_default();
            size_t *cap = live ? &cfg.budget.live_bytes : &cfg.budget.work_units;
            size_t lower = 0, upper = *cap;
            assert(geometry_budget_trial(&cfg, domain, operation) == MESH_OK);
            while (upper - lower > 1) {
                *cap = lower + (upper - lower) / 2;
                const MeshApiStatus status = geometry_budget_trial(&cfg, domain, operation);
                assert(status == MESH_BUDGET || status == MESH_OK);
                if (status == MESH_OK) upper = *cap;
                else lower = *cap;
            }
            *cap = upper;
            assert(geometry_budget_trial(&cfg, domain, operation) == MESH_OK);
            *cap = lower;
            assert(geometry_budget_trial(&cfg, domain, operation) == MESH_BUDGET);
        }
    }
}

typedef struct { size_t calls, fail_at, live; } GeometryAllocator;

static void *geometry_alloc(void *user, size_t bytes)
{
    GeometryAllocator *a = user;
    if (++a->calls == a->fail_at) return NULL;
    void *value = malloc(bytes);
    if (value) ++a->live;
    return value;
}

static void geometry_free(void *user, void *value)
{
    GeometryAllocator *a = user;
    if (value) {
        assert(a->live);
        --a->live;
        free(value);
    }
}

static void *geometry_realloc(void *user, void *value, size_t bytes)
{
    GeometryAllocator *a = user;
    if (!value) return geometry_alloc(user, bytes);
    if (++a->calls == a->fail_at) return NULL;
    if (bytes) return realloc(value, bytes);
    geometry_free(user, value);
    return NULL;
}

static void check_geometry_fault(MeshContext *ctx, GeometryAllocator *a, MeshAccounting before, size_t live,
                                 MeshApiStatus status, MeshValue *result, MeshValue *marker, const char *id)
{
    a->fail_at = 0;
    if (status != MESH_NOMEM)
        fprintf(stderr, "%s allocation failure: %s (%s)\n", id, mesh_status_string(status),
                mesh_context_diagnostic(ctx).message);
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(status == MESH_NOMEM && result == marker && a->live == live && after.live_bytes == before.live_bytes &&
           after.emitted_bytes == before.emitted_bytes && after.charged_work >= before.charged_work);
}

static MeshApiStatus piecewise_partial_trial(const MeshConfig *limits, bool join, size_t fault,
                                             size_t *allocations, bool *entered)
{
    GeometryAllocator allocator = {0};
    MeshConfig config = *limits;
    config.allocator = (MeshAllocator){&allocator, geometry_alloc, geometry_realloc, geometry_free};
    MeshContext *ctx = NULL;
    MeshApiStatus status = mesh_context_create(&config, &ctx);
    *entered = false;
    if (status != MESH_OK)
        return status;
    MeshValue *field = cubic_join_field(ctx, MESH_DOMAIN_Q);
    const MeshRequest partial = {.operation_id = "calculus.partial"}, evaluate = {.operation_id = "function.evaluate"};
    const char *partial_pin = "S42.piecewise.partial.v1";
    for (size_t order = 1; status == MESH_OK && order <= 3; ++order) {
        const MeshValue *args[] = {field};
        MeshValue *next = NULL;
        status = mesh_call_specialist(ctx, partial_pin, &partial, args, 1, NULL, &next);
        if (status == MESH_OK) {
            mesh_value_release(field);
            field = next;
        }
    }
    MeshValue *point = NULL;
    const MeshNumberInput zero = {0};
    if (status == MESH_OK && join)
        status = mesh_value_import(ctx, "scalar.rational@1", &zero, sizeof zero, &point);
    if (status == MESH_OK) {
        *entered = true;
        const MeshValue *args[] = {field, point};
        const MeshAccounting before = mesh_context_usage(ctx);
        const size_t live = allocator.live;
        const size_t start = allocator.calls;
        allocator.fail_at = fault ? start + fault : 0;
        MeshValue *result = field;
        status = mesh_call_specialist(ctx, join ? "S42.piecewise.evaluate.q.v1" : partial_pin,
                                     join ? &evaluate : &partial, args, join ? 2 : 1, NULL, &result);
        *allocations = allocator.calls - start;
        if (fault) {
            check_geometry_fault(ctx, &allocator, before, live, status, result, field, "repeated S42");
        } else if (status == MESH_OK) {
            mesh_value_release(result);
        } else {
            const MeshAccounting after = mesh_context_usage(ctx);
            assert(status == MESH_BUDGET && result == field && allocator.live == live);
            assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
            assert(after.charged_work >= before.charged_work);
        }
    }
    mesh_value_release(point);
    mesh_value_release(field);
    assert(mesh_context_destroy(ctx) == MESH_OK && allocator.live == 0);
    return status;
}

static void check_repeated_piecewise_limits(void)
{
    size_t total = 0, caps_during_call = 0;
    for (unsigned join = 0; join < 2; ++join) {
        MeshConfig config = mesh_config_default();
        config.budget.work_units = SIZE_MAX;
        size_t allocations;
        bool entered;
        assert(piecewise_partial_trial(&config, join, 0, &allocations, &entered) == MESH_OK && entered);
        const size_t expected = allocations;
        total += expected;
        for (size_t i = 1; i <= expected; ++i)
            assert(piecewise_partial_trial(&config, join, i, &allocations, &entered) == MESH_NOMEM && entered);
        for (unsigned live = 0; live < 2; ++live) {
            MeshConfig limited = config;
            size_t *cap = live ? &limited.budget.live_bytes : &limited.budget.work_units;
            /* Both limits keep enough capacity to import the small root. */
            size_t lower = live ? 8192 : 100000, upper = *cap;
            while (upper - lower > 1) {
                *cap = lower + (upper - lower) / 2;
                const MeshApiStatus status = piecewise_partial_trial(&limited, join, 0, &allocations, &entered);
                assert(status == MESH_OK || status == MESH_BUDGET);
                if (status == MESH_OK)
                    upper = *cap;
                else
                    lower = *cap;
            }
            *cap = upper;
            assert(piecewise_partial_trial(&limited, join, 0, &allocations, &entered) == MESH_OK && entered);
            *cap = upper - 1;
            assert(piecewise_partial_trial(&limited, join, 0, &allocations, &entered) == MESH_BUDGET);
            caps_during_call += entered;
        }
    }
    printf("Repeated piecewise partials and joins passed %zu allocation failures and four adjacent caps (%zu at call).\n",
           total, caps_during_call);
}

static size_t geometry_import_faults(MeshContext *ctx, GeometryAllocator *a, const char *id, const void *data,
                                     size_t size, MeshValue *marker)
{
    const size_t start = a->calls;
    MeshValue *result = NULL;
    assert(mesh_value_import(ctx, id, data, size, &result) == MESH_OK);
    const size_t allocations = a->calls - start;
    assert(allocations);
    mesh_value_release(result);
    for (size_t fault = 1; fault <= allocations; ++fault) {
        const MeshAccounting before = mesh_context_usage(ctx);
        const size_t live = a->live;
        a->fail_at = a->calls + fault;
        result = marker;
        const MeshApiStatus status = mesh_value_import(ctx, id, data, size, &result);
        check_geometry_fault(ctx, a, before, live, status, result, marker, id);
    }
    return allocations;
}

static size_t piecewise_import_rejection(MeshContext *ctx, GeometryAllocator *allocator, MeshValue *retained,
                                         const MeshPiecewisePolynomialInput *input, size_t size,
                                         MeshApiStatus expected, bool allocated)
{
    const char *format = "field.piecewise_polynomial@1";
    const size_t calls = allocator->calls, live = allocator->live;
    const MeshAccounting before = mesh_context_usage(ctx);
    MeshValue *result = retained;
    assert(mesh_value_import(ctx, format, input, size, &result) == expected && result == retained);
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(allocator->live == live && after.live_bytes == before.live_bytes &&
           after.emitted_bytes == before.emitted_bytes && after.charged_work >= before.charged_work);
    const size_t reached = allocator->calls - calls;
    assert((reached != 0) == allocated);
    if (!allocated) {
        allocator->fail_at = calls + 1;
        assert(mesh_value_import(ctx, format, input, size, &result) == expected && result == retained);
        assert(allocator->calls == calls && allocator->live == live);
        allocator->fail_at = 0;
    }
    for (size_t fault = 1; fault <= reached; ++fault) {
        const MeshAccounting checkpoint = mesh_context_usage(ctx);
        allocator->fail_at = allocator->calls + fault;
        result = retained;
        const MeshApiStatus status = mesh_value_import(ctx, format, input, size, &result);
        assert(allocator->calls >= allocator->fail_at);
        check_geometry_fault(ctx, allocator, checkpoint, live, status, result, retained, format);
    }
    return reached;
}

static void check_piecewise_retained(MeshContext *ctx, MeshValue *field, MeshDomain domain)
{
    const bool exact = domain == MESH_DOMAIN_Q;
    const char *pin = exact ? "S42.piecewise.evaluate.q.v1" : "S42.piecewise.evaluate.interval.v1";
    const MeshRequest evaluate = {.operation_id = "function.evaluate"};
    MeshPolicy policy = mesh_policy_default();
    if (!exact) policy.precision = MESH_PRECISION_ENCLOSED;
    const int points[] = {0, 2};
    const char *values[] = {"1208925819614629174706177", "1208925819614629174706182"};
    const MeshInterval expected[] = {{0.5, 1}, {5.5, 6}};
    const uint32_t one = 1;
    for (size_t i = 0; i < sizeof points / sizeof *points; ++i) {
        uint32_t magnitude;
        const MeshNumberInput input = piecewise_value(domain, &magnitude, points[i], &one);
        MeshValue *point = import_piecewise_point(ctx, domain, &input);
        const MeshValue *operands[] = {field, point};
        for (size_t pinned = 0; pinned < 2; ++pinned) {
            MeshValue *value = NULL;
            const MeshApiStatus status = pinned ? mesh_call_specialist(ctx, pin, &evaluate, operands, 2, &policy, &value)
                                                : mesh_call(ctx, &evaluate, operands, 2, &policy, &value);
            assert(status == MESH_OK);
            if (exact) {
                check_piecewise_result(ctx, value, domain, values[i], 0);
            } else {
                MeshInterval enclosure;
                assert(mesh_value_get_interval(ctx, value, &enclosure) == MESH_OK);
                assert(enclosure.lower <= expected[i].lower && enclosure.upper >= expected[i].upper &&
                       enclosure.upper - enclosure.lower < 0.500001);
                mesh_value_release(value);
            }
        }
        mesh_value_release(point);
    }
    const int d = domain;
    printf("registration_oracle %s inputs=%d,%d domain=%d case=retained-coefficient-evaluation checks=%zu\n",
           pin, d, d, d, sizeof points / sizeof *points);
}

static void check_retained_piecewise_join(MeshContext *ctx, MeshValue *field)
{
    const MeshRequest partial = {.operation_id = "calculus.partial"};
    const MeshValue *source[] = {field};
    MeshValue *derivative = NULL;
    assert(mesh_call_specialist(ctx, "S42.piecewise.partial.v1", &partial, source, 1, NULL, &derivative) == MESH_OK);
    mesh_value_release(field);
    /* At x=1, C+2x and C+1+x² agree and both have derivative 2. */
    const uint32_t one = 1;
    const MeshNumberInput knot = {.numerator = {1, 1, &one}};
    MeshValue *point = import_piecewise_point(ctx, MESH_DOMAIN_Q, &knot);
    const MeshValue *operands[] = {derivative, point};
    const MeshRequest evaluate = {.operation_id = "function.evaluate"};
    MeshValue *result = NULL;
    assert(mesh_call_specialist(ctx, "S42.piecewise.evaluate.q.v1", &evaluate, operands, 2, NULL, &result) == MESH_OK);
    check_piecewise_result(ctx, result, MESH_DOMAIN_Q, "2", 2);
    mesh_value_release(point);
    mesh_value_release(derivative);
    printf("registration_oracle S42.piecewise.partial.v1 inputs=4 domain=4 case=retained-wide-smooth-join checks=1\n");
    printf("registration_oracle S42.piecewise.evaluate.q.v1 inputs=4,4 domain=4 case=retained-wide-smooth-join checks=1\n");
}

static void check_piecewise_import_semantics(void)
{
    const MeshDomain domains[] = {MESH_DOMAIN_Q, MESH_DOMAIN_INTERVAL};
    size_t prechecked = 0, rejected = 0, allocations = 0;
    for (size_t mode = 0; mode < sizeof domains / sizeof *domains; ++mode) {
        const MeshDomain domain = domains[mode];
        const bool exact = domain == MESH_DOMAIN_Q;
        uint32_t first[] = {1, 0, UINT32_C(1) << 16}, second[] = {2, 0, UINT32_C(1) << 16};
        uint32_t last[] = {16, 0, UINT32_C(1) << 16}, one = 1, two = 2;
        MeshNumberInput breaks[] = {
            exact ? (MeshNumberInput){.numerator = {-1, 1, &two}} : (MeshNumberInput){.interval = {-2, -2}},
            exact ? (MeshNumberInput){.numerator = {1, 1, &one}} : (MeshNumberInput){.interval = {1, 1}},
            exact ? (MeshNumberInput){.numerator = {1, 3, last}} : (MeshNumberInput){.interval = {3, 3}},
        };
        MeshPolynomialTermInput left[] = {
            {0, exact ? (MeshNumberInput){.numerator = {1, 3, first}} : (MeshNumberInput){.interval = {0.5, 1}}},
            {1, exact ? (MeshNumberInput){.numerator = {1, 1, &two}} : (MeshNumberInput){.interval = {2, 2}}},
        };
        MeshPolynomialTermInput right[] = {
            {0, exact ? (MeshNumberInput){.numerator = {1, 3, second}} : (MeshNumberInput){.interval = {1.5, 2}}},
            {2, exact ? (MeshNumberInput){.numerator = {1, 1, &one}} : (MeshNumberInput){.interval = {1, 1}}},
        };
        MeshUnivariateInput cells[] = {{domain, 2, left}, {domain, 2, right}};
        const MeshPiecewisePolynomialInput model = {domain, 2, breaks, cells};
        GeometryAllocator allocator = {0};
        MeshConfig config = mesh_config_default();
        config.budget.work_units = SIZE_MAX;
        config.allocator = (MeshAllocator){&allocator, geometry_alloc, geometry_realloc, geometry_free};
        MeshContext *ctx = NULL;
        MeshValue *retained = NULL;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        assert(mesh_value_import(ctx, "field.piecewise_polynomial@1", &model, sizeof model, &retained) == MESH_OK);

        const struct { MeshPiecewisePolynomialInput input; MeshApiStatus status; } early[] = {
            {{domain, 0, breaks, cells}, MESH_INVALID},
            {{domain, 2, NULL, cells}, MESH_INVALID},
            {{domain, 2, breaks, NULL}, MESH_INVALID},
            {{MESH_DOMAIN_Z, 2, breaks, cells}, MESH_UNSUPPORTED},
            {{domain, SIZE_MAX, breaks, cells}, MESH_RANGE},
        };
        for (size_t i = 0; i < sizeof early / sizeof *early; ++i) {
            piecewise_import_rejection(ctx, &allocator, retained, &early[i].input, sizeof model, early[i].status, false);
            ++prechecked;
        }
        piecewise_import_rejection(ctx, &allocator, retained, &model, sizeof model - 1, MESH_INVALID, false);
        ++prechecked;

        const MeshNumberInput malformed_knots[] = {breaks[0], breaks[1],
            exact ? (MeshNumberInput){.numerator = {1, 1, NULL}} : (MeshNumberInput){.interval = {2, 3}}};
        MeshNumberInput altered_breaks[] = {breaks[0], breaks[1], breaks[2]};
        MeshPiecewisePolynomialInput broken = {domain, 2, altered_breaks, cells};
        for (size_t i = 0; i < sizeof malformed_knots / sizeof *malformed_knots; ++i) {
            altered_breaks[2] = malformed_knots[i];
            allocations += piecewise_import_rejection(ctx, &allocator, retained, &broken, sizeof broken, MESH_INVALID, true);
            ++rejected;
        }

        MeshPolynomialTermInput altered_terms[] = {right[0], right[1]};
        const struct { MeshUnivariateInput cell; MeshApiStatus status; } bad_cells[] = {
            {{MESH_DOMAIN_NAT, 2, right}, MESH_INVALID},
            {{domain, 2, NULL}, MESH_INVALID},
            {{domain, SIZE_MAX, right}, MESH_BUDGET},
        };
        MeshUnivariateInput altered_cells[] = {cells[0], cells[1]};
        broken.breakpoints = breaks;
        broken.cells = altered_cells;
        for (size_t i = 0; i < sizeof bad_cells / sizeof *bad_cells; ++i) {
            altered_cells[1] = bad_cells[i].cell;
            allocations += piecewise_import_rejection(ctx, &allocator, retained, &broken, sizeof broken, bad_cells[i].status, true);
            ++rejected;
        }
        altered_cells[1] = (MeshUnivariateInput){domain, 2, altered_terms};
        const MeshNumberInput zero = {0};
        const MeshPolynomialTermInput bad_terms[] = {
            {0, right[1].coefficient}, {2, zero},
            {2, exact ? (MeshNumberInput){.numerator = {1, 3, second}, .denominator = {-1, 1, &two}}
                      : (MeshNumberInput){.interval = {2, 1}}},
        };
        for (size_t i = 0; i < sizeof bad_terms / sizeof *bad_terms; ++i) {
            altered_terms[1] = bad_terms[i];
            allocations += piecewise_import_rejection(ctx, &allocator, retained, &broken, sizeof broken, MESH_INVALID, true);
            ++rejected;
        }
        altered_terms[0] = right[1];
        altered_terms[1] = right[0];
        allocations += piecewise_import_rejection(ctx, &allocator, retained, &broken, sizeof broken, MESH_INVALID, true);
        ++rejected;

        /* Isolate the join's admission from the earlier wide evaluations. */
        MeshContext *join_context = NULL;
        MeshValue *join_source = NULL;
        if (exact) {
            MeshConfig join_config = mesh_config_default();
            join_config.budget.work_units = SIZE_MAX;
            assert(mesh_context_create(&join_config, &join_context) == MESH_OK);
            assert(mesh_value_import(join_context, "field.piecewise_polynomial@1", &model, sizeof model,
                                     &join_source) == MESH_OK);
        }
        memset(breaks, 0, sizeof breaks);
        memset(cells, 0, sizeof cells);
        memset(left, 0, sizeof left);
        memset(right, 0, sizeof right);
        memset(first, 0, sizeof first);
        memset(second, 0, sizeof second);
        memset(last, 0, sizeof last);
        one = 0;
        two = 0;
        check_piecewise_retained(ctx, retained, domain);
        mesh_value_release(retained);
        assert(mesh_context_destroy(ctx) == MESH_OK && allocator.live == 0);
        if (exact) {
            check_retained_piecewise_join(join_context, join_source);
            assert(mesh_context_destroy(join_context) == MESH_OK);
        }
    }
    printf("Piecewise typed imports checked %zu preallocation refusals, %zu late refusals, and %zu injected failures.\n",
           prechecked, rejected, allocations);
}

static size_t check_geometry_faults(MeshDomain domain)
{
    const uint64_t repeated[] = {5, UINT64_MAX, 1};
    GeometryValues v = {0};
    GeometryAllocator allocator = {0};
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = SIZE_MAX;
    cfg.allocator = (MeshAllocator){&allocator, geometry_alloc, geometry_realloc, geometry_free};
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    assert(geometry_import(ctx, domain, repeated, &v) == MESH_OK);
    MeshPolicy policy = mesh_policy_default();
    if (domain == MESH_DOMAIN_INTERVAL) policy.precision = MESH_PRECISION_ENCLOSED;
    const uint32_t wide[] = {1, 0, 1};
    MeshAffine3Input map = {.domain = domain};
    if (domain == MESH_DOMAIN_Q) map.matrix[0].numerator = (MeshIntegerInput){1, 3, wide};
    else map.matrix[0].interval = (MeshInterval){-1.5, -0.25};
    size_t swept = geometry_import_faults(ctx, &allocator, "geometry.affine3@1", &map, sizeof map, v.map[0]);
    const MeshAffine3InstanceGroup groups[] = {
        {v.map[0], v.box[0], 1}, {v.map[1], v.box[1], 4}, {v.map[2], v.box[2], UINT64_MAX},
    };
    const MeshAffine3InstancesInput instances = {3, groups};
    swept += geometry_import_faults(ctx, &allocator, "geometry.affine3_instances@1", &instances, sizeof instances, v.instances);
    for (size_t op = 0; op < sizeof geometry_operations / sizeof *geometry_operations; ++op) {
        const MeshValue *args[2];
        const size_t n = geometry_arguments(&v, op, args);
        const size_t start = allocator.calls;
        MeshValue *result = NULL;
        assert(geometry_call(ctx, geometry_pins[op], &geometry_operations[op], args, n, &policy, &result) == MESH_OK);
        const size_t allocations = allocator.calls - start;
        assert(allocations);
        mesh_value_release(result);
        for (size_t fault = 1; fault <= allocations; ++fault) {
            const MeshAccounting before = mesh_context_usage(ctx);
            const size_t live = allocator.live;
            allocator.fail_at = allocator.calls + fault;
            result = v.map[0];
            const MeshApiStatus status = geometry_call(ctx, geometry_pins[op], &geometry_operations[op], args, n,
                                                       &policy, &result);
            check_geometry_fault(ctx, &allocator, before, live, status, result, v.map[0], geometry_pins[op]);
        }
        swept += allocations;
    }
    geometry_release(&v);
    assert(mesh_context_destroy(ctx) == MESH_OK && allocator.live == 0);
    return swept;
}

enum { TRANSLATION_BATCH = 32, TRANSLATION_PROBES = 8, TRANSLATION_CORNERS = 32 };
typedef struct { int64_t low, high; } DyadicRange;
typedef struct {
    DyadicRange map[2][GEOMETRY_COEFFICIENTS];
    DyadicRange point[TRANSLATION_PROBES][GEOMETRY_DIM];
} TranslationFixture;
typedef struct {
    DyadicRange exact[TRANSLATION_PROBES][GEOMETRY_DIM];
    DyadicRange boxed[TRANSLATION_PROBES][GEOMETRY_DIM];
} TranslationOracle;

static TranslationFixture translation_fixture(size_t index)
{
    TranslationFixture result = {0};
    for (size_t map = 0; map < 2; ++map) {
        for (size_t i = 0; i < GEOMETRY_COEFFICIENTS; ++i) {
            const int64_t value = geometry_maps[(index + map) % GEOMETRY_GROUPS][i] +
                                  (int64_t)((index * (i + 3 + map) + 3 * map) % 7) - 3;
            const bool uncertain = i >= 9 || i == map || i == 5 + map;
            result.map[map][i] = (DyadicRange){value, value + (uncertain ? (int64_t)((index + i + map) % 3 + 1) : 0)};
        }
    }
    for (size_t point = 1; point <= 6; ++point) {
        const int64_t unit = point % 2 ? 4 : -4;
        result.point[point][(point - 1) / 2] = (DyadicRange){unit, unit};
    }
    for (size_t axis = 0; axis < GEOMETRY_DIM; ++axis) {
        const int64_t value = geometry_point[axis] + (int64_t)((index + axis) % 3) - 1;
        result.point[7][axis] = (DyadicRange){value, value + (int64_t)axis + 1};
    }
    return result;
}

static void include_dyadic(DyadicRange *range, int64_t point)
{
    if (point < range->low) range->low = point;
    if (point > range->high) range->high = point;
}

static void translation_corner(const DyadicRange *map, size_t corner, int64_t *out)
{
    for (size_t i = 0; i < GEOMETRY_COEFFICIENTS; ++i) {
        const bool varied = map[i].low != map[i].high;
        out[i] = varied && (corner & 1u) ? map[i].high : map[i].low;
        if (varied) corner >>= 1;
    }
}

static void dyadic_affine_action(const int64_t *map, const int64_t *point, int64_t point_scale, int64_t *out)
{
    for (size_t row = 0; row < GEOMETRY_DIM; ++row) {
        out[row] = map[9 + row] * point_scale;
        for (size_t col = 0; col < GEOMETRY_DIM; ++col) out[row] += map[3 * row + col] * point[col];
    }
}

/* The input coefficients and coordinates are exact quarter units. Matrix
 * products use sixteenths and each complete applied corner uses sixty-fourths. */
static TranslationOracle translation_oracle(const TranslationFixture *fixture)
{
    TranslationOracle result = {0};
    DyadicRange composed[GEOMETRY_COEFFICIENTS];
    for (size_t i = 0; i < GEOMETRY_COEFFICIENTS; ++i) composed[i] = (DyadicRange){INT64_MAX, INT64_MIN};
    for (size_t i = 0; i < TRANSLATION_PROBES; ++i)
        for (size_t j = 0; j < GEOMETRY_DIM; ++j) result.exact[i][j] = (DyadicRange){INT64_MAX, INT64_MIN};
    for (size_t outer = 0; outer < TRANSLATION_CORNERS; ++outer) {
        int64_t a[GEOMETRY_COEFFICIENTS];
        translation_corner(fixture->map[0], outer, a);
        for (size_t inner = 0; inner < TRANSLATION_CORNERS; ++inner) {
            int64_t b[GEOMETRY_COEFFICIENTS], translation[GEOMETRY_DIM];
            translation_corner(fixture->map[1], inner, b);
            dyadic_affine_action(a, b + 9, 4, translation);
            for (size_t row = 0; row < GEOMETRY_DIM; ++row) {
                include_dyadic(&composed[9 + row], translation[row]);
                for (size_t col = 0; col < GEOMETRY_DIM; ++col) {
                    int64_t value = 0;
                    for (size_t k = 0; k < GEOMETRY_DIM; ++k) value += a[3 * row + k] * b[3 * k + col];
                    include_dyadic(&composed[3 * row + col], value);
                }
            }
            for (size_t probe = 0; probe < TRANSLATION_PROBES; ++probe)
                for (size_t p = 0; p < (probe == 7 ? 8u : 1u); ++p) {
                    int64_t point[GEOMETRY_DIM], intermediate[GEOMETRY_DIM], out[GEOMETRY_DIM];
                    for (size_t k = 0; k < GEOMETRY_DIM; ++k) {
                        const DyadicRange input = fixture->point[probe][k];
                        point[k] = (p >> k) & 1u ? input.high : input.low;
                    }
                    dyadic_affine_action(b, point, 4, intermediate);
                    dyadic_affine_action(a, intermediate, 16, out);
                    for (size_t k = 0; k < GEOMETRY_DIM; ++k) include_dyadic(&result.exact[probe][k], out[k]);
                }
        }
    }
    /* Each composed coefficient has an individual interval. Evaluate the
     * independent box of coefficient hulls to bound loss of correlation. */
    for (size_t probe = 0; probe < TRANSLATION_PROBES; ++probe)
        for (size_t row = 0; row < GEOMETRY_DIM; ++row) {
            DyadicRange total = {4 * composed[9 + row].low, 4 * composed[9 + row].high};
            for (size_t col = 0; col < GEOMETRY_DIM; ++col) {
                const DyadicRange coeff = composed[3 * row + col], x = fixture->point[probe][col];
                DyadicRange product = {INT64_MAX, INT64_MIN};
                include_dyadic(&product, coeff.low * x.low);
                include_dyadic(&product, coeff.low * x.high);
                include_dyadic(&product, coeff.high * x.low);
                include_dyadic(&product, coeff.high * x.high);
                total.low += product.low;
                total.high += product.high;
            }
            result.boxed[probe][row] = total;
        }
    return result;
}

static MeshNumberInput translation_number(DyadicRange value)
{
    return (MeshNumberInput){.interval = {(double)value.low / 4, (double)value.high / 4}};
}

static MeshApiStatus translation_map(MeshContext *ctx, const DyadicRange *entries, MeshValue **out)
{
    MeshAffine3Input input = {.domain = MESH_DOMAIN_INTERVAL};
    for (size_t i = 0; i < 9; ++i) input.matrix[i] = translation_number(entries[i]);
    for (size_t i = 0; i < 3; ++i) input.bias[i] = translation_number(entries[9 + i]);
    return mesh_value_import(ctx, "geometry.affine3@1", &input, sizeof input, out);
}

static MeshApiStatus translation_point(MeshContext *ctx, const DyadicRange *range, const uint64_t *labels, MeshValue **out)
{
    MeshNumberInput entries[GEOMETRY_DIM];
    for (size_t i = 0; i < GEOMETRY_DIM; ++i) entries[i] = translation_number(range[i]);
    const MeshNumericVectorInput input = {MESH_DOMAIN_INTERVAL, GEOMETRY_DIM, labels, entries};
    return mesh_value_import(ctx, "vector.number@1", &input, sizeof input, out);
}

static void check_translation_point(MeshContext *ctx, const MeshValue *value, const MeshPolicy *policy,
                                    const TranslationOracle *oracle, size_t probe)
{
    const MeshValue *inputs[] = {value};
    for (uint64_t row = 0; row < GEOMETRY_DIM; ++row) {
        const MeshAttr index = {.key = "index", .kind = MESH_ATTR_U64, .as.u64 = row};
        const MeshRequest entry = {"vector.entry", &index, 1};
        MeshValue *component = NULL;
        MeshInterval actual;
        assert(mesh_call(ctx, &entry, inputs, 1, policy, &component) == MESH_OK);
        assert(mesh_value_get_interval(ctx, component, &actual) == MESH_OK);
        const DyadicRange exact = oracle->exact[probe][row], box = oracle->boxed[probe][row];
        assert(isfinite(actual.lower) && isfinite(actual.upper));
        assert(actual.lower <= (double)exact.low / 64 && (double)exact.high / 64 <= actual.upper);
        assert((double)box.low / 64 - 1e-10 <= actual.lower && actual.upper <= (double)box.high / 64 + 1e-10);
        mesh_value_release(component);
    }
}

static MeshApiStatus translation_plan(MeshContext *ctx, const MeshValue *const *sample, const MeshPolicy *policy,
                                      MeshPlan **out)
{
    MeshGraph *graph = NULL;
    MeshNodeId inputs[3], outputs[2];
    MeshApiStatus status = mesh_graph_create(ctx, &graph);
    for (size_t i = 0; status == MESH_OK && i < 3; ++i) status = mesh_graph_input(graph, i, &inputs[i]);
    if (status == MESH_OK) status = mesh_graph_add(graph, &geometry_operations[0], inputs, 2, &outputs[0]);
    if (status == MESH_OK) {
        const MeshNodeId args[] = {outputs[0], inputs[2]};
        status = mesh_graph_add(graph, &geometry_operations[1], args, 2, &outputs[1]);
    }
    if (status == MESH_OK) status = mesh_graph_set_outputs(graph, outputs, 2);
    if (status == MESH_OK) status = mesh_plan_compile(ctx, graph, sample, 3, policy, out);
    mesh_graph_release(graph);
    return status;
}

static void check_translation_batch(void)
{
    MeshConfig config = mesh_config_default();
    config.budget.work_units = 2000000000u;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_ENCLOSED;
    MeshPlan *plan = NULL;
    for (size_t batch = 0; batch < TRANSLATION_BATCH; ++batch) {
        const TranslationFixture fixture = translation_fixture(batch);
        const TranslationOracle oracle = translation_oracle(&fixture);
        MeshValue *outer = NULL, *inner = NULL, *point = NULL;
        assert(translation_map(ctx, fixture.map[0], &outer) == MESH_OK);
        assert(translation_map(ctx, fixture.map[1], &inner) == MESH_OK);
        assert(translation_point(ctx, fixture.point[7], NULL, &point) == MESH_OK);
        const MeshValue *inputs[] = {outer, inner, point};
        if (!plan) assert(translation_plan(ctx, inputs, &policy, &plan) == MESH_OK);
        if (!batch) {
            const uint64_t reordered[] = {0, 2, 1};
            MeshValue *wrong = NULL;
            assert(translation_point(ctx, fixture.point[7], reordered, &wrong) == MESH_OK);
            const MeshValue *bad[] = {outer, inner, wrong};
            MeshValue *unchanged[] = {outer, point};
            const MeshAccounting before = mesh_context_usage(ctx);
            assert(mesh_plan_run(ctx, plan, bad, 3, unchanged, 2) == MESH_STALE_PLAN);
            assert(unchanged[0] == outer && unchanged[1] == point);
            const MeshValue *bad_eval[] = {outer, wrong};
            for (size_t mode = 0; mode < 2; ++mode)
                assert(geometry_call(ctx, mode ? geometry_pins[1] : NULL, &geometry_operations[1], bad_eval, 2,
                                     &policy, &unchanged[1]) == MESH_INVALID && unchanged[1] == point);
            const MeshAccounting after = mesh_context_usage(ctx);
            assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
            mesh_value_release(wrong);
        }
        MeshValue *observed[2] = {NULL, NULL}, *maps[2] = {NULL, NULL};
        assert(mesh_plan_run(ctx, plan, inputs, 3, observed, 2) == MESH_OK);
        for (size_t mode = 0; mode < 2; ++mode)
            assert(geometry_call(ctx, mode ? geometry_pins[0] : NULL, &geometry_operations[0], inputs, 2,
                                 &policy, &maps[mode]) == MESH_OK);
        mesh_value_release(inner);
        mesh_value_release(outer);
        check_affine_axes(observed[0]);
        check_translation_point(ctx, observed[1], &policy, &oracle, 7);
        mesh_value_release(observed[1]);
        mesh_value_release(observed[0]);
        for (size_t probe = 0; probe < TRANSLATION_PROBES; ++probe) {
            MeshValue *coordinate = point;
            if (probe != 7) assert(translation_point(ctx, fixture.point[probe], NULL, &coordinate) == MESH_OK);
            for (size_t mode = 0; mode < 2; ++mode) {
                check_affine_axes(maps[mode]);
                const MeshValue *args[] = {maps[mode], coordinate};
                MeshValue *value = NULL;
                assert(geometry_call(ctx, mode ? geometry_pins[1] : NULL, &geometry_operations[1], args, 2,
                                     &policy, &value) == MESH_OK);
                check_translation_point(ctx, value, &policy, &oracle, probe);
                mesh_value_release(value);
            }
            if (probe != 7) mesh_value_release(coordinate);
        }
        mesh_value_release(maps[1]);
        mesh_value_release(maps[0]);
        mesh_value_release(point);
    }
    mesh_plan_release(plan);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    printf("registration_oracle S44.affine3.compose.v1 inputs=7,7 domain=7 case=translated-corner-batch checks=%d\n",
           TRANSLATION_BATCH * TRANSLATION_PROBES * GEOMETRY_DIM);
    printf("registration_oracle S44.affine3.evaluate.v1 inputs=7,7 domain=7 case=translated-corner-batch checks=%d\n",
           TRANSLATION_BATCH * TRANSLATION_PROBES * GEOMETRY_DIM);
}

static MeshApiStatus translation_run_trial(const MeshConfig *limits, size_t fault, bool narrow,
                                           size_t *allocations, bool *ran)
{
    GeometryAllocator allocator = {0};
    MeshConfig config = *limits;
    config.allocator = (MeshAllocator){&allocator, geometry_alloc, geometry_realloc, geometry_free};
    MeshContext *ctx = NULL;
    *allocations = 0;
    *ran = false;
    MeshApiStatus status = mesh_context_create(&config, &ctx);
    if (status != MESH_OK) return status;
    const TranslationFixture fixture = translation_fixture(0);
    MeshValue *outer = NULL, *inner = NULL, *point = NULL;
    status = translation_map(ctx, fixture.map[0], &outer);
    if (status == MESH_OK) status = translation_map(ctx, fixture.map[1], &inner);
    if (status == MESH_OK) status = translation_point(ctx, fixture.point[7], NULL, &point);
    const MeshValue *inputs[] = {outer, inner, point};
    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_ENCLOSED;
    policy.use_abs_tolerance = narrow;
    MeshPlan *plan = NULL;
    if (status == MESH_OK) status = translation_plan(ctx, inputs, &policy, &plan);
    if (status == MESH_OK) {
        *ran = true;
        MeshValue *outputs[] = {outer, point};
        const size_t start = allocator.calls, live = allocator.live;
        const MeshAccounting before = mesh_context_usage(ctx);
        allocator.fail_at = fault ? start + fault : 0;
        status = mesh_plan_run(ctx, plan, inputs, 3, outputs, 2);
        *allocations = allocator.calls - start;
        allocator.fail_at = 0;
        if (status == MESH_OK) {
            assert(!fault && !narrow && outputs[0] != outer && outputs[1] != point);
            mesh_value_release(outputs[1]);
            mesh_value_release(outputs[0]);
        } else {
            assert(status == (fault ? MESH_NOMEM : narrow ? MESH_GUARANTEE : MESH_BUDGET));
            assert(outputs[0] == outer && outputs[1] == point && allocator.live == live);
            const MeshAccounting after = mesh_context_usage(ctx);
            assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes &&
                   after.charged_work >= before.charged_work);
            if (fault) {
                assert(*allocations >= fault);
                assert(mesh_plan_run(ctx, plan, inputs, 3, outputs, 2) == MESH_OK);
                mesh_value_release(outputs[1]);
                mesh_value_release(outputs[0]);
            }
        }
    }
    mesh_plan_release(plan);
    mesh_value_release(point);
    mesh_value_release(inner);
    mesh_value_release(outer);
    assert(mesh_context_destroy(ctx) == MESH_OK && allocator.live == 0);
    return status;
}

static void check_translation_limits(void)
{
    const MeshConfig defaults = mesh_config_default();
    size_t allocations;
    bool ran;
    assert(translation_run_trial(&defaults, 0, false, &allocations, &ran) == MESH_OK && ran && allocations);
    const size_t faults = allocations;
    for (size_t i = 1; i <= faults; ++i)
        assert(translation_run_trial(&defaults, i, false, &allocations, &ran) == MESH_NOMEM && ran);
    assert(translation_run_trial(&defaults, 0, true, &allocations, &ran) == MESH_GUARANTEE && ran);
    for (size_t memory = 0; memory < 2; ++memory) {
        MeshConfig config = defaults;
        size_t *cap = memory ? &config.budget.live_bytes : &config.budget.work_units;
        size_t low = 0, high = *cap;
        while (high - low > 1) {
            *cap = low + (high - low) / 2;
            const MeshApiStatus status = translation_run_trial(&config, 0, false, &allocations, &ran);
            assert(status == MESH_OK || status == MESH_BUDGET);
            if (status == MESH_OK) high = *cap;
            else low = *cap;
        }
        *cap = low;
        assert(translation_run_trial(&config, 0, false, &allocations, &ran) == MESH_BUDGET);
        *cap = high;
        assert(translation_run_trial(&config, 0, false, &allocations, &ran) == MESH_OK && ran);
    }
    printf("Interval affine composition passed %zu allocation failures and two adjacent graph caps.\n", faults);
}

enum { GEOMETRIC_FIELD_COMPONENTS = 8, GEOMETRIC_FIELD_AXES = 4 };
static const uint64_t geometric_field_ids[] = {5, 71, 103, UINT64_MAX};
static const uint64_t geometric_field_shape[] = {2, 3, 2, 2};

static MeshValue *geometric_field_component(MeshContext *ctx, bool tensor, const uint64_t *ids, int index)
{
    const int64_t factors[] = {index + 1, -(index + 2), 1, 0, -2, -1, 2, 3, -3};
    MeshValue *value = NULL;
    if (tensor) {
        const uint64_t ranks[] = {1, 1, 1, 1, 1};
        const MeshTtI64Input input = {ids, geometric_field_shape, ranks, GEOMETRIC_FIELD_AXES, factors, 9};
        assert(mesh_value_import(ctx, "function.tt@1", &input, sizeof input, &value) == MESH_OK);
    } else {
        const MeshCpI64Input input = {ids, geometric_field_shape, GEOMETRIC_FIELD_AXES, 1, factors, 9};
        assert(mesh_value_import(ctx, "function.cp@1", &input, sizeof input, &value) == MESH_OK);
    }
    return value;
}

static void check_geometric_field_alias(MeshContext *ctx, bool tensor, MeshValue *value, int index)
{
    const char *pin = tensor ? "S18" : "S15";
    const int64_t middle[] = {1, 0, -2};
    for (size_t i = 0; i < GEOMETRIC_FIELD_AXES; ++i) {
        MeshAxisGroup axis;
        assert(mesh_value_axis_group(value, "domain", i, &axis) == MESH_OK);
        assert(axis.id_base == geometric_field_ids[i] && axis.arity == geometric_field_shape[i]);
    }
    for (uint64_t x = 0; x < 2; ++x)
        for (uint64_t y = 0; y < 3; ++y)
            for (uint64_t z = 0; z < 2; ++z)
                for (uint64_t t = 0; t < 2; ++t) {
                    const uint64_t point[] = {x, y, z, t};
                    const int64_t expected = (x ? -(index + 2) : index + 1) * middle[y] *
                                             (z ? 2 : -1) * (t ? -3 : 3);
                    assert(field_evaluate(ctx, value, pin, point, GEOMETRIC_FIELD_AXES) == expected);
                }
}

static size_t check_multi_component_b10(bool tensor)
{
    const char *format = "field.cp_or_tt@1/vector-input";
    const char *pin = tensor ? "S49.field.to_tt.v1" : "S49.field.to_cp.v1";
    const uint64_t selected[] = {51, UINT64_MAX, 0, 131, 37, 2, 109, 17};
    GeometryAllocator allocator = {0};
    MeshConfig config = mesh_config_default();
    config.allocator = (MeshAllocator){&allocator, geometry_alloc, geometry_realloc, geometry_free};
    MeshContext *ctx = NULL, *foreign = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_context_create(NULL, &foreign) == MESH_OK);
    MeshValue *source[GEOMETRIC_FIELD_COMPONENTS], *field = NULL, *replacement = NULL;
    uint64_t labels[GEOMETRIC_FIELD_COMPONENTS];
    const MeshValue *components[GEOMETRIC_FIELD_COMPONENTS];
    for (size_t i = 0; i < GEOMETRIC_FIELD_COMPONENTS; ++i) {
        source[i] = geometric_field_component(ctx, tensor, geometric_field_ids, (int)i);
        labels[i] = selected[i];
        components[i] = source[i];
    }
    const size_t last = GEOMETRIC_FIELD_COMPONENTS - 1;
    components[last] = source[0];
    const MeshStructuredVectorFieldInput input = {GEOMETRIC_FIELD_COMPONENTS, labels, components};
    assert(mesh_value_import(ctx, format, &input, sizeof input, &field) == MESH_OK);
    const size_t faults = geometry_import_faults(ctx, &allocator, format, &input, sizeof input, field);
    const uint64_t swapped[] = {5, 71, UINT64_MAX, 103};
    MeshValue *invalid[] = {geometric_field_component(ctx, tensor, swapped, 7),
                            geometric_field_component(foreign, tensor, geometric_field_ids, 7)};
    for (size_t i = 0; i < 2; ++i) {
        components[last] = invalid[i];
        MeshValue *marker = field;
        const MeshAccounting before = mesh_context_usage(ctx);
        assert(mesh_value_import(ctx, format, &input, sizeof input, &marker) == MESH_INVALID && marker == field);
        const MeshAccounting after = mesh_context_usage(ctx);
        assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
    }
    mesh_value_release(invalid[1]);
    mesh_value_release(invalid[0]);
    assert(mesh_context_destroy(foreign) == MESH_OK);
    for (size_t i = 0; i < GEOMETRIC_FIELD_COMPONENTS; ++i) {
        labels[i] = selected[last - i];
        components[i] = source[last - i];
    }
    assert(mesh_value_import(ctx, format, &input, sizeof input, &replacement) == MESH_OK);
    memset(labels, 0, sizeof labels);
    memset(components, 0, sizeof components);
    for (size_t i = 0; i < GEOMETRIC_FIELD_COMPONENTS; ++i) mesh_value_release(source[i]);

    const MeshValue *initial[] = {field}, *reordered[] = {replacement};
    MeshAttr label = {.key = "component", .kind = MESH_ATTR_U64};
    const MeshRequest unwrap = {"convert.function", &label, 1};
    for (size_t i = 0; i < GEOMETRIC_FIELD_COMPONENTS; ++i) {
        label.as.u64 = selected[i];
        for (size_t mode = 0; mode < 2; ++mode) {
            MeshValue *value = NULL;
            assert(geometry_call(ctx, mode ? pin : NULL, &unwrap, initial, 1, NULL, &value) == MESH_OK);
            assert(value == source[i == last ? 0 : i]);
            mesh_value_release(value);
        }
    }
    printf("registration_oracle %s inputs=3 domain=3 case=signed-labelled-component-selection checks=%d\n",
           pin, GEOMETRIC_FIELD_COMPONENTS);
    MeshGraph *graph = NULL;
    MeshPlan *plan = NULL;
    MeshNodeId slot, outputs[2];
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    assert(mesh_graph_input(graph, 0, &slot) == MESH_OK);
    label.as.u64 = selected[0];
    assert(mesh_graph_add(graph, &unwrap, &slot, 1, &outputs[0]) == MESH_OK);
    label.as.u64 = selected[last];
    assert(mesh_graph_add(graph, &unwrap, &slot, 1, &outputs[1]) == MESH_OK);
    label.as.u64 = UINT64_MAX;
    assert(mesh_graph_set_outputs(graph, outputs, 2) == MESH_OK);
    assert(mesh_plan_compile(ctx, graph, initial, 1, NULL, &plan) == MESH_OK);
    mesh_graph_release(graph);
    MeshValue *original[2] = {NULL, NULL}, *replayed[2] = {NULL, NULL};
    assert(mesh_plan_run(ctx, plan, initial, 1, original, 2) == MESH_OK);
    assert(original[0] == source[0] && original[1] == source[0]);
    assert(mesh_plan_run(ctx, plan, reordered, 1, replayed, 2) == MESH_OK);
    assert(replayed[0] == source[0] && replayed[1] == source[last]);
    mesh_value_release(replacement);
    mesh_value_release(field);
    mesh_plan_release(plan);
    mesh_value_release(original[0]);
    check_geometric_field_alias(ctx, tensor, original[1], 0);
    mesh_value_release(original[1]);
    check_geometric_field_alias(ctx, tensor, replayed[0], 0);
    check_geometric_field_alias(ctx, tensor, replayed[1], (int)last);
    mesh_value_release(replayed[0]);
    mesh_value_release(replayed[1]);
    assert(mesh_context_destroy(ctx) == MESH_OK && allocator.live == 0);
    return faults;
}

int main(void)
{
    uint32_t one = 1, two = 2, three = 3;
    MeshNumberInput z = {0}, p1 = {.numerator = {1, 1, &one}}, p2 = {.numerator = {1, 1, &two}},
                    p3 = {.numerator = {1, 1, &three}}, n1 = {.numerator = {-1, 1, &one}};
    MeshAffine3Input a = {
        .domain = MESH_DOMAIN_Q, .matrix = {p2, z, z, z, p2, z, z, z, p2}, .bias = {p1, z, n1}};
    MeshAffine3Input b = {
        .domain = MESH_DOMAIN_Q, .matrix = {p1, z, z, z, p1, z, z, z, p1}, .bias = {p1, p1, p1}};
    MeshNumberInput point[] = {p1, p2, p3};
    MeshNumericVectorInput p = {MESH_DOMAIN_Q, 3, NULL, point};
    MeshContext *c = NULL;
    MeshValue *av = NULL, *bv = NULL, *pv = NULL;
    MeshConfig config = mesh_config_default();
    config.budget.work_units = 1000000000;
    assert(mesh_context_create(&config, &c) == MESH_OK);
    assert(mesh_value_import(c, "geometry.affine3@1", &a, sizeof a, &av) == MESH_OK);
    assert(mesh_value_import(c, "geometry.affine3@1", &b, sizeof b, &bv) == MESH_OK);
    assert(mesh_value_import(c, "vector.number@1", &p, sizeof p, &pv) == MESH_OK);
    MeshValue *v = call(c, "map.evaluate", av, pv);
    assert(entry(c, v, 0) == 3 && entry(c, v, 1) == 4 && entry(c, v, 2) == 5);
    MeshValue *ab = call(c, "map.compose", av, bv), *w = call(c, "map.evaluate", ab, pv);
    assert(entry(c, w, 0) == 5 && entry(c, w, 1) == 6 && entry(c, w, 2) == 7);
    MeshNumberInput low[] = {z, z, z}, high[] = {p1, p1, p1};
    MeshBoxInput bi = {MESH_DOMAIN_Q, 3, low, high};
    MeshValue *box = NULL;
    assert(mesh_value_import(c, "bounds.box@1", &bi, sizeof bi, &box) == MESH_OK);
    MeshValue *hull = call(c, "geometry.aabb_transform", av, box);
    assert(endpoint(c, hull, 0, false) == 1 && endpoint(c, hull, 0, true) == 3);
    assert(endpoint(c, hull, 1, false) == 0 && endpoint(c, hull, 1, true) == 2);
    assert(endpoint(c, hull, 2, false) == -1 && endpoint(c, hull, 2, true) == 1);
    MeshAffine3InstanceGroup group_specs[] = {{av, box, 100}, {bv, box, 1}};
    MeshAffine3InstancesInput is = {2, group_specs};
    MeshValue *instances = NULL, *union_box = NULL;
    assert(mesh_value_import(c, "geometry.affine3_instances@1", &is, sizeof is, &instances) == MESH_OK);
    MeshRequest ir = {"geometry.instance_bounds", NULL, 0};
    const MeshValue *iaa[] = {instances};
    assert(mesh_call(c, &ir, iaa, 1, NULL, &union_box) == MESH_OK);
    assert(endpoint(c, union_box, 0, false) == 1 && endpoint(c, union_box, 0, true) == 3);
    assert(endpoint(c, union_box, 1, false) == 0 && endpoint(c, union_box, 1, true) == 2);
    assert(endpoint(c, union_box, 2, false) == -1 && endpoint(c, union_box, 2, true) == 2);
    mesh_value_release(union_box);
    mesh_value_release(instances);
    mesh_value_release(hull);
    mesh_value_release(box);
    mesh_value_release(w);
    mesh_value_release(ab);
    mesh_value_release(v);
    MeshAffine3Input ai = {.domain = MESH_DOMAIN_INTERVAL};
    for (size_t i = 0; i < 3; ++i)
        ai.matrix[3 * i + i].interval = (MeshInterval){2, 2};
    ai.bias[0].interval = (MeshInterval){1, 1};
    ai.bias[2].interval = (MeshInterval){-1, -1};
    MeshNumberInput il[3] = {0}, iu[3] = {0};
    for (size_t i = 0; i < 3; ++i)
        iu[i].interval = (MeshInterval){1, 1};
    MeshBoxInput ib = {MESH_DOMAIN_INTERVAL, 3, il, iu};
    MeshValue *ia = NULL, *ibv = NULL, *ih = NULL, *ie = NULL;
    assert(mesh_value_import(c, "geometry.affine3@1", &ai, sizeof ai, &ia) == MESH_OK);
    assert(mesh_value_import(c, "bounds.box@1", &ib, sizeof ib, &ibv) == MESH_OK);
    MeshPolicy pol = mesh_policy_default();
    pol.precision = MESH_PRECISION_ENCLOSED;
    MeshRequest ar = {"geometry.aabb_transform", NULL, 0};
    const MeshValue *aa[] = {ia, ibv};
    assert(mesh_call(c, &ar, aa, 2, &pol, &ih) == MESH_OK);
    MeshAttr at[] = {{.key = "axis", .kind = MESH_ATTR_U64, .as.u64 = 0},
                     {.key = "upper", .kind = MESH_ATTR_BOOL, .as.boolean = true}};
    MeshRequest er = {"bounds.endpoint", at, 2};
    const MeshValue *ea[] = {ih};
    MeshInterval iv;
    assert(mesh_call(c, &er, ea, 1, &pol, &ie) == MESH_OK);
    assert(mesh_value_get_interval(c, ie, &iv) == MESH_OK && iv.upper >= 3);
    mesh_value_release(ie);
    mesh_value_release(ih);
    mesh_value_release(ibv);
    mesh_value_release(ia);
    mesh_value_release(pv);
    mesh_value_release(bv);
    mesh_value_release(av);
    assert(mesh_context_destroy(c) == MESH_OK);
    piecewise_tests();
    check_piecewise_lookup_scale();
    check_piecewise_domains(MESH_DOMAIN_Q);
    check_piecewise_domains(MESH_DOMAIN_INTERVAL);
    check_repeated_piecewise_partial(MESH_DOMAIN_Q, true);
    check_repeated_piecewise_partial(MESH_DOMAIN_Q, false);
    check_repeated_piecewise_partial(MESH_DOMAIN_INTERVAL, true);
    check_repeated_piecewise_partial(MESH_DOMAIN_INTERVAL, false);
    check_piecewise_partial_plan();
    check_uncertain_piecewise_join();
    check_repeated_piecewise_limits();
    check_piecewise_import_semantics();
    projection_tests();
    check_field_bridge(false);
    check_field_bridge(true);
    const size_t cp_field_faults = check_multi_component_b10(false);
    const size_t tt_field_faults = check_multi_component_b10(true);
    printf("Four-axis multi-component B10 checks passed %zu allocation failures.\n", cp_field_faults + tt_field_faults);
    instance_repeat_test();
    check_repeated_affine();
    check_geometry_group_cap();
    check_geometry_oracles(MESH_DOMAIN_Q, true);
    check_geometry_oracles(MESH_DOMAIN_Q, false);
    check_geometry_oracles(MESH_DOMAIN_INTERVAL, true);
    check_geometry_oracles(MESH_DOMAIN_INTERVAL, false);
    check_geometry_guards();
    check_geometry_budgets(MESH_DOMAIN_Q);
    check_geometry_budgets(MESH_DOMAIN_INTERVAL);
    check_geometry_plan_bound(MESH_DOMAIN_Q);
    check_geometry_plan_bound(MESH_DOMAIN_INTERVAL);
    check_translation_batch();
    check_translation_limits();
    const size_t q_faults = check_geometry_faults(MESH_DOMAIN_Q),
                 interval_faults = check_geometry_faults(MESH_DOMAIN_INTERVAL);
    printf("Geometry passed %zu Q and %zu interval allocation failures.\n", q_faults, interval_faults);
    puts("g4 field tests passed");
    return 0;
}
