#include <mesh/formats/expression.h>

enum { IAD_TERMS = 32, IAD_GROUPS = 8, IAD_INPUTS = IAD_TERMS + IAD_GROUPS,
       IAD_DEPTH = 12, IAD_NODES = IAD_INPUTS + 4 * IAD_TERMS + IAD_DEPTH, IAD_SCALE = 8 };
typedef enum { IAD_FORWARD, IAD_GRADIENT, IAD_VJP, IAD_OPERATIONS } IntervalAdOperation;

typedef struct { uint32_t lower, upper; } IntervalAdPositive;
typedef struct { int64_t lower, upper; } IntervalAdNumerators;

typedef struct {
    size_t terms, groups, depth;
    uint32_t weight[IAD_TERMS];
    unsigned denominator_exponent[IAD_GROUPS];
    IntervalAdPositive x[IAD_TERMS], dx[IAD_TERMS], minus_dy[IAD_GROUPS], cotangent;
    bool negative_cotangent;
} IntervalAdFixture;

static const struct {
    const char *name, *pin;
    MeshRequest request;
    size_t operands;
} interval_ad_operations[] = {
    {"forward", "S45.expression.forward.v1", {.operation_id = "calculus.directional_derivative"}, 3},
    {"gradient", "S46.expression.gradient.v1", {.operation_id = "calculus.gradient"}, 2},
    {"vjp", "S46.expression.vjp.interval.v1", {.operation_id = "calculus.vjp"}, 3},
};

static uint64_t interval_ad_endpoint(IntervalAdPositive interval, unsigned upper)
{
    return upper ? interval.upper : interval.lower;
}

static uint64_t interval_ad_weighted(uint64_t sum, uint64_t left, uint64_t right)
{
    if (left && right > ((uint64_t)INT64_MAX - sum) / left) exit(2);
    return sum + left * right;
}

static uint64_t interval_ad_dyadic(uint64_t value, unsigned scale, unsigned divisor_exponent)
{
    if (divisor_exponent > scale || scale - divisor_exponent >= 63 ||
        value > (uint64_t)INT64_MAX >> (scale - divisor_exponent)) exit(2);
    return value << (scale - divisor_exponent);
}

static void interval_ad_bound(IntervalAdNumerators *out, uint64_t magnitude, unsigned upper, bool negative)
{
    if ((upper != 0) != negative) out->upper = negative ? -(int64_t)magnitude : (int64_t)magnitude;
    else out->lower = negative ? -(int64_t)magnitude : (int64_t)magnitude;
}

/* F = 2^depth sum_i w_i*x_i/y_group(i), with nonnegative, independent boxes
 * for x, y, dx and -dy and strictly positive y. The JVP is a sum of the
 * nonnegative contributions w_i*dx_i/y and w_i*x_i*(-dy)/y^2, so its extrema
 * and the primal extrema use the same choices of all endpoints. Each
 * gradient magnitude is monotone with these choices as well. The cotangent
 * has a fixed sign and multiplies the gradient by an independent magnitude. */
static void interval_ad_conventional(const IntervalAdFixture *f, IntervalAdOperation operation, IntervalAdNumerators *out)
{
    const unsigned scale = IAD_SCALE + (unsigned)f->depth;
    const bool forward = operation == IAD_FORWARD;
    const bool negative_seed = operation == IAD_VJP && f->negative_cotangent;
    for (unsigned side = 0; side < 2; ++side) {
        uint64_t sums[IAD_GROUPS] = {0}, tangents[IAD_GROUPS] = {0};
        const uint64_t seed = operation == IAD_VJP ? interval_ad_endpoint(f->cotangent, side) : 1;
        for (size_t i = 0; i < f->terms; ++i) {
            const size_t g = i % f->groups;
            sums[g] = interval_ad_weighted(sums[g], f->weight[i], interval_ad_endpoint(f->x[i], side));
            if (forward) {
                tangents[g] = interval_ad_weighted(tangents[g], f->weight[i], interval_ad_endpoint(f->dx[i], side));
            } else {
                const unsigned reciprocal = f->denominator_exponent[g] + 1 - side;
                const uint64_t magnitude = interval_ad_dyadic(f->weight[i], scale, reciprocal);
                interval_ad_bound(&out[i], interval_ad_weighted(0, seed, magnitude), side, negative_seed);
            }
        }
        uint64_t primal = 0, tangent = 0;
        for (size_t g = 0; g < f->groups; ++g) {
            const unsigned reciprocal = f->denominator_exponent[g] + 1 - side;
            const uint64_t slope = interval_ad_dyadic(sums[g], scale, 2 * reciprocal);
            if (forward) {
                primal = interval_ad_weighted(primal, 1, interval_ad_dyadic(sums[g], scale, reciprocal));
                tangent = interval_ad_weighted(tangent, 1, interval_ad_dyadic(tangents[g], scale, reciprocal));
                tangent = interval_ad_weighted(tangent, slope, interval_ad_endpoint(f->minus_dy[g], side));
            } else {
                interval_ad_bound(&out[f->terms + g], interval_ad_weighted(0, seed, slope), side, !negative_seed);
            }
        }
        if (forward) {
            interval_ad_bound(&out[0], primal, side, false);
            interval_ad_bound(&out[1], tangent, side, false);
        }
    }
}

