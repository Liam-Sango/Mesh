#include <mesh/formats/grid.h>

enum { FIELD_AXES = 3, FIELD_TAPS = 5, FIELD_METHODS = 3 };
typedef enum { STENCIL_CP_POINT, STENCIL_TT_POINT, STENCIL_RAYLEIGH, STENCIL_TRACE,
               FILTER_CP_POINT, FILTER_FIELD_SUM, FIELD_OPERATIONS } FieldOperation;

typedef struct {
    size_t axes, rank, taps, length[FIELD_AXES], stride[FIELD_AXES], start[FIELD_AXES], points, local, sample;
    uint64_t ids[FIELD_AXES], dims[FIELD_AXES], at[FIELD_AXES];
    int64_t offset[FIELD_AXES][FIELD_TAPS], weight[FIELD_AXES][FIELD_TAPS];
    int64_t *factors;
    MeshGridBoundary boundary;
} FieldFixture;

typedef struct { int64_t numerator; uint64_t denominator; } FieldScalar;

typedef struct {
    MeshRequest main, observer;
    const char *main_pin, *observer_pin;
} FieldBenchmarkRoute;

static const FieldBenchmarkRoute field_benchmark_routes[] = {
    {{.operation_id = "linear.apply"}, {.operation_id = "function.evaluate"}, "S47.grid.cp.v1", "S15.cp.evaluate.v1"},
    {{.operation_id = "linear.apply"}, {.operation_id = "function.evaluate"}, "S47.grid.tt.v1", "S18.tt.evaluate.v1"},
    {{.operation_id = "linear.rayleigh"}, {0}, "S47.grid.rayleigh.v1", NULL},
    {{.operation_id = "linear.to_kronecker"}, {.operation_id = "linear.trace"}, "B11.grid.kronecker.v1", "S17"},
    {{.operation_id = "signal.filter"}, {.operation_id = "function.evaluate"}, "S48.filter.cp.v1", "S48.field.eval.v1"},
    {{.operation_id = "signal.filter"}, {.operation_id = "function.sum"}, "S48.filter.field.v1", "S48.field.sum.v1"},
};

static const char *const field_operation_names[] = {"S47_cp_sample", "S47_tt_sample", "S47_rayleigh", "S47_kronecker_trace",
                                                     "S48_cp_sample", "S48_field_total"};

static void field_bench_require(bool ok, const char *label, const char *reason)
{
    if (!ok) {
        fprintf(stderr, "%s: %s\n", label, reason);
        exit(2);
    }
}

static uint32_t field_random(uint32_t *state)
{
    *state = *state * UINT32_C(1664525) + UINT32_C(1013904223);
    return *state;
}

static void field_fixture(FieldFixture *f, size_t side, size_t axes, size_t rank, size_t taps,
                           unsigned width, uint32_t seed, MeshGridBoundary boundary)
{
    *f = (FieldFixture){.axes = axes, .rank = rank, .taps = taps, .points = 1, .boundary = boundary};
    for (size_t a = axes; a-- > 0;) {
        f->ids[a] = 101 - a * 9;
        f->length[a] = a == 0 ? side : a == 1 ? side + 1 : side / 2 + 1;
        f->dims[a] = f->length[a];
        f->stride[a] = f->points;
        f->points *= f->length[a];
    }
    for (size_t a = 0; a < axes; ++a) {
        f->start[a] = f->local;
        f->local += f->length[a];
        f->at[a] = a == 0 ? (seed % 2 ? 0 : f->length[a] - 1) : (field_random(&seed) >> 16) % f->length[a];
        f->sample += f->stride[a] * f->at[a];
        const int64_t offsets[] = {1, 0, -2, (int64_t)f->length[a] + 1, -1};
        for (size_t i = 0; i < taps; ++i) {
            const uint32_t choice = field_random(&seed);
            const int64_t magnitude = !i ? INT64_C(1) << (width - 1) : width == 1 ? 1 : 1 + (choice >> 24) % 3;
            f->offset[a][i] = a % 2 ? -offsets[i] : offsets[i];
            f->weight[a][i] = choice >> 31 ? -magnitude : magnitude;
        }
    }
    f->factors = malloc(rank * f->local * sizeof *f->factors);
    field_bench_require(f->factors != NULL, "field input", "factor allocation");
    for (size_t a = 0; a < rank * f->local; ++a) {
        const uint32_t choice = field_random(&seed) >> 24;
        const int64_t magnitude = 1 + (choice & 1);
        f->factors[a] = choice & 2 ? -magnitude : magnitude;
    }
}

