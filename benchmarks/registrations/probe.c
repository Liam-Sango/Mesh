#define MESH_BENCH_PROBE_IMPLEMENTATION
#include "probe.h"
#include "../harness/timing.h"
#include "api/value.h"
#include "api/work_ledger.h"
#include "core/execution.h"
#include "specialists/discrete/inference.h"
#include "specialists/linear/tensor.h"

#include <errno.h>
#include <fenv.h>
#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { MAX_SHAPES = 16, SHAPES_PER_DOMAIN = 4, RESERVED_DOMAIN_SHAPES = 4, MAX_PINS = 512 };

typedef struct {
    size_t calls, outstanding;
} Allocations;

typedef struct {
    MeshContext *ctx;
    const char *pin;
    const MeshRequest *request;
    const MeshValue *const *inputs;
    size_t arity;
    const MeshPolicy *policy;
    MeshValue *expected;
    MeshContext original;
    MeshExecution execution;
    MeshWorkLedger *ledger;
    MeshMetadata *replay_meta;
    MeshWorkPolicy policy_work;
    size_t references[MESH_API_INPUTS];
    size_t expected_references;
    uint64_t operand_fingerprints[MESH_API_INPUTS];
} Fixture;

typedef struct {
    size_t work, live, output;
} Caps;

typedef struct {
    MeshApiStatus status;
    MeshAccounting usage;
    size_t allocations;
    Caps caps;
    size_t reserved, inner;
    MeshWorkDiagnosticV2 work;
    uint64_t debit_fingerprint;
} Trial;

typedef struct {
    uint64_t pin;
    uint64_t shape[MAX_SHAPES], domains[MAX_SHAPES];
    size_t count;
} Seen;

static Seen observations[MAX_PINS];
static const Caps unlimited = { SIZE_MAX, SIZE_MAX, SIZE_MAX };

static void fail(const Fixture *fixture, const char *why)
{
    fprintf(stderr, "mesh_pin probe failed for %s (%s)\n", fixture->pin, why);
    exit(2);
}

/* Timed calls use the same system allocator without counting callbacks.
 * Neither path touches a fixture's custom allocator (possibly a fault injector). */
static void *system_allocate(void *user, size_t size)
{
    (void)user;
    return malloc(size);
}

static void *system_reallocate(void *user, void *memory, size_t size)
{
    (void)user;
    return realloc(memory, size);
}

static void system_free(void *user, void *memory)
{
    (void)user;
    free(memory);
}

static void *count_allocate(void *user, size_t size)
{
    Allocations *allocations = user;
    ++allocations->calls;
    void *memory = malloc(size ? size : 1);
    if (memory)
        ++allocations->outstanding;
    return memory;
}

static void count_free(void *user, void *memory)
{
    Allocations *allocations = user;
    if (memory) {
        if (!allocations->outstanding)
            abort();
        --allocations->outstanding;
    }
    free(memory);
}

static void *count_reallocate(void *user, void *memory, size_t size)
{
    if (!memory)
        return count_allocate(user, size);
    if (!size) {
        count_free(user, memory);
        return NULL;
    }
    Allocations *allocations = user;
    ++allocations->calls;
    return realloc(memory, size);
}

static void reset_usage(const Fixture *fixture)
{
    MeshContext *ctx = fixture->ctx;
    ctx->emitted_bytes = 0;
    ctx->execution->usage.work = 0;
    if (fixture->ledger) {
        if (ctx->execution->facade_work_v2)
            mesh_api_work_detach(ctx);
        mesh_api_work_attach(ctx, fixture->ledger, fixture->policy_work);
    }
    ctx->execution->reserved_total = ctx->execution->undebited_total = 0;
    ctx->execution->usage.peak_bytes = fixture->execution.usage.live_bytes;
}

static void reset(const Fixture *fixture, Caps caps, Allocations *allocations)
{
    MeshContext *ctx = fixture->ctx;
    if (allocations) {
        *allocations = (Allocations){0};
        ctx->config.allocator = (MeshAllocator){allocations, count_allocate, count_reallocate, count_free};
    } else {
        ctx->config.allocator = (MeshAllocator){NULL, system_allocate, system_reallocate, system_free};
    }
    ctx->config.budget.work_units = caps.work;
    ctx->config.budget.live_bytes = caps.live;
    ctx->config.budget.output_bytes = caps.output;
    ctx->execution->limits = (MeshLimits){caps.work, caps.live};
    reset_usage(fixture);
}

static void check_cleanup(const Fixture *fixture, const Allocations *allocations)
{
    const MeshContext *ctx = fixture->ctx;
    if (ctx->handles != fixture->original.handles || ctx->generation != fixture->original.generation ||
        ctx->execution->usage.live_bytes != fixture->execution.usage.live_bytes ||
        (fixture->ledger && (fixture->ledger->scope || fixture->ledger->operation_depth)) ||
        ctx->execution->work_reserved || (allocations && allocations->outstanding) ||
        fixture->expected->references != fixture->expected_references)
        fail(fixture, "context or result ownership after cleanup");
    for (size_t i = 0; i < fixture->arity; ++i)
        if (fixture->inputs[i]->references != fixture->references[i])
            fail(fixture, "input ownership after cleanup");
    /* The counting allocator's user data is local to the caller. */
    fixture->ctx->config.allocator = fixture->original.config.allocator;
}

static MeshApiStatus invoke(const Fixture *fixture, MeshValue **result)
{
    return mesh_call_specialist(fixture->ctx, fixture->pin, fixture->request, fixture->inputs,
                                fixture->arity, fixture->policy, result);
}

static bool same_info(const MeshValueInfo *a, const MeshValueInfo *b)
{
    return a->domain == b->domain && a->guarantee == b->guarantee && !strcmp(a->format_id, b->format_id) &&
           !strcmp(a->semantic_kind, b->semantic_kind) && a->stored_bytes == b->stored_bytes &&
           a->logical_axis_count == b->logical_axis_count && a->coefficient_bits_upper == b->coefficient_bits_upper &&
           a->terms_upper == b->terms_upper && a->rank_upper == b->rank_upper &&
           a->context_bits_upper == b->context_bits_upper && a->bounds_known == b->bounds_known &&
           a->logical_axis_count_known == b->logical_axis_count_known;
}

static bool same_metadata(const MeshMetadata *a, const MeshMetadata *b)
{
    if (!same_info(&a->info, &b->info) || a->kind != b->kind || a->unit_mass != b->unit_mass ||
        a->normalized_enclosure != b->normalized_enclosure || a->integer_entries != b->integer_entries ||
        a->axis.id_base != b->axis.id_base || a->axis.count != b->axis.count || a->axis.arity != b->axis.arity ||
        a->axis_count_high != b->axis_count_high || a->exponent_upper != b->exponent_upper ||
        a->group_count != b->group_count || a->retained_bytes != b->retained_bytes ||
        a->factor_table_bits_upper != b->factor_table_bits_upper)
        return false;
    if (mesh_inference_kind(a->kind))
        return a->inference == b->inference;
    if (a->kind == MESH_KIND_SCHUR) {
        if (a->schur.boundary != b->schur.boundary || a->schur.blocks != b->schur.blocks ||
            a->schur.dimension != b->schur.dimension)
            return false;
        for (size_t i = 0; i < a->schur.blocks; ++i)
            if (a->schur.sizes[i] != b->schur.sizes[i])
                return false;
        return true;
    }
    return !memcmp(a->layout, b->layout, sizeof a->layout);
}

