#include <mesh/families/calculus.h>
#include <mesh/families/linear_algebra.h>

enum { LEGACY_NUMERIC_METHODS = 3 };
typedef enum { LEGACY_RAYLEIGH, LEGACY_SENSITIVITY, LEGACY_NUMERIC_CASES } LegacyNumericKind;

typedef struct {
    uint64_t dimension;
    size_t groups;
    MeshLinearAxisGroup *linear;
    MeshCalculusGroup *calculus;
} LegacyNumericFixture;

typedef struct { int64_t numerator; uint64_t denominator; } LegacyRatio;
typedef struct { int64_t x, y, a, b, cross; } LegacyLinearCell;
typedef struct { double base, slope; } LegacyExpandedFactor;

static const char *const legacy_numeric_pins[] = {"S03.rayleigh.v1", "S07.sensitivity.v1"};
static const char *const legacy_numeric_formats[] = {"legacy.linear_groups@1", "legacy.calculus_groups@1"};
static const MeshRequest legacy_numeric_requests[] = {{.operation_id = "linear.rayleigh"},
                                                       {.operation_id = "calculus.log_derivative_at_zero"}};

static void legacy_numeric_require(bool ok, const char *label, const char *reason)
{
    if (!ok) {
        fprintf(stderr, "%s: %s\n", label, reason);
        exit(2);
    }
}

static uint64_t legacy_magnitude(int64_t x)
{
    return x < 0 ? (uint64_t)(-(x + 1)) + 1 : (uint64_t)x;
}

static uint32_t legacy_random(uint32_t *seed)
{
    *seed = *seed * UINT32_C(1664525) + UINT32_C(1013904223);
    return *seed;
}

static int64_t legacy_signed_width(uint32_t *seed, unsigned width)
{
    const uint64_t high = legacy_random(seed), low = legacy_random(seed);
    const uint64_t bit = UINT64_C(1) << (width - 1);
    const int64_t magnitude = (int64_t)(bit | (((high << 32) | low) & (bit - 1)));
    return high >> 31 ? -magnitude : magnitude;
}

static size_t legacy_group_bytes(LegacyNumericKind kind, size_t groups)
{
    return groups * (kind == LEGACY_RAYLEIGH ? sizeof(MeshLinearAxisGroup) : sizeof(MeshCalculusGroup));
}

static void legacy_numeric_fixture(LegacyNumericFixture *f, LegacyNumericKind kind, uint64_t dimension,
                                   size_t groups, unsigned width, int scale, uint32_t seed)
{
    *f = (LegacyNumericFixture){.dimension = dimension, .groups = groups};
    void *actual = malloc(legacy_group_bytes(kind, groups));
    legacy_numeric_require(actual != NULL, "legacy fixture", "input allocation");
    if (kind == LEGACY_RAYLEIGH) f->linear = actual;
    else f->calculus = actual;
    const uint64_t extra = dimension % groups;
    const size_t rotation = legacy_random(&seed) % groups;
    for (size_t i = 0; i < groups; ++i) {
        const uint64_t repeats = dimension / groups + ((i + rotation) % groups < extra);
        const uint32_t choice = legacy_random(&seed) >> 24;
        const int exponent = choice & 1 ? scale : -scale;
        if (kind == LEGACY_RAYLEIGH) {
            const int x = choice & 2 ? 1 : -1, y = choice & 4 ? 2 : -2;
            const int64_t d0 = legacy_signed_width(&seed, width), d1 = legacy_signed_width(&seed, width),
                          cross = legacy_signed_width(&seed, width);
            const bool swap = (choice & 8) != 0;
            f->linear[i] = (MeshLinearAxisGroup){repeats, {scalbn(swap ? y : x, exponent), scalbn(swap ? x : y, exponent)},
                                                 {scalbn((double)d0, -3), scalbn((double)d1, -3)}, scalbn((double)cross, -3)};
        } else {
            const int base = choice & 2 ? 3 : 5;
            const int64_t slope = legacy_signed_width(&seed, width);
            f->calculus[i] = (MeshCalculusGroup){repeats, scalbn(base, exponent), scalbn((double)slope, exponent - 3)};
        }
    }
}