/* The signed coordinates in these fixtures are small. A dense convolution
 * uses x(j-offset). The stencil uses x(j+offset). Neither baseline calls
 * a Mesh representation, router or contraction. */
static bool field_shift(const FieldFixture *f, size_t axis, size_t at, size_t tap, bool convolution, size_t *in)
{
    const int64_t length = (int64_t)f->length[axis], delta = f->offset[axis][tap];
    int64_t j = (int64_t)at + (convolution ? -delta : delta);
    if (f->boundary == MESH_BOUNDARY_ZERO && (j < 0 || j >= length)) return false;
    if (f->boundary == MESH_BOUNDARY_PERIODIC) j = (j % length + length) % length;
    *in = (size_t)j;
    return true;
}

static int64_t field_local_action(const FieldFixture *f, const int64_t *rank, size_t axis, size_t point,
                                  bool convolution)
{
    const int64_t *entries = rank + f->start[axis];
    int64_t out = 0;
    for (size_t i = 0; i < f->taps; ++i) {
        size_t j;
        if (field_shift(f, axis, point, i, convolution, &j)) out += f->weight[axis][i] * entries[j];
    }
    return out;
}

static FieldScalar field_reduced(int64_t numerator, uint64_t denominator)
{
    uint64_t gcd = denominator;
    for (uint64_t r = (numerator < 0 ? (uint64_t)(-numerator) : (uint64_t)numerator) % gcd; r;) {
        const uint64_t q = gcd % r;
        gcd = r;
        r = q;
    }
    return (FieldScalar){numerator / (int64_t)gcd, denominator / gcd};
}

static FieldScalar field_structured(const FieldFixture *f, FieldOperation operation)
{
    int64_t answer = 0;
    if (operation == STENCIL_RAYLEIGH) {
        int64_t denominator = 1;
        for (size_t a = 0; a < f->axes; ++a) {
            int64_t norm = 0, local = 0;
            for (size_t i = 0; i < f->length[a]; ++i) {
                const int64_t x = f->factors[f->start[a] + i];
                norm += x * x;
                local += x * field_local_action(f, f->factors, a, i, false);
            }
            answer = answer * norm + local * denominator;
            denominator *= norm;
        }
        return field_reduced(answer, (uint64_t)denominator);
    }
    if (operation == STENCIL_TRACE) {
        for (size_t a = 0; a < f->axes; ++a)
            for (size_t tap = 0; tap < f->taps; ++tap) {
                size_t j;
                if (field_shift(f, a, 0, tap, false, &j) && !j)
                    answer += (int64_t)f->points * f->weight[a][tap];
            }
        return (FieldScalar){answer, 1};
    }
    for (size_t r = 0; r < f->rank; ++r) {
        const int64_t *factor = f->factors + r * f->local;
        if (operation == STENCIL_CP_POINT || operation == STENCIL_TT_POINT) {
            for (size_t axis = 0; axis < f->axes; ++axis) {
                int64_t contribution = field_local_action(f, factor, axis, f->at[axis], false);
                for (size_t other = 0; other < f->axes; ++other)
                    if (axis != other) contribution *= factor[f->start[other] + f->at[other]];
                answer += contribution;
            }
        } else {
            int64_t contribution = 1;
            for (size_t axis = 0; axis < f->axes; ++axis) {
                int64_t reduced = 0;
                if (operation == FILTER_FIELD_SUM) {
                    for (size_t j = 0; j < f->length[axis]; ++j)
                        reduced += field_local_action(f, factor, axis, j, true);
                } else {
                    reduced = field_local_action(f, factor, axis, f->at[axis], true);
                }
                contribution *= reduced;
            }
            answer += contribution;
        }
    }
    return (FieldScalar){answer, 1};
}

