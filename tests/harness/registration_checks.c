#define MESH_TEST_REPLAY_IMPLEMENTATION
#include <replay.h>
#include "api/native.h"
#include "specialists/discrete/inference.h"
#include "core/execution.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Keep records separate so the system allocator and sanitizers still see
 * the exact payload extent. Records are test infrastructure and must never
 * change the allocation ordinal used by the existing fault replays. */
typedef struct TrialBlock {
    struct TrialBlock *next;
    void *address;
    size_t bytes;
} TrialBlock;

typedef struct {
    TrialBlock *blocks;
    const MeshExecution *execution;
    size_t attempted, fail_on, live, peak;
} TrialAllocator;

typedef struct {
    MeshContext *ctx;
    const char *pin;
    const MeshRequest *request;
    const MeshValue *operands[MESH_API_INPUTS];
    size_t arity;
    const MeshPolicy *policy;
    MeshValue *marker;
    size_t references[MESH_API_INPUTS], handles, live, emitted, emitted_on_success;
    const void *descriptor;
    size_t descriptor_size;
} Fixture;

typedef struct {
    MeshApiStatus status;
    MeshAccounting usage;
    size_t allocations;
} Trial;

static void fail(const Fixture *fixture, const char *check, size_t value, MeshApiStatus status)
{
    fprintf(stderr, "Registration check failed for %s, %s (%zu), status=%s\n",
            fixture->pin ? fixture->pin : "(null)", check, value, mesh_status_string(status));
    abort();
}

/* Execution posts a change immediately after the allocator returns. Check
 * the previous change on the next callback and the final one at trial exit. */
static void check_ledger(const TrialAllocator *allocator)
{
    if (allocator->execution->usage.live_bytes != allocator->live ||
        allocator->execution->usage.peak_bytes != allocator->peak) {
        fprintf(stderr, "Trial byte accounting disagrees at allocation %zu (fault %zu)\n",
                allocator->attempted, allocator->fail_on);
        abort();
    }
}

static TrialBlock **find_block(TrialAllocator *allocator, const void *address)
{
    TrialBlock **link = &allocator->blocks;
    while (*link && (*link)->address != address)
        link = &(*link)->next;
    if (!*link) {
        fputs("Trial release or resize has no matching acquisition\n", stderr);
        abort();
    }
    return link;
}

static void record_block(TrialAllocator *allocator, TrialBlock *block, void *memory, size_t bytes)
{
    if (bytes > SIZE_MAX - allocator->live)
        abort();
    allocator->live += bytes;
    if (allocator->live > allocator->peak)
        allocator->peak = allocator->live;
    block->address = memory;
    block->bytes = bytes;
}

static void *trial_allocate(void *state, size_t bytes)
{
    TrialAllocator *allocator = state;
    check_ledger(allocator);
    if (++allocator->attempted == allocator->fail_on)
        return NULL;
    void *memory = malloc(bytes ? bytes : 1);
    if (!memory)
        return NULL;
    TrialBlock *block = malloc(sizeof *block);
    if (!block)
        abort();
    block->next = allocator->blocks;
    allocator->blocks = block;
    record_block(allocator, block, memory, bytes);
    return memory;
}

static void trial_free(void *state, void *memory)
{
    TrialAllocator *allocator = state;
    check_ledger(allocator);
    if (memory) {
        TrialBlock **link = find_block(allocator, memory);
        TrialBlock *block = *link;
        *link = block->next;
        allocator->live -= block->bytes;
        free(block);
    }
    free(memory);
}

static void *trial_reallocate(void *state, void *memory, size_t bytes)
{
    if (!memory)
        return trial_allocate(state, bytes);
    if (!bytes) {
        trial_free(state, memory);
        return NULL;
    }
    TrialAllocator *allocator = state;
    check_ledger(allocator);
    TrialBlock *block = *find_block(allocator, memory);
    if (++allocator->attempted == allocator->fail_on)
        return NULL;
    void *resized = realloc(memory, bytes);
    if (resized) {
        allocator->live -= block->bytes;
        record_block(allocator, block, resized, bytes);
    }
    return resized;
}

static MeshAllocator begin_trial(const Fixture *fixture, TrialAllocator *allocator, size_t work, size_t live)
{
    MeshContext *ctx = fixture->ctx;
    MeshExecution *execution = ctx->execution;
    const MeshAllocator original_allocator = ctx->config.allocator;
    ctx->config.allocator = (MeshAllocator){allocator, trial_allocate, trial_reallocate, trial_free};
    ctx->config.budget.work_units = work;
    ctx->config.budget.live_bytes = live;
    execution->limits = (MeshLimits){work, live};
    execution->usage.work = 0;
    if (execution->facade_work_v2) {
        /* Each trial has its own zero-based counters and no caller probes. */
        MeshWorkLedger *ledger = execution->facade_ledger;
        *ledger = (MeshWorkLedger){.owner = ctx, .policy = ledger->policy};
    }
    execution->reserved_total = execution->undebited_total = 0;
    execution->usage.peak_bytes = fixture->live;
    allocator->execution = execution;
    allocator->live = allocator->peak = fixture->live;
    ctx->emitted_bytes = fixture->emitted;
    return original_allocator;
}

