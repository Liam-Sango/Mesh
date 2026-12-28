#include "../harness/timing.h"

#include <inttypes.h>
#include <mesh/formats/vector.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { ANSWER_FIELDS = 4, ANSWER_BYTES = 256, LIVE_LIMIT = 32 * 1024 * 1024 };
static const uint64_t work_limit = UINT64_C(1) << 40;

typedef struct {
    size_t length;
    MeshNumberInput *entries;
    uint32_t *numerators, *denominators;
} StressVector;

typedef struct {
    const char *id, *profile, *registration;
    size_t size, output_count;
    MeshApiStatus expected_status;
    MeshRequest request;
} StressCase;

typedef struct {
    uint64_t import_ns, call_ns;
    size_t work, peak, emitted;
    char answer[ANSWER_FIELDS][ANSWER_BYTES];
} StressTrial;

static void require(bool condition, const char *message)
{
    if (!condition) {
        fprintf(stderr, "stress benchmark: %s\n", message);
        exit(2);
    }
}

static void check(MeshContext *ctx, MeshApiStatus status)
{
    if (status != MESH_OK) {
        const MeshDiagnostic diagnostic = mesh_context_diagnostic(ctx);
        fprintf(stderr, "stress benchmark: %s: %s\n", mesh_status_string(status),
                diagnostic.message ? diagnostic.message : "no diagnostic");
        exit(2);
    }
}

static StressVector vector(size_t length)
{
    StressVector value = {
        length, calloc(length, sizeof *value.entries),
        calloc(length, sizeof *value.numerators), calloc(length, sizeof *value.denominators)
    };
    require(value.entries && value.numerators && value.denominators, "fixture allocation failed");
    return value;
}

static void set(StressVector *value, size_t index, int numerator, uint32_t denominator)
{
    value->numerators[index] = (uint32_t)(numerator < 0 ? -(int64_t)numerator : numerator);
    value->denominators[index] = denominator;
    value->entries[index] = (MeshNumberInput){0};
    if (numerator) {
        value->entries[index].numerator = (MeshIntegerInput){numerator < 0 ? -1 : 1, 1, value->numerators + index};
        if (denominator != 1)
            value->entries[index].denominator = (MeshIntegerInput){1, 1, value->denominators + index};
    }
}

static void release(StressVector *value)
{
    free(value->entries);
    free(value->numerators);
    free(value->denominators);
}

static MeshValue *import(MeshContext *context, const StressVector *value)
{
    const MeshNumericVectorInput typed = {MESH_DOMAIN_Q, value->length, NULL, value->entries};
    MeshValue *imported = NULL;
    check(context, mesh_value_import(context, "vector.number@1", &typed, sizeof typed, &imported));
    return imported;
}

static void decode(MeshContext *context, MeshValue *result, size_t index, char *answer)
{
    const MeshAttr coordinate = {"index", MESH_ATTR_U64, {.u64 = index}};
    const MeshRequest query = {"vector.entry", &coordinate, 1};
    const MeshValue *inputs[] = {result};
    MeshValue *entry = NULL;
    check(context, mesh_call(context, &query, inputs, 1, NULL, &entry));
    MeshBlob text = {0};
    check(context, mesh_value_export(context, entry, "text/canonical", NULL, 0, &text));
    require(text.size && text.size < ANSWER_BYTES, "invalid canonical output size");
    memcpy(answer, text.data, text.size);
    answer[text.size] = '\0';
    mesh_blob_release(context, &text);
    mesh_value_release(entry);
}