/* These fixtures use local vectors proportional to (±1, ±2) or a
 * permutation, a matrix with entries a/8, and factors proportional to
 * b+t*s/8 with b either 3 or 5. The common denominators are 40 for the
 * quotient and 120 for the normalized derivative. Bounded integer
 * accumulation is a conventional exact algorithm for these inputs. */
static LegacyLinearCell legacy_linear_cell(const MeshLinearAxisGroup *g)
{
    const int unscale = 1 - ilogb(fmax(fabs(g->vector[0]), fabs(g->vector[1])));
    return (LegacyLinearCell){(int64_t)scalbn(g->vector[0], unscale), (int64_t)scalbn(g->vector[1], unscale),
                              (int64_t)scalbn(g->diagonal[0], 3), (int64_t)scalbn(g->diagonal[1], 3),
                              (int64_t)scalbn(g->off_diagonal, 3)};
}

static void legacy_factor_cell(double base, double slope, int64_t *b, int64_t *s)
{
    const int exponent = ilogb(base);
    const bool three = scalbn(base, -exponent) == 1.5;
    *b = three ? 3 : 5;
    *s = (int64_t)scalbn(slope, (three ? 4 : 5) - exponent);
}

static LegacyRatio legacy_ratio(int64_t numerator, uint64_t denominator)
{
    uint64_t gcd = denominator;
    for (uint64_t r = legacy_magnitude(numerator) % gcd; r;) {
        const uint64_t q = gcd % r;
        gcd = r;
        r = q;
    }
    return (LegacyRatio){numerator / (int64_t)gcd, denominator / gcd};
}

static LegacyRatio legacy_numeric_structured(const LegacyNumericFixture *fixture, LegacyNumericKind kind,
                                             uint64_t *absolute_sum)
{
    int64_t total = 0;
    uint64_t total_magnitude = 0;
    for (size_t i = 0; i < fixture->groups; ++i) {
        int64_t contribution;
        if (kind == LEGACY_RAYLEIGH) {
            const MeshLinearAxisGroup *group = &fixture->linear[i];
            const LegacyLinearCell a = legacy_linear_cell(group);
            contribution = (int64_t)group->count * (a.a * a.x * a.x + 2 * a.cross * a.x * a.y + a.b * a.y * a.y);
        } else {
            const MeshCalculusGroup *group = &fixture->calculus[i];
            int64_t base, slope;
            legacy_factor_cell(group->base, group->slope, &base, &slope);
            contribution = (int64_t)group->count * (15 / base) * slope;
        }
        total += contribution;
        total_magnitude += legacy_magnitude(contribution);
    }
    if (absolute_sum) *absolute_sum = total_magnitude;
    return legacy_ratio(total, kind == LEGACY_RAYLEIGH ? 40 : 120);
}

static size_t legacy_explicit_bytes(LegacyNumericKind kind, const LegacyNumericFixture *f, size_t *extent)
{
    if (kind == LEGACY_RAYLEIGH) {
        if (f->dimension >= sizeof(size_t) * CHAR_BIT) return SIZE_MAX;
        const size_t side = (size_t)1 << f->dimension;
        if (side > SIZE_MAX / sizeof(int64_t) / (side + 1)) return SIZE_MAX;
        *extent = side;
        return side * (side + 1) * sizeof(int64_t);
    }
    if (f->dimension > SIZE_MAX / sizeof(LegacyExpandedFactor)) return SIZE_MAX;
    *extent = (size_t)f->dimension;
    return *extent * sizeof(LegacyExpandedFactor);
}

