#ifndef MESH_COMPARATIVE_LEGACY_PROBABILITY_INCLUDED
#define MESH_COMPARATIVE_LEGACY_PROBABILITY_INCLUDED

#include <mesh/formats/legacy.h>
#include <float.h>
#include <math.h>

enum { LP_CASE_BYTES = 8 * 1024 * 1024, LP_EXPLICIT_TRIALS = 65536, LP_OUTCOME_TRIALS = 12 };
typedef enum { LP_REGULAR, LP_RARE, LP_FAIR, LP_DETERMINISTIC } LpShape;

typedef struct {
    size_t groups;
    uint64_t trials;
    double bias;
    const MeshGroupedBernoulli *moments;
    const MeshProbabilityGroup *parity;
} LpFixture;

typedef struct { double *probabilities, *weights; } LpTrials;
typedef struct { long double sum, correction; } LpSum;
typedef struct { long double result[2], scale[2]; } LpAnswer;

static void lp_add(LpSum *acc, long double term)
{
    const long double sum = acc->sum + term;
    acc->correction += fabsl(acc->sum) >= fabsl(term) ? (acc->sum - sum) + term : (term - sum) + acc->sum;
    acc->sum = sum;
}

static LpAnswer lp_grouped_moments(const LpFixture *f)
{
    LpSum mean = {f->bias, 0}, variance = {0};
    long double absolute = fabsl(f->bias);
    for (size_t i = 0; i < f->groups; ++i) {
        const MeshGroupedBernoulli group = f->moments[i];
        const long double p = group.probability, w = group.weight;
        const long double expected = (long double)group.count * (p * w);
        lp_add(&mean, expected);
        lp_add(&variance, (long double)group.count * ((w * w) * p * (1 - p)));
        absolute += fabsl(expected);
    }
    const long double v = variance.sum + variance.correction;
    return (LpAnswer){{mean.sum + mean.correction, v}, {absolute, v}};
}

/* The parity characteristic product has sign (-1)^b, where b counts
 * above-half probabilities of odd multiplicity. Its logarithmic magnitude
 * lets the baseline use expm1 to avoid subtracting neighboring numbers. */
static LpAnswer lp_grouped_parity(const LpFixture *f)
{
    long double odd;
    if (f->trials <= 1) {
        odd = f->trials ? f->parity[0].probability : 0;
    } else {
        bool negative = false;
        LpSum log_product = {0};
        for (size_t i = 0; i < f->groups; ++i) {
            const MeshProbabilityGroup group = f->parity[i];
            if (!group.count)
                continue;
            const long double p = group.probability;
            if (p == 0.5L)
                return (LpAnswer){{0.5L, 0}, {0.5L, 0}};
            negative ^= p > 0.5L && (group.count & 1u);
            const long double q = p > 0.5L ? 1 - p : p;
            if (q)
                lp_add(&log_product, (long double)group.count * log1pl(-2 * q));
        }
        const long double minority = -0.5L * expm1l(log_product.sum + log_product.correction);
        odd = negative ? 1 - minority : minority;
    }
    return (LpAnswer){{odd, 0}, {odd, 0}};
}

static void lp_expand_trials(const LpFixture *f, const LpTrials *trials)
{
    size_t at = 0;
    for (size_t i = 0; i < f->groups; ++i) {
        const uint64_t count = f->parity ? f->parity[i].count : f->moments[i].count;
        const double probability = f->parity ? f->parity[i].probability : f->moments[i].probability;
        const double weight = f->parity ? 1 : f->moments[i].weight;
        for (uint64_t j = 0; j < count; ++j) {
            trials->probabilities[at] = probability;
            if (trials->weights)
                trials->weights[at] = weight;
            ++at;
        }
    }
    if (at != f->trials)
        exit(2);
}

static long double lp_outcome(const LpTrials *trials, size_t count, uint64_t assignment, long double *score)
{
    long double mass = 1;
    for (size_t i = 0; i < count; ++i) {
        const long double p = trials->probabilities[i];
        if ((assignment >> i) & 1u) {
            *score += trials->weights ? trials->weights[i] : 1;
            mass *= p;
        } else {
            mass *= 1 - p;
        }
    }
    return mass;
}