static StressTrial trial(const StressCase *job, const StressVector *models, bool pinned)
{
    MeshConfig config = mesh_config_default();
    /* S84 reserves work from the product of every coefficient denominator,
     * even when the actual dyadic denominators share factors. */
    config.budget.work_units = work_limit > SIZE_MAX ? SIZE_MAX : (size_t)work_limit;
    config.budget.live_bytes = LIVE_LIMIT;
    config.budget.output_bytes = ANSWER_FIELDS * ANSWER_BYTES;
    config.budget.resident_bytes = (models[0].length + models[1].length) *
        (sizeof(MeshNumberInput) + 2 * sizeof(uint32_t));
    MeshContext *context = NULL;
    require(mesh_context_create(&config, &context) == MESH_OK, "context creation failed");
    StressTrial sample = {0};
    const uint64_t begin_import = bench_time_ns();
    MeshValue *left = import(context, &models[0]);
    MeshValue *right = import(context, &models[1]);
    sample.import_ns = bench_time_ns() - begin_import;
    const MeshValue *inputs[] = {left, right};
    MeshValue *result = left;
    const MeshAccounting before = mesh_context_usage(context);
    const uint64_t begin_call = bench_time_ns();
    const MeshApiStatus status = pinned
        ? mesh_call_specialist(context, job->registration, &job->request, inputs, 2, NULL, &result)
        : mesh_call(context, &job->request, inputs, 2, NULL, &result);
    sample.call_ns = bench_time_ns() - begin_call;
    const MeshAccounting after = mesh_context_usage(context);
    sample.work = after.charged_work - before.charged_work;
    if (status != job->expected_status) {
        fprintf(stderr, "%s %s extent %zu: expected %s\n", job->id, job->profile,
                job->size, mesh_status_string(job->expected_status));
        check(context, status);
        require(false, "expected refusal was admitted");
    }
    if (status == MESH_OK) {
        MeshValueInfo info;
        check(context, mesh_value_describe(result, &info));
        require(info.domain == MESH_DOMAIN_Q && info.guarantee == MESH_PRECISION_EXACT &&
                strcmp(info.format_id, "vector.number@1") == 0 && info.logical_axis_count_known &&
                info.logical_axis_count == job->output_count, "unexpected result metadata");
        for (size_t i = 0; i < job->output_count; ++i)
            decode(context, result, i, sample.answer[i]);
        mesh_value_release(result);
    } else {
        require(result == left && after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes,
                "refused call changed the output or retained resources");
    }
    const MeshAccounting usage = mesh_context_usage(context);
    sample.peak = usage.peak_bytes;
    sample.emitted = usage.emitted_bytes;
    mesh_value_release(right);
    mesh_value_release(left);
    require(usage.charged_work <= config.budget.work_units, "work budget was exceeded");
    require(mesh_context_destroy(context) == MESH_OK, "context destruction failed");
    return sample;
}

static void measure(const StressCase *job, const StressVector *models)
{
    StressTrial evidence[2] = {0};
    uint64_t imports[2][BENCH_TIMING_REPS], calls[2][BENCH_TIMING_REPS];
    for (size_t rep = 0; rep < BENCH_TIMING_REPS; ++rep) {
        for (size_t offset = 0; offset < 2; ++offset) {
            const size_t path = (rep + offset) % 2;
            const StressTrial observed = trial(job, models, path == 0);
            if (rep == 0) evidence[path] = observed;
            require(observed.work == evidence[path].work && observed.peak == evidence[path].peak &&
                    observed.emitted == evidence[path].emitted &&
                    !memcmp(observed.answer, evidence[path].answer, sizeof observed.answer),
                    "repeated fixture changed its answer or resource evidence");
            imports[path][rep] = observed.import_ns;
            calls[path][rep] = observed.call_ns;
        }
    }
    for (size_t path = 0; path < 2; ++path) {
        printf("%s %s %zu %s %s %zu %zu %zu", job->id, job->profile, job->size,
               path ? "routed" : "direct", job->expected_status == MESH_OK ? "ok" : "guarantee",
               evidence[path].work, evidence[path].peak, evidence[path].emitted);
        for (size_t i = 0; i < BENCH_TIMING_REPS; ++i) printf(" %" PRIu64, imports[path][i]);
        for (size_t i = 0; i < BENCH_TIMING_REPS; ++i) printf(" %" PRIu64, calls[path][i]);
        for (size_t i = 0; i < job->output_count; ++i) printf(" %s", evidence[path].answer[i]);
        putchar('\n');
    }
}

static void chebyshev(size_t size, int point_numerator, bool geometric)
{
    const StressCase job = {
        "S84", geometric ? "geometric" : "polynomial", "S84.chebyshev.evaluate.v1", size, 2,
        MESH_OK, {.operation_id = "chebyshev.evaluate"}
    };
    StressVector models[] = {vector(4 + 2 * size), vector(1)};
    set(&models[0], 0, -2, 1);
    set(&models[0], 1, 2, 1);
    set(&models[1], 0, point_numerator, 4);
    if (geometric) {
        set(&models[0], 2, 3, 1);
        set(&models[0], 3, -1, 2);
    }
    for (size_t i = 0; i < size; ++i) {
        if (geometric) {
            const uint32_t power = UINT32_C(1) << i;
            const int adjustment = i % 4 == 1 ? 1 : 0;
            set(&models[0], 4 + 2 * i, (i % 2 ? -3 : 3) + adjustment, power);
            set(&models[0], 5 + 2 * i, adjustment, power);
        } else {
            set(&models[0], 4 + 2 * i, (int)((11 * i + size) % 17) - 8, (uint32_t)(1 + i % 4));
        }
    }
    measure(&job, models);
    release(&models[1]);
    release(&models[0]);
}