static void interval_ad_explicit(const IntervalAdFixture *f, IntervalAdOperation operation, uint64_t corners,
                                 size_t count, IntervalAdNumerators *out)
{
    const size_t inputs = f->terms + f->groups;
    const bool forward = operation == IAD_FORWARD;
    const unsigned scale = IAD_SCALE + (unsigned)f->depth;
    for (size_t i = 0; i < count; ++i) out[i] = (IntervalAdNumerators){INT64_MAX, INT64_MIN};
    for (uint64_t corner = 0; corner < corners; ++corner) {
        uint64_t result[IAD_INPUTS] = {0};
        for (size_t i = 0; i < f->terms; ++i) {
            const size_t g = i % f->groups, y = f->terms + g;
            const unsigned exponent = f->denominator_exponent[g] + (unsigned)((corner >> y) & 1u);
            const uint64_t x = interval_ad_endpoint(f->x[i], (unsigned)((corner >> i) & 1u));
            /* Differentiate each quotient at this single corner. Every use
             * of a shared denominator reads the same bit. */
            const uint64_t a = interval_ad_dyadic(f->weight[i], scale, exponent);
            const uint64_t b = interval_ad_dyadic(interval_ad_weighted(0, f->weight[i], x), scale, 2 * exponent);
            if (forward) {
                const uint64_t dx = interval_ad_endpoint(f->dx[i], (unsigned)((corner >> (inputs + i)) & 1u));
                const uint64_t minus_dy = interval_ad_endpoint(f->minus_dy[g], (unsigned)((corner >> (inputs + y)) & 1u));
                result[0] = interval_ad_weighted(result[0], a, x);
                result[1] = interval_ad_weighted(interval_ad_weighted(result[1], a, dx), b, minus_dy);
            } else {
                result[i] = a;
                result[y] = interval_ad_weighted(result[y], 1, b);
            }
        }
        const uint64_t seed = operation == IAD_VJP ? interval_ad_endpoint(f->cotangent, (unsigned)((corner >> inputs) & 1u)) : 1;
        for (size_t i = 0; i < count; ++i) {
            const bool negative = !forward && ((i >= f->terms) != (operation == IAD_VJP && f->negative_cotangent));
            const int64_t magnitude = (int64_t)interval_ad_weighted(0, result[i], seed);
            const int64_t value = negative ? -magnitude : magnitude;
            if (value < out[i].lower) out[i].lower = value;
            if (value > out[i].upper) out[i].upper = value;
        }
    }
}

static MeshInterval interval_ad_encode_result(IntervalAdNumerators exact)
{
    const int64_t largest = INT64_C(1) << 53;
    if (exact.lower < -largest || exact.upper > largest || exact.lower > exact.upper) exit(2);
    return (MeshInterval){ldexp((double)exact.lower, -IAD_SCALE), ldexp((double)exact.upper, -IAD_SCALE)};
}

static MeshInterval interval_ad_box(IntervalAdPositive source, bool negative)
{
    return negative ? (MeshInterval){-(double)source.upper, -(double)source.lower}
                    : (MeshInterval){(double)source.lower, (double)source.upper};
}