static Trial end_trial(const Fixture *fixture, MeshAllocator original_allocator, const TrialAllocator *allocator,
                       MeshApiStatus status, size_t work, size_t live)
{
    MeshContext *ctx = fixture->ctx;
    check_ledger(allocator);
    const MeshAccounting usage = mesh_context_usage(ctx);
    if (ctx->execution->facade_work_v2) {
        const MeshWorkLedger *ledger = ctx->execution->facade_ledger;
        if (ledger->scope || ledger->reserved || ledger->operation_depth)
            fail(fixture, "unclosed work scope", allocator->fail_on, status);
    }
    const size_t expected_output = status == MESH_OK ? fixture->emitted_on_success : fixture->emitted;
    if (usage.live_bytes != fixture->live || usage.emitted_bytes != expected_output ||
        ctx->handles != fixture->handles || allocator->blocks || ctx->execution->work_reserved ||
        ctx->execution->undebited_total > ctx->execution->reserved_total ||
        ctx->execution->reserved_total > usage.charged_work ||
        usage.charged_work > work || usage.peak_bytes > live)
        fail(fixture, "accounting or cleanup", allocator->fail_on, status);
    ctx->config.allocator = original_allocator;
    return (Trial){status, usage, allocator->attempted};
}

static void check_result_metadata(const Fixture *fixture, const MeshValue *result, size_t trial)
{
    MeshValueInfo expected, observed;
    if (!result || result->context != fixture->ctx || !result->references ||
        mesh_value_describe(fixture->marker, &expected) != MESH_OK ||
        mesh_value_describe(result, &observed) != MESH_OK || expected.domain != observed.domain ||
        expected.guarantee != observed.guarantee || strcmp(expected.format_id, observed.format_id))
        fail(fixture, "replay result metadata or ownership", trial, MESH_OK);
}

static Trial run(const Fixture *fixture, const MeshRequest *request, const MeshValue *const *inputs,
                 size_t arity, const MeshPolicy *policy, size_t work, size_t live, size_t fail_on,
                 size_t *ownership)
{
    MeshContext *ctx = fixture->ctx;
    TrialAllocator allocator = {.fail_on = fail_on};
    const MeshAllocator original_allocator = begin_trial(fixture, &allocator, work, live);

    const size_t original_references = fixture->marker->references;
    MeshValue *owned_inputs[MESH_API_INPUTS];
    if (ownership) {
        for (size_t i = 0; i < arity; ++i) {
            owned_inputs[i] = (MeshValue *)inputs[i];
            const MeshApiStatus retained = mesh_value_retain(owned_inputs[i]);
            if (retained != MESH_OK)
                fail(fixture, "retain replay input", i, retained);
        }
    }
    const size_t marker_references = fixture->marker->references;
    MeshValue *result = fixture->marker;
    const MeshApiStatus status = mesh_call_specialist(ctx, fixture->pin, request, inputs, arity, policy, &result);
    if (mesh_context_diagnostic(ctx).code != status)
        fail(fixture, "diagnostic", fail_on, status);
    if (status == MESH_OK) {
        check_result_metadata(fixture, result, fail_on);
        if (ownership) {
            /* The published value may be an alias. Its owned reference is
             * independent of the references held to the replay inputs. */
            if (result == fixture->marker && result->references <= marker_references)
                fail(fixture, "unretained result alias", 0, status);
            for (size_t i = 0; i < arity; ++i) {
                size_t borrowed_references = fixture->references[i];
                for (size_t j = 0; j < arity; ++j)
                    borrowed_references += result == owned_inputs[j];
                if (result == owned_inputs[i] && result->references <= borrowed_references)
                    fail(fixture, "unretained input alias", i, status);
            }
            const size_t published_references = result->references;
            const MeshApiStatus retained = mesh_value_retain(result);
            if (retained != MESH_OK || result->references != published_references + 1)
                fail(fixture, "retain published value", 0, retained);
            ++*ownership;
            mesh_value_release(result);
            if (result->references != published_references)
                fail(fixture, "release published reference", 0, status);
            ++*ownership;
        }
    } else if (result != fixture->marker) {
        fail(fixture, "changed result on refusal", fail_on, status);
    }
    if (ownership) {
        for (size_t i = 0; i < arity; ++i) {
            const size_t references = owned_inputs[i]->references;
            if (references <= 1)
                fail(fixture, "missing replay input reference", i, status);
            mesh_value_release(owned_inputs[i]);
            if (owned_inputs[i]->references != references - 1)
                fail(fixture, "release replay input reference", i, status);
            ++*ownership;
        }
        if (status == MESH_OK) {
            check_result_metadata(fixture, result, fail_on);
            ++*ownership;
        }
    }
    if (status == MESH_OK)
        mesh_value_release(result);
    if (fixture->marker->references != original_references)
        fail(fixture, "changed original result ownership", 0, status);
    for (size_t i = 0; i < fixture->arity; ++i)
        if (fixture->operands[i]->references != fixture->references[i])
            fail(fixture, "changed input ownership", i, status);
    return end_trial(fixture, original_allocator, &allocator, status, work, live);
}

