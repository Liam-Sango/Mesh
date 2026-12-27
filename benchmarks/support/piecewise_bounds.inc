#ifndef MESH_COMPARATIVE_PIECEWISE_BOUNDS_INCLUDED
#define MESH_COMPARATIVE_PIECEWISE_BOUNDS_INCLUDED

#include <mesh/formats/structured_fields.h>
#include <float.h>
#include <math.h>

enum { PB_CASE_BYTES = 8 * 1024 * 1024, PB_CELL_LIMIT = 1024, PB_CORNER_BITS = 12 };

typedef struct {
    MeshRequest request, followup;
    const char *pin, *followup_pin;
    size_t inputs, leading_inputs;
} PbOperation;

typedef struct {
    MeshGraph *graph;
    MeshPlan *plan;
    double elapsed;
    size_t work, stored;
} PbPlan;

typedef struct {
    double calls[3][REPS], decode[3][REPS];
    size_t work[3], emitted[3];
} PbTimings;

static MeshNumberInput pb_number(MeshDomain domain, int64_t units, const uint32_t *divisor, uint32_t limbs[2])
{
    if (domain == MESH_DOMAIN_INTERVAL) {
        const double value = (double)units / *divisor;
        return (MeshNumberInput){.interval = {value, value}};
    }
    const uint64_t magnitude = units < 0 ? UINT64_C(0) - (uint64_t)units : (uint64_t)units;
    limbs[0] = (uint32_t)magnitude;
    limbs[1] = (uint32_t)(magnitude >> 32);
    return (MeshNumberInput){
        .numerator = {(units > 0) - (units < 0), limbs[1] ? 2u : magnitude ? 1u : 0u, magnitude ? limbs : NULL},
        .denominator = {magnitude ? 1 : 0, magnitude ? 1u : 0u, magnitude ? divisor : NULL},
    };
}

static MeshPolicy pb_policy(MeshDomain domain)
{
    MeshPolicy policy = mesh_policy_default();
    if (domain == MESH_DOMAIN_INTERVAL)
        policy.precision = MESH_PRECISION_ENCLOSED;
    return policy;
}

static MeshConfig pb_config(size_t source_bytes, size_t typed_bytes)
{
    if (source_bytes + typed_bytes >= PB_CASE_BYTES)
        exit(2);
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX / 4;
    config.budget.live_bytes = PB_CASE_BYTES - source_bytes - typed_bytes;
    return config;
}

static PbPlan pb_compile(MeshContext *ctx, const PbOperation *operation, const MeshValue *const *args,
                         const MeshPolicy *policy)
{
    PbPlan compiled = {0};
    size_t before = mesh_context_usage(ctx).charged_work;
    double t0 = now();
    MeshNodeId input[3], output;
    CHECK(mesh_graph_create(ctx, &compiled.graph));
    for (size_t i = 0; i < operation->inputs; ++i)
        CHECK(mesh_graph_input(compiled.graph, i, &input[i]));
    CHECK(mesh_graph_add(compiled.graph, &operation->request, input, operation->leading_inputs, &output));
    if (operation->followup_pin) {
        const MeshNodeId next[] = {output, input[1]};
        CHECK(mesh_graph_add(compiled.graph, &operation->followup, next, 2, &output));
    }
    CHECK(mesh_graph_set_outputs(compiled.graph, &output, 1));
    CHECK(mesh_plan_compile(ctx, compiled.graph, args, operation->inputs, policy, &compiled.plan));
    compiled.elapsed = now() - t0;
    compiled.work = mesh_context_usage(ctx).charged_work - before;
    for (size_t i = 0; i < operation->inputs; ++i) {
        MeshValueInfo info;
        CHECK(mesh_value_describe(args[i], &info));
        compiled.stored += info.stored_bytes;
    }
    MeshBlob explanation = {0};
    CHECK(mesh_plan_explain(ctx, compiled.plan, &explanation));
    printf("route=%s\n", (const char *)explanation.data);
    mesh_blob_release(ctx, &explanation);
    return compiled;
}

static MeshValue *pb_run(MeshContext *ctx, const PbOperation *operation, const MeshValue *const *args,
                         const MeshPolicy *policy, const PbPlan *compiled, size_t method)
{
    MeshValue *out = NULL;
    if (method == 2) {
        CHECK(mesh_plan_run(ctx, compiled->plan, args, operation->inputs, &out, 1));
        return out;
    }
    if (method == 0)
        CHECK(mesh_call_specialist(ctx, operation->pin, &operation->request, args, operation->leading_inputs, policy, &out));
    else
        CHECK(mesh_call(ctx, &operation->request, args, operation->leading_inputs, policy, &out));
    if (operation->followup_pin) {
        MeshValue *initial = out;
        const MeshValue *next[] = {initial, args[1]};
        if (method == 0)
            CHECK(mesh_call_specialist(ctx, operation->followup_pin, &operation->followup, next, 2, policy, &out));
        else
            CHECK(mesh_call(ctx, &operation->followup, next, 2, policy, &out));
        mesh_value_release(initial);
    }
    return out;
}