static size_t interval_ad_program(const IntervalAdFixture *f, bool grouped, MeshExpressionNode *nodes)
{
    const size_t n = f->terms + f->groups;
    for (size_t i = 0; i < n; ++i) nodes[i] = (MeshExpressionNode){.op = MESH_EXPR_INPUT, .slot = i};
    size_t used = n, contributions[IAD_TERMS], sums[IAD_GROUPS];
    for (size_t g = 0; g < f->groups; ++g) sums[g] = SIZE_MAX;
    for (size_t i = 0; i < f->terms; ++i) {
        const size_t g = i % f->groups, weight = used++;
        const double value = f->weight[i];
        nodes[weight] = (MeshExpressionNode){.op = MESH_EXPR_CONSTANT, .constant = {.interval = {value, value}}};
        const size_t product = used++;
        nodes[product] = (MeshExpressionNode){.op = MESH_EXPR_MULTIPLY, .left = weight, .right = i};
        if (grouped) {
            if (sums[g] == SIZE_MAX) sums[g] = product;
            else {
                const size_t next = used++;
                nodes[next] = (MeshExpressionNode){.op = MESH_EXPR_ADD, .left = sums[g], .right = product};
                sums[g] = next;
            }
        } else {
            contributions[i] = used++;
            nodes[contributions[i]] = (MeshExpressionNode){.op = MESH_EXPR_DIVIDE, .left = product, .right = f->terms + g};
        }
    }
    if (grouped) {
        for (size_t g = 0; g < f->groups; ++g) {
            contributions[g] = used++;
            nodes[contributions[g]] = (MeshExpressionNode){.op = MESH_EXPR_DIVIDE, .left = sums[g], .right = f->terms + g};
        }
    }
    const size_t addends = grouped ? f->groups : f->terms;
    size_t root = contributions[0];
    for (size_t i = 1; i < addends; ++i) {
        nodes[used] = (MeshExpressionNode){.op = MESH_EXPR_ADD, .left = root, .right = contributions[i]};
        root = used++;
    }
    for (size_t i = 0; i < f->depth; ++i) {
        nodes[used] = (MeshExpressionNode){.op = MESH_EXPR_ADD, .left = root, .right = root};
        root = used++;
    }
    if (used > IAD_NODES || root != used - 1) exit(2);
    return used;
}

static MeshApiStatus interval_ad_call(MeshContext *ctx, IntervalAdOperation operation, const MeshValue *const *inputs,
                                     const MeshPolicy *policy, bool pinned, MeshValue **out)
{
    const MeshRequest *request = &interval_ad_operations[operation].request;
    const size_t count = interval_ad_operations[operation].operands;
    if (pinned) return mesh_call_specialist(ctx, interval_ad_operations[operation].pin, request, inputs, count, policy, out);
    return mesh_call(ctx, request, inputs, count, policy, out);
}

static void interval_ad_decode(MeshContext *ctx, IntervalAdOperation operation, MeshValue *value, const uint64_t *labels,
                               size_t count, MeshInterval *out, const MeshPolicy *policy)
{
    if (operation != IAD_FORWARD) {
        MeshValueInfo info;
        CHECK(mesh_value_describe(value, &info));
        if (info.logical_axis_count != count || info.domain != MESH_DOMAIN_INTERVAL) exit(2);
    }
    for (size_t i = 0; i < count; ++i) {
        MeshValue *entry = NULL;
        if (operation == IAD_FORWARD) {
            CHECK(mesh_tuple_get(ctx, value, i, &entry));
        } else {
            MeshAxisGroup axis;
            CHECK(mesh_value_axis_group(value, "domain", i, &axis));
            if (axis.id_base != labels[i] || axis.count != 1) exit(2);
            const MeshValue *inputs[] = {value};
            const MeshAttr slot = {.key = "index", .kind = MESH_ATTR_U64, .as.u64 = i};
            const MeshRequest get = {"vector.entry", &slot, 1};
            CHECK(mesh_call_specialist(ctx, "mesh.vector.entry.v1", &get, inputs, 1, policy, &entry));
        }
        CHECK(mesh_value_get_interval(ctx, entry, &out[i]));
        mesh_value_release(entry);
    }
}

static double interval_ad_validate(MeshInterval actual, MeshInterval exact, double margin, const char *label, size_t index)
{
    const double excess = fmax(exact.lower - actual.lower, actual.upper - exact.upper);
    if (!isfinite(actual.lower) || !isfinite(actual.upper) || actual.lower > exact.lower || actual.upper < exact.upper ||
        excess > margin) {
        fprintf(stderr, "%s component %zu got [%a,%a] for exact [%a,%a] (excess margin %a)\n",
                label, index, actual.lower, actual.upper, exact.lower, exact.upper, margin);
        exit(2);
    }
    return excess;
}