static void legacy_dense_rayleigh(const LegacyNumericFixture *f, size_t side, int64_t *values)
{
    /* A 4 MiB cap admits at most nine binary axes of a full square matrix. */
    LegacyLinearCell axes[9];
    legacy_numeric_require(f->dimension <= sizeof axes / sizeof *axes, "dense Rayleigh", "axis scratch bound");
    size_t occurrence = 0;
    for (size_t g = 0; g < f->groups; ++g) {
        const LegacyLinearCell a = legacy_linear_cell(&f->linear[g]);
        for (uint64_t j = 0; j < f->linear[g].count; ++j) axes[occurrence++] = a;
    }
    for (size_t row = 0; row < side; ++row) {
        int64_t amplitude = 1;
        for (size_t i = 0; i < occurrence; ++i) amplitude *= (row >> i) & 1 ? axes[i].y : axes[i].x;
        values[row] = amplitude;
        for (size_t col = 0; col < side; ++col) {
            int64_t entry = 0;
            for (size_t a = 0; a < occurrence; ++a) {
                if (((row ^ col) & ~((size_t)1 << a)) != 0) continue;
                entry += row != col ? axes[a].cross : (row >> a) & 1 ? axes[a].b : axes[a].a;
            }
            values[side + row * side + col] = entry;
        }
    }
}

static void legacy_expand_factors(const LegacyNumericFixture *f, LegacyExpandedFactor *values)
{
    size_t i = 0;
    for (size_t g = 0; g < f->groups; ++g)
        for (uint64_t count = 0; count < f->calculus[g].count; ++count)
            values[i++] = (LegacyExpandedFactor){f->calculus[g].base, f->calculus[g].slope};
}

static LegacyRatio legacy_explicit_numeric(LegacyNumericKind kind, size_t extent, const void *values)
{
    int64_t numerator = 0;
    if (kind == LEGACY_RAYLEIGH) {
        const int64_t *vector = values, *matrix = vector + extent;
        uint64_t norm = 0;
        for (size_t i = 0; i < extent; ++i) {
            norm += (uint64_t)(vector[i] * vector[i]);
            int64_t row_dot = 0;
            for (size_t j = 0; j < extent; ++j) row_dot += matrix[i * extent + j] * vector[j];
            numerator += vector[i] * row_dot;
        }
        return legacy_ratio(numerator, 8 * norm);
    }
    const LegacyExpandedFactor *factors = values;
    /* Multiply the explicitly stored factors normalized at zero. Only
     * the linear coefficient is needed, so no higher powers are kept. */
    for (size_t i = 0; i < extent; ++i) {
        int64_t b, s;
        legacy_factor_cell(factors[i].base, factors[i].slope, &b, &s);
        numerator += (15 / b) * s;
    }
    return legacy_ratio(numerator, 120);
}

static void legacy_check_product_rule(const LegacyExpandedFactor *factors, size_t count, LegacyRatio expected)
{
    /* Independently form P(0) and P'(0) without normalizing factors at
     * zero. This check is used only for short fixtures that fit int64. */
    int64_t product = 1, derivative = 0;
    for (size_t i = 0; i < count; ++i) {
        int64_t b, s;
        legacy_factor_cell(factors[i].base, factors[i].slope, &b, &s);
        derivative = derivative * 8 * b + product * s;
        product *= 8 * b;
    }
    const LegacyRatio result = legacy_ratio(derivative, (uint64_t)product);
    legacy_numeric_require(result.numerator == expected.numerator && result.denominator == expected.denominator,
                           "explicit product derivative", "product rule disagrees with the normalized result");
}

static MeshInterval legacy_numeric_interval(LegacyRatio a)
{
    const double value = (double)a.numerator, denominator = (double)a.denominator;
    if (a.denominator == 1 && legacy_magnitude(a.numerator) <= (UINT64_C(1) << 53))
        return (MeshInterval){value, value};
    const bool exact = legacy_magnitude(a.numerator) <= (UINT64_C(1) << 53);
    const double lower = exact ? value : nextafter(value, -INFINITY), upper = exact ? value : nextafter(value, INFINITY);
    return (MeshInterval){nextafter(lower / denominator, -INFINITY), nextafter(upper / denominator, INFINITY)};
}

/* Compare a finite binary64 endpoint with the exact signed fraction. Its
 * 53-bit significand times the denominator (at most 120) fits in uint64.
 * Keep the binary exponent separate to avoid floating-point comparisons
 * that round the independent oracle a second time. */