static Trial replay(const Fixture *fixture, size_t work, size_t live, size_t fail_on)
{
    return run(fixture, fixture->request, fixture->operands, fixture->arity, fixture->policy, work, live, fail_on,
               NULL);
}

static void refusal(const Fixture *fixture, const MeshRequest *request, const MeshValue *const *inputs,
                    size_t arity, const MeshPolicy *policy, MeshApiStatus expected, const char *check)
{
    const Trial trial = run(fixture, request, inputs, arity, policy, SIZE_MAX, SIZE_MAX, 0, NULL);
    if (trial.status != expected)
        fail(fixture, check, arity, trial.status);
}

static size_t guards(const Fixture *fixture, MeshValue *foreign)
{
    MeshRequest bad = *fixture->request;
    const MeshValue *operands[MESH_API_INPUTS + 1] = {0};
    memcpy(operands, fixture->operands, fixture->arity * sizeof *operands);
    operands[fixture->arity] = fixture->marker;
    bad.operation_id = NULL;
    refusal(fixture, &bad, operands, fixture->arity, fixture->policy, MESH_INVALID, "missing operation");
    bad = *fixture->request;
    bad.attrs = NULL;
    bad.attr_count = 1;
    refusal(fixture, &bad, operands, fixture->arity, fixture->policy, MESH_INVALID, "missing attribute array");
    MeshPolicy policy = fixture->policy ? *fixture->policy : mesh_policy_default();
    policy.precision = MESH_PRECISION_IEEE64;
    refusal(fixture, fixture->request, operands, fixture->arity, &policy, MESH_GUARANTEE, "IEEE64 guarantee");
    const MeshApiStatus extra = fixture->arity == MESH_API_INPUTS ? MESH_INVALID : MESH_NO_ROUTE;
    refusal(fixture, fixture->request, operands, fixture->arity + 1, fixture->policy, extra, "extra operand");
    if (fixture->arity)
        refusal(fixture, fixture->request, operands, fixture->arity - 1, fixture->policy, MESH_NO_ROUTE, "missing operand");
    for (size_t i = 0; i < fixture->arity; ++i) {
        operands[i] = NULL;
        refusal(fixture, fixture->request, operands, fixture->arity, fixture->policy, MESH_INVALID, "null operand");
        operands[i] = foreign;
        refusal(fixture, fixture->request, operands, fixture->arity, fixture->policy, MESH_INVALID, "foreign operand");
        operands[i] = fixture->operands[i];
    }
    size_t checked = 4 + (fixture->arity != 0) + 2 * fixture->arity;
    if (fixture->request->attr_count) {
        const MeshAttr duplicate[] = {fixture->request->attrs[0], fixture->request->attrs[0]};
        bad = (MeshRequest){fixture->request->operation_id, duplicate, 2};
        refusal(fixture, &bad, operands, fixture->arity, fixture->policy, MESH_INVALID, "duplicate attribute");
        ++checked;
    }
    return checked;
}

static MeshApiStatus capped(const Fixture *fixture, bool work, size_t cap)
{
    return replay(fixture, work ? cap : SIZE_MAX, work ? SIZE_MAX : cap, 0).status;
}

typedef MeshApiStatus (*CapTrial)(const Fixture *, bool, size_t);

static size_t boundary(const Fixture *fixture, CapTrial trial, bool work, size_t high)
{
    const char *check = work ? "work boundary" : "live boundary";
    size_t low = work ? 0 : fixture->live;
    const MeshApiStatus at_low = trial(fixture, work, low);
    if (at_low != MESH_BUDGET)
        fail(fixture, check, low, at_low);
    MeshApiStatus at_high = trial(fixture, work, high);
    while (at_high == MESH_BUDGET && high < SIZE_MAX) {
        low = high;
        high = high > SIZE_MAX / 2 ? SIZE_MAX : high * 2;
        at_high = trial(fixture, work, high);
    }
    if (at_high != MESH_OK)
        fail(fixture, check, high, at_high);
    while (high - low > 1) {
        const size_t middle = low + (high - low) / 2;
        const MeshApiStatus status = trial(fixture, work, middle);
        if (status == MESH_OK)
            high = middle;
        else if (status == MESH_BUDGET)
            low = middle;
        else
            fail(fixture, check, middle, status);
    }
    return high;
}