static void interval_ad_refusals(MeshContext *ctx, IntervalAdOperation operation, const MeshValue *const *inputs,
                                const MeshPolicy *policy, const MeshNumericVectorInput *point, size_t pole_at, const char *label)
{
    MeshNumberInput pole[IAD_INPUTS];
    memcpy(pole, point->entries, point->length * sizeof *pole);
    pole[pole_at].interval = (MeshInterval){-1, 1};
    const MeshNumericVectorInput pole_point = {point->domain, point->length, point->axis_ids, pole};
    MeshValue *pole_value = NULL;
    CHECK(mesh_value_import(ctx, "vector.number@1", &pole_point, sizeof pole_point, &pole_value));
    MeshPolicy zero_tolerance = *policy;
    zero_tolerance.abs_tolerance = 0;
    const char *guards[] = {"pole", "zero_tolerance"};
    for (size_t guard = 0; guard < 2; ++guard) {
        const MeshValue *operands[] = {inputs[0], guard == 0 ? pole_value : inputs[1], inputs[2]};
        const MeshPolicy *request_policy = guard == 0 ? policy : &zero_tolerance;
        size_t work[2];
        for (size_t mode = 0; mode < 2; ++mode) {
            MeshValue *sentinel = pole_value, *result = sentinel;
            const MeshAccounting before = mesh_context_usage(ctx);
            const MeshApiStatus status = interval_ad_call(ctx, operation, operands, request_policy, mode == 0, &result);
            const MeshAccounting after = mesh_context_usage(ctx);
            if (status != MESH_GUARANTEE || result != sentinel || after.live_bytes != before.live_bytes ||
                after.emitted_bytes != before.emitted_bytes || after.charged_work < before.charged_work) {
                fprintf(stderr, "%s %s guard via %s: %s (%s)\n", label, guards[guard], mode ? "router" : "pin",
                        mesh_status_string(status), mesh_context_diagnostic(ctx).message);
                exit(2);
            }
            work[mode] = after.charged_work - before.charged_work;
        }
        printf("interval_ad_refusal %s guard=%s direct=guarantee routed=guarantee direct_work=%zu routed_work=%zu\n",
               label, guards[guard], work[0], work[1]);
    }
    mesh_value_release(pole_value);
}