static size_t field_coordinate(const FieldFixture *f, size_t index, size_t axis)
{
    return index / f->stride[axis] % f->length[axis];
}

static void field_build_dense(const FieldFixture *f, FieldOperation operation, int64_t *dense)
{
    if (operation == STENCIL_TRACE) {
        memset(dense, 0, f->points * f->points * sizeof *dense);
        for (size_t row = 0; row < f->points; ++row)
            for (size_t axis = 0; axis < f->axes; ++axis) {
                const size_t at = field_coordinate(f, row, axis);
                for (size_t t = 0; t < f->taps; ++t) {
                    size_t j;
                    if (field_shift(f, axis, at, t, false, &j)) {
                        const size_t col = row - at * f->stride[axis] + j * f->stride[axis];
                        dense[row * f->points + col] += f->weight[axis][t];
                    }
                }
            }
    } else {
        for (size_t i = 0; i < f->points; ++i) {
            int64_t sum = 0;
            for (size_t r = 0; r < f->rank; ++r) {
                int64_t product = 1;
                for (size_t a = 0; a < f->axes; ++a)
                    product *= f->factors[r * f->local + f->start[a] + field_coordinate(f, i, a)];
                sum += product;
            }
            dense[i] = sum;
        }
    }
}

static int64_t field_dense_axis(const FieldFixture *f, const int64_t *dense, size_t axis,
                                size_t index, bool convolution)
{
    const size_t at = field_coordinate(f, index, axis);
    int64_t sum = 0;
    for (size_t t = 0; t < f->taps; ++t) {
        size_t j;
        if (field_shift(f, axis, at, t, convolution, &j))
            sum += f->weight[axis][t] * dense[index - at * f->stride[axis] + j * f->stride[axis]];
    }
    return sum;
}

static FieldScalar field_dense_result(const FieldFixture *f, FieldOperation operation, int64_t *dense)
{
    int64_t answer = 0;
    switch (operation) {
    case STENCIL_TRACE:
        for (size_t i = 0; i < f->points; ++i) answer += dense[i * (f->points + 1)];
        break;
    case STENCIL_RAYLEIGH: {
        int64_t norm = 0;
        for (size_t i = 0; i < f->points; ++i) {
            norm += dense[i] * dense[i];
            for (size_t a = 0; a < f->axes; ++a)
                answer += dense[i] * field_dense_axis(f, dense, a, i, false);
        }
        return field_reduced(answer, (uint64_t)norm);
    }
    case STENCIL_CP_POINT:
    case STENCIL_TT_POINT:
        for (size_t a = 0; a < f->axes; ++a) answer += field_dense_axis(f, dense, a, f->sample, false);
        break;
    case FILTER_CP_POINT: {
        size_t combinations = 1;
        for (size_t a = 0; a < f->axes; ++a) combinations *= f->taps;
        for (size_t i = 0; i < combinations; ++i) {
            size_t code = i, index = 0;
            int64_t weight = 1;
            for (size_t a = 0; a < f->axes && weight; ++a) {
                const size_t tap = code % f->taps;
                code /= f->taps;
                size_t j;
                if (field_shift(f, a, f->at[a], tap, true, &j)) {
                    index += j * f->stride[a];
                    weight *= f->weight[a][tap];
                } else {
                    weight = 0;
                }
            }
            answer += weight * dense[index];
        }
        break;
    }
    case FILTER_FIELD_SUM: {
        const int64_t *previous = dense;
        for (size_t a = 0; a < f->axes; ++a) {
            int64_t *current = dense + (1 + a % 2) * f->points;
            for (size_t i = 0; i < f->points; ++i) current[i] = field_dense_axis(f, previous, a, i, true);
            previous = current;
        }
        for (size_t i = 0; i < f->points; ++i) answer += previous[i];
        break;
    }
    default:
        exit(2);
    }
    return (FieldScalar){answer, 1};
}