static LpAnswer lp_outcomes(const LpFixture *f, const LpTrials *trials)
{
    const size_t count = (size_t)f->trials;
    const uint64_t outcomes = UINT64_C(1) << count;
    LpSum total = {0}, first = {0}, variance = {0};
    for (uint64_t assignment = 0; assignment < outcomes; ++assignment) {
        long double score = f->bias;
        const long double mass = lp_outcome(trials, count, assignment, &score);
        lp_add(&total, mass);
        if (f->parity)
            lp_add(&first, ((unsigned)score & 1u) ? mass : 0);
        else
            lp_add(&first, mass * score);
    }
    if (fabsl((total.sum + total.correction) - 1) > 16 * LDBL_EPSILON * (count + 1))
        exit(2);
    const long double mean = first.sum + first.correction;
    if (!f->parity)
        for (uint64_t assignment = 0; assignment < outcomes; ++assignment) {
            long double score = f->bias;
            const long double mass = lp_outcome(trials, count, assignment, &score);
            const long double residual = score - mean;
            lp_add(&variance, mass * residual * residual);
        }
    return (LpAnswer){{mean, variance.sum + variance.correction}, {0, 0}};
}

static LpAnswer lp_expanded_scan(const LpFixture *f, const LpTrials *trials)
{
    if (f->parity) {
        long double odd = 0;
        bool flip = false;
        for (size_t i = 0; i < f->trials; ++i) {
            const long double p = trials->probabilities[i];
            const long double minority = p > 0.5L ? 1 - p : p;
            flip ^= p > 0.5L;
            odd = odd * (1 - minority) + (1 - odd) * minority;
        }
        return (LpAnswer){{flip ? 1 - odd : odd, 0}, {0, 0}};
    }
    LpSum mean = {f->bias, 0}, variance = {0};
    for (size_t i = 0; i < f->trials; ++i) {
        const long double p = trials->probabilities[i], w = trials->weights[i];
        lp_add(&mean, p * w);
        lp_add(&variance, (p * w) * ((1 - p) * w));
    }
    return (LpAnswer){{mean.sum + mean.correction, variance.sum + variance.correction}, {0, 0}};
}

static MeshInterval lp_reference_interval(long double expected, long double scale, size_t steps, bool nonnegative,
                                          bool probability)
{
    const long double radius = (32.0L + 8.0L * steps) * LDBL_EPSILON * scale;
    const long double lo = expected - radius, hi = expected + radius;
    const double lower = (double)lo, upper = (double)hi;
    return (MeshInterval){
        nonnegative && lower <= 0 ? 0 : (long double)lower > lo ? nextafter(lower, -INFINITY) : lower,
        probability && upper >= 1 ? 1 : (long double)upper < hi ? nextafter(upper, INFINITY) : upper,
    };
}

static double lp_check_enclosure(MeshInterval value, long double expected, long double scale, size_t groups,
                                 bool nonnegative, bool probability)
{
    const double width = value.upper - value.lower;
    const long double limit = 256.0L * DBL_EPSILON * (groups + 1) * scale;
    if (!isfinite(value.lower) || !isfinite(value.upper) || value.lower > expected || value.upper < expected ||
        width > limit || (nonnegative && value.lower < 0) || (probability && value.upper > 1)) {
        fprintf(stderr, "probability enclosure [%.17g, %.17g] for %.21Lg (width limit %.5Lg)\n",
                value.lower, value.upper, expected, limit);
        exit(2);
    }
    return width;
}

static uint64_t lp_random(uint32_t *state)
{
    const uint64_t high = matrix_word(state);
    return (high << 32) | matrix_word(state);
}

static double lp_probability(uint32_t *state, unsigned bits, LpShape shape, size_t group)
{
    const uint64_t random = lp_random(state), denominator = UINT64_C(1) << bits;
    if (shape == LP_FAIR)
        return 0.5;
    if (shape == LP_DETERMINISTIC)
        return (double)(random & 1u);
    const uint64_t upper = denominator / 2 - 1, rare_limit = upper > 3 ? 3 : upper;
    const uint64_t q = 1 + (random >> 5) % (shape == LP_RARE ? rare_limit : upper);
    const uint64_t numerator = (group + (random >> 63)) & 1u ? denominator - q : q;
    return ldexp((double)numerator, -(int)bits);
}