static void interval_ad_compare(const IntervalAdFixture *f, IntervalAdOperation operation, const MeshExpressionInput *program,
                                const MeshNumericVectorInput *point, const MeshNumericVectorInput *direction,
                                const char *label, double construction, double encoding, bool check_guards)
{
    const size_t n = f->terms + f->groups, operands = interval_ad_operations[operation].operands;
    const size_t count = operation == IAD_FORWARD ? 2 : n;
    const size_t corner_bits = n + (operation == IAD_FORWARD ? n : operation == IAD_VJP ? 1 : 0);
    const uint64_t corners = corner_bits < 64 ? UINT64_C(1) << corner_bits : 0;
    const bool enumerate = corners && corners <= UINT64_C(65536) / f->terms;
    const size_t encoded_bytes = program->node_count * sizeof *program->nodes + n * (sizeof *point->entries + sizeof *point->axis_ids) +
                                 (operation == IAD_FORWARD ? n * sizeof *direction->entries : operation == IAD_VJP ? sizeof(MeshInterval) : 0);
    const size_t output_bytes = count * sizeof(MeshInterval);
    const size_t conventional_payload = sizeof *f + 2 * IAD_GROUPS * sizeof(uint64_t) + count * sizeof(IntervalAdNumerators) + output_bytes;
    const size_t explicit_payload = sizeof *f + IAD_INPUTS * sizeof(uint64_t) + count * sizeof(IntervalAdNumerators) + output_bytes;
    if (conventional_payload > PROCESS_BYTES || (enumerate && explicit_payload > PROCESS_BYTES)) exit(2);

    IntervalAdNumerators expected[IAD_INPUTS];
    MeshInterval exact[IAD_INPUTS];
    double margin[IAD_INPUTS], max_width = 0;
    uint64_t checksum = 0;
    interval_ad_conventional(f, operation, expected);
    for (size_t i = 0; i < count; ++i) {
        exact[i] = interval_ad_encode_result(expected[i]);
        margin[i] = fmax(fabs(exact[i].lower), fabs(exact[i].upper)) * 0x1p-39;
        max_width = fmax(max_width, (exact[i].upper - exact[i].lower) + 2 * margin[i]);
        checksum = (checksum * 31 + (uint64_t)expected[i].lower) * 31 + (uint64_t)expected[i].upper;
    }
    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_ENCLOSED;
    policy.use_abs_tolerance = true;
    policy.abs_tolerance = nextafter(max_width, INFINITY);

    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = SIZE_MAX / 2;
    cfg.budget.live_bytes = PROCESS_BYTES;
    cfg.budget.resident_bytes = sizeof *f + encoded_bytes + output_bytes;
    cfg.budget.max_coefficient_bits = 64;
    MeshContext *ctx = NULL;
    MeshValue *model = NULL, *x = NULL, *seed = NULL;
    CHECK(mesh_context_create(&cfg, &ctx));
    double begin = now();
    CHECK(mesh_value_import(ctx, "expression.dag@1", program, sizeof *program, &model));
    CHECK(mesh_value_import(ctx, "vector.number@1", point, sizeof *point, &x));
    if (operation == IAD_FORWARD) {
        CHECK(mesh_value_import(ctx, "vector.number@1", direction, sizeof *direction, &seed));
    } else if (operation == IAD_VJP) {
        const MeshInterval cotangent = interval_ad_box(f->cotangent, f->negative_cotangent);
        CHECK(mesh_value_import(ctx, "scalar.interval@1", &cotangent, sizeof cotangent, &seed));
    }
    const double importing = now() - begin;
    const size_t import_work = mesh_context_usage(ctx).charged_work;
    const MeshValue *inputs[] = {model, x, seed};
    MeshGraph *graph = NULL;
    MeshPlan *plan = NULL;
    MeshNodeId slots[3], output;
    begin = now();
    CHECK(mesh_graph_create(ctx, &graph));
    for (size_t i = 0; i < operands; ++i) CHECK(mesh_graph_input(graph, i, &slots[i]));
    CHECK(mesh_graph_add(graph, &interval_ad_operations[operation].request, slots, operands, &output));
    CHECK(mesh_graph_set_outputs(graph, &output, 1));
    CHECK(mesh_plan_compile(ctx, graph, inputs, operands, &policy, &plan));
    const double planning = now() - begin;
    const size_t plan_work = mesh_context_usage(ctx).charged_work - import_work;
    MeshBlob explain = {0};
    CHECK(mesh_plan_explain(ctx, plan, &explain));
    printf("route=%s\n", (const char *)explain.data);
    mesh_blob_release(ctx, &explain);
    size_t stored_bytes = 0;
    for (size_t i = 0; i < operands; ++i) {
        MeshValueInfo info;
        CHECK(mesh_value_describe(inputs[i], &info));
        if (info.domain != MESH_DOMAIN_INTERVAL || info.coefficient_bits_upper != 64) exit(2);
        stored_bytes += info.stored_bytes;
    }

    double structured[REPS], structured_encoding[REPS], explicit_time[REPS], explicit_encoding[REPS];
    double timings[3][REPS], decoding[3][REPS], max_relative_excess = 0;
    size_t work[3] = {0}, decode_work[3] = {0};
    for (size_t rep = 0; rep < REPS; ++rep) {
        IntervalAdNumerators answer[IAD_INPUTS];
        MeshInterval materialized[IAD_INPUTS];
        begin = now();
        interval_ad_conventional(f, operation, answer);
        structured[rep] = now() - begin;
        begin = now();
        for (size_t i = 0; i < count; ++i) materialized[i] = interval_ad_encode_result(answer[i]);
        structured_encoding[rep] = now() - begin;
        for (size_t i = 0; i < count; ++i) {
            if (materialized[i].lower != exact[i].lower || materialized[i].upper != exact[i].upper) exit(2);
        }
        if (enumerate) {
            begin = now();
            interval_ad_explicit(f, operation, corners, count, answer);
            explicit_time[rep] = now() - begin;
            begin = now();
            for (size_t i = 0; i < count; ++i) materialized[i] = interval_ad_encode_result(answer[i]);
            explicit_encoding[rep] = now() - begin;
            for (size_t i = 0; i < count; ++i) {
                if (materialized[i].lower != exact[i].lower || materialized[i].upper != exact[i].upper) exit(2);
            }
        }
        for (size_t method = 0; method < 3; ++method) {
            MeshValue *value = NULL;
            const size_t before = mesh_context_usage(ctx).charged_work;
            begin = now();
            const MeshApiStatus status = method == 2 ? mesh_plan_run(ctx, plan, inputs, operands, &value, 1)
                                                    : interval_ad_call(ctx, operation, inputs, &policy, method == 0, &value);
            timings[method][rep] = now() - begin;
            if (status != MESH_OK)
                fprintf(stderr, "%s: %s (%s)\n", label, mesh_status_string(status), mesh_context_diagnostic(ctx).message);
            CHECK(status);
            const size_t call_work = mesh_context_usage(ctx).charged_work;
            work[method] = call_work - before;
            begin = now();
            interval_ad_decode(ctx, operation, value, point->axis_ids, count, materialized, &policy);
            decoding[method][rep] = now() - begin;
            decode_work[method] = mesh_context_usage(ctx).charged_work - call_work;
            for (size_t i = 0; i < count; ++i) {
                const double excess = interval_ad_validate(materialized[i], exact[i], margin[i], label, i);
                const double magnitude = fmax(fabs(exact[i].lower), fabs(exact[i].upper));
                max_relative_excess = fmax(max_relative_excess, magnitude > 0 ? excess / magnitude : 0);
            }
            mesh_value_release(value);
        }
    }
    const size_t peak = mesh_context_usage(ctx).peak_bytes;
    if (peak > cfg.budget.live_bytes) exit(2);
    printf("%s result=verified encoded_input_bytes=%zu stored_bytes=%zu peak_bytes=%zu cap_bytes=%zu "
           "structured_payload_bytes=%zu explicit_payload_bytes=%zu output=%zu_interval:%zu checksum=%" PRIu64
           " corner_bits=%zu abs_tolerance=%a max_relative_excess=%a construction_us=%.3f encode_us=%.3f import_us=%.3f plan_us=%.3f"
           " import_work=%zu plan_work=%zu direct_work=%zu routed_work=%zu reuse_work=%zu"
           " direct_decode_work=%zu routed_decode_work=%zu reuse_decode_work=%zu",
           label, encoded_bytes, stored_bytes, peak, (size_t)PROCESS_BYTES, conventional_payload, explicit_payload, count,
           output_bytes, checksum, corner_bits, policy.abs_tolerance, max_relative_excess, construction * 1e6, encoding * 1e6,
           importing * 1e6, planning * 1e6, import_work, plan_work, work[0], work[1], work[2], decode_work[0], decode_work[1], decode_work[2]);
    report("structured", structured);
    report("structured_encode", structured_encoding);
    if (enumerate) {
        report("enumeration", explicit_time);
        report("enumeration_encode", explicit_encoding);
    } else printf(" enumeration=not_run_analytic_2^%zu_corners", corner_bits);
    const char *methods[] = {"direct", "routed", "reuse"}, *decodes[] = {"direct_decode", "routed_decode", "reuse_decode"};
    for (size_t method = 0; method < 3; ++method) {
        report(methods[method], timings[method]);
        report(decodes[method], decoding[method]);
    }
    puts("");
    if (check_guards) interval_ad_refusals(ctx, operation, inputs, &policy, point, f->terms, label);
    mesh_plan_release(plan);
    mesh_graph_release(graph);
    mesh_value_release(seed);
    mesh_value_release(x);
    mesh_value_release(model);
    CHECK(mesh_context_destroy(ctx));
}