static void taylor(size_t steps, bool backward, bool coupled)
{
    /* x' = 1/2, y' = -3x²/4 + x/2, or x' = 1/4 - x/2. */
    static const int polynomial[] = {1, 1, 0, 2, -3, 1, 1, 0, 2, 1, 1, 0};
    static const uint32_t divisors[] = {1, 2, 1, 1, 4, 1, 1, 1, 1, 2, 1, 1};
    static const int affine[] = {1, 1, 0, 1, -1, 1, 0};
    static const uint32_t affine_divisors[] = {1, 4, 1, 1, 2, 1, 1};
    const MeshAttr count = {"steps", MESH_ATTR_U64, {.u64 = steps}};
    const StressCase job = {
        "S98", coupled ? (backward ? "coupled-backward" : "coupled-forward") : "affine-radius",
        "S98.taylor.advance.v1", steps, coupled ? 4 : 2, MESH_OK, {"taylor.advance", &count, 1}
    };
    StressVector models[] = {
        vector(coupled ? 5 : 4),
        vector(coupled ? sizeof polynomial / sizeof *polynomial : sizeof affine / sizeof *affine)
    };
    set(&models[0], 0, backward ? -1 : 1, coupled ? 32 : 16);
    set(&models[0], 1, coupled ? 0 : 1, 128);
    set(&models[0], 2, -1, 4);
    if (coupled) set(&models[0], 3, 1, 8);
    set(&models[0], models[0].length - 1, 2, 1);
    for (size_t i = 0; i < models[1].length; ++i)
        set(&models[1], i, coupled ? polynomial[i] : affine[i], coupled ? divisors[i] : affine_divisors[i]);
    measure(&job, models);
    release(&models[1]);
    release(&models[0]);
}

static void monte(size_t size, unsigned bits, bool short_tape)
{
    size_t draws = 16 * size;
    int lo = 10, hi = -11;
    StressVector model = vector(2 + size);
    set(&model, 0, 2, 1);
    set(&model, 1, 1, 8);
    for (size_t i = 0; i < size; ++i) {
        const int value = (int)((13 * i + size) % 21) - 11;
        if (value < lo) lo = value;
        if (value > hi) hi = value;
        set(&model, 2 + i, value, 3);
    }
    if (short_tape) {
        const int range = hi - lo;
        draws = (size_t)((range * range * 5 + 71) / 72 - 1);
    }
    const MeshAttr iid = {"iid", MESH_ATTR_U64, {.u64 = 1}};
    const StressCase job = {
        "S100", short_tape ? "short-tape" : "dyadic-table", "S100.monte.estimate.v1", size, short_tape ? 0 : 4,
        short_tape ? MESH_GUARANTEE : MESH_OK, {"monte.estimate", &iid, 1}
    };
    StressVector models[] = {model, vector(draws * bits)};
    uint32_t state = UINT32_C(31991) + (uint32_t)size;
    for (size_t d = 0; d < draws; ++d) {
        state = UINT32_C(1664525) * state + UINT32_C(1013904223);
        const uint32_t index = (state >> 24) & ((uint32_t)size - 1);
        for (unsigned b = 0; b < bits; ++b)
            set(&models[1], d * bits + b, (int)((index >> (bits - b - 1)) & 1), 1);
    }
    measure(&job, models);
    release(&models[1]);
    release(&models[0]);
}

int mesh_stress(void)
{
    const int points[] = {-3, 1, 5};
    for (size_t scale = 0; scale < sizeof points / sizeof *points; ++scale) {
        const size_t size = (size_t)8 << scale;
        chebyshev(size, points[scale], false);
        chebyshev(size, points[scale], true);
    }
    for (size_t steps = 2; steps <= 8; steps *= 2) {
        taylor(steps, false, true);
        taylor(steps, true, true);
        taylor(steps, false, false);
    }
    for (unsigned bits = 2; bits <= 4; ++bits) {
        const size_t size = (size_t)1 << bits;
        monte(size, bits, false);
        monte(size, bits, true);
    }
    return 0;
}