/* The ordinary oracle owns a v1 result. A v2 probe can tighten numeric
 * bounds without changing the payload or structural metadata. Capture the
 * first such certificate and require exactly the same one on every replay. */
static bool replay_metadata(const Fixture *fixture, const MeshValue *expected, const MeshValue *actual)
{
    const MeshMetadata *a = &expected->meta, *b = &actual->meta;
    if (!fixture->ledger || expected != fixture->expected)
        return same_metadata(a, b);
    if (fixture->replay_meta->info.format_id)
        return same_metadata(fixture->replay_meta, b);
    if (same_metadata(a, b)) {
        *fixture->replay_meta = *a;
        return true;
    }
    MeshMetadata adjusted = *a;
    const char *pin = fixture->pin;
    const bool refined = !strncmp(pin, "S15.", 4) || !strncmp(pin, "S18.", 4) ||
                         !strncmp(pin, "S22.", 4) || !strncmp(pin, "S26.", 4) ||
                         !strncmp(pin, "S42.", 4) || !strncmp(pin, "S49.", 4) ||
                         !strncmp(pin, "S89.", 4) || !strncmp(pin, "S97.", 4);
    if (refined && b->info.coefficient_bits_upper < a->info.coefficient_bits_upper &&
        b->retained_bytes <= a->retained_bytes) {
        adjusted.info.coefficient_bits_upper = b->info.coefficient_bits_upper;
        adjusted.retained_bytes = b->retained_bytes;
    }
    /* dense_measure replaces a vector's width with its actual width,
     * preserving the probe's retained-byte allowance. Check that allowance
     * against the live result even when both measured widths coincide. */
    if ((!strncmp(pin, "S89.", 4) || !strncmp(pin, "S97.", 4)) &&
        b->kind == MESH_KIND_NUM_VECTOR && b->retained_bytes <= a->retained_bytes) {
        const size_t live = fixture->ctx->execution->usage.live_bytes;
        const size_t baseline = fixture->execution.usage.live_bytes;
        if (live < baseline || live - baseline > b->retained_bytes)
            return false;
        adjusted.retained_bytes = b->retained_bytes;
    }
    if (!strcmp(fixture->pin, "S15.cp.normalize.v1") && !a->factor_table_bits_upper &&
        b->factor_table_bits_upper <= b->info.coefficient_bits_upper)
        adjusted.factor_table_bits_upper = b->factor_table_bits_upper;
    if (!strcmp(fixture->pin, "S18.tt.normalize.v1") &&
        b->layout[MESH_TT_LIFTED_WIDTH] <= a->layout[MESH_TT_LIFTED_WIDTH])
        adjusted.layout[MESH_TT_LIFTED_WIDTH] = b->layout[MESH_TT_LIFTED_WIDTH];
    if (!same_metadata(&adjusted, b))
        return false;
    *fixture->replay_meta = adjusted;
    return true;
}

typedef struct {
    const char *gate, *phase;
    MeshNodeId node;
    size_t committed, requested;
    uint64_t debits;
} WorkGate;

typedef struct {
    WorkGate *gates;
    WorkGate peak;
    size_t capacity, count, target, maximum_capacity;
    bool reached, matched, balanced;
} PhaseSweep;

static bool same_text(const char *a, const char *b)
{
    return a == b || (a && b && !strcmp(a, b));
}

#ifdef MESH_BENCH_RECOUNT
static void recount_gate(size_t committed, size_t work);
#endif

static bool observe_gate(void *user, const MeshWorkLedger *ledger,
                         const char *gate, size_t committed, size_t work)
{
#ifdef MESH_BENCH_RECOUNT
    recount_gate(committed, work);
#endif
    PhaseSweep *sweep = user;
    const size_t index = sweep->count++;
    const WorkGate event = {gate, ledger->phase, ledger->node, committed, work,
                            *ledger->debit_fingerprint};
    const size_t required = committed + work;
    if (required > sweep->maximum_capacity) {
        sweep->maximum_capacity = required;
        sweep->peak = event;
    }
    if (ledger->reserved || ledger->issued_overflow || ledger->released_overflow ||
        ledger->released > ledger->issued || ledger->issued - ledger->released != ledger->scoped)
        sweep->balanced = false;
    if (sweep->target == SIZE_MAX) {
        if (index < sweep->capacity)
            sweep->gates[index] = event;
        return false;
    }
    if (index > sweep->target)
        return false;
    const WorkGate *expected = &sweep->gates[index];
    if (!same_text(event.gate, expected->gate) || !same_text(event.phase, expected->phase) ||
        event.node != expected->node || event.committed != expected->committed ||
        event.requested != expected->requested || event.debits != expected->debits)
        sweep->matched = false;
    if (index != sweep->target)
        return false;
    sweep->reached = true;
    return sweep->matched;
}

typedef struct {
    size_t canonical, dense, numeric_vector, unsigned_vector, identity, metadata, native_payload;
} Comparison;

static bool fingerprint_value(const MeshValue *, uint64_t *);

static void compare_value(const Fixture *, const MeshValue *, const MeshValue *, Comparison *);

#ifdef MESH_BENCH_RECOUNT
static void recount_stop(void);
#endif

static Trial replay_observed(const Fixture *fixture, Caps caps, PhaseSweep *sweep)
{
    Allocations allocations;
    reset(fixture, caps, &allocations);
    MeshValue *result = fixture->expected;
    uint64_t trace = UINT64_C(14695981039346656037);
    if (fixture->ledger) {
        fixture->ledger->debit_fingerprint = &trace;
        if (sweep) {
            fixture->ledger->observe_gate = observe_gate;
            fixture->ledger->observe_gate_user = sweep;
        }
    }
    const MeshApiStatus status = invoke(fixture, &result);
#ifdef MESH_BENCH_RECOUNT
    recount_stop();
#endif
    if (fixture->ledger) {
        fixture->ledger->debit_fingerprint = NULL;
        fixture->ledger->observe_gate = NULL;
        fixture->ledger->observe_gate_user = NULL;
    }
    const MeshExecution *exec = fixture->ctx->execution;
    if (sweep)
        caps.work = exec->limits.work;
    const MeshWorkDiagnosticV2 work = mesh_context_work_diagnostic_v2(fixture->ctx);
    const Trial trial = {status, mesh_context_usage(fixture->ctx), allocations.calls, caps,
                         fixture->ledger ? work.issued_work : exec->reserved_total,
                         fixture->ledger ? work.scoped_work : exec->reserved_total - exec->undebited_total,
                         work, trace};
    if (fixture->ledger && (work.reserved_work || work.broken_proof ||
        work.available_work != caps.work - trial.usage.charged_work || work.code != status))
        fail(fixture, "work ledger balance");
    if (mesh_context_diagnostic(fixture->ctx).code != status || trial.usage.charged_work > caps.work ||
        trial.usage.peak_bytes > caps.live || trial.usage.emitted_bytes > caps.output)
        fail(fixture, "trial diagnostics or limits");
    if (status == MESH_OK) {
        if (!result || !replay_metadata(fixture, fixture->expected, result))
            fail(fixture, "trial result metadata");
        if (sweep) {
            Comparison comparison = {0};
            compare_value(fixture, fixture->expected, result, &comparison);
        }
        mesh_value_release(result);
    } else if (trial.usage.emitted_bytes) {
        fail(fixture, "refusal retained an output charge");
    } else if (result != fixture->expected) {
        fail(fixture, "refusal published a value");
    }
    check_cleanup(fixture, &allocations);
    return trial;
}