/* Reimport creates a fresh identity. Compare the model dimensions and
 * bounds that the inference probes actually consume. */
static bool same_layout(const MeshMetadata *a, const MeshMetadata *b)
{
    /* Repeated imports own distinct copies of the partition. */
    if (a->kind == MESH_KIND_SCHUR)
        return a->schur.boundary == b->schur.boundary && a->schur.blocks == b->schur.blocks &&
               a->schur.dimension == b->schur.dimension && a->schur.sizes && b->schur.sizes &&
               !memcmp(a->schur.sizes, b->schur.sizes, a->schur.blocks * sizeof(size_t));
    if (!mesh_inference_kind(a->kind))
        return !memcmp(a->layout, b->layout, sizeof a->layout);
    const Inference *x = a->inference, *y = b->inference;
    if (x->n != y->n || x->bags != y->bags || x->factors != y->factors || x->cuts != y->cuts ||
        x->stride != y->stride || x->cells != y->cells || x->edges != y->edges ||
        x->bits != y->bits || x->cases != y->cases || x->visits != y->visits ||
        x->max_degree != y->max_degree || x->validation != y->validation)
        return false;
    for (size_t i = 0; i < x->bags; ++i)
        if (x->bag[i].cells != y->bag[i].cells || x->bag[i].shared != y->bag[i].shared)
            return false;
    return true;
}

static bool same_import_metadata(const MeshMetadata *a, const MeshMetadata *b)
{
    return !strcmp(a->info.format_id, b->info.format_id) &&
           !strcmp(a->info.semantic_kind, b->info.semantic_kind) && a->kind == b->kind && a->unit_mass == b->unit_mass &&
           a->normalized_enclosure == b->normalized_enclosure && a->integer_entries == b->integer_entries &&
           same_layout(a, b) && a->exponent_upper == b->exponent_upper && a->group_count == b->group_count && a->axis_count_high == b->axis_count_high &&
           a->axis.id_base == b->axis.id_base && a->axis.count == b->axis.count && a->axis.arity == b->axis.arity &&
           a->info.domain == b->info.domain && a->info.guarantee == b->info.guarantee &&
           a->info.logical_axis_count == b->info.logical_axis_count && a->info.stored_bytes == b->info.stored_bytes &&
           a->info.coefficient_bits_upper == b->info.coefficient_bits_upper && a->info.terms_upper == b->info.terms_upper &&
           a->info.rank_upper == b->info.rank_upper && a->info.context_bits_upper == b->info.context_bits_upper &&
           a->info.bounds_known == b->info.bounds_known && a->retained_bytes == b->retained_bytes &&
           a->factor_table_bits_upper == b->factor_table_bits_upper &&
           a->info.logical_axis_count_known == b->info.logical_axis_count_known;
}

typedef struct SeenCallFixture {
    struct SeenCallFixture *next;
    char *pin;
    MeshDomain result_domain;
    size_t arity;
    unsigned char input_domains[MESH_API_INPUTS];
} SeenCallFixture;

static SeenCallFixture *seen_call_fixtures;

static void clear_seen_call_fixtures(void)
{
    while (seen_call_fixtures) {
        SeenCallFixture *entry = seen_call_fixtures;
        seen_call_fixtures = entry->next;
        free(entry->pin);
        free(entry);
    }
}

static bool first_fixture(const char *pin, MeshDomain domain, const unsigned char *input_domains, size_t arity)
{
    for (const SeenCallFixture *entry = seen_call_fixtures; entry; entry = entry->next)
        if (!strcmp(entry->pin, pin) && entry->result_domain == domain && entry->arity == arity &&
            !memcmp(entry->input_domains, input_domains, arity))
            return false;

    /* Only replay exact built-in pins. Use a separate default context so
     * inspection cannot change the fixture's counters or diagnostics. */
    MeshContext *catalogue = NULL;
    MeshBlob description = {0};
    if (mesh_context_create(NULL, &catalogue) != MESH_OK)
        abort();
    const MeshApiStatus status = mesh_registry_describe(catalogue, pin, &description);
    if (status != MESH_OK && status != MESH_UNSUPPORTED)
        abort();
    const char *name = description.data ? strchr(description.data, ' ') : NULL;
    const size_t length = strlen(pin);
    const bool exact = name && !strncmp(name + 1, pin, length) && name[1 + length] == ' ';
    mesh_blob_release(catalogue, &description);
    if (mesh_context_destroy(catalogue) != MESH_OK)
        abort();
    if (!exact)
        return false;

    if (!seen_call_fixtures && atexit(clear_seen_call_fixtures))
        abort();
    SeenCallFixture *entry = malloc(sizeof *entry);
    char *copy = malloc(length + 1);
    if (!entry || !copy)
        abort();
    memcpy(copy, pin, length + 1);
    *entry = (SeenCallFixture){.next = seen_call_fixtures, .pin = copy, .result_domain = domain, .arity = arity};
    memcpy(entry->input_domains, input_domains, arity);
    seen_call_fixtures = entry;
    return true;
}