static void pb_report_calls(PbTimings *timed)
{
    const char *methods[] = {"direct", "routed", "reuse"};
    const char *decodes[] = {"direct_decode", "routed_decode", "reuse_decode"};
    for (size_t method = 0; method < 3; ++method) {
        if (timed->emitted[method] != timed->emitted[2])
            exit(2);
        report(methods[method], timed->calls[method]);
        report(decodes[method], timed->decode[method]);
    }
    puts("");
}

/* side is zero for a value enclosure and ±1 for a chosen hull endpoint. */
static double pb_decode_number(MeshContext *ctx, MeshDomain domain, const MeshValue *value, int64_t exact,
                               uint64_t denominator, int side, double tolerance, double *max_error)
{
    if (domain == MESH_DOMAIN_Q) {
        char canonical[CANONICAL_BYTES];
        fraction_text(canonical, exact, denominator);
        MeshBlob text = {0};
        const double t0 = now();
        CHECK(mesh_value_export(ctx, value, "text/canonical", NULL, 0, &text));
        const double elapsed = now() - t0;
        if (text.size != strlen(canonical) || memcmp(text.data, canonical, text.size)) {
            fprintf(stderr, "exact result %s disagrees with %s\n", (const char *)text.data, canonical);
            exit(2);
        }
        mesh_blob_release(ctx, &text);
        return elapsed;
    }
    MeshInterval bounds;
    const double t0 = now();
    CHECK(mesh_value_get_interval(ctx, value, &bounds));
    const double elapsed = now() - t0;
    const long double expected = (long double)exact / denominator;
    const long double lower = expected - bounds.lower, upper = bounds.upper - expected;
    if (!isfinite(bounds.lower) || !isfinite(bounds.upper) || bounds.lower > bounds.upper ||
        (side && bounds.lower != bounds.upper) || (side <= 0 && lower < 0) || (side >= 0 && upper < 0) ||
        (side <= 0 && lower > tolerance) || (side >= 0 && upper > tolerance)) {
        fprintf(stderr, "enclosure [%g,%g] misses %.21Lg or exceeds tolerance %g on side %d\n",
                bounds.lower, bounds.upper, expected, tolerance, side);
        exit(2);
    }
    const double excess = (double)(side < 0 ? lower : side > 0 ? upper : lower > upper ? lower : upper);
    if (excess > *max_error)
        *max_error = excess;
    return elapsed;
}

typedef struct { char text[CANONICAL_BYTES]; MeshInterval enclosure; } PbEncoding;

static PbEncoding pb_reference_number(MeshDomain domain, int64_t exact, uint64_t divisor, int side)
{
    PbEncoding output = {0};
    if (domain == MESH_DOMAIN_Q) {
        fraction_text(output.text, exact, divisor);
    } else {
        const double value = (double)((long double)exact / divisor);
        const double lo = nextafter(value, -INFINITY), hi = nextafter(value, INFINITY);
        output.enclosure = (MeshInterval){side > 0 ? hi : lo, side < 0 ? lo : hi};
    }
    return output;
}

static bool pb_same_reference(MeshDomain domain, const PbEncoding *left, const PbEncoding *right)
{
    return domain == MESH_DOMAIN_Q ? !strcmp(left->text, right->text) :
           left->enclosure.lower == right->enclosure.lower && left->enclosure.upper == right->enclosure.upper;
}

typedef enum { PB_EVALUATE, PB_INTEGRATE, PB_DERIVATIVE } PbPieceAction;

typedef struct {
    size_t cells;
    unsigned degree;
    uint32_t scale;
    const int64_t *knots, *coefficients;
    int64_t point, lower, upper;
    PbPieceAction action;
} PbPieceFixture;

enum { PB_COEFFICIENT_DENOMINATOR = 4, PB_INTEGRAL_LCM = 60 };

static int64_t pb_power(int64_t value, unsigned exponent)
{
    int64_t result = 1;
    for (unsigned i = 0; i < exponent; ++i)
        result *= value;
    return result;
}

static size_t pb_find_cell(const PbPieceFixture *f, int64_t point)
{
    size_t lo = 0, hi = f->cells - 1;
    while (lo < hi) {
        const size_t mid = lo + (hi - lo + 1) / 2;
        if (point < f->knots[mid])
            hi = mid - 1;
        else
            lo = mid;
    }
    return lo;
}

static unsigned pb_piece_degree(const PbPieceFixture *f)
{
    return f->degree + (f->action == PB_INTEGRATE) - (f->action == PB_DERIVATIVE);
}

static int64_t pb_piece_weight(const PbPieceFixture *f, size_t cell, unsigned degree)
{
    const int64_t *row = f->coefficients + cell * (f->degree + 1);
    if (f->action == PB_INTEGRATE)
        return degree ? row[degree - 1] * (PB_INTEGRAL_LCM / degree) : 0;
    if (f->action == PB_DERIVATIVE)
        return row[degree + 1] * (degree + 1);
    return row[degree];
}