static Trial replay(const Fixture *fixture, Caps caps)
{
    return replay_observed(fixture, caps, NULL);
}

static bool same_integer(const MeshInteger *a, const MeshInteger *b)
{
    return a->sign == b->sign && a->size == b->size &&
           (!a->size || !memcmp(a->heap ? a->heap : a->small, b->heap ? b->heap : b->small,
                                a->size * sizeof *a->small));
}

static bool same_number(MeshDomain domain, const MeshNum *a, const MeshNum *b)
{
    if (domain == MESH_DOMAIN_INTERVAL)
        return a->interval.lower == b->interval.lower && a->interval.upper == b->interval.upper;
    return a->positive_infinity == b->positive_infinity &&
           (a->positive_infinity ||
            (same_integer(&a->numerator, &b->numerator) && same_integer(&a->denominator, &b->denominator)));
}

static void reset_verification_budget(MeshContext *ctx)
{
    const size_t live = ctx->execution->usage.live_bytes;
    const size_t extra = 16 * (size_t)1024 * 1024;
    const size_t live_limit = live > SIZE_MAX - extra ? SIZE_MAX : live + extra;
    ctx->config.budget.work_units = 10000000;
    ctx->config.budget.live_bytes = live_limit;
    ctx->config.budget.output_bytes = extra;
    ctx->execution->limits = (MeshLimits){ctx->config.budget.work_units, live_limit};
    if (ctx->execution->facade_work_v2)
        mesh_api_work_detach(ctx);
    ctx->execution->usage.work = 0;
    ctx->execution->reserved_total = ctx->execution->undebited_total = 0;
    ctx->emitted_bytes = 0;
}

static void compare_value(const Fixture *fixture, const MeshValue *expected, const MeshValue *actual,
                          Comparison *comparison)
{
    if (!replay_metadata(fixture, expected, actual))
        fail(fixture, "verification result metadata");
    if (expected == actual) {
        ++comparison->identity;
        return;
    }
    if (expected->meta.kind == MESH_KIND_TUPLE) {
        const size_t count = expected->data.tuple.count;
        if (count != actual->data.tuple.count)
            fail(fixture, "verification tuple length");
        for (size_t i = 0; i < count; ++i)
            compare_value(fixture, expected->data.tuple.items[i], actual->data.tuple.items[i], comparison);
        return;
    }
    if (expected->meta.kind == MESH_KIND_NUM_VECTOR) {
        /* src/core/vector.c stores all IDs first, then all numeric cells.
         * Its private view helper is unavailable to shared-library clients. */
        const size_t count = expected->meta.layout[MESH_VECTOR_LENGTH];
        const size_t stride = sizeof(uint64_t) + sizeof(MeshNum);
        const uint64_t *a_ids = expected->data.native.payload;
        const uint64_t *b_ids = actual->data.native.payload;
        /* mesh_native_new allocates one backing byte for an empty array. */
        if (count > SIZE_MAX / stride || expected->data.native.bytes != (count ? count * stride : 1) ||
            actual->data.native.bytes != expected->data.native.bytes || !a_ids || !b_ids)
            fail(fixture, "verification numeric vector size");
        const MeshNum *a = count ? (const MeshNum *)(const void *)(a_ids + count) : NULL;
        const MeshNum *b = count ? (const MeshNum *)(const void *)(b_ids + count) : NULL;
        for (size_t i = 0; i < count; ++i)
            if (a_ids[i] != b_ids[i] || !same_number(expected->meta.info.domain, &a[i], &b[i]))
                fail(fixture, "verification numeric vector entry");
        ++comparison->numeric_vector;
        return;
    }
    if (expected->meta.kind == MESH_KIND_U64_VECTOR) {
        const size_t bytes = expected->data.native.bytes;
        if (bytes != actual->data.native.bytes ||
            (bytes && memcmp(expected->data.native.payload, actual->data.native.payload, bytes)))
            fail(fixture, "verification unsigned vector entry");
        ++comparison->unsigned_vector;
        return;
    }
    const char *targets[] = {"text/canonical", "array/row-major-i64"};
    for (size_t i = 0; i < sizeof targets / sizeof *targets; ++i) {
        MeshBlob a = {0}, b = {0};
        MeshContext *ctx = fixture->ctx;
        reset_verification_budget(ctx);
        const MeshApiStatus first = mesh_value_export(ctx, expected, targets[i], NULL, 0, &a);
        if (first != MESH_OK)
            continue;
        reset_verification_budget(ctx);
        const MeshApiStatus second = mesh_value_export(ctx, actual, targets[i], NULL, 0, &b);
        const bool equal = second == MESH_OK && a.size == b.size && (!a.size || !memcmp(a.data, b.data, a.size));
        mesh_blob_release(ctx, &b);
        mesh_blob_release(ctx, &a);
        if (!equal)
            fail(fixture, "verification output bytes");
        if (i == 0)
            ++comparison->canonical;
        else
            ++comparison->dense;
        return;
    }
    uint64_t a, b;
    /* Compare the same payload with the already checked v2 bounds.
     * Operand fingerprints continue to include their original metadata. */
    MeshValue reference = *expected;
    if (fixture->ledger && expected == fixture->expected)
        reference.meta = *fixture->replay_meta;
    if (!fingerprint_value(&reference, &a) || !fingerprint_value(actual, &b)) {
        fprintf(stderr, "missing result payload traversal for %s\n", expected->meta.info.format_id);
        fail(fixture, "verification result payload");
    }
    if (a != b)
        fail(fixture, "verification native payload");
    ++comparison->native_payload;
}