/* Replays overwrite both diagnostic text buffers and accounting state.
 * Preserve the successful operation, including the separate v2 ledger,
 * so callers see exactly its diagnostics after the fault trials finish. */
typedef struct {
    MeshContext context;
    MeshExecution execution;
    MeshWorkLedger ledger;
} ReplaySnapshot;

static ReplaySnapshot snapshot_operation(const MeshContext *ctx)
{
    ReplaySnapshot saved = {.context = *ctx, .execution = *ctx->execution};
    if (saved.execution.facade_work_v2)
        saved.ledger = *saved.execution.facade_ledger;
    return saved;
}

static void restore_operation(MeshContext *ctx, const ReplaySnapshot *saved)
{
    *ctx = saved->context;
    *ctx->execution = saved->execution;
    if (saved->execution.facade_work_v2)
        *ctx->execution->facade_ledger = saved->ledger;
}

/* Replays borrow the immutable inputs to the oracle fixture. Restore its
 * allocator, limits and accounting only after checking that the replays have
 * released all new memory and references. The library itself is uninstrumented. */
MeshApiStatus mesh_test_call_specialist(MeshContext *ctx, const char *pin, const MeshRequest *request,
    const MeshValue *const *inputs, size_t arity, const MeshPolicy *policy, MeshValue **out)
{
    Fixture fixture = {.ctx = ctx, .pin = pin, .request = request, .arity = arity, .policy = policy};
    if (ctx)
        fixture.emitted = mesh_context_usage(ctx).emitted_bytes;
    if (inputs && arity <= MESH_API_INPUTS && arity)
        memcpy(fixture.operands, inputs, arity * sizeof *inputs);
    const MeshApiStatus status = mesh_call_specialist(ctx, pin, request, inputs, arity, policy, out);
    if (status != MESH_OK)
        return status;
    if (!ctx || !pin || !request || !out || !*out || arity > MESH_API_INPUTS)
        fail(&fixture, "invalid successful call", arity, status);
    const MeshDomain domain = (*out)->meta.info.domain;
    if ((unsigned)domain > MESH_DOMAIN_IEEE64)
        fail(&fixture, "invalid result domain", domain, status);
    unsigned char input_domains[MESH_API_INPUTS];
    for (size_t i = 0; i < arity; ++i) {
        const MeshValue *operand = fixture.operands[i];
        if (!operand || (unsigned)operand->meta.info.domain > MESH_DOMAIN_IEEE64)
            fail(&fixture, "invalid operand on successful call", i, status);
        input_domains[i] = (unsigned char)operand->meta.info.domain;
        fixture.references[i] = operand->references;
    }
    if (!first_fixture(pin, domain, input_domains, arity))
        return status;

    MeshContext *other = NULL;
    MeshValue *foreign = NULL;
    const int64_t one = 1;
    if (mesh_context_create(NULL, &other) != MESH_OK ||
        mesh_value_import(other, "scalar.i64@1", &one, sizeof one, &foreign) != MESH_OK)
        fail(&fixture, "foreign input fixture", 0, status);

    MeshExecution *execution = ctx->execution;
    const ReplaySnapshot saved = snapshot_operation(ctx);
    if (execution->allocator != &ctx->config.allocator || execution->work_reserved)
        fail(&fixture, "invalid replay baseline", 0, status);
    fixture.marker = *out;
    fixture.handles = ctx->handles;
    fixture.live = saved.execution.usage.live_bytes;
    fixture.emitted_on_success = ctx->emitted_bytes;

    size_t ownership = 0;
    const Trial baseline = run(&fixture, request, fixture.operands, arity, policy, SIZE_MAX, SIZE_MAX, 0, &ownership);
    if (baseline.status != MESH_OK)
        fail(&fixture, "successful replay", 0, baseline.status);
    const size_t verified_guards = guards(&fixture, foreign);
    size_t previous_work = 0;
    for (size_t i = 1; i <= baseline.allocations; ++i) {
        const Trial fault = replay(&fixture, SIZE_MAX, SIZE_MAX, i);
        if (fault.status != MESH_NOMEM || fault.allocations < i || fault.usage.charged_work < previous_work)
            fail(&fixture, "allocation failure", i, fault.status);
        previous_work = fault.usage.charged_work;
    }
    const size_t work = boundary(&fixture, capped, true, baseline.usage.charged_work);
    const size_t live = boundary(&fixture, capped, false, baseline.usage.peak_bytes);

    restore_operation(ctx, &saved);
    mesh_value_release(foreign);
    if (mesh_context_destroy(other) != MESH_OK)
        fail(&fixture, "foreign context cleanup", 0, status);
    printf("registration_check %s op=%s domain=%d inputs=", pin, request->operation_id, (int)domain);
    if (!arity)
        fputs("(none)", stdout);
    for (size_t i = 0; i < arity; ++i)
        printf("%s%u", i ? "," : "", (unsigned)input_domains[i]);
    printf(" guards=%zu faults=%zu work=%zu live_extra=%zu format=%s guarantee=%d ownership=%zu",
           verified_guards, baseline.allocations, work, live - fixture.live,
           (*out)->meta.info.format_id, (int)(*out)->meta.info.guarantee, ownership);
#ifdef MESH_REPLAY_ASAN_UBSAN
    fputs(" instrumentation=asan-ubsan", stdout);
#endif
    putchar('\n');
    return status;
}