static int legacy_endpoint_compare(double value, LegacyRatio a)
{
    if (value == 0) return (a.numerator < 0) - (a.numerator > 0);
    if (!a.numerator) return value < 0 ? -1 : 1;
    const bool negative = value < 0;
    if (negative != (a.numerator < 0)) return negative ? -1 : 1;
    int exponent;
    const double fraction = frexp(fabs(value), &exponent);
    const uint64_t significand = (uint64_t)scalbn(fraction, 53) * a.denominator;
    const uint64_t magnitude = legacy_magnitude(a.numerator);
    const int shift = exponent - 53;
    int cmp;
    if (shift >= 0) {
        if (shift >= 64 || significand > UINT64_MAX >> shift) cmp = 1;
        else {
            const uint64_t product = significand << shift;
            cmp = (product > magnitude) - (product < magnitude);
        }
    } else if (shift <= -64) {
        cmp = -1;
    } else {
        const unsigned places = (unsigned)(-shift);
        const uint64_t whole = significand >> places;
        if (whole != magnitude) cmp = whole > magnitude ? 1 : -1;
        else cmp = (significand & ((UINT64_C(1) << places) - 1)) != 0;
    }
    return negative ? -cmp : cmp;
}

static void legacy_numeric_check(MeshInterval value, LegacyRatio exact, double tolerance, const char *label)
{
    legacy_numeric_require(isfinite(value.lower) && isfinite(value.upper) &&
                           legacy_endpoint_compare(value.lower, exact) <= 0 &&
                           legacy_endpoint_compare(value.upper, exact) >= 0 &&
                           value.upper - value.lower <= tolerance, label, "incorrect or over-wide enclosure");
}