static MeshNumberInput field_encode_number(MeshDomain domain, int64_t x, uint32_t *magnitude)
{
    if (domain == MESH_DOMAIN_INTERVAL) return (MeshNumberInput){.interval = {(double)x, (double)x}};
    *magnitude = (uint32_t)(x < 0 ? -x : x);
    return (MeshNumberInput){.numerator = {(x > 0) - (x < 0), x ? 1u : 0u, x ? magnitude : NULL}};
}

static size_t field_coefficient_count(const FieldFixture *f, bool tt, uint64_t *ranks)
{
    if (!tt) return f->rank * f->local;
    size_t cells = 0;
    ranks[0] = ranks[f->axes] = 1;
    for (size_t i = 1; i < f->axes; ++i) ranks[i] = f->rank;
    for (size_t i = 0; i < f->axes; ++i) cells += (size_t)(ranks[i] * f->length[i] * ranks[i + 1]);
    return cells;
}

static void field_encode_tt(const FieldFixture *f, MeshDomain domain, const uint64_t *ranks, MeshNumberInput *encoded,
                             uint32_t *limbs)
{
    size_t at = 0;
    for (size_t a = 0; a < f->axes; ++a) {
        for (size_t from = 0; from < ranks[a]; ++from) {
            for (size_t x = 0; x < f->length[a]; ++x) {
                for (size_t to = 0; to < ranks[a + 1]; ++to) {
                    const size_t term = a ? from : to;
                    const int64_t value = !a || a + 1 == f->axes || from == to ?
                                          f->factors[term * f->local + f->start[a] + x] : 0;
                    encoded[at] = field_encode_number(domain, value, &limbs[at]);
                    ++at;
                }
            }
        }
    }
}

static double field_decode(MeshContext *ctx, const MeshValue *value, MeshDomain domain, FieldScalar expected,
                            const char *label)
{
    const double start = now();
    bool correct;
    if (domain == MESH_DOMAIN_INTERVAL) {
        MeshInterval actual;
        CHECK(mesh_value_get_interval(ctx, value, &actual));
        const double x = (double)expected.numerator / (double)expected.denominator;
        correct = isfinite(actual.lower) && isfinite(actual.upper) && actual.lower <= x && actual.upper >= x;
    } else if (expected.denominator == 1) {
        int64_t actual = 0;
        CHECK(mesh_value_get_i64(ctx, value, &actual));
        correct = actual == expected.numerator;
    } else {
        MeshBlob actual = {0};
        char text[CANONICAL_BYTES];
        fraction_text(text, expected.numerator, expected.denominator);
        CHECK(mesh_value_export(ctx, value, "text/canonical", NULL, 0, &actual));
        correct = !strcmp(actual.data, text);
        mesh_blob_release(ctx, &actual);
    }
    const double elapsed = now() - start;
    field_bench_require(correct, label, "observation disagrees with independent oracle");
    return elapsed;
}

static double field_baseline_decode(MeshDomain domain, FieldScalar number, const char *wanted)
{
    /* Baselines already hold an exact normalized numerator/denominator. */
    if (domain == MESH_DOMAIN_Q && number.denominator == 1) return 0;
    const double start = now();
    if (domain == MESH_DOMAIN_Q) {
        char actual[CANONICAL_BYTES];
        fraction_text(actual, number.numerator, number.denominator);
        const double elapsed = now() - start;
        field_bench_require(!strcmp(actual, wanted), "field baseline", "invalid canonical fraction");
        return elapsed;
    }
    volatile MeshInterval enclosed;
    /* Dyadic integer results fit exactly in binary64 for the interval
     * sweep. For nonintegral Rayleigh, widening each endpoint by one ULP
     * encloses the quotient rounded by this host operation. */
    const double value = (double)number.numerator / (double)number.denominator;
    enclosed.lower = number.denominator == 1 ? value : nextafter(value, -INFINITY);
    enclosed.upper = number.denominator == 1 ? value : nextafter(value, INFINITY);
    const double elapsed = now() - start;
    field_bench_require(enclosed.lower <= value && enclosed.upper >= value, "field baseline", "invalid enclosure");
    return elapsed;
}