static Comparison verify_repetition(const Fixture *fixture, uint64_t *output_digest)
{
    Allocations allocations;
    reset(fixture, unlimited, &allocations);
    MeshValue *result = NULL;
    if (invoke(fixture, &result) != MESH_OK || !result)
        fail(fixture, "verification call failed");

    Comparison comparison = {0};
    compare_value(fixture, fixture->expected, result, &comparison);
    /* Fingerprint the actual replay output outside timed batches. A matching
     * shape alone cannot distinguish two different numerical results. */
    if (!fingerprint_value(result, output_digest)) {
        fprintf(stderr, "missing replay payload traversal for %s\n", result->meta.info.format_id);
        fail(fixture, "verification output fingerprint");
    }
    mesh_value_release(result);
    check_cleanup(fixture, &allocations);
    return comparison;
}

static uint64_t batch(const Fixture *fixture, size_t count, BenchWindow *window)
{
    reset(fixture, unlimited, NULL);
    const uint64_t start = bench_time_ns();
    for (size_t i = 0; i < count; ++i) {
        reset_usage(fixture);
        MeshValue *result = NULL;
        if (invoke(fixture, &result) != MESH_OK || !result)
            fail(fixture, "timed operation failed");
        BENCH_KEEP(result);
        mesh_value_release(result);
    }
    const uint64_t end = bench_time_ns();
    check_cleanup(fixture, NULL);
    if (end < start)
        fail(fixture, "clock moved backwards");
    if (window)
        *window = (BenchWindow){start, end};
    return end - start;
}

static Trial cap_trial(const Fixture *fixture, bool work, size_t limit)
{
    Caps caps = unlimited;
    if (work)
        caps.work = limit;
    else
        caps.live = limit;
    const Trial trial = replay(fixture, caps);
    if (trial.status != MESH_OK && trial.status != MESH_BUDGET)
        fail(fixture, "unexpected boundary status");
    return trial;
}

static void boundary(const Fixture *fixture, bool work, size_t estimate, Trial *admit, Trial *refuse)
{
    const size_t floor = work ? 0 : fixture->execution.usage.live_bytes;
    *admit = cap_trial(fixture, work, estimate);
    size_t high = estimate;
    while (admit->status != MESH_OK && high < SIZE_MAX) {
        const size_t width = high - floor;
        high = width >= SIZE_MAX - high ? SIZE_MAX : high + (width ? width : 1);
        *admit = cap_trial(fixture, work, high);
    }
    if (admit->status != MESH_OK || high == floor)
        fail(fixture, "missing boundary admission");
    *refuse = cap_trial(fixture, work, high - 1);
    if (refuse->status == MESH_BUDGET)
        return;
    *refuse = cap_trial(fixture, work, floor);
    if (refuse->status != MESH_BUDGET)
        fail(fixture, "missing boundary refusal");

    size_t low = floor;
    while (high - low > 1) {
        const size_t middle = low + (high - low) / 2;
        const Trial trial = cap_trial(fixture, work, middle);
        if (trial.status == MESH_OK) {
            high = middle;
            *admit = trial;
        } else {
            low = middle;
            *refuse = trial;
        }
    }
}

static uint64_t hash_number(uint64_t hash, uint64_t value)
{
    for (unsigned i = 0; i < 8; ++i) {
        hash ^= value & UINT64_C(255);
        hash *= UINT64_C(1099511628211);
        value >>= 8;
    }
    return hash;
}

static uint64_t hash_text(uint64_t hash, const char *text)
{
    if (text)
        for (; *text; ++text) {
            hash ^= (unsigned char)*text;
            hash *= UINT64_C(1099511628211);
        }
    return hash_number(hash, text != NULL);
}


static uint64_t operand_fingerprint(const Fixture *fixture, const MeshValue *value)
{
    uint64_t hash;
    if (!fingerprint_value(value, &hash)) {
        fprintf(stderr, "missing operand payload traversal for %s\n", value->meta.info.format_id);
        fail(fixture, "operand payload");
    }
    return hash;
}

static void check_operands(const Fixture *fixture)
{
    for (size_t i = 0; i < fixture->arity; ++i)
        if (operand_fingerprint(fixture, fixture->inputs[i]) != fixture->operand_fingerprints[i])
            fail(fixture, "operand payload changed during replay");
}

static void print_operands(const Fixture *fixture)
{
    fputs(",\"operand_fingerprint_scheme\":\"mesh.bench.operand.v1\",\"operand_exports\":[", stdout);
    for (size_t i = 0; i < fixture->arity; ++i)
        printf("%s\"%016" PRIx64 "\"", i ? "," : "", fixture->operand_fingerprints[i]);
    putchar(']');
}

static uint64_t hash_numbers(uint64_t hash, const size_t *values, size_t count)
{
    for (size_t i = 0; i < count; ++i)
        hash = hash_number(hash, values[i]);
    return hash;
}

static uint64_t hash_metadata(uint64_t hash, const MeshMetadata *metadata)
{
    const MeshValueInfo *info = &metadata->info;
    hash = hash_text(hash_text(hash, info->format_id), info->semantic_kind);
    const size_t shape[] = {
        metadata->kind, info->domain, info->guarantee,
        info->coefficient_bits_upper, info->terms_upper, info->rank_upper,
        info->context_bits_upper, info->bounds_known, info->logical_axis_count_known,
        metadata->group_count, metadata->factor_table_bits_upper,
        metadata->unit_mass, metadata->normalized_enclosure, metadata->integer_entries,
    };
    hash = hash_numbers(hash, shape, sizeof shape / sizeof *shape);
    hash = hash_number(hash, info->logical_axis_count);
    hash = hash_number(hash, metadata->axis.id_base);
    hash = hash_number(hash, metadata->axis.count);
    hash = hash_number(hash, metadata->axis.arity);
    hash = hash_number(hash, metadata->axis_count_high);
    hash = hash_number(hash, metadata->exponent_upper);
    if (metadata->kind == MESH_KIND_SCHUR) {
        const size_t dimensions[] = {metadata->schur.boundary, metadata->schur.blocks, metadata->schur.dimension};
        hash = hash_numbers(hash, dimensions, sizeof dimensions / sizeof *dimensions);
        return hash_numbers(hash, metadata->schur.sizes, metadata->schur.blocks);
    }
    if (mesh_inference_kind(metadata->kind)) {
        const Inference *model = metadata->inference;
        const size_t dimensions[] = {
            model->n, model->bags, model->factors, model->cuts, model->cells, model->edges, model->width,
            model->bits, model->cases, model->visits, model->max_degree, model->validation,
        };
        hash = hash_numbers(hash, dimensions, sizeof dimensions / sizeof *dimensions);
        hash = hash_numbers(hash, model->arity, model->n);
        for (size_t i = 0; i < model->bags; ++i) {
            hash = hash_number(hash, model->bag[i].cells);
            hash = hash_number(hash, model->bag[i].shared);
        }
        return hash;
    }
    return hash_numbers(hash, metadata->layout, sizeof metadata->layout / sizeof *metadata->layout);
}

static uint64_t hash_float(uint64_t hash, double value)
{
    char number[64];
    snprintf(number, sizeof number, "%a", value);
    return hash_text(hash, number);
}

#include "probe_payload.h"