static void legacy_numeric_case(LegacyNumericKind kind, uint64_t dimension, size_t groups,
                                unsigned width, int scale, uint32_t seed)
{
    LegacyNumericFixture fixture;
    double start = now();
    legacy_numeric_fixture(&fixture, kind, dimension, groups, width, scale, seed);
    const double construction = now() - start;
    const size_t input_bytes = sizeof fixture + legacy_group_bytes(kind, groups);
    const size_t compact_bytes = input_bytes + sizeof(MeshInterval) + sizeof(LegacyRatio) +
                                 (kind == LEGACY_RAYLEIGH ? sizeof(LegacyLinearCell) : 2 * sizeof(int64_t));
    size_t extent = 0;
    const size_t raw_explicit = legacy_explicit_bytes(kind, &fixture, &extent);
    const size_t scratch = kind == LEGACY_RAYLEIGH ? 9 * sizeof(LegacyLinearCell) : 0;
    const size_t explicit_bytes = raw_explicit > SIZE_MAX - compact_bytes - scratch ? SIZE_MAX :
                                  raw_explicit + compact_bytes + scratch;
    void *expanded = NULL;
    double explicit_construction = 0;
    if (explicit_bytes <= PROCESS_BYTES) {
        start = now();
        expanded = malloc(raw_explicit);
        legacy_numeric_require(expanded != NULL, "legacy explicit", "explicit allocation");
        if (kind == LEGACY_RAYLEIGH) legacy_dense_rayleigh(&fixture, extent, expanded);
        else legacy_expand_factors(&fixture, expanded);
        explicit_construction = now() - start;
    }
    uint64_t absolute_sum;
    const LegacyRatio expected = legacy_numeric_structured(&fixture, kind, &absolute_sum);
    if (kind == LEGACY_SENSITIVITY && expanded && (extent <= 2 || (extent <= 4 && width <= 25)))
        legacy_check_product_rule(expanded, extent, expected);
    const double tolerance = 1e-12 + scalbn((double)absolute_sum / (kind == LEGACY_RAYLEIGH ? 40 : 120), -32);
    char label[220];
    snprintf(label, sizeof label, "legacy_numeric operation=%s groups=%zu dimension=%" PRIu64
             " width=%u scale_exponent=%d seed=%" PRIu32 " logical=%s%" PRIu64,
             legacy_numeric_pins[kind], groups, dimension, width, scale, seed,
             kind == LEGACY_RAYLEIGH ? "2^" : "product_degree:", dimension);

    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    config.budget.live_bytes = PROCESS_BYTES;
    config.budget.resident_bytes = compact_bytes;
    MeshContext *ctx = NULL;
    CHECK(mesh_context_create(&config, &ctx));
    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_ENCLOSED;
    policy.use_abs_tolerance = true;
    policy.abs_tolerance = tolerance;
    const MeshLinearModel linear = {fixture.linear, groups};
    const MeshCalculusModel calculus = {fixture.calculus, groups};
    const void *data = kind == LEGACY_RAYLEIGH ? (const void *)&linear : (const void *)&calculus;
    const size_t size = kind == LEGACY_RAYLEIGH ? sizeof linear : sizeof calculus;
    MeshValue *value = NULL;
    const size_t before_import = mesh_context_usage(ctx).charged_work;
    start = now();
    CHECK(mesh_value_import(ctx, legacy_numeric_formats[kind], data, size, &value));
    const double import = now() - start;
    const size_t after_import = mesh_context_usage(ctx).charged_work;
    MeshValueInfo info;
    CHECK(mesh_value_describe(value, &info));
    legacy_numeric_require(info.logical_axis_count_known && info.logical_axis_count == dimension && info.terms_upper == groups,
                           label, "incorrect grouped shape metadata");

    MeshGraph *graph = NULL;
    MeshPlan *plan = NULL;
    MeshNodeId input, output;
    const MeshValue *args[] = {value};
    const MeshRequest *request = &legacy_numeric_requests[kind];
    start = now();
    CHECK(mesh_graph_create(ctx, &graph));
    CHECK(mesh_graph_input(graph, 0, &input));
    CHECK(mesh_graph_add(graph, request, &input, 1, &output));
    CHECK(mesh_graph_set_outputs(graph, &output, 1));
    CHECK(mesh_plan_compile(ctx, graph, args, 1, &policy, &plan));
    const double planning = now() - start;
    const size_t after_plan = mesh_context_usage(ctx).charged_work;
    mesh_graph_release(graph);
    MeshBlob explained = {0};
    CHECK(mesh_plan_explain(ctx, plan, &explained));
    printf("route=%s\n", (const char *)explained.data);
    mesh_blob_release(ctx, &explained);
    double conventional[REPS], explicit_time[REPS], calls[LEGACY_NUMERIC_METHODS][REPS], decode[LEGACY_NUMERIC_METHODS][REPS];
    size_t work[LEGACY_NUMERIC_METHODS] = {0}, decode_work[LEGACY_NUMERIC_METHODS] = {0};
    double reported_width = 0;
    for (size_t rep = 0; rep < REPS; ++rep) {
        start = now();
        const MeshInterval conventional_result = legacy_numeric_interval(legacy_numeric_structured(&fixture, kind, NULL));
        conventional[rep] = now() - start;
        legacy_numeric_check(conventional_result, expected, tolerance, label);
        if (expanded) {
            start = now();
            const LegacyRatio explicit_ratio = legacy_explicit_numeric(kind, extent, expanded);
            const MeshInterval explicit_result = legacy_numeric_interval(explicit_ratio);
            explicit_time[rep] = now() - start;
            legacy_numeric_check(explicit_result, expected, tolerance, label);
            legacy_numeric_require(explicit_ratio.numerator == expected.numerator && explicit_ratio.denominator == expected.denominator,
                                   label, "explicit exact result disagrees with grouped rational reference");
        }
        for (size_t method = 0; method < LEGACY_NUMERIC_METHODS; ++method) {
            MeshValue *result = NULL;
            const size_t before = mesh_context_usage(ctx).charged_work;
            start = now();
            if (method == 0) CHECK(mesh_call_specialist(ctx, legacy_numeric_pins[kind], request, args, 1, &policy, &result));
            else if (method == 1) CHECK(mesh_call(ctx, request, args, 1, &policy, &result));
            else CHECK(mesh_plan_run(ctx, plan, args, 1, &result, 1));
            calls[method][rep] = now() - start;
            const size_t after = mesh_context_usage(ctx).charged_work;
            work[method] = after - before;
            MeshInterval enclosure;
            start = now();
            CHECK(mesh_value_get_interval(ctx, result, &enclosure));
            decode[method][rep] = now() - start;
            decode_work[method] = mesh_context_usage(ctx).charged_work - after;
            legacy_numeric_check(enclosure, expected, tolerance, label);
            if (!method && !rep) reported_width = enclosure.upper - enclosure.lower;
            mesh_value_release(result);
        }
    }
    const MeshAccounting usage = mesh_context_usage(ctx);
    char rational_text[CANONICAL_BYTES];
    fraction_text(rational_text, expected.numerator, expected.denominator);
    printf("%s result=verified value=%s output=interval_endpoints:1:%zu abs_tolerance=%.17g width_observed=%.17g"
           " input_bytes=%zu stored_bytes=%zu peak_bytes=%zu cap_bytes=%zu structured_required_bytes=%zu"
           " input_construction_us=%.3f import_us=%.3f plan_us=%.3f import_work=%zu plan_work=%zu"
           " direct_work=%zu routed_work=%zu reuse_work=%zu direct_decode_work=%zu routed_decode_work=%zu reuse_decode_work=%zu",
           label, rational_text, sizeof(MeshInterval), tolerance, reported_width, input_bytes, info.stored_bytes, usage.peak_bytes,
           (size_t)PROCESS_BYTES, compact_bytes, construction * 1e6, import * 1e6, planning * 1e6, after_import - before_import,
           after_plan - after_import, work[0], work[1], work[2], decode_work[0], decode_work[1], decode_work[2]);
    if (explicit_bytes == SIZE_MAX) printf(" explicit_required_bytes=unrepresentable");
    else printf(" explicit_required_bytes=%zu", explicit_bytes);
    report("structured", conventional);
    if (expanded) {
        printf(" explicit_construction_us=%.3f", explicit_construction * 1e6);
        report("enumeration", explicit_time);
    } else {
        printf(" enumeration=refused_by_byte_cap");
    }
    const char *methods[] = {"direct", "routed", "reuse"};
    const char *decoding[] = {"direct_decode", "routed_decode", "reuse_decode"};
    for (size_t method = 0; method < LEGACY_NUMERIC_METHODS; ++method) {
        report(methods[method], calls[method]);
        report(decoding[method], decode[method]);
    }
    puts("");
    mesh_plan_release(plan);
    mesh_value_release(value);
    CHECK(mesh_context_destroy(ctx));
    free(expanded);
    free(fixture.linear);
    free(fixture.calculus);
}

static void benchmark_legacy_numeric(void)
{
    const uint64_t dimensions[] = {4, 8, 9, 10, 16, 64, 1024, 65536, 1048576, UINT64_C(1) << 40, UINT64_C(1) << 48};
    const size_t structures[] = {1, 4, 16, 64, 256, 1024, 4096};
    const unsigned widths[] = {2, 10, 25, 42, 52};
    for (uint32_t seed = 1; seed <= 3; ++seed) {
        for (LegacyNumericKind kind = LEGACY_RAYLEIGH; kind < LEGACY_NUMERIC_CASES; ++kind) {
            for (size_t i = 0; i < sizeof dimensions / sizeof *dimensions; ++i)
                legacy_numeric_case(kind, dimensions[i], 4, 8, 0, seed);
            for (size_t i = 0; i < sizeof structures / sizeof *structures; ++i)
                legacy_numeric_case(kind, 8192, structures[i], 8, 0, seed);
            for (size_t i = 0; i < sizeof widths / sizeof *widths; ++i)
                legacy_numeric_case(kind, 2, 2, widths[i], 0, seed);
            legacy_numeric_case(kind, 9, 4, 8, 240, seed);
            legacy_numeric_case(kind, 9, 4, 8, 500, seed);
        }
    }
}