static int64_t pb_piece_horner(const PbPieceFixture *f, size_t cell, int64_t point)
{
    unsigned power = pb_piece_degree(f);
    int64_t result = pb_piece_weight(f, cell, power), scale = 1;
    while (power) {
        scale *= f->scale;
        result = result * point + pb_piece_weight(f, cell, --power) * scale;
    }
    return result;
}

static int64_t pb_piece_conventional(const PbPieceFixture *f)
{
    if (f->action != PB_INTEGRATE)
        return pb_piece_horner(f, pb_find_cell(f, f->point), f->point);
    int64_t total = 0;
    for (size_t i = pb_find_cell(f, f->lower); i < f->cells && f->knots[i] < f->upper; ++i) {
        const int64_t lo = f->lower > f->knots[i] ? f->lower : f->knots[i];
        const int64_t hi = f->upper < f->knots[i + 1] ? f->upper : f->knots[i + 1];
        total += pb_piece_horner(f, i, hi) - pb_piece_horner(f, i, lo);
    }
    return total;
}

static int64_t pb_piece_explicit(const PbPieceFixture *f)
{
    const unsigned degree = pb_piece_degree(f);
    int64_t total = 0;
    for (size_t i = 0; i < f->cells; ++i) {
        if (f->action != PB_INTEGRATE) {
            if (f->point >= f->knots[i] && (f->point < f->knots[i + 1] || i + 1 == f->cells)) {
                for (unsigned j = 0; j <= degree; ++j)
                    total += pb_piece_weight(f, i, j) * pb_power(f->point, j) * pb_power(f->scale, degree - j);
                break;
            }
        } else {
            const int64_t lo = f->lower > f->knots[i] ? f->lower : f->knots[i];
            const int64_t hi = f->upper < f->knots[i + 1] ? f->upper : f->knots[i + 1];
            if (lo < hi)
                for (unsigned j = 1; j <= degree; ++j)
                    total += pb_piece_weight(f, i, j) * (pb_power(hi, j) - pb_power(lo, j)) *
                             pb_power(f->scale, degree - j);
        }
    }
    return total;
}