static void field_benchmark_case(FieldOperation operation, MeshDomain domain, MeshGridBoundary boundary, size_t side,
                                 size_t axes, size_t rank, size_t taps, unsigned width, uint32_t seed)
{
    const bool stencil = operation < FILTER_CP_POINT, tt = operation == STENCIL_TT_POINT;
    const FieldBenchmarkRoute *route = &field_benchmark_routes[operation];
    const size_t operands = operation == STENCIL_TRACE ? 1 : 2;
    if (operation == STENCIL_RAYLEIGH || operation == STENCIL_TRACE) rank = 1;

    double start = now();
    FieldFixture fixture;
    field_fixture(&fixture, side, axes, rank, taps, width, seed, boundary);
    const double construction = now() - start;
    char label[256];
    snprintf(label, sizeof label, "field_ops operation=%s domain=%s boundary=%s axes=%zu shape=%zux%zux%zu"
             " points=%zu rank=%zu taps=%zu width=%u seed=%" PRIu32, field_operation_names[operation],
             domain == MESH_DOMAIN_Q ? "Q" : "interval-singletons", boundary == MESH_BOUNDARY_ZERO ? "zero" : "periodic",
             axes, fixture.length[0], fixture.length[1], axes > 2 ? fixture.length[2] : 1,
             fixture.points, rank, taps, width, seed);
    const size_t compact_bytes = sizeof fixture + rank * fixture.local * sizeof *fixture.factors +
                                 sizeof(FieldScalar) + CANONICAL_BYTES;
    /* The largest grid in this sweep is 1024 by 1025, and trace cases stop
     * well before that. These size products are representable on 32 bits. */
    const size_t cells = operation == STENCIL_TRACE ? fixture.points * fixture.points :
                         operation == FILTER_FIELD_SUM ? 3 * fixture.points : fixture.points;
    const size_t explicit_bytes = compact_bytes + cells * sizeof(int64_t);
    int64_t *dense = NULL;
    double explicit_construction = 0;
    if (explicit_bytes <= PROCESS_BYTES) {
        start = now();
        dense = malloc(cells * sizeof *dense);
        field_bench_require(dense != NULL, label, "explicit grid allocation");
        field_build_dense(&fixture, operation, dense);
        explicit_construction = now() - start;
    }

    start = now();
    uint64_t ranks[FIELD_AXES + 1];
    const size_t n = operands == 2 ? field_coefficient_count(&fixture, tt, ranks) : 0;
    MeshNumberInput *coefficients = n ? malloc(n * sizeof *coefficients) : NULL;
    uint32_t *limbs = n ? malloc(n * sizeof *limbs) : NULL;
    field_bench_require(!n || (coefficients && limbs), label, "typed coefficient allocation");
    if (tt) field_encode_tt(&fixture, domain, ranks, coefficients, limbs);
    else
        for (size_t i = 0; i < n; ++i)
            coefficients[i] = field_encode_number(domain, fixture.factors[i], &limbs[i]);
    MeshGridKernelAxis local[FIELD_AXES];
    MeshNumberInput weights[FIELD_AXES][FIELD_TAPS];
    uint32_t magnitudes[FIELD_AXES][FIELD_TAPS], one[FIELD_AXES];
    for (size_t a = 0; a < axes; ++a) {
        for (size_t i = 0; i < taps; ++i)
            weights[a][i] = field_encode_number(domain, fixture.weight[a][i], &magnitudes[a][i]);
        local[a] = (MeshGridKernelAxis){fixture.ids[a], fixture.dims[a], taps, fixture.offset[a], weights[a],
                                        field_encode_number(domain, 1, &one[a])};
    }
    const MeshGridKernelInput spec = {domain, boundary, axes, local};
    const size_t encoding_bytes = n * (sizeof *coefficients + sizeof *limbs) + sizeof local + sizeof weights +
                                  sizeof magnitudes + sizeof ranks + sizeof one;
    const double encoding = now() - start;
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    config.budget.live_bytes = PROCESS_BYTES;
    config.budget.resident_bytes = compact_bytes + encoding_bytes;
    MeshContext *ctx = NULL;
    CHECK(mesh_context_create(&config, &ctx));
    MeshPolicy policy = mesh_policy_default();
    if (domain == MESH_DOMAIN_INTERVAL) policy.precision = MESH_PRECISION_ENCLOSED;

    MeshValue *kernel = NULL, *source = NULL, *field = NULL;
    const size_t before_import = mesh_context_usage(ctx).charged_work;
    start = now();
    CHECK(mesh_value_import(ctx, stencil ? "linear.grid_stencil@1" : "signal.separable_kernel@1", &spec, sizeof spec, &kernel));
    if (tt) {
        const MeshTtInput data = {domain, fixture.ids, fixture.dims, ranks, axes, coefficients, n};
        CHECK(mesh_value_import(ctx, "function.tt@1", &data, sizeof data, &source));
    } else if (operands == 2) {
        const MeshCpInput data = {domain, fixture.ids, fixture.dims, axes, rank, coefficients, n};
        CHECK(mesh_value_import(ctx, "function.cp@1", &data, sizeof data, &source));
    }
    if (operation == FILTER_FIELD_SUM) {
        const MeshSeparableFieldInput wrapper = {source};
        CHECK(mesh_value_import(ctx, "field.separable_discrete@1", &wrapper, sizeof wrapper, &field));
    }
    const double import = now() - start;
    const size_t after_import = mesh_context_usage(ctx).charged_work;
    const MeshValue *in[] = {kernel, field ? field : source};
    const MeshAttr point = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {fixture.at, axes}};
    MeshRequest observer = route->observer;
    if (operation == STENCIL_CP_POINT || operation == STENCIL_TT_POINT || operation == FILTER_CP_POINT) {
        observer.attrs = &point;
        observer.attr_count = 1;
    }
    MeshGraph *graph = NULL;
    MeshPlan *plan = NULL;
    MeshNodeId roots[2], tmp, result;
    start = now();
    CHECK(mesh_graph_create(ctx, &graph));
    for (size_t i = 0; i < operands; ++i) CHECK(mesh_graph_input(graph, i, &roots[i]));
    CHECK(mesh_graph_add(graph, &route->main, roots, operands, &tmp));
    result = tmp;
    if (route->observer_pin) CHECK(mesh_graph_add(graph, &observer, &tmp, 1, &result));
    CHECK(mesh_graph_set_outputs(graph, &result, 1));
    const MeshApiStatus planned = mesh_plan_compile(ctx, graph, in, operands, &policy, &plan);
    if (planned != MESH_OK) fprintf(stderr, "%s\n", label);
    CHECK(planned);
    const double plan_time = now() - start;
    const size_t after_plan = mesh_context_usage(ctx).charged_work;
    mesh_graph_release(graph);
    MeshBlob explain = {0};
    CHECK(mesh_plan_explain(ctx, plan, &explain));
    printf("route=%s\n", (const char *)explain.data);
    mesh_blob_release(ctx, &explain);
    size_t stored = 0, kernel_bits = 0, source_bits = 0;
    for (size_t i = 0; i < operands; ++i) {
        MeshValueInfo info;
        CHECK(mesh_value_describe(in[i], &info));
        stored += info.stored_bytes;
        if (i) source_bits = info.coefficient_bits_upper;
        else kernel_bits = info.coefficient_bits_upper;
    }

    const FieldScalar expected = field_structured(&fixture, operation);
    char text[CANONICAL_BYTES];
    fraction_text(text, expected.numerator, expected.denominator);
    double conventional[REPS], enumeration[REPS], calls[FIELD_METHODS][REPS], decode[FIELD_METHODS][REPS];
    double conventional_decode[REPS], explicit_decode[REPS];
    size_t work[FIELD_METHODS] = {0}, decode_work[FIELD_METHODS] = {0};
    for (size_t rep = 0; rep < REPS; ++rep) {
        start = now();
        FieldScalar actual = field_structured(&fixture, operation);
        conventional[rep] = now() - start;
        field_bench_require(actual.numerator == expected.numerator && actual.denominator == expected.denominator,
                            label, "structured oracle mismatch");
        conventional_decode[rep] = field_baseline_decode(domain, actual, text);
        if (dense) {
            start = now();
            actual = field_dense_result(&fixture, operation, dense);
            enumeration[rep] = now() - start;
            field_bench_require(actual.numerator == expected.numerator && actual.denominator == expected.denominator,
                                label, "explicit baseline mismatch");
            explicit_decode[rep] = field_baseline_decode(domain, actual, text);
        }
        for (size_t method = 0; method < FIELD_METHODS; ++method) {
            MeshValue *out = NULL;
            const size_t before_work = mesh_context_usage(ctx).charged_work;
            start = now();
            if (method == 2) {
                CHECK(mesh_plan_run(ctx, plan, in, operands, &out, 1));
            } else {
                if (method == 0)
                    CHECK(mesh_call_specialist(ctx, route->main_pin, &route->main, in, operands, &policy, &out));
                else
                    CHECK(mesh_call(ctx, &route->main, in, operands, &policy, &out));
                if (route->observer_pin) {
                    MeshValue *intermediate = out;
                    const MeshValue *args[] = {intermediate};
                    if (method == 0)
                        CHECK(mesh_call_specialist(ctx, route->observer_pin, &observer, args, 1, &policy, &out));
                    else
                        CHECK(mesh_call(ctx, &observer, args, 1, &policy, &out));
                    mesh_value_release(intermediate);
                }
            }
            calls[method][rep] = now() - start;
            const size_t after_work = mesh_context_usage(ctx).charged_work;
            work[method] = after_work - before_work;
            decode[method][rep] = field_decode(ctx, out, domain, expected, label);
            decode_work[method] = mesh_context_usage(ctx).charged_work - after_work;
            mesh_value_release(out);
        }
    }
    const MeshAccounting usage = mesh_context_usage(ctx);
    const char *output = domain == MESH_DOMAIN_INTERVAL ? "interval_endpoints" :
                         expected.denominator == 1 ? "i64" : "canonical_Q";
    const size_t output_bytes = domain == MESH_DOMAIN_INTERVAL ? sizeof(MeshInterval) :
                                expected.denominator == 1 ? sizeof(int64_t) : strlen(text) + 1;
    printf("%s result=verified value=%s output=%s:1:%zu encoded_input_bytes=%zu declared_resident_bytes=%zu"
           " stored_bytes=%zu kernel_bits=%zu source_bits=%zu peak_bytes=%zu cap_bytes=%zu"
           " structured_required_bytes=%zu explicit_required_bytes=%zu"
           " input_construction_us=%.3f encode_us=%.3f import_us=%.3f plan_us=%.3f import_work=%zu plan_work=%zu"
           " direct_work=%zu routed_work=%zu reuse_work=%zu direct_decode_work=%zu routed_decode_work=%zu reuse_decode_work=%zu",
           label, text, output, output_bytes, encoding_bytes, config.budget.resident_bytes, stored, kernel_bits,
           source_bits, usage.peak_bytes,
           (size_t)PROCESS_BYTES, compact_bytes, explicit_bytes, construction * 1e6, encoding * 1e6, import * 1e6, plan_time * 1e6,
           after_import - before_import, after_plan - after_import, work[0], work[1], work[2],
           decode_work[0], decode_work[1], decode_work[2]);
    report("structured", conventional);
    if (domain == MESH_DOMAIN_INTERVAL || expected.denominator != 1) report("structured_decode", conventional_decode);
    if (dense) {
        printf(" explicit_construction_us=%.3f", explicit_construction * 1e6);
        report("enumeration", enumeration);
        if (domain == MESH_DOMAIN_INTERVAL || expected.denominator != 1) report("enumeration_decode", explicit_decode);
    } else {
        printf(" enumeration=refused_by_byte_cap");
    }
    const char *methods[] = {"direct", "routed", "reuse"};
    const char *decoding[] = {"direct_decode", "routed_decode", "reuse_decode"};
    for (size_t method = 0; method < FIELD_METHODS; ++method) {
        report(methods[method], calls[method]);
        report(decoding[method], decode[method]);
    }
    puts("");
    mesh_plan_release(plan);
    mesh_value_release(field);
    mesh_value_release(source);
    mesh_value_release(kernel);
    CHECK(mesh_context_destroy(ctx));
    free(limbs);
    free(coefficients);
    free(dense);
    free(fixture.factors);
}