static void lp_case(bool parity, size_t groups, uint64_t repeats, unsigned probability_bits, unsigned weight_bits,
                    LpShape shape, uint32_t seed)
{
    if (groups && repeats > UINT64_MAX / groups)
        exit(2);
    const uint64_t trials = repeats * groups;
    const size_t source_bytes = groups * (parity ? sizeof(MeshProbabilityGroup) : sizeof(MeshGroupedBernoulli));
    const size_t outputs = parity ? 1 : 2;
    const double bias = parity || repeats > (UINT64_C(1) << 32) ? 0 : (double)((int)seed - 2) / 8;
    uint32_t random = seed;
    double t0 = now();
    MeshGroupedBernoulli *weighted = parity ? NULL : malloc(source_bytes);
    MeshProbabilityGroup *unweighted = parity ? malloc(source_bytes) : NULL;
    if (parity ? !unweighted : !weighted)
        exit(1);
    size_t above_half = 0, negative_weights = 0;
    const uint32_t high = weight_bits ? UINT32_C(1) << (weight_bits - 1) : 1;
    for (size_t i = 0; i < groups; ++i) {
        const double p = lp_probability(&random, probability_bits, shape, i);
        above_half += p > 0.5;
        if (parity) {
            unweighted[i] = (MeshProbabilityGroup){repeats, p};
        } else {
            const uint32_t word = matrix_word(&random);
            const uint32_t magnitude = high | ((word >> 4) & (high - 1));
            const double w = ldexp((double)magnitude, -3);
            const bool negative = ((word >> 31) + i + seed) & 1u;
            negative_weights += negative;
            weighted[i] = (MeshGroupedBernoulli){repeats, negative ? -w : w, p};
        }
    }
    const double construction = now() - t0;
    const LpFixture fixture = {groups, trials, bias, weighted, unweighted};
    const MeshGroupedBernoulliInput moments = {bias, weighted, groups};
    const MeshProbabilityModel model = {unweighted, groups};
    const bool explicit_runs = trials <= LP_EXPLICIT_TRIALS;
    const bool full_distribution = trials <= LP_OUTCOME_TRIALS;
    const size_t baseline_bytes = source_bytes + outputs * sizeof(MeshInterval);
    const size_t trial_bytes = explicit_runs ? (size_t)trials * (parity ? 1 : 2) * sizeof(double) : 0;
    const size_t explicit_bytes = explicit_runs ? baseline_bytes + trial_bytes : 0;
    if (baseline_bytes >= LP_CASE_BYTES || explicit_bytes >= LP_CASE_BYTES)
        exit(2);
    MeshConfig config = mesh_config_default();
    config.budget.live_bytes = LP_CASE_BYTES - source_bytes;
    config.budget.work_units = SIZE_MAX <= UINT32_MAX ? SIZE_MAX : SIZE_MAX / 4;
    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_ENCLOSED;
    MeshContext *ctx = NULL;
    MeshValue *input = NULL;
    CHECK(mesh_context_create(&config, &ctx));
    t0 = now();
    if (parity)
        CHECK(mesh_value_import(ctx, "legacy.parity_groups@1", &model, sizeof model, &input));
    else
        CHECK(mesh_value_import(ctx, "legacy.fp_groups@1", &moments, sizeof moments, &input));
    const double imported = now() - t0;
    const size_t import_work = mesh_context_usage(ctx).charged_work;
    MeshValueInfo info;
    CHECK(mesh_value_describe(input, &info));
    const MeshRequest request = {parity ? "distribution.parity_odd" : "distribution.moments12", NULL, 0};
    const char *pin = parity ? "S05.parity.v1" : "S02.moments.v1";
    const MeshValue *args[] = {input};
    MeshGraph *graph = NULL;
    MeshPlan *plan = NULL;
    MeshNodeId slot, root;
    t0 = now();
    CHECK(mesh_graph_create(ctx, &graph));
    CHECK(mesh_graph_input(graph, 0, &slot));
    CHECK(mesh_graph_add(graph, &request, &slot, 1, &root));
    CHECK(mesh_graph_set_outputs(graph, &root, 1));
    CHECK(mesh_plan_compile(ctx, graph, args, 1, &policy, &plan));
    const double planning = now() - t0;
    const size_t plan_work = mesh_context_usage(ctx).charged_work - import_work;
    MeshBlob explanation = {0};
    CHECK(mesh_plan_explain(ctx, plan, &explanation));
    printf("route=%s\n", (const char *)explanation.data);
    mesh_blob_release(ctx, &explanation);

    const LpAnswer reference = parity ? lp_grouped_parity(&fixture) : lp_grouped_moments(&fixture);
    double conventional[REPS], conventional_decode[REPS], explicit_construct[REPS], explicit_t[REPS], explicit_decode[REPS];
    double calls[3][REPS], decodes[3][REPS], max_width[2] = {0};
    size_t work[3] = {0}, emitted[3] = {0};
    for (size_t rep = 0; rep < REPS; ++rep) {
        t0 = now();
        const LpAnswer grouped = parity ? lp_grouped_parity(&fixture) : lp_grouped_moments(&fixture);
        conventional[rep] = now() - t0;
        t0 = now();
        MeshInterval boxes[2];
        for (size_t j = 0; j < outputs; ++j)
            boxes[j] = lp_reference_interval(grouped.result[j], grouped.scale[j], groups, parity || j != 0, parity);
        conventional_decode[rep] = now() - t0;
        for (size_t j = 0; j < outputs; ++j)
            (void)lp_check_enclosure(boxes[j], reference.result[j], reference.scale[j], groups, parity || j != 0, parity);

        if (explicit_runs) {
            t0 = now();
            double *storage = malloc(trial_bytes);
            if (!storage)
                exit(1);
            const LpTrials expanded = {storage, parity ? NULL : storage + trials};
            lp_expand_trials(&fixture, &expanded);
            explicit_construct[rep] = now() - t0;
            t0 = now();
            const LpAnswer explicit_value = full_distribution ? lp_outcomes(&fixture, &expanded) : lp_expanded_scan(&fixture, &expanded);
            explicit_t[rep] = now() - t0;
            t0 = now();
            for (size_t j = 0; j < outputs; ++j)
                boxes[j] = lp_reference_interval(explicit_value.result[j], reference.scale[j], (size_t)trials,
                                                  parity || j != 0, parity);
            explicit_decode[rep] = now() - t0;
            for (size_t j = 0; j < outputs; ++j) {
                const long double slack = 64 * LDBL_EPSILON * (trials + 1) * reference.scale[j];
                if (fabsl(explicit_value.result[j] - reference.result[j]) > slack) {
                    fprintf(stderr, "grouped %s disagrees with explicit %s at %" PRIu64 " trials: %.21Lg vs %.21Lg\n",
                            parity ? "parity" : "moments", full_distribution ? "outcomes" : "scan", trials,
                            reference.result[j], explicit_value.result[j]);
                    exit(2);
                }
                if (boxes[j].lower > reference.result[j] || boxes[j].upper < reference.result[j] ||
                    boxes[j].lower > explicit_value.result[j] || boxes[j].upper < explicit_value.result[j])
                    exit(2);
            }
            free(storage);
        }
        for (size_t method = 0; method < 3; ++method) {
            const MeshAccounting before = mesh_context_usage(ctx);
            MeshValue *result = NULL;
            t0 = now();
            if (method == 0)
                CHECK(mesh_call_specialist(ctx, pin, &request, args, 1, &policy, &result));
            else if (method == 1)
                CHECK(mesh_call(ctx, &request, args, 1, &policy, &result));
            else
                CHECK(mesh_plan_run(ctx, plan, args, 1, &result, 1));
            calls[method][rep] = now() - t0;
            work[method] = mesh_context_usage(ctx).charged_work - before.charged_work;
            t0 = now();
            if (parity) {
                CHECK(mesh_value_get_interval(ctx, result, &boxes[0]));
            } else {
                for (size_t j = 0; j < outputs; ++j) {
                    MeshValue *scalar = NULL;
                    CHECK(mesh_tuple_get(ctx, result, j, &scalar));
                    CHECK(mesh_value_get_interval(ctx, scalar, &boxes[j]));
                    mesh_value_release(scalar);
                }
            }
            decodes[method][rep] = now() - t0;
            emitted[method] = mesh_context_usage(ctx).emitted_bytes - before.emitted_bytes;
            for (size_t j = 0; j < outputs; ++j) {
                const double width = lp_check_enclosure(boxes[j], reference.result[j], reference.scale[j], groups,
                                                       parity || j != 0, parity);
                if (width > max_width[j])
                    max_width[j] = width;
            }
            mesh_value_release(result);
        }
    }
    const MeshAccounting stats = mesh_context_usage(ctx);
    if (stats.peak_bytes > config.budget.live_bytes || emitted[2] != outputs * sizeof(MeshInterval))
        exit(2);
    printf("grouped_bernoulli_%s groups=%zu repeats=%" PRIu64 " logical_trials=%" PRIu64
           " probability_bits=%u weight_bits=%u shape=%s above_half_groups=%zu negative_weight_groups=%zu seed=%u "
           "case_cap_bytes=%u input_bytes=%zu stored_bytes=%zu peak_bytes=%zu structured_payload_bytes=%zu "
           "output=%zu_intervals:%zu %s=%.17Lg first_width=%.9g",
           parity ? "parity" : "moments", groups, repeats, trials, probability_bits, weight_bits,
           shape == LP_REGULAR ? "regular" : shape == LP_RARE ? "rare" : shape == LP_FAIR ? "fair" : "deterministic",
           above_half, negative_weights, (unsigned)seed, (unsigned)LP_CASE_BYTES, source_bytes, info.stored_bytes,
           stats.peak_bytes, baseline_bytes, outputs, emitted[2], parity ? "odd" : "mean", reference.result[0], max_width[0]);
    if (!parity)
        printf(" variance=%.17Lg variance_width=%.9g", reference.result[1], max_width[1]);
    printf(" construction_us=%.3f import_us=%.3f plan_us=%.3f import_work=%zu plan_work=%zu "
           "direct_work=%zu routed_work=%zu reuse_work=%zu oracle=enclosed_reference",
           construction * 1e6, imported * 1e6, planning * 1e6, import_work, plan_work, work[0], work[1], work[2]);
    report("structured", conventional);
    report("structured_decode", conventional_decode);
    if (explicit_runs) {
        printf(" explicit=%s explicit_payload_bytes=%zu", full_distribution ? "outcomes" : "expanded_trials", explicit_bytes);
        report("explicit_construct", explicit_construct);
        report("explicit", explicit_t);
        report("explicit_decode", explicit_decode);
    } else {
        printf(" explicit=not_run_analytic_trials_above_%u", (unsigned)LP_EXPLICIT_TRIALS);
    }
    const char *methods[] = {"direct", "routed", "reuse"}, *exports[] = {"direct_decode", "routed_decode", "reuse_decode"};
    for (size_t method = 0; method < 3; ++method) {
        if (emitted[method] != emitted[2])
            exit(2);
        report(methods[method], calls[method]);
        report(exports[method], decodes[method]);
    }
    puts("");
    mesh_plan_release(plan);
    mesh_graph_release(graph);
    mesh_value_release(input);
    CHECK(mesh_context_destroy(ctx));
    free(weighted);
    free(unweighted);
}