static void pb_piece_case(MeshDomain domain, size_t count, unsigned degree, unsigned width, size_t span,
                          PbPieceAction action, uint32_t seed)
{
    const bool interval = domain == MESH_DOMAIN_INTERVAL;
    const uint32_t scale = (uint32_t)(4 * count), coefficient_denominator = PB_COEFFICIENT_DENOMINATOR;
    const size_t nterms = count * (degree + 1);
    const size_t source_bytes = (count + 1 + nterms) * sizeof(int64_t);
    double t0 = now();
    int64_t *knots = malloc((count + 1) * sizeof *knots), *coefficients = malloc(nterms * sizeof *coefficients);
    if (!knots || !coefficients)
        exit(1);
    uint32_t random = seed;
    for (size_t i = 0; i <= count; ++i)
        knots[i] = (int64_t)(4 * i + (i && i != count ? (matrix_word(&random) >> 21 & 1u) * 2u : 0));
    const int64_t high = INT64_C(1) << (width - 1);
    for (size_t i = 0; i < nterms; ++i) {
        const uint32_t word = matrix_word(&random);
        const int64_t magnitude = high | ((word >> 5) & (high - 1));
        coefficients[i] = word & UINT32_C(0x80000000) ? -magnitude : magnitude;
    }
    const size_t located = count / 2 + (matrix_word(&random) >> 8) % (count / 2);
    const int64_t point = seed == 3 && action == PB_EVALUATE ? knots[count] : (knots[located] + knots[located + 1]) / 2;
    const PbPieceFixture fixture = {count, degree, scale, knots, coefficients, point, knots[count - span] + 1,
                                   knots[count], action};
    const double construction = now() - t0;
    t0 = now();
    MeshUnivariateInput *polynomials = malloc(count * sizeof *polynomials);
    MeshPolynomialTermInput *terms = malloc(nterms * sizeof *terms);
    MeshNumberInput *breakpoints = malloc((count + 1) * sizeof *breakpoints);
    uint32_t (*limbs)[2] = malloc((count + 1 + nterms) * sizeof *limbs);
    if (!polynomials || !terms || !breakpoints || !limbs)
        exit(1);
    for (size_t i = 0; i <= count; ++i)
        breakpoints[i] = pb_number(domain, knots[i], &scale, limbs[i]);
    for (size_t i = 0; i < count; ++i) {
        polynomials[i] = (MeshUnivariateInput){domain, degree + 1, terms + i * (degree + 1)};
        for (unsigned j = 0; j <= degree; ++j) {
            const size_t idx = i * (degree + 1) + j;
            terms[idx] = (MeshPolynomialTermInput){j, pb_number(domain, coefficients[idx], &coefficient_denominator,
                                                              limbs[count + 1 + idx])};
        }
    }
    const MeshPiecewisePolynomialInput model = {domain, count, breakpoints, polynomials};
    const MeshPolicy policy = pb_policy(domain);
    const size_t typed_bytes = count * sizeof *polynomials + nterms * sizeof *terms + (count + 1) * sizeof *breakpoints +
                               (count + 1 + nterms) * sizeof *limbs + 2 * sizeof(MeshNumberInput);
    const double encoding = now() - t0;
    MeshConfig config = pb_config(source_bytes, typed_bytes);
    if (interval)
        config.budget.max_coefficient_bits = 64;
    MeshContext *ctx = NULL;
    MeshValue *inputs[3] = {0};
    CHECK(mesh_context_create(&config, &ctx));
    t0 = now();
    CHECK(mesh_value_import(ctx, "field.piecewise_polynomial@1", &model, sizeof model, &inputs[0]));
    const size_t query_count = action == PB_INTEGRATE ? 2 : 1;
    const int64_t query[] = {action == PB_INTEGRATE ? fixture.lower : point, fixture.upper};
    for (size_t i = 0; i < query_count; ++i) {
        uint32_t storage[2];
        const MeshNumberInput value = pb_number(domain, query[i], &scale, storage);
        if (interval)
            CHECK(mesh_value_import(ctx, "scalar.interval@1", &value.interval, sizeof value.interval, &inputs[1 + i]));
        else
            CHECK(mesh_value_import(ctx, "scalar.rational@1", &value, sizeof value, &inputs[1 + i]));
    }
    const double imported = now() - t0;
    const size_t import_work = mesh_context_usage(ctx).charged_work;
    const char *evaluate = interval ? "S42.piecewise.evaluate.interval.v1" : "S42.piecewise.evaluate.q.v1";
    const char *integral = interval ? "S42.piecewise.integral.interval.v1" : "S42.piecewise.integral.q.v1";
    const PbOperation operation = {
        .request = {action == PB_INTEGRATE ? "calculus.definite_integral" :
                    action == PB_DERIVATIVE ? "calculus.partial" : "function.evaluate", NULL, 0},
        .followup = {"function.evaluate", NULL, 0},
        .pin = action == PB_INTEGRATE ? integral : action == PB_DERIVATIVE ? "S42.piecewise.partial.v1" : evaluate,
        .followup_pin = action == PB_DERIVATIVE ? evaluate : NULL,
        .inputs = query_count + 1,
        .leading_inputs = action == PB_DERIVATIVE ? 1 : query_count + 1,
    };
    const MeshValue *args[] = {inputs[0], inputs[1], inputs[2]};
    const PbPlan compiled = pb_compile(ctx, &operation, args, &policy);
    const int64_t expected = pb_piece_conventional(&fixture);
    const uint64_t divisor = (uint64_t)pb_power(scale, pb_piece_degree(&fixture)) * coefficient_denominator *
                             (action == PB_INTEGRATE ? PB_INTEGRAL_LCM : 1);
    const double tolerance = 8 * DBL_EPSILON * (double)(count + 1) * (double)(degree + 1) * (double)(high + 1);
    const bool explicit_enabled = count <= PB_CELL_LIMIT;
    double conventional[REPS], explicit_t[REPS], baseline_decode[REPS], explicit_decode[REPS], max_excess = 0;
    PbTimings timing = {0};
    for (size_t rep = 0; rep < REPS; ++rep) {
        t0 = now();
        const int64_t got = pb_piece_conventional(&fixture);
        conventional[rep] = now() - t0;
        sink = got;
        if (got != expected)
            exit(2);
        t0 = now();
        const PbEncoding reference = pb_reference_number(domain, got, divisor, 0);
        baseline_decode[rep] = now() - t0;
        if (explicit_enabled) {
            t0 = now();
            const int64_t brute = pb_piece_explicit(&fixture);
            explicit_t[rep] = now() - t0;
            sink = brute;
            if (brute != expected)
                exit(2);
            t0 = now();
            const PbEncoding decoded = pb_reference_number(domain, brute, divisor, 0);
            explicit_decode[rep] = now() - t0;
            if (!pb_same_reference(domain, &decoded, &reference))
                exit(2);
        }
        for (size_t method = 0; method < 3; ++method) {
            const MeshAccounting before = mesh_context_usage(ctx);
            t0 = now();
            MeshValue *value = pb_run(ctx, &operation, args, &policy, &compiled, method);
            timing.calls[method][rep] = now() - t0;
            timing.work[method] = mesh_context_usage(ctx).charged_work - before.charged_work;
            timing.decode[method][rep] = pb_decode_number(ctx, domain, value, expected, divisor, 0, tolerance, &max_excess);
            timing.emitted[method] = mesh_context_usage(ctx).emitted_bytes - before.emitted_bytes;
            mesh_value_release(value);
        }
    }
    const MeshAccounting peak = mesh_context_usage(ctx);
    if (peak.peak_bytes > config.budget.live_bytes)
        exit(2);
    char answer[CANONICAL_BYTES];
    fraction_text(answer, expected, divisor);
    printf("piecewise_field operation=%s domain=%s cells=%zu degree=%u terms=%u width=%u span=%zu seed=%u "
           "case_cap_bytes=%u input_bytes=%zu encoded_bytes=%zu stored_bytes=%zu peak_bytes=%zu baseline_payload_bytes=%zu "
           "output=%s output_bytes=%zu result=%s max_excess=%.9g construction_us=%.3f encode_us=%.3f import_us=%.3f "
           "plan_us=%.3f import_work=%zu plan_work=%zu direct_work=%zu routed_work=%zu reuse_work=%zu oracle=%s",
           action == PB_EVALUATE ? "evaluate" : action == PB_INTEGRATE ? "integral" : "partial_evaluate",
           interval ? "INTERVAL" : "Q", count, degree, degree + 1, width, action == PB_INTEGRATE ? span : 1, (unsigned)seed,
           (unsigned)PB_CASE_BYTES, source_bytes, typed_bytes, compiled.stored, peak.peak_bytes, source_bytes + CANONICAL_BYTES,
           interval ? "enclosure" : "canonical", timing.emitted[2], answer, max_excess, construction * 1e6, encoding * 1e6,
           imported * 1e6, compiled.elapsed * 1e6, import_work, compiled.work, timing.work[0], timing.work[1], timing.work[2],
           interval ? "enclosed" : "exact_match");
    report("structured", conventional);
    report("structured_decode", baseline_decode);
    if (explicit_enabled) {
        report("enumeration", explicit_t);
        report("enumeration_decode", explicit_decode);
    } else {
        printf(" enumeration=not_run_analytic_linear_scan_above_%u", (unsigned)PB_CELL_LIMIT);
    }
    pb_report_calls(&timing);
    mesh_plan_release(compiled.plan);
    mesh_graph_release(compiled.graph);
    for (size_t i = 0; i < query_count + 1; ++i)
        mesh_value_release(inputs[i]);
    CHECK(mesh_context_destroy(ctx));
    free(limbs);
    free(breakpoints);
    free(terms);
    free(polynomials);
    free(coefficients);
    free(knots);
}