static uint64_t hash_policy(uint64_t hash, const MeshPolicy *policy)
{
    const MeshPolicy defaults = mesh_policy_default();
    if (!policy)
        policy = &defaults;
    const size_t flags[] = {
        policy->precision, policy->compact_only, policy->allow_dense, policy->prefer_memory,
        policy->use_abs_tolerance, policy->use_rel_tolerance, policy->disable_fusion,
    };
    hash = hash_numbers(hash, flags, sizeof flags / sizeof *flags);
    if (policy->use_abs_tolerance)
        hash = hash_float(hash, policy->abs_tolerance);
    if (policy->use_rel_tolerance)
        hash = hash_float(hash, policy->rel_tolerance);
    return hash_text(hash, policy->result_format);
}

static uint64_t hash_attr(uint64_t hash, const MeshAttr *attr)
{
    hash = hash_number(hash_text(hash, attr->key), attr->kind);
    switch (attr->kind) {
    case MESH_ATTR_U64: return hash_number(hash, attr->as.u64);
    case MESH_ATTR_I64: return hash_number(hash, (uint64_t)attr->as.i64);
    case MESH_ATTR_BOOL: return hash_number(hash, attr->as.boolean);
    case MESH_ATTR_F64: return hash_float(hash, attr->as.f64);
    case MESH_ATTR_STRING: return hash_text(hash, attr->as.string);
    case MESH_ATTR_U64_LIST:
        hash = hash_number(hash, attr->as.u64_list.length);
        for (size_t i = 0; i < attr->as.u64_list.length; ++i)
            hash = hash_number(hash, attr->as.u64_list.data[i]);
        return hash;
    }
    return hash;
}

static const char *active_variant;

void mesh_bench_variant(const char *label)
{
    active_variant = label;
}

static bool observe(const Fixture *fixture, const char *variant, uint64_t *shape,
                    uint64_t *width_independent, uint64_t *attribute_shape)
{
    const uint64_t seed = UINT64_C(14695981039346656037);
    const uint64_t pin = hash_text(seed, fixture->pin);
    uint64_t attrs = hash_number(seed, fixture->request->attr_count);
    for (size_t i = 0; i < fixture->request->attr_count; ++i)
        attrs = hash_attr(attrs, &fixture->request->attrs[i]);
    *attribute_shape = attrs;
    *shape = hash_number(hash_text(hash_text(pin, variant), fixture->request->operation_id), attrs);
    *shape = hash_policy(*shape, fixture->policy);
    uint64_t domains = hash_number(seed, fixture->expected->meta.info.domain);
    /* An inferred width can also appear on a downstream operand. Keep
     * the full identity alongside a second hash excluding just widths. */
    MeshMetadata result = fixture->expected->meta;
    result.info.coefficient_bits_upper = 0;
    *width_independent = hash_metadata(hash_number(*shape, fixture->arity), &result);
    *shape = hash_metadata(hash_number(*shape, fixture->arity), &fixture->expected->meta);
    for (size_t i = 0; i < fixture->arity; ++i) {
        const MeshMetadata *operand = &fixture->inputs[i]->meta;
        domains = hash_number(domains, operand->info.domain);
        *shape = hash_metadata(*shape, operand);
        result = *operand;
        result.info.coefficient_bits_upper = 0;
        *width_independent = hash_metadata(*width_independent, &result);
    }
    for (size_t i = 0; i < MAX_PINS; ++i) {
        Seen *seen = &observations[i];
        if (seen->count && seen->pin != pin)
            continue;
        if (seen->count == MAX_SHAPES)
            return false;
        size_t domain_shapes = 0;
        for (size_t j = 0; j < seen->count; ++j) {
            if (seen->shape[j] == *shape)
                return false;
            if (seen->domains[j] == domains)
                ++domain_shapes;
        }
        if (domain_shapes && seen->count >= MAX_SHAPES - RESERVED_DOMAIN_SHAPES)
            return false;
        if (domain_shapes >= SHAPES_PER_DOMAIN && !*variant)
            return false;
        seen->pin = pin;
        seen->domains[seen->count] = domains;
        seen->shape[seen->count++] = *shape;
        return true;
    }
    fail(fixture, "pin catalogue full");
    return false;
}

bool mesh_bench_pin_requested(const char *pin)
{
    const char *list = getenv("MESH_BENCH_PINS");
    if (!list || !pin || !*pin)
        return false;
    const size_t pin_length = strlen(pin);
    for (const char *p = list; *p;) {
        const size_t length = strcspn(p, ",");
        if (length == pin_length && !memcmp(p, pin, length))
            return true;
        p += length;
        if (*p == ',')
            ++p;
    }
    return false;
}

static size_t cap_setting(const Fixture *fixture, const char *name, size_t fallback)
{
    const char *text = getenv(name);
    if (!text)
        return fallback;
    char *end = NULL;
    errno = 0;
    const uintmax_t cap = strtoumax(text, &end, 10);
    if (*text < '0' || *text > '9' || *end || errno || cap > SIZE_MAX)
        fail(fixture, "invalid fixed budget environment setting");
    return (size_t)cap;
}

static void print_string(const char *text)
{
    putchar('"');
    for (; *text; ++text) {
        const unsigned char c = (unsigned char)*text;
        if (c == '"' || c == '\\')
            printf("\\%c", c);
        else if (c < 0x20)
            printf("\\u%04x", (unsigned)c);
        else
            putchar(c);
    }
    putchar('"');
}

static void print_info(const MeshMetadata *metadata)
{
    const MeshValueInfo *info = &metadata->info;
    fputs("{\"format\":", stdout);
    print_string(info->format_id);
    fputs(",\"semantic_kind\":", stdout);
    print_string(info->semantic_kind);
    printf(",\"domain\":%d,\"guarantee\":%d,\"stored_bytes\":%zu,"
           "\"logical_axes\":%" PRIu64 ",\"logical_axes_known\":%s,"
           "\"coefficient_bits_upper\":%zu,\"terms_upper\":%zu,\"rank_upper\":%zu,"
           "\"context_bits_upper\":%zu,\"bounds_known\":%s",
           (int)info->domain, (int)info->guarantee, info->stored_bytes, info->logical_axis_count,
           info->logical_axis_count_known ? "true" : "false", info->coefficient_bits_upper,
           info->terms_upper, info->rank_upper, info->context_bits_upper, info->bounds_known ? "true" : "false");
    if (metadata->kind == MESH_KIND_SCHUR) {
        printf(",\"layout\":[%zu,%zu,%zu]", metadata->schur.boundary, metadata->schur.blocks,
               metadata->schur.dimension);
    } else if (mesh_inference_kind(metadata->kind)) {
        const Inference *model = metadata->inference;
        printf(",\"layout\":[%zu,%zu,%zu,%zu,%zu]", model->n, model->bags, model->factors,
               model->cuts, model->cells);
    } else {
        printf(",\"layout\":[%zu,%zu,%zu,%zu]", metadata->layout[0], metadata->layout[1],
               metadata->layout[2], metadata->layout[3]);
    }
    putchar('}');
}