typedef struct SeenValueFixture {
    struct SeenValueFixture *next;
    size_t size;
    MeshDomain domain;
    char selector[];
} SeenValueFixture;

static SeenValueFixture *seen_value_fixtures;

static void clear_seen_value_fixtures(void)
{
    while (seen_value_fixtures) {
        SeenValueFixture *entry = seen_value_fixtures;
        seen_value_fixtures = entry->next;
        free(entry);
    }
}

static bool first_value_fixture(const char *selector, size_t size, MeshDomain domain)
{
    for (const SeenValueFixture *entry = seen_value_fixtures; entry; entry = entry->next)
        if (entry->size == size && entry->domain == domain && !strcmp(entry->selector, selector))
            return false;
    if (!seen_value_fixtures && atexit(clear_seen_value_fixtures))
        abort();
    const size_t bytes = strlen(selector) + 1;
    SeenValueFixture *entry = malloc(sizeof *entry + bytes);
    if (!entry)
        abort();
    *entry = (SeenValueFixture){.next = seen_value_fixtures, .size = size, .domain = domain};
    memcpy(entry->selector, selector, bytes);
    seen_value_fixtures = entry;
    return true;
}

static Trial run_import(const Fixture *fixture, const void *input, size_t size, size_t work, size_t live,
                        size_t fail_on)
{
    MeshContext *ctx = fixture->ctx;
    TrialAllocator allocator = {.fail_on = fail_on};
    const MeshAllocator original_allocator = begin_trial(fixture, &allocator, work, live);
    MeshValue *result = fixture->marker;
    const MeshApiStatus status = mesh_value_import(ctx, fixture->pin, input, size, &result);
    if (mesh_context_diagnostic(ctx).code != status)
        fail(fixture, "import diagnostic", fail_on, status);
    if (status == MESH_OK) {
        if (!result || result->context != ctx || result->references != 1 ||
            !same_import_metadata(&result->meta, &fixture->marker->meta))
            fail(fixture, "imported ownership or metadata", size, status);
        mesh_value_release(result);
    } else if (result != fixture->marker) {
        fail(fixture, "changed result on import refusal", size, status);
    }
    return end_trial(fixture, original_allocator, &allocator, status, work, live);
}

static Trial replay_import(const Fixture *fixture, size_t work, size_t live, size_t fail_on)
{
    return run_import(fixture, fixture->descriptor, fixture->descriptor_size, work, live, fail_on);
}

static MeshApiStatus capped_import(const Fixture *fixture, bool work, size_t cap)
{
    return replay_import(fixture, work ? cap : SIZE_MAX, work ? SIZE_MAX : cap, 0).status;
}

static size_t import_guards(const Fixture *fixture)
{
    const size_t size = fixture->descriptor_size;
    const Trial missing = run_import(fixture, NULL, size, SIZE_MAX, SIZE_MAX, 0);
    if (missing.status != MESH_INVALID)
        fail(fixture, "null typed descriptor", size, missing.status);
    const size_t invalid_sizes[] = {size - 1, size + 1};
    for (size_t i = 0; i < sizeof invalid_sizes / sizeof *invalid_sizes; ++i) {
        const Trial malformed = run_import(fixture, fixture->descriptor, invalid_sizes[i], SIZE_MAX, SIZE_MAX, 0);
        if (malformed.status != MESH_INVALID)
            fail(fixture, "bad typed descriptor size", invalid_sizes[i], malformed.status);
    }
    return 3;
}