typedef enum { PB_AFFINE, PB_DOT, PB_INTERSECT } PbBoxAction;

typedef struct {
    size_t axes, rows;
    const int64_t *lower, *upper, *other_lower, *other_upper, *matrix, *bias;
    uint32_t scale;
    PbBoxAction action;
} PbBoxFixture;

static bool pb_box_conventional(const PbBoxFixture *f, int64_t *range)
{
    int64_t *minimum = range, *maximum = range + f->rows;
    if (f->action == PB_INTERSECT) {
        for (size_t i = 0; i < f->axes; ++i) {
            minimum[i] = f->lower[i] > f->other_lower[i] ? f->lower[i] : f->other_lower[i];
            maximum[i] = f->upper[i] < f->other_upper[i] ? f->upper[i] : f->other_upper[i];
            if (minimum[i] > maximum[i])
                return false;
        }
    } else if (f->action == PB_DOT) {
        minimum[0] = maximum[0] = 0;
        for (size_t i = 0; i < f->axes; ++i) {
            const int64_t products[] = {f->lower[i] * f->other_lower[i], f->lower[i] * f->other_upper[i],
                                        f->upper[i] * f->other_lower[i], f->upper[i] * f->other_upper[i]};
            int64_t lo = products[0], hi = products[0];
            for (size_t j = 1; j < 4; ++j) {
                if (products[j] < lo) lo = products[j];
                if (products[j] > hi) hi = products[j];
            }
            minimum[0] += lo;
            maximum[0] += hi;
        }
    } else {
        for (size_t i = 0; i < f->rows; ++i) {
            int64_t lo = f->bias[i] * f->scale, hi = lo;
            for (size_t j = 0; j < f->axes; ++j) {
                const int64_t coefficient = f->matrix[i * f->axes + j];
                lo += coefficient * (coefficient < 0 ? f->upper[j] : f->lower[j]);
                hi += coefficient * (coefficient < 0 ? f->lower[j] : f->upper[j]);
            }
            minimum[i] = lo;
            maximum[i] = hi;
        }
    }
    return true;
}

static bool pb_box_explicit(const PbBoxFixture *f, int64_t *range)
{
    int64_t *minimum = range, *maximum = range + f->rows;
    if (f->action == PB_INTERSECT) {
        for (size_t j = 0; j < f->axes; ++j) {
            const int64_t endpoints[] = {f->lower[j], f->upper[j], f->other_lower[j], f->other_upper[j]};
            minimum[j] = INT64_MAX;
            maximum[j] = INT64_MIN;
            for (size_t k = 0; k < 4; ++k) {
                const int64_t x = endpoints[k];
                if (x >= endpoints[0] && x <= endpoints[1] && x >= endpoints[2] && x <= endpoints[3]) {
                    if (x < minimum[j]) minimum[j] = x;
                    if (x > maximum[j]) maximum[j] = x;
                }
            }
            if (minimum[j] > maximum[j])
                return false;
        }
        return true;
    }
    const size_t bits = f->action == PB_AFFINE ? f->axes : 2 * f->axes;
    if (bits > PB_CORNER_BITS)
        exit(2);
    for (size_t i = 0; i < f->rows; ++i) {
        minimum[i] = INT64_MAX;
        maximum[i] = INT64_MIN;
        for (uint64_t mask = 0; mask < (UINT64_C(1) << bits); ++mask) {
            int64_t value = f->action == PB_AFFINE ? f->bias[i] * f->scale : 0;
            for (size_t j = 0; j < f->axes; ++j) {
                const int64_t x = (mask >> j) & 1u ? f->upper[j] : f->lower[j];
                const int64_t y = f->action == PB_AFFINE ? f->matrix[i * f->axes + j] :
                                  (mask >> (f->axes + j)) & 1u ? f->other_upper[j] : f->other_lower[j];
                value += x * y;
            }
            if (value < minimum[i]) minimum[i] = value;
            if (value > maximum[i]) maximum[i] = value;
        }
    }
    return true;
}