static IntervalAdPositive interval_ad_random_box(uint32_t *state, unsigned span)
{
    const uint32_t lower = 1 + (matrix_word(state) >> 8) % 4;
    return (IntervalAdPositive){lower, lower + span};
}

static void interval_ad_case(size_t terms, size_t groups, size_t depth, unsigned width, unsigned span, bool grouped,
                             uint32_t seed, bool check_guards)
{
    if (terms < 2 || terms > IAD_TERMS || !groups || groups > IAD_GROUPS || groups > terms || depth > IAD_DEPTH ||
        !width || width > 24 || !span || span > 4) exit(2);
    const double start = now();
    IntervalAdFixture fixture = {.terms = terms, .groups = groups, .depth = depth, .negative_cotangent = seed == 2};
    uint32_t state = seed;
    const size_t wide = (matrix_word(&state) >> 8) % terms;
    const uint32_t leading = UINT32_C(1) << (width - 1);
    for (size_t i = 0; i < terms; ++i) {
        const uint32_t random = matrix_word(&state) >> 8;
        fixture.weight[i] = i == wide ? leading + random % leading : width == 1 ? 1 : 1 + random % 3;
        fixture.x[i] = interval_ad_random_box(&state, span);
        fixture.dx[i] = interval_ad_random_box(&state, span);
    }
    for (size_t g = 0; g < groups; ++g) {
        fixture.denominator_exponent[g] = (matrix_word(&state) >> 8) % 4;
        fixture.minus_dy[g] = interval_ad_random_box(&state, span);
    }
    fixture.cotangent = interval_ad_random_box(&state, span);
    const double construction = now() - start;
    const double encode_start = now();
    const size_t n = terms + groups;
    uint64_t labels[IAD_INPUTS];
    MeshNumberInput point[IAD_INPUTS] = {0}, direction[IAD_INPUTS] = {0};
    MeshExpressionNode nodes[IAD_NODES];
    for (size_t i = 0; i < n; ++i) labels[i] = 211 + 5 * (n - 1 - i);
    for (size_t i = 0; i < terms; ++i) {
        point[i].interval = interval_ad_box(fixture.x[i], false);
        direction[i].interval = interval_ad_box(fixture.dx[i], false);
    }
    for (size_t g = 0; g < groups; ++g) {
        const int exponent = (int)fixture.denominator_exponent[g];
        point[terms + g].interval = (MeshInterval){ldexp(1, exponent), ldexp(1, exponent + 1)};
        direction[terms + g].interval = interval_ad_box(fixture.minus_dy[g], true);
    }
    const size_t node_count = interval_ad_program(&fixture, grouped, nodes);
    const MeshExpressionInput program = {MESH_DOMAIN_INTERVAL, n, node_count, node_count - 1, labels, nodes};
    const MeshNumericVectorInput x = {MESH_DOMAIN_INTERVAL, n, labels, point}, dx = {MESH_DOMAIN_INTERVAL, n, labels, direction};
    const double encoding = now() - encode_start;
    for (IntervalAdOperation operation = IAD_FORWARD; operation < IAD_OPERATIONS; ++operation) {
        char label[206];
        snprintf(label, sizeof label,
                 "interval_ad op=%s terms=%zu groups=%zu layout=%s nodes=%zu depth=%zu coeff_width=%u span=%u seed=%u cotangent=%s",
                 interval_ad_operations[operation].name, terms, groups, grouped ? "grouped" : "per_term", node_count,
                 depth, width, span, (unsigned)seed, fixture.negative_cotangent ? "negative" : "positive");
        interval_ad_compare(&fixture, operation, &program, &x, &dx, label, construction, encoding, check_guards);
    }
}