MeshApiStatus mesh_test_value_import(MeshContext *ctx, const char *selector, const void *input, size_t size,
                                    MeshValue **out)
{
    const MeshApiStatus status = mesh_value_import(ctx, selector, input, size, out);
    if (status != MESH_OK)
        return status;
    Fixture fixture = {.ctx = ctx, .pin = selector, .descriptor_size = size};
    if (!ctx || !selector || !input || !out || !*out || !size || size == SIZE_MAX)
        fail(&fixture, "invalid successful import", size, status);
    fixture.marker = *out;
    const MeshValueInfo *info = &fixture.marker->meta.info;
    if (ctx->extensions || !first_value_fixture(selector, size, info->domain))
        return status;

    MeshExecution *execution = ctx->execution;
    const ReplaySnapshot saved = snapshot_operation(ctx);
    if (execution->allocator != &ctx->config.allocator || execution->work_reserved)
        fail(&fixture, "invalid import baseline", 0, status);
    fixture.handles = ctx->handles;
    fixture.live = saved.execution.usage.live_bytes;
    fixture.emitted = ctx->emitted_bytes;
    fixture.emitted_on_success = fixture.emitted;

    /* Both invalid lengths stay within allocated, aligned storage. The valid
     * descriptor's nested pointers remain borrowed throughout the replays. */
    void *descriptor = calloc(size + 1, 1);
    if (!descriptor)
        fail(&fixture, "test descriptor allocation", size, MESH_NOMEM);
    memcpy(descriptor, input, size);
    fixture.descriptor = descriptor;

    const Trial baseline = replay_import(&fixture, SIZE_MAX, SIZE_MAX, 0);
    if (baseline.status != MESH_OK || !baseline.allocations)
        fail(&fixture, "successful import replay", 0, baseline.status);
    const size_t verified_guards = import_guards(&fixture);
    size_t previous_work = 0;
    for (size_t i = 1; i <= baseline.allocations; ++i) {
        const Trial fault = replay_import(&fixture, SIZE_MAX, SIZE_MAX, i);
        if (fault.status != MESH_NOMEM || fault.allocations < i || fault.usage.charged_work < previous_work)
            fail(&fixture, "import allocation failure", i, fault.status);
        previous_work = fault.usage.charged_work;
    }
    const size_t work = boundary(&fixture, capped_import, true, baseline.usage.charged_work);
    const size_t live = boundary(&fixture, capped_import, false, baseline.usage.peak_bytes);
    if (memcmp(input, descriptor, size))
        fail(&fixture, "modified borrowed descriptor", size, status);
    free(descriptor);

    restore_operation(ctx, &saved);
    printf("import_check %s format=%s domain=%d size=%zu guards=%zu faults=%zu work=%zu live_extra=%zu\n",
           selector, info->format_id, (int)info->domain, size, verified_guards, baseline.allocations, work,
           live - fixture.live);
    return status;
}

typedef struct {
    Fixture context;
    const MeshValue *value;
    const char *target;
    const MeshAttr *attrs;
    size_t attr_count, references;
    MeshBlob expected;
} ExportFixture;

static bool same_blob(const MeshBlob *a, const MeshBlob *b)
{
    return a->data == b->data && a->size == b->size && a->_owned == b->_owned;
}

static Trial run_export(const ExportFixture *export, const char *target, const MeshAttr *attrs,
                        size_t count, size_t output_limit, size_t fail_on)
{
    const Fixture *fixture = &export->context;
    MeshContext *ctx = fixture->ctx;
    TrialAllocator allocator = {.fail_on = fail_on};
    const MeshAllocator original_allocator = begin_trial(fixture, &allocator, SIZE_MAX, SIZE_MAX);
    ctx->config.budget.output_bytes = output_limit;
    MeshBlob blob = export->expected;
    const MeshApiStatus status = mesh_value_export(ctx, export->value, target, attrs, count, &blob);
    if (mesh_context_diagnostic(ctx).code != status)
        fail(fixture, "export diagnostic", fail_on, status);
    if (status == MESH_OK) {
        if (!blob._owned || same_blob(&blob, &export->expected) || blob.size != export->expected.size ||
            (blob.size && (!blob.data || memcmp(blob.data, export->expected.data, blob.size))))
            fail(fixture, "changed replay bytes or invalid blob ownership", blob.size, status);
        mesh_blob_release(ctx, &blob);
    } else if (!same_blob(&blob, &export->expected)) {
        fail(fixture, "changed blob on export refusal", fail_on, status);
    }
    if (export->value->references != export->references)
        fail(fixture, "changed export input ownership", fail_on, status);
    return end_trial(fixture, original_allocator, &allocator, status, SIZE_MAX, SIZE_MAX);
}