static double pb_decode_box(MeshContext *ctx, const MeshPolicy *policy, MeshDomain domain, const MeshValue *box,
                            bool nonempty, const int64_t *expected, size_t rows, uint64_t divisor, double tolerance,
                            double *max_excess)
{
    const MeshRequest empty = {"bounds.is_empty", NULL, 0};
    const MeshValue *args[] = {box};
    MeshValue *flag = NULL;
    int64_t state;
    double t0 = now();
    CHECK(mesh_call_specialist(ctx, "S43.box.empty.v1", &empty, args, 1, policy, &flag));
    CHECK(mesh_value_get_i64(ctx, flag, &state));
    double elapsed = now() - t0;
    mesh_value_release(flag);
    if (state != !nonempty)
        exit(2);
    if (nonempty)
        for (size_t side = 0; side < 2; ++side)
            for (size_t axis = 0; axis < rows; ++axis) {
                const MeshAttr indices[] = {{"axis", MESH_ATTR_U64, {.u64 = axis}},
                                            {"upper", MESH_ATTR_BOOL, {.boolean = side != 0}}};
                const MeshRequest endpoint = {"bounds.endpoint", indices, 2};
                MeshValue *value = NULL;
                t0 = now();
                CHECK(mesh_call_specialist(ctx, "S43.box.endpoint.v1", &endpoint, args, 1, policy, &value));
                elapsed += now() - t0;
                elapsed += pb_decode_number(ctx, domain, value, expected[side * rows + axis], divisor,
                                            side ? 1 : -1, tolerance, max_excess);
                mesh_value_release(value);
            }
    return elapsed;
}

static void pb_box_reference(MeshDomain domain, const int64_t *data, size_t rows, uint64_t divisor, PbEncoding *encoded)
{
    for (size_t i = 0; i < 2 * rows; ++i)
        encoded[i] = pb_reference_number(domain, data[i], divisor, i < rows ? -1 : 1);
}