static void print_trial(const char *label, const Trial *trial)
{
    printf(",\"%s\":{\"status\":", label);
    print_string(mesh_status_string(trial->status));
    printf(",\"reserved_units\":%zu,\"inner_units\":%zu", trial->reserved, trial->inner);
    if (trial->work.policy) {
        printf(",\"released_units\":%zu,\"peak_reserved\":%zu,\"largest_reservation\":%zu,"
               "\"direct_units\":%zu,\"opaque_units\":%zu,\"resource\":%d,\"saturated\":%s",
               trial->work.released_work, trial->work.peak_reserved_work, trial->work.largest_reservation,
               trial->work.direct_work, trial->work.opaque_work, (int)trial->work.resource,
               trial->work.issued_work_overflow || trial->work.released_work_overflow ? "true" : "false");
        printf(",\"debit_fingerprint\":\"%016" PRIx64 "\"", trial->debit_fingerprint);
        printf(",\"largest_phase\":%zu", trial->work.largest_phase);
        printf(",\"requested\":%zu,\"remaining\":%zu,\"node\":%" PRIu32
               ",\"broken_proof\":%s,\"phase\":", trial->work.requested, trial->work.remaining,
               trial->work.node, trial->work.broken_proof ? "true" : "false");
        if (trial->work.phase)
            print_string(trial->work.phase);
        else
            fputs("null", stdout);
    }
    printf(",\"status_code\":%d,\"work_units\":%zu,\"live_bytes\":%zu,\"peak_bytes\":%zu,"
           "\"output_bytes\":%zu,\"alloc_calls\":%zu,\"work_limit\":%zu,\"live_limit\":%zu,\"output_limit\":%zu}",
           (int)trial->status, trial->usage.charged_work, trial->usage.live_bytes, trial->usage.peak_bytes,
           trial->usage.emitted_bytes, trial->allocations, trial->caps.work, trial->caps.live, trial->caps.output);
}

static void print_optional_text(const char *text)
{
    if (text)
        print_string(text);
    else
        fputs("null", stdout);
}

static bool balanced_trial(const Trial *trial)
{
    const MeshWorkDiagnosticV2 *work = &trial->work;
    return !work->issued_work_overflow && !work->released_work_overflow &&
           work->released_work <= work->issued_work &&
           work->issued_work - work->released_work == work->scoped_work &&
           work->scoped_work <= trial->usage.charged_work &&
           trial->usage.charged_work - work->scoped_work == work->direct_work;
}

static void sweep_phases(const Fixture *fixture, const char *variant, uint64_t shape,
                         uint64_t width_independent)
{
    const size_t gate_limit = cap_setting(fixture, "MESH_BENCH_SWEEP_GATES", 256);
    const size_t work_limit = cap_setting(fixture, "MESH_BENCH_SWEEP_WORK", 4096);
    if (!gate_limit || gate_limit > 4096 || !work_limit)
        fail(fixture, "invalid sweep limits");
    WorkGate *gates = calloc(gate_limit, sizeof *gates);
    if (!gates)
        fail(fixture, "sweep trace allocation");
    PhaseSweep baseline = {.gates = gates, .capacity = gate_limit, .target = SIZE_MAX, .balanced = true};
    const Trial normal = replay_observed(fixture, unlimited, &baseline);
    if (normal.status != MESH_OK)
        fail(fixture, "unlimited sweep replay");
    const bool small = baseline.count <= gate_limit && normal.usage.charged_work <= work_limit;
    fputs("mesh_phase_sweep {\"pin\":", stdout);
    print_string(fixture->pin);
    fputs(",\"variant\":", stdout);
    print_string(variant);
    printf(",\"shape\":\"%016" PRIx64 "\",\"width_independent_shape\":\"%016" PRIx64
           "\",\"gate_count\":%zu,\"trace_capacity\":%zu,\"trace_balanced\":%s,"
           "\"within_gate_limit\":%s,\"within_work_limit\":%s",
           shape, width_independent, baseline.count, baseline.maximum_capacity,
           baseline.balanced && balanced_trial(&normal) ? "true" : "false",
           baseline.count <= gate_limit ? "true" : "false",
           normal.usage.charged_work <= work_limit ? "true" : "false");
    print_operands(fixture);
    print_trial("success", &normal);
    fputs(",\"boundaries\":[", stdout);
    size_t passed = 0;
    for (size_t i = 0; small && i < baseline.count; ++i) {
        const WorkGate *gate = &gates[i];
        PhaseSweep attempt = {.gates = gates, .target = i, .matched = true, .balanced = true};
        const Trial refusal = replay_observed(fixture, unlimited, &attempt);
        attempt.balanced = attempt.balanced && balanced_trial(&refusal);
        const bool retained = refusal.usage.charged_work == gate->committed &&
                              refusal.debit_fingerprint == gate->debits;
        const bool first = refusal.status == MESH_BUDGET && refusal.work.resource == MESH_RESOURCE_WORK &&
                           refusal.caps.work == gate->committed + gate->requested - 1 &&
                           refusal.work.requested == gate->requested &&
                           refusal.work.remaining == gate->requested - 1 &&
                           refusal.work.node == gate->node && same_text(refusal.work.phase, gate->phase);
        const bool passed_gate = attempt.reached && attempt.matched && attempt.balanced && retained && first;
        passed += passed_gate;
        printf("%s{\"ordinal\":%zu,\"gate\":", i ? "," : "", i);
        print_string(gate->gate);
        fputs(",\"phase\":", stdout);
        print_optional_text(gate->phase);
        printf(",\"node\":%" PRIu32 ",\"committed\":%zu,\"required\":%zu,"
               "\"prefix_debits\":\"%016" PRIx64 "\",\"prefix_matched\":%s,"
               "\"reached\":%s,\"trace_balanced\":%s,\"retained\":%s,\"first_failure\":%s,\"passed\":%s",
               gate->node, gate->committed, gate->requested, gate->debits,
               attempt.matched ? "true" : "false", attempt.reached ? "true" : "false",
               attempt.balanced ? "true" : "false", retained ? "true" : "false",
               first ? "true" : "false", passed_gate ? "true" : "false");
        print_trial("refusal", &refusal);
        putchar('}');
    }
    printf("],\"passed\":%zu}\n", passed);
    free(gates);
}

/* Preserve the enclosures that were checked by the independent grid.
 * Scanning a vector is deliberately outside all measurement intervals. */
static void print_interval(const Fixture *fixture, MeshInterval bounds, size_t *count)
{
    if (!isfinite(bounds.lower) || !isfinite(bounds.upper) || bounds.lower > bounds.upper)
        fail(fixture, "invalid output enclosure");
    printf("%s[%.17g,%.17g]", *count ? "," : "", bounds.lower, bounds.upper);
    ++*count;
}