static Trial replay_export(const ExportFixture *export, size_t output_limit, size_t fail_on)
{
    return run_export(export, export->target, export->attrs, export->attr_count, output_limit, fail_on);
}

static void check_export_guards(const ExportFixture *export)
{
    const Fixture *fixture = &export->context;
    const Trial missing = run_export(export, NULL, export->attrs, export->attr_count, SIZE_MAX, 0);
    if (missing.status != MESH_INVALID)
        fail(fixture, "null export target", 0, missing.status);
    const Trial missing_attrs = run_export(export, export->target, NULL, 1, SIZE_MAX, 0);
    if (missing_attrs.status != MESH_INVALID)
        fail(fixture, "null export attributes", 1, missing_attrs.status);
    MeshContext *other = NULL;
    if (mesh_context_create(NULL, &other) != MESH_OK)
        fail(fixture, "foreign export context", 0, MESH_INTERNAL);
    const MeshAccounting before = mesh_context_usage(other);
    MeshBlob blob = export->expected;
    const MeshApiStatus foreign = mesh_value_export(other, export->value, export->target, export->attrs,
                                                    export->attr_count, &blob);
    const MeshAccounting after = mesh_context_usage(other);
    if (foreign != MESH_INVALID || mesh_context_diagnostic(other).code != foreign ||
        !same_blob(&blob, &export->expected) || before.live_bytes != after.live_bytes ||
        before.emitted_bytes != after.emitted_bytes || mesh_context_destroy(other) != MESH_OK)
        fail(fixture, "foreign export ownership", 0, foreign);
}

MeshApiStatus mesh_test_value_export(MeshContext *ctx, const MeshValue *value, const char *target,
                                    const MeshAttr *attrs, size_t attr_count, MeshBlob *out)
{
    const size_t emitted = ctx ? ctx->emitted_bytes : 0;
    const MeshApiStatus status = mesh_value_export(ctx, value, target, attrs, attr_count, out);
    if (status != MESH_OK)
        return status;
    ExportFixture export = {
        .context = {.ctx = ctx, .pin = target, .emitted = emitted},
        .value = value, .target = target, .attrs = attrs, .attr_count = attr_count,
    };
    Fixture *fixture = &export.context;
    if (!ctx || !value || !target || !out || !out->_owned || (out->size && !out->data))
        fail(fixture, "invalid successful export", 0, status);
    if (ctx->extensions)
        return status;
    const MeshValueInfo *info = &value->meta.info;
    const size_t key_size = strlen(info->format_id) + strlen(target) + 2;
    char *key = malloc(key_size);
    if (!key)
        fail(fixture, "test export key allocation", key_size, MESH_NOMEM);
    snprintf(key, key_size, "%s %s", info->format_id, target);
    const bool first = first_value_fixture(key, out->size != 0, info->domain);
    free(key);
    if (!first)
        return status;

    MeshExecution *execution = ctx->execution;
    const ReplaySnapshot saved = snapshot_operation(ctx);
    if (execution->allocator != &ctx->config.allocator || execution->work_reserved ||
        ctx->emitted_bytes < emitted || ctx->emitted_bytes - emitted != out->size)
        fail(fixture, "invalid export baseline", 0, status);
    fixture->handles = ctx->handles;
    fixture->live = saved.execution.usage.live_bytes;
    fixture->emitted_on_success = ctx->emitted_bytes;
    export.expected = *out;
    export.references = value->references;

    const Trial fitting = replay_export(&export, fixture->emitted_on_success, 0);
    if (fitting.status != MESH_OK || !fitting.allocations)
        fail(fixture, "export at exact output cap", fitting.allocations, fitting.status);
    if (out->size) {
        const Trial short_cap = replay_export(&export, fixture->emitted_on_success - 1, 0);
        if (short_cap.status != MESH_BUDGET)
            fail(fixture, "export one byte short", out->size, short_cap.status);
    }
    check_export_guards(&export);
    size_t previous_work = 0;
    for (size_t i = 1; i <= fitting.allocations; ++i) {
        const Trial fault = replay_export(&export, fixture->emitted_on_success, i);
        if (fault.status != MESH_NOMEM || fault.allocations < i || fault.usage.charged_work < previous_work)
            fail(fixture, "export allocation failure", i, fault.status);
        previous_work = fault.usage.charged_work;
    }

    restore_operation(ctx, &saved);
    printf("export_check %s target=%s domain=%d bytes=%zu guards=3 faults=%zu edge=%d\n",
           info->format_id, target, (int)info->domain, out->size, fitting.allocations, out->size != 0);
    return status;
}