static void pb_box_case(MeshDomain domain, size_t n, size_t rows, size_t support, unsigned width,
                        PbBoxAction action, uint32_t seed)
{
    const bool affine = action == PB_AFFINE, dot = action == PB_DOT, interval = domain == MESH_DOMAIN_INTERVAL;
    const uint32_t scale = 4;
    const size_t count = 2 * n + (affine ? rows * (n + 1) : 2 * n);
    const size_t source_bytes = count * sizeof(int64_t), output_cells = 2 * rows;
    double t0 = now();
    int64_t *numbers = calloc(count, sizeof *numbers);
    if (!numbers)
        exit(1);
    int64_t *lower = numbers, *upper = lower + n, *other = upper + n;
    int64_t *last = other + (affine ? rows * n : n);
    const int64_t high = width ? INT64_C(1) << (width - 1) : 1;
    uint32_t random = seed;
    for (size_t j = 0; j < n; ++j) {
        const uint32_t bits = matrix_word(&random);
        lower[j] = (int64_t)((bits >> 22) % 21) - 10;
        upper[j] = lower[j] + 2 + (int64_t)((bits >> 16) % 11);
        if (dot) {
            const int64_t magnitude = high | ((bits >> 5) & (high - 1));
            other[j] = bits & UINT32_C(0x80000000) ? -magnitude : magnitude;
            last[j] = other[j] + 1 + (int64_t)(bits % 13);
        } else if (!affine) {
            other[j] = lower[j] + 1;
            last[j] = upper[j] + 1 + (int64_t)((bits >> 11) % 5);
        }
    }
    if (action == PB_INTERSECT && seed > 1) {
        const size_t pivot = (matrix_word(&random) >> 12) % n;
        other[pivot] = upper[pivot] + (seed == 3);
        last[pivot] = other[pivot] + 2;
    }
    if (affine)
        for (size_t i = 0; i < rows; ++i) {
            const size_t first = (matrix_word(&random) >> 9) % n;
            for (size_t k = 0; k < support; ++k) {
                const uint32_t bits = matrix_word(&random);
                const int64_t magnitude = high | ((bits >> 5) & (high - 1));
                other[i * n + (first + k) % n] = bits & UINT32_C(0x80000000) ? -magnitude : magnitude;
            }
            last[i] = (int64_t)((matrix_word(&random) >> 18) % 17) - 8;
        }
    const PbBoxFixture fixture = {n, rows, lower, upper, affine ? NULL : other, affine ? NULL : last,
                                  affine ? other : NULL, affine ? last : NULL, scale, action};
    const double construction = now() - t0;
    t0 = now();
    MeshNumberInput *typed = malloc(count * sizeof *typed);
    uint32_t (*limbs)[2] = malloc(count * sizeof *limbs);
    if (!typed || !limbs)
        exit(1);
    for (size_t i = 0; i < count; ++i)
        typed[i] = pb_number(domain, numbers[i], &scale, limbs[i]);
    const MeshBoxInput a = {domain, n, typed, typed + n};
    const MeshBoxInput b = {domain, n, typed + 2 * n, affine ? NULL : typed + 3 * n};
    const MeshAffineBoundsInput transform = {domain, rows, n, typed + 2 * n, typed + 2 * n + (affine ? rows * n : 0),
                                            affine ? rows * n : 0, rows};
    const double encoding = now() - t0;
    const MeshPolicy policy = pb_policy(domain);
    const size_t typed_bytes = count * (sizeof *typed + sizeof *limbs);
    const size_t output_storage = output_cells * (2 * sizeof(int64_t) + 2 * sizeof(PbEncoding));
    const size_t host_bytes = source_bytes + output_storage;
    MeshConfig config = pb_config(host_bytes, typed_bytes);
    if (interval)
        config.budget.max_coefficient_bits = 64;
    MeshContext *ctx = NULL;
    MeshValue *values[2] = {0};
    CHECK(mesh_context_create(&config, &ctx));
    t0 = now();
    CHECK(mesh_value_import(ctx, "bounds.box@1", &a, sizeof a, &values[affine ? 1 : 0]));
    if (affine)
        CHECK(mesh_value_import(ctx, "bounds.affine_map@1", &transform, sizeof transform, &values[0]));
    else
        CHECK(mesh_value_import(ctx, "bounds.box@1", &b, sizeof b, &values[1]));
    const double imported = now() - t0;
    const size_t import_work = mesh_context_usage(ctx).charged_work;
    const PbOperation calculation = {
        .request = {affine ? "bounds.affine" : dot ? "bounds.dot" : "bounds.intersect", NULL, 0},
        .pin = affine ? "S43.box.affine.v1" : dot ? "S43.box.dot.v1" : "S43.box.intersect.v1",
        .inputs = 2,
        .leading_inputs = 2,
    };
    const MeshValue *args[] = {values[0], values[1]};
    const PbPlan compiled = pb_compile(ctx, &calculation, args, &policy);
    int64_t *oracle = malloc(output_cells * sizeof *oracle), *observed = malloc(output_cells * sizeof *observed);
    PbEncoding *reference = malloc(output_cells * sizeof *reference), *decoded = malloc(output_cells * sizeof *decoded);
    if (!oracle || !observed || !reference || !decoded)
        exit(1);
    const bool nonempty = pb_box_conventional(&fixture, oracle);
    const uint64_t divisor = action == PB_INTERSECT ? scale : (uint64_t)scale * scale;
    const size_t corner_bits = dot ? 2 * n : affine ? n : 0;
    const bool explicit_enabled = corner_bits <= PB_CORNER_BITS;
    const double tolerance = 32 * DBL_EPSILON * (double)(n + 1) * (double)(n + 1) * (double)(high + 1);
    double conventional[REPS], explicit_t[REPS], baseline_decode[REPS], explicit_decode[REPS], max_excess = 0;
    PbTimings timing = {0};
    for (size_t rep = 0; rep < REPS; ++rep) {
        t0 = now();
        bool exists = pb_box_conventional(&fixture, observed);
        conventional[rep] = now() - t0;
        sink = exists ? observed[0] : 0;
        if (exists != nonempty || (exists && memcmp(observed, oracle, output_cells * sizeof *oracle)))
            exit(2);
        t0 = now();
        if (exists)
            pb_box_reference(domain, observed, rows, divisor, reference);
        baseline_decode[rep] = now() - t0;
        if (explicit_enabled) {
            t0 = now();
            exists = pb_box_explicit(&fixture, observed);
            explicit_t[rep] = now() - t0;
            sink = exists ? observed[0] : 0;
            if (exists != nonempty || (exists && memcmp(observed, oracle, output_cells * sizeof *oracle)))
                exit(2);
            t0 = now();
            if (exists)
                pb_box_reference(domain, observed, rows, divisor, decoded);
            explicit_decode[rep] = now() - t0;
            if (exists)
                for (size_t j = 0; j < output_cells; ++j)
                    if (!pb_same_reference(domain, &decoded[j], &reference[j]))
                        exit(2);
        }
        for (size_t method = 0; method < 3; ++method) {
            const MeshAccounting before = mesh_context_usage(ctx);
            t0 = now();
            MeshValue *result = pb_run(ctx, &calculation, args, &policy, &compiled, method);
            timing.calls[method][rep] = now() - t0;
            timing.work[method] = mesh_context_usage(ctx).charged_work - before.charged_work;
            timing.decode[method][rep] = pb_decode_box(ctx, &policy, domain, result, nonempty, oracle, rows, divisor,
                                                       tolerance, &max_excess);
            timing.emitted[method] = mesh_context_usage(ctx).emitted_bytes - before.emitted_bytes;
            mesh_value_release(result);
        }
    }
    const MeshAccounting peak = mesh_context_usage(ctx);
    if (peak.peak_bytes > config.budget.live_bytes)
        exit(2);
    uint64_t checksum = 0;
    if (nonempty)
        for (size_t i = 0; i < output_cells; ++i)
            checksum = checksum * UINT64_C(1099511628211) + (uint64_t)oracle[i];
    printf("box_bounds operation=%s domain=%s axes=%zu rows=%zu support=%zu width=%u seed=%u "
           "case_cap_bytes=%u input_bytes=%zu encoded_bytes=%zu stored_bytes=%zu peak_bytes=%zu baseline_payload_bytes=%zu "
           "output=%s endpoints=%zu output_bytes=%zu checksum=%" PRIu64 " max_excess=%.9g construction_us=%.3f "
           "encode_us=%.3f import_us=%.3f plan_us=%.3f import_work=%zu plan_work=%zu direct_work=%zu routed_work=%zu "
           "reuse_work=%zu oracle=%s",
           affine ? "affine" : dot ? "dot" : "intersection", interval ? "INTERVAL" : "Q", n, rows, support, width,
           (unsigned)seed, (unsigned)PB_CASE_BYTES, source_bytes, typed_bytes, compiled.stored, peak.peak_bytes, host_bytes,
           nonempty ? interval ? "enclosed_endpoints" : "exact_endpoints" : "empty_flag", nonempty ? output_cells : 0,
           timing.emitted[2], checksum, max_excess, construction * 1e6, encoding * 1e6, imported * 1e6,
           compiled.elapsed * 1e6, import_work, compiled.work, timing.work[0], timing.work[1], timing.work[2],
           interval && nonempty ? "enclosed" : "exact_match");
    report("structured", conventional);
    report("structured_decode", baseline_decode);
    if (explicit_enabled) {
        report("enumeration", explicit_t);
        report("enumeration_decode", explicit_decode);
    } else {
        printf(" enumeration=not_run_analytic_2^%zu_corners", corner_bits);
    }
    pb_report_calls(&timing);
    mesh_plan_release(compiled.plan);
    mesh_graph_release(compiled.graph);
    mesh_value_release(values[1]);
    mesh_value_release(values[0]);
    CHECK(mesh_context_destroy(ctx));
    free(decoded);
    free(reference);
    free(observed);
    free(oracle);
    free(limbs);
    free(typed);
    free(numbers);
}