static void print_enclosures(const Fixture *fixture, const MeshValue *v, size_t *count)
{
    if (v->meta.kind == MESH_KIND_INTERVAL) {
        print_interval(fixture, v->data.interval, count);
    } else if (v->meta.kind == MESH_KIND_TUPLE) {
        for (size_t i = 0; i < v->data.tuple.count; ++i)
            print_enclosures(fixture, v->data.tuple.items[i], count);
    } else if (v->meta.kind == MESH_KIND_NUM_VECTOR && v->meta.info.domain == MESH_DOMAIN_INTERVAL) {
        const size_t n = v->meta.layout[MESH_VECTOR_LENGTH];
        const uint64_t *ids = v->data.native.payload;
        const MeshNum *cells = (const MeshNum *)(const void *)(ids + n);
        for (size_t i = 0; i < n; ++i)
            print_interval(fixture, cells[i].interval, count);
    }
}

#ifdef MESH_BENCH_RECOUNT
#include "recount.h"
#endif

MeshApiStatus mesh_bench_call_specialist(MeshContext *ctx, const char *pin, const MeshRequest *request,
    const MeshValue *const *inputs, size_t arity, const MeshPolicy *policy, MeshValue **out)
{
    /* A successful call can publish into a slot in the operand array. */
    const MeshValue *operands[MESH_API_INPUTS];
    if (inputs && arity <= MESH_API_INPUTS)
        memcpy(operands, inputs, arity * sizeof *inputs);
    const MeshApiStatus status = mesh_call_specialist(ctx, pin, request, inputs, arity, policy, out);
    if (status != MESH_OK || !mesh_bench_pin_requested(pin) || ctx->extensions)
        return status;
    if (ctx->execution->facade_work_v2) {
        const MeshWorkDiagnosticV2 d = mesh_context_work_diagnostic_v2(ctx);
        if (d.broken_proof || d.reserved_work)
            return MESH_INTERNAL;
        printf("mesh_application %s %zu\n", pin, d.charged_delta);
        return status;
    }
    const int saved_errno = errno;
    inputs = operands;
    Fixture fixture = {
        .ctx = ctx, .pin = pin, .request = request, .inputs = inputs, .arity = arity, .policy = policy,
        .expected = *out, .original = *ctx, .execution = *ctx->execution, .expected_references = (*out)->references,
    };
    fenv_t environment;
    if (fegetenv(&environment))
        fail(&fixture, "cannot save floating-point environment");
    uint64_t shape, width_independent, attributes;
    const char *variant = active_variant ? active_variant : getenv("MESH_BENCH_VARIANT");
    if (!variant)
        variant = "";
    if (!observe(&fixture, variant, &shape, &width_independent, &attributes)) {
        if (fesetenv(&environment))
            fail(&fixture, "cannot restore floating-point environment");
        errno = saved_errno;
        return status;
    }
    if (ctx->execution->allocator != &ctx->config.allocator || ctx->execution->work_reserved)
        fail(&fixture, "invalid baseline execution state");
    for (size_t i = 0; i < arity; ++i)
        fixture.references[i] = inputs[i]->references;

    /* Replay the same prepared handles in an isolated ledger. Setup and
     * the original oracle continue under their original context contract. */
    MeshWorkLedger ledger;
    MeshMetadata replay_meta = {0};
    fixture.replay_meta = &replay_meta;
    const char *work_policy = getenv("MESH_BENCH_WORK_POLICY");
    if (work_policy && *work_policy) {
        if (strcmp(work_policy, "guaranteed") && strcmp(work_policy, "incremental"))
            fail(&fixture, "unknown work policy");
        fixture.policy_work = !strcmp(work_policy, "guaranteed") ? MESH_WORK_GUARANTEED : MESH_WORK_INCREMENTAL;
        fixture.ledger = &ledger;
    }
    for (size_t i = 0; i < fixture.arity; ++i)
        fixture.operand_fingerprints[i] = operand_fingerprint(&fixture, fixture.inputs[i]);
#ifdef MESH_BENCH_RECOUNT
    if (fixture.ledger) {
        recount_fixture(&fixture, variant, shape);
        check_operands(&fixture);
        *ctx->execution = fixture.execution;
        *ctx = fixture.original;
        if (fesetenv(&environment))
            fail(&fixture, "cannot restore floating-point environment");
        errno = saved_errno;
        return status;
    }
#endif
    if (getenv("MESH_BENCH_SWEEP_WORK")) {
        if (!fixture.ledger || fixture.policy_work != MESH_WORK_INCREMENTAL)
            fail(&fixture, "phase sweep requires incremental accounting");
        sweep_phases(&fixture, variant, shape, width_independent);
        check_operands(&fixture);
        *ctx->execution = fixture.execution;
        *ctx = fixture.original;
        if (fesetenv(&environment))
            fail(&fixture, "cannot restore floating-point environment");
        errno = saved_errno;
        return status;
    }
    /* The maximum prefix cost plus root headroom is necessary for this
     * stream. Test that limit and its predecessor against actual execution.
     * No binary search or global monotonicity assumption is needed for v2. */
    PhaseSweep trace = {.target = SIZE_MAX, .balanced = true};
    const Trial success = replay_observed(&fixture, unlimited, fixture.ledger ? &trace : NULL);
    if (success.status != MESH_OK) {
        fprintf(stderr, "status=%d resource=%d phase=%s requested=%zu available=%zu charged=%zu\n",
                success.status, success.work.resource, success.work.phase ? success.work.phase : "-",
                success.work.requested, success.work.remaining, success.usage.charged_work);
        fail(&fixture, "unlimited replay");
    }
    uint64_t output_digest;
    const Comparison comparison = verify_repetition(&fixture, &output_digest);

    const size_t live = fixture.execution.usage.live_bytes;
    const size_t extra = cap_setting(&fixture, "MESH_BENCH_BYTE_CAP", 64 * 1024);
    const Caps fixed_caps = {
        cap_setting(&fixture, "MESH_BENCH_WORK_CAP", 50000),
        extra > SIZE_MAX - live ? SIZE_MAX : live + extra,
        cap_setting(&fixture, "MESH_BENCH_OUTPUT_CAP", 64 * 1024),
    };
    /* Separate the common storage experiment from Mesh-specific work and
     * emission limits. Only the request itself is on the single-call clock. */
    Caps memory_caps = unlimited;
    memory_caps.live = fixed_caps.live;
    reset(&fixture, memory_caps, NULL);
    MeshValue *limited = NULL;
    const uint64_t start = bench_time_ns();
    const MeshApiStatus admitted = invoke(&fixture, &limited);
    const uint64_t duration = bench_time_ns() - start;
    if (admitted == MESH_OK) {
        if (!limited || !replay_metadata(&fixture, fixture.expected, limited))
            fail(&fixture, "memory-only replay result");
        mesh_value_release(limited);
    } else if (admitted != MESH_BUDGET || limited) {
        fail(&fixture, "memory-only admission");
    }
    check_cleanup(&fixture, NULL);
    const Trial fixed = replay(&fixture, fixed_caps);
    const Trial work_only = cap_trial(&fixture, true, fixed_caps.work);
    Trial output_only = {0};
    if (fixture.ledger)
        output_only = replay(&fixture, (Caps){SIZE_MAX, SIZE_MAX, fixed_caps.output});
    /* Total live caps include the prepared operands. Never run a context
     * whose starting residency already exceeds its limit. */
    const Caps profiles[] = {{100000000, 256u << 20, 16u << 20},
                             {1000000000, 512u << 20, 64u << 20}};
    Trial measured[2] = {0};
    for (size_t i = 0; i < 2; ++i)
        if (live <= profiles[i].live)
            measured[i] = replay(&fixture, profiles[i]);
    if (fixed.status != MESH_OK && fixed.status != MESH_BUDGET)
        fail(&fixture, "fixed budget status");
    Trial work_admission, work_refusal, byte_admission, byte_refusal;
    if (fixture.ledger) {
        if (!trace.balanced || !trace.count || trace.maximum_capacity < success.usage.charged_work)
            fail(&fixture, "missing root capacity witness");
        work_admission = cap_trial(&fixture, true, trace.maximum_capacity);
        work_refusal = cap_trial(&fixture, true, trace.maximum_capacity - 1);
        if (work_admission.status != MESH_OK || work_refusal.status != MESH_BUDGET ||
            work_admission.debit_fingerprint != success.debit_fingerprint)
            fail(&fixture, "capacity witness does not reproduce the pinned stream");
    } else {
        boundary(&fixture, true, success.usage.charged_work, &work_admission, &work_refusal);
    }
    boundary(&fixture, false, success.usage.peak_bytes, &byte_admission, &byte_refusal);

    size_t count = 1;
    uint64_t elapsed[BENCH_TIMING_REPS];
    BenchWindow windows[BENCH_TIMING_REPS];
    for (;;) {
        const size_t next = bench_timing_batch(count, batch(&fixture, count, NULL));
        if (next == count)
            break;
        count = next;
    }
    for (size_t i = 0; i < BENCH_TIMING_REPS; ++i)
        elapsed[i] = batch(&fixture, count, &windows[i]);
    bench_timing_windows(windows);
    const uint64_t throughput_one = batch(&fixture, 1, NULL);
    const bool measure_throughput = throughput_one < UINT64_C(1000000);
    const uint64_t throughput_four = measure_throughput ? batch(&fixture, 4, NULL) : 0;
    const uint64_t throughput_sixteen = measure_throughput ? batch(&fixture, 16, NULL) : 0;

    check_operands(&fixture);
    fputs("mesh_pin {\"pin\":", stdout);
    print_string(pin);
    if (fixture.ledger)
        print_operands(&fixture);
    printf(",\"payload\":{\"scheme\":\"mesh.bench.payload.v1\",\"result\":\"%016" PRIx64
           "\",\"inputs\":[", output_digest);
    for (size_t i = 0; i < fixture.arity; ++i)
        printf("%s\"%016" PRIx64 "\"", i ? "," : "", fixture.operand_fingerprints[i]);
    fputs("]}", stdout);
    *ctx->execution = fixture.execution;
    *ctx = fixture.original;
    fputs(",\"operation\":", stdout);
    print_string(request->operation_id);
    fputs(",\"variant\":", stdout);
    print_string(variant);
    printf(",\"width_independent_shape\":\"%016" PRIx64 "\"", width_independent);
    printf(",\"shape\":\"%016" PRIx64 "\",\"attribute_shape\":\"%016" PRIx64
           "\",\"attribute_count\":%zu,\"inputs\":[", shape, attributes, request->attr_count);
    for (size_t i = 0; i < arity; ++i) {
        if (i)
            putchar(',');
        print_info(&inputs[i]->meta);
    }
    fputs("],\"result\":", stdout);
    print_info(fixture.ledger ? fixture.replay_meta : &fixture.expected->meta);
    if (*variant && fixture.expected->meta.info.guarantee == MESH_PRECISION_ENCLOSED) {
        size_t count = 0;
        fputs(",\"enclosures\":[", stdout);
        print_enclosures(&fixture, fixture.expected, &count);
        putchar(']');
    }
    fputs(",\"work_model\":", stdout);
    print_string(success.usage.work_model);
    if (fixture.ledger) {
        fputs(",\"work_policy\":", stdout);
        print_string(work_policy);
        printf(",\"capacity_witness\":{\"gate_count\":%zu,\"committed\":%zu,"
               "\"required\":%zu,\"node\":%" PRIu32 ",\"gate\":",
               trace.count, trace.peak.committed, trace.peak.requested, trace.peak.node);
        print_string(trace.peak.gate);
        fputs(",\"phase\":", stdout);
        print_optional_text(trace.peak.phase);
        putchar('}');
    }
    printf(",\"baseline_live_bytes\":%zu,\"comparison\":{\"canonical\":%zu,\"dense_i64\":%zu,"
           "\"numeric_vector\":%zu,\"unsigned_vector\":%zu,\"identity\":%zu,\"metadata_only\":%zu",
           live, comparison.canonical, comparison.dense, comparison.numeric_vector, comparison.unsigned_vector,
           comparison.identity, comparison.metadata);
    printf(",\"native_payload\":%zu", comparison.native_payload);
    putchar('}');
    printf(",\"memory_trial\":{\"executed\":%s,\"duration_ns\":%" PRIu64 ",\"limit\":%zu}",
           admitted == MESH_OK ? "true" : "false", duration, extra);
    print_trial("success", &success);
    print_trial("work_only", &work_only);
    if (fixture.ledger)
        print_trial("output_only", &output_only);
    for (size_t i = 0; i < 2; ++i)
        if (live <= profiles[i].live)
            print_trial(i ? "high_capacity" : "default_budget", &measured[i]);
    print_trial("fixed", &fixed);
    print_trial("work_admission", &work_admission);
    print_trial("work_refusal", &work_refusal);
    print_trial("byte_admission", &byte_admission);
    print_trial("byte_refusal", &byte_refusal);
    fputs(",\"elapsed_ns\":[", stdout);
    for (size_t i = 0; i < BENCH_TIMING_REPS; ++i)
        printf("%s%" PRIu64, i ? "," : "", elapsed[i]);
    fputs("],\"iterations\":[", stdout);
    for (size_t i = 0; i < BENCH_TIMING_REPS; ++i)
        printf("%s%zu", i ? "," : "", count);
    printf("],\"throughput\":[{\"iterations\":1,\"elapsed_ns\":%" PRIu64 "}", throughput_one);
    if (measure_throughput)
        printf(",{\"iterations\":4,\"elapsed_ns\":%" PRIu64 "},"
               "{\"iterations\":16,\"elapsed_ns\":%" PRIu64 "}", throughput_four, throughput_sixteen);
    puts("]}");
    if (fesetenv(&environment))
        fail(&fixture, "cannot restore floating-point environment");
    errno = saved_errno;
    return status;
}