static void legacy_probability_sweep(void)
{
    const size_t groups[] = {1, 4, 8, 16, 32, 128, 512, 1024, 4096};
    const uint64_t repetitions[] = {1, 2, 8, 64, 4096, UINT64_C(1) << 32, UINT64_C(1) << 52};
    const unsigned probability_width[] = {2, 7, 21, 53}, weight_width[] = {1, 9, 21};
    for (uint32_t seed = 1; seed <= 3; ++seed) {
        for (size_t i = 0; i < sizeof groups / sizeof groups[0]; ++i) {
            lp_case(false, groups[i], 1, 3, 5, LP_REGULAR, seed);
            lp_case(true, groups[i], 1, 3, 0, LP_REGULAR, seed);
        }
        for (size_t i = 0; i < sizeof repetitions / sizeof repetitions[0]; ++i) {
            const uint64_t repeat = repetitions[i];
            if (repeat != 1) {
                lp_case(false, 4, repeat, 3, 5, LP_REGULAR, seed);
                lp_case(true, 4, repeat, 3, 0, LP_REGULAR, seed);
            }
            lp_case(true, 4, repeat, 53, 0, LP_RARE, seed);
        }
        for (size_t i = 0; i < sizeof probability_width / sizeof probability_width[0]; ++i) {
            lp_case(true, 8, 1, probability_width[i], 0, LP_REGULAR, seed);
            lp_case(true, 8, 8, probability_width[i], 0, LP_RARE, seed);
            for (size_t j = 0; j < sizeof weight_width / sizeof weight_width[0]; ++j)
                lp_case(false, 8, 1, probability_width[i], weight_width[j], LP_REGULAR, seed);
        }
        lp_case(false, 1, UINT64_MAX, 3, 1, LP_FAIR, seed);
        lp_case(true, 1, UINT64_MAX, 53, 0, LP_RARE, seed);
        lp_case(true, 1, UINT64_MAX, 3, 0, LP_FAIR, seed);
        lp_case(true, 1, UINT64_MAX, 3, 0, LP_DETERMINISTIC, seed);
    }
}

#endif