static void piecewise_bounds_sweep(void)
{
    const MeshDomain domains[] = {MESH_DOMAIN_Q, MESH_DOMAIN_INTERVAL};
    const size_t pieces[] = {4, 8, 16, 64, 256, 1024, 4096}, boxes[] = {4, 6, 8, 12, 16, 32, 64, 128};
    const unsigned widths[] = {1, 9, 17}, box_widths[] = {1, 9, 25};
    for (size_t d = 0; d < sizeof domains / sizeof *domains; ++d)
        for (uint32_t seed = 1; seed <= 3; ++seed) {
            const MeshDomain domain = domains[d];
            for (size_t i = 0; i < sizeof pieces / sizeof *pieces; ++i) {
                const size_t cells = pieces[i];
                pb_piece_case(domain, cells, 1, 5, 1, PB_EVALUATE, seed);
                if (domain == MESH_DOMAIN_INTERVAL || cells <= 256)
                    pb_piece_case(domain, cells, 1, 5, cells < 8 ? cells : 8, PB_INTEGRATE, seed);
                if (cells <= 256)
                    pb_piece_case(domain, cells, 2, 5, 1, PB_DERIVATIVE, seed);
            }
            for (unsigned degree = 1; degree <= 4; degree *= 2)
                for (size_t i = 0; i < sizeof widths / sizeof *widths; ++i) {
                    pb_piece_case(domain, 8, degree, widths[i], 1, PB_EVALUATE, seed);
                    pb_piece_case(domain, 8, degree, widths[i], 8, PB_INTEGRATE, seed);
                    pb_piece_case(domain, 8, degree, widths[i], 1, PB_DERIVATIVE, seed);
                }
            for (size_t span = 1; span <= 128; span *= 4)
                pb_piece_case(domain, 128, 1, 5, span, PB_INTEGRATE, seed);
            for (size_t i = 0; i < sizeof boxes / sizeof *boxes; ++i) {
                const size_t axes = boxes[i];
                pb_box_case(domain, axes, 4, 4, 5, PB_AFFINE, seed);
                pb_box_case(domain, axes, 1, axes, 5, PB_DOT, seed);
                pb_box_case(domain, axes, axes, axes, 0, PB_INTERSECT, seed);
            }
            for (size_t rows = 2; rows <= 16; rows *= 2)
                for (size_t support = 1; support <= 16; support *= 4)
                    for (size_t i = 0; i < sizeof box_widths / sizeof *box_widths; ++i)
                        pb_box_case(domain, 16, rows, support, box_widths[i], PB_AFFINE, seed);
            for (size_t i = 0; i < sizeof box_widths / sizeof *box_widths; ++i)
                pb_box_case(domain, 6, 1, 6, box_widths[i], PB_DOT, seed);
        }
}

#endif