static void run_interval_ad_comparisons(void)
{
    const size_t dimensions[][2] = {{2, 1}, {4, 2}, {8, 2}, {16, 4}, {32, 8}};
    const size_t groups[] = {1, 4, 8}, depths[] = {1, 4, 8, 12};
    const unsigned widths[] = {5, 12, 24}, spans[] = {2, 4};
    const size_t grouped_dimensions[][2] = {{4, 2}, {8, 2}, {32, 8}};
    for (uint32_t seed = 1; seed <= 3; ++seed) {
        for (size_t i = 0; i < sizeof dimensions / sizeof *dimensions; ++i)
            interval_ad_case(dimensions[i][0], dimensions[i][1], 0, 1, 1, false, seed, i == 0);
        for (size_t i = 0; i < sizeof groups / sizeof *groups; ++i)
            interval_ad_case(8, groups[i], 0, 1, 1, false, seed, false);
        for (size_t i = 0; i < sizeof depths / sizeof *depths; ++i)
            interval_ad_case(4, 2, depths[i], 1, 1, false, seed, false);
        for (size_t i = 0; i < sizeof widths / sizeof *widths; ++i)
            interval_ad_case(4, 2, 0, widths[i], 1, false, seed, false);
        for (size_t i = 0; i < sizeof spans / sizeof *spans; ++i)
            interval_ad_case(4, 2, 0, 1, spans[i], false, seed, false);
        for (size_t i = 0; i < sizeof grouped_dimensions / sizeof *grouped_dimensions; ++i)
            interval_ad_case(grouped_dimensions[i][0], grouped_dimensions[i][1], 0, 1, 1, true, seed, false);
    }
}