static void benchmark_field_ops(void)
{
    const size_t sides[] = {4, 8, 16, 32, 128, 1024};
    const unsigned widths[] = {1, 8, 16};
    for (uint32_t seed = 1; seed <= 3; ++seed) {
        for (FieldOperation op = STENCIL_CP_POINT; op < FIELD_OPERATIONS; ++op) {
            for (size_t i = 0; i < sizeof sides / sizeof *sides; ++i) {
                if (op == STENCIL_TRACE && i > 3) break;
                field_benchmark_case(op, MESH_DOMAIN_INTERVAL, MESH_BOUNDARY_PERIODIC, sides[i], 2, 2, 3, 4, seed);
                if (SIZE_MAX > UINT32_MAX && i < 3)
                    field_benchmark_case(op, MESH_DOMAIN_Q, MESH_BOUNDARY_ZERO, sides[i], 2, 2, 3, 4, seed);
            }
            for (size_t taps = 1; taps <= FIELD_TAPS; taps += 2) {
                field_benchmark_case(op, MESH_DOMAIN_INTERVAL, MESH_BOUNDARY_ZERO, 8, 3, 2, taps, 4, seed);
                if (SIZE_MAX > UINT32_MAX)
                    field_benchmark_case(op, MESH_DOMAIN_Q, MESH_BOUNDARY_PERIODIC, 4, 3, 2, taps, 4, seed);
            }
            for (size_t i = 0; i < sizeof widths / sizeof *widths; ++i) {
                field_benchmark_case(op, MESH_DOMAIN_INTERVAL, MESH_BOUNDARY_PERIODIC, 8, 2, 1, 3, widths[i], seed);
                if (SIZE_MAX > UINT32_MAX)
                    field_benchmark_case(op, MESH_DOMAIN_Q, MESH_BOUNDARY_ZERO, 8, 2, 1, 3, widths[i], seed);
            }
            const bool rank_one = op == STENCIL_RAYLEIGH || op == STENCIL_TRACE;
            if (rank_one) {
                field_benchmark_case(op, MESH_DOMAIN_INTERVAL, MESH_BOUNDARY_PERIODIC, 8, 3, 1, 3, 4, seed);
            } else {
                for (size_t rank = 1; rank <= 4; rank *= 2) {
                    field_benchmark_case(op, MESH_DOMAIN_INTERVAL, MESH_BOUNDARY_PERIODIC, 8, 3, rank, 3, 4, seed);
                    if (SIZE_MAX > UINT32_MAX && rank != 2)
                        field_benchmark_case(op, MESH_DOMAIN_Q, MESH_BOUNDARY_PERIODIC, 4, 3, rank, 3, 4, seed);
                }
            }
            if (SIZE_MAX > UINT32_MAX)
                field_benchmark_case(op, MESH_DOMAIN_Q, MESH_BOUNDARY_ZERO, 4, 3, 2, 3, 4, seed);
            if (SIZE_MAX <= UINT32_MAX)
                field_benchmark_case(op, MESH_DOMAIN_Q, MESH_BOUNDARY_ZERO, 4, 2, 1, 1, 1, seed);
        }
    }
}
