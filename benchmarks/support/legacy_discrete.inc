#ifndef MESH_COMPARATIVE_LEGACY_DISCRETE_INCLUDED
#define MESH_COMPARATIVE_LEGACY_DISCRETE_INCLUDED

#include <mesh/formats/legacy.h>

enum { LEGACY_DISCRETE_BYTES = 8 * 1024 * 1024, LEGACY_DISCRETE_STEPS = 1024 * 1024,
       LEGACY_DISCRETE_TEXT = 144, LEGACY_DISCRETE_STAGES = 128 };

typedef enum { LEGACY_AFFINE, LEGACY_CONTROL, LEGACY_EVENT } LegacyDiscreteKind;

typedef struct {
    const MeshIntegerAffine *stages;
    size_t count;
    MeshIntegerAffine reference;
} LegacyAffineFixture;

typedef struct {
    LegacyDiscreteKind kind;
    uint64_t width, horizon;
    union {
        LegacyAffineFixture affine;
        MeshNonlinearMap control[3];
        MeshDynamicsInput events;
    } model;
} LegacyDiscreteFixture;

typedef struct {
    uint64_t agreement, exponent, witness;
} LegacyDiscreteAnswer;

static uint64_t legacy_discrete_valuation(int64_t value)
{
    uint64_t bits = (uint64_t)value;
    if (!bits)
        return UINT64_MAX;
    uint64_t exponent = 0;
    while (!(bits & 1u)) {
        ++exponent;
        bits >>= 1;
    }
    return exponent;
}

/* The signed fixture coefficients and all stage products fit in int64_t. */
static MeshIntegerAffine legacy_discrete_affine_fold(const LegacyAffineFixture *model)
{
    MeshIntegerAffine folded = {1, 0};
    for (size_t i = 0; i < model->count; ++i) {
        folded.offset = model->stages[i].scale * folded.offset + model->stages[i].offset;
        folded.scale *= model->stages[i].scale;
    }
    return folded;
}

static LegacyDiscreteAnswer legacy_discrete_conventional(const LegacyDiscreteFixture *fixture,
                                                          const MeshIntegerAffine *folded)
{
    const uint64_t width = fixture->width;
    if (fixture->kind == LEGACY_AFFINE) {
        const MeshIntegerAffine reference = fixture->model.affine.reference;
        const uint64_t shift = legacy_discrete_valuation(folded->scale - reference.scale);
        const uint64_t offset = legacy_discrete_valuation(folded->offset - reference.offset);
        const uint64_t exponent = shift < width ? shift : width;
        const bool agreement = exponent <= offset;
        const uint64_t witness = agreement && exponent == width ? UINT64_MAX : (uint64_t)(offset >= width);
        return (LegacyDiscreteAnswer){agreement, agreement ? exponent : 0, witness};
    }
    if (fixture->kind == LEGACY_CONTROL) {
        const MeshNonlinearMap *maps = fixture->model.control;
        LegacyDiscreteAnswer answer = {0, width - 4, UINT64_MAX};
        for (unsigned c = 0; c < 16; ++c) {
            const unsigned middle = c ^ maps[0].mask[c];
            const unsigned result = middle ^ maps[1].mask[middle];
            if (result == (unsigned)(c ^ maps[2].mask[c]))
                ++answer.agreement;
            else if (answer.witness == UINT64_MAX)
                answer.witness = c;
        }
        return answer;
    }
    const MeshDynamicsInput *model = &fixture->model.events;
    unsigned predecessors[8] = {0};
    for (unsigned state = 0; state < 8; ++state)
        predecessors[model->next[state]] |= 1u << state;
    unsigned seen = 0, frontier = model->events;
    for (uint64_t step = 0; step < fixture->horizon && frontier; ++step) {
        unsigned next = 0;
        for (unsigned state = 0; state < 8; ++state)
            if (frontier & (1u << state))
                next |= predecessors[state];
        frontier = next & ~seen;
        seen |= frontier;
    }
    uint64_t reached = 0;
    for (; seen; seen &= seen - 1)
        ++reached;
    return (LegacyDiscreteAnswer){reached, model->free_bits, UINT64_MAX};
}

static unsigned legacy_discrete_context(uint64_t point, uint64_t width, unsigned pivots)
{
    unsigned context = 0;
    for (uint64_t bit = 0; bit < width; ++bit)
        context ^= (unsigned)((point >> bit) & 1u) << (bit % pivots);
    return context;
}

static uint64_t legacy_discrete_xor(const MeshNonlinearMap *map, uint64_t point, uint64_t width)
{
    return point ^ map->mask[legacy_discrete_context(point, width, 4)];
}

static LegacyDiscreteAnswer legacy_discrete_explicit(const LegacyDiscreteFixture *fixture)
{
    const uint64_t width = fixture->width, size = UINT64_C(1) << width, mask = size - 1;
    uint64_t matches = 0, witness = UINT64_MAX;
    for (uint64_t point = 0; point < size; ++point) {
        bool match = false;
        switch (fixture->kind) {
        case LEGACY_AFFINE: {
            const LegacyAffineFixture *model = &fixture->model.affine;
            uint64_t x = point;
            for (size_t step = 0; step < model->count; ++step)
                x = ((uint64_t)model->stages[step].scale * x + (uint64_t)model->stages[step].offset) & mask;
            match = x == (((uint64_t)model->reference.scale * point + (uint64_t)model->reference.offset) & mask);
            break;
        }
        case LEGACY_CONTROL: {
            const MeshNonlinearMap *maps = fixture->model.control;
            const uint64_t first = legacy_discrete_xor(&maps[0], point, width);
            match = legacy_discrete_xor(&maps[1], first, width) == legacy_discrete_xor(&maps[2], point, width);
            break;
        }
        case LEGACY_EVENT: {
            const MeshDynamicsInput *model = &fixture->model.events;
            uint64_t x = point;
            for (uint64_t step = 0; step < fixture->horizon; ++step) {
                const unsigned current = legacy_discrete_context(x, width, 3), next = model->next[current];
                x ^= current ^ next;
                if (model->events & (1u << legacy_discrete_context(x, width, 3))) {
                    match = true;
                    break;
                }
            }
            break;
        }
        }
        if (match)
            ++matches;
        else if (witness == UINT64_MAX && fixture->kind != LEGACY_EVENT)
            witness = point;
    }
    if (fixture->kind == LEGACY_AFFINE) {
        const uint64_t exponent = matches ? legacy_discrete_valuation((int64_t)matches) : 0;
        if (matches && matches != (UINT64_C(1) << exponent))
            exit(2);
        return (LegacyDiscreteAnswer){matches != 0, exponent, witness};
    }
    const uint64_t exponent = width - (fixture->kind == LEGACY_CONTROL ? 4u : 3u);
    if (matches & ((UINT64_C(1) << exponent) - 1))
        exit(2);
    return (LegacyDiscreteAnswer){matches >> exponent, exponent, witness};
}

static void legacy_discrete_term(char text[LEGACY_DISCRETE_TEXT], uint64_t coefficient, uint64_t exponent)
{
    if (!coefficient)
        memcpy(text, "0", 2);
    else
        snprintf(text, LEGACY_DISCRETE_TEXT, "%" PRIu64 "*2^%" PRIu64, coefficient, exponent);
}

static void legacy_discrete_output(char text[LEGACY_DISCRETE_TEXT], const LegacyDiscreteFixture *fixture,
                                   LegacyDiscreteAnswer answer)
{
    legacy_discrete_term(text, answer.agreement, answer.exponent);
    if (fixture->kind == LEGACY_EVENT)
        return;
    char agree[LEGACY_DISCRETE_TEXT], differ[LEGACY_DISCRETE_TEXT];
    memcpy(agree, text, strlen(text) + 1);
    if (fixture->kind == LEGACY_CONTROL)
        legacy_discrete_term(differ, 16 - answer.agreement, answer.exponent);
    else if (answer.agreement && answer.exponent < fixture->width)
        snprintf(differ, sizeof differ, "-1*2^%" PRIu64 " + 1*2^%" PRIu64, answer.exponent, fixture->width);
    else
        legacy_discrete_term(differ, !answer.agreement, fixture->width);
    const size_t a = strlen(agree), d = strlen(differ);
    if (a + d > LEGACY_DISCRETE_TEXT - 32)
        exit(2);
    text[0] = '(';
    memcpy(text + 1, agree, a);
    memcpy(text + 1 + a, ", ", 2);
    memcpy(text + 3 + a, differ, d);
    const size_t used = 3 + a + d;
    if (answer.witness == UINT64_MAX)
        memcpy(text + used, ")", 2);
    else
        snprintf(text + used, LEGACY_DISCRETE_TEXT - used, ", %" PRIu64 ")", answer.witness);
}

static bool legacy_discrete_enumerable(const LegacyDiscreteFixture *fixture)
{
    if (fixture->width > 16)
        return false;
    const uint64_t points = UINT64_C(1) << fixture->width;
    const uint64_t multiplier = fixture->kind == LEGACY_AFFINE ? fixture->model.affine.count + 1 :
                               fixture->kind == LEGACY_CONTROL ? 3 * fixture->width : 2 * fixture->width;
    const uint64_t limit = LEGACY_DISCRETE_STEPS / points / multiplier;
    return fixture->kind == LEGACY_EVENT ? fixture->horizon <= limit : limit != 0;
}

static void legacy_discrete_case(const char *label, const LegacyDiscreteFixture *fixture,
                                 size_t source_bytes, double construction)
{
    const bool affine = fixture->kind == LEGACY_AFFINE, events = fixture->kind == LEGACY_EVENT;
    const MeshAttr attr = {.key = events ? "horizon" : "bits", .kind = MESH_ATTR_U64,
                          .as.u64 = events ? fixture->horizon : fixture->width};
    const MeshRequest prepare = {.operation_id = events ? "dynamics.summarize" : "map.compose"};
    const MeshRequest query = {events ? "dynamics.event_count" : "map.compare", affine ? NULL : &attr, affine ? 0u : 1u};
    const char *prepare_pin = events ? "S06.summarize.v1" : "S04.xor.compose.v1";
    const char *query_pin = events ? "S06.event_count.v1" : affine ? "S01.modular.compare.v1" : "S04.xor.compare.v1";
    const size_t count = events ? 1u : affine ? 2u : 3u;
    const size_t baseline_bytes = source_bytes + 8 * sizeof(unsigned) + sizeof(MeshIntegerAffine) +
                                  2 * sizeof(LegacyDiscreteAnswer) + 4 * LEGACY_DISCRETE_TEXT;
    if (baseline_bytes > LEGACY_DISCRETE_BYTES)
        exit(2);
    MeshConfig config = mesh_config_default();
    config.budget.live_bytes = LEGACY_DISCRETE_BYTES - source_bytes;
    MeshContext *ctx = NULL;
    MeshValue *input[3] = {NULL};
    CHECK(mesh_context_create(&config, &ctx));
    double t0 = now();
    if (affine) {
        const LegacyAffineFixture *model = &fixture->model.affine;
        const MeshModularAffineInput left = {fixture->width, model->stages, model->count},
                                     right = {fixture->width, &model->reference, 1};
        CHECK(mesh_value_import(ctx, "map.modular_affine@1", &left, sizeof left, &input[0]));
        CHECK(mesh_value_import(ctx, "map.modular_affine@1", &right, sizeof right, &input[1]));
    } else if (events) {
        CHECK(mesh_value_import(ctx, "legacy.dynamics@1", &fixture->model.events,
                                sizeof fixture->model.events, &input[0]));
    } else {
        for (size_t i = 0; i < count; ++i)
            CHECK(mesh_value_import(ctx, "legacy.nonlinear_map@1", &fixture->model.control[i],
                                    sizeof fixture->model.control[i], &input[i]));
    }
    const double imported = now() - t0;
    const size_t import_work = mesh_context_usage(ctx).charged_work;
    size_t stored_bytes = 0;
    for (size_t i = 0; i < count; ++i) {
        MeshValueInfo info;
        CHECK(mesh_value_describe(input[i], &info));
        stored_bytes += info.stored_bytes;
    }
    const MeshValue *args[] = {input[0], input[1], input[2]};
    const size_t prep_count = events ? 1u : 2u, query_count = events ? 1u : 2u;
    const MeshValue *prep_args[] = {events ? input[0] : input[1], input[0]};
    const MeshValue *query_args[] = {input[0], affine ? input[1] : input[2]};
    MeshGraph *graph = NULL;
    MeshPlan *plan = NULL;
    MeshNodeId slots[3], intermediate, output;
    t0 = now();
    CHECK(mesh_graph_create(ctx, &graph));
    for (size_t i = 0; i < count; ++i)
        CHECK(mesh_graph_input(graph, i, &slots[i]));
    if (affine) {
        intermediate = slots[0];
    } else {
        const MeshNodeId prep_inputs[] = {events ? slots[0] : slots[1], slots[0]};
        CHECK(mesh_graph_add(graph, &prepare, prep_inputs, prep_count, &intermediate));
    }
    const MeshNodeId query_inputs[] = {intermediate, affine ? slots[1] : events ? slots[0] : slots[2]};
    CHECK(mesh_graph_add(graph, &query, query_inputs, query_count, &output));
    CHECK(mesh_graph_set_outputs(graph, &output, 1));
    CHECK(mesh_plan_compile(ctx, graph, args, count, NULL, &plan));
    const double planning = now() - t0;
    const size_t plan_work = mesh_context_usage(ctx).charged_work - import_work;
    mesh_graph_release(graph);

    MeshBlob explain = {0};
    CHECK(mesh_plan_explain(ctx, plan, &explain));
    printf("route=%s\n", (const char *)explain.data);
    mesh_blob_release(ctx, &explain);
    const bool enumerate = legacy_discrete_enumerable(fixture);
    double structured[REPS], structured_encode[REPS], structured_decode[REPS];
    double explicit_time[REPS], explicit_decode[REPS], calls[3][REPS], decode[3][REPS];
    size_t work[3] = {0}, output_bytes = 0;
    char expected[LEGACY_DISCRETE_TEXT];
    for (size_t r = 0; r < REPS; ++r) {
        MeshIntegerAffine folded = {0, 0};
        if (affine) {
            t0 = now();
            folded = legacy_discrete_affine_fold(&fixture->model.affine);
            structured_encode[r] = now() - t0;
        }
        t0 = now();
        LegacyDiscreteAnswer baseline = legacy_discrete_conventional(fixture, &folded);
        structured[r] = now() - t0;
        t0 = now();
        legacy_discrete_output(expected, fixture, baseline);
        structured_decode[r] = now() - t0;
        output_bytes = strlen(expected);
        if (enumerate) {
            char text[LEGACY_DISCRETE_TEXT];
            t0 = now();
            const LegacyDiscreteAnswer full = legacy_discrete_explicit(fixture);
            explicit_time[r] = now() - t0;
            t0 = now();
            legacy_discrete_output(text, fixture, full);
            explicit_decode[r] = now() - t0;
            if (strcmp(expected, text)) {
                fprintf(stderr, "%s conventional %s differs from enumeration %s\n", label, expected, text);
                exit(2);
            }
        }
        for (size_t method = 0; method < 3; ++method) {
            MeshValue *middle = NULL, *result = NULL;
            const size_t before = mesh_context_usage(ctx).charged_work;
            t0 = now();
            if (method == 2) {
                CHECK(mesh_plan_run(ctx, plan, args, count, &result, 1));
            } else {
                if (!affine) {
                    if (method == 0)
                        CHECK(mesh_call_specialist(ctx, prepare_pin, &prepare, prep_args, prep_count, NULL, &middle));
                    else
                        CHECK(mesh_call(ctx, &prepare, prep_args, prep_count, NULL, &middle));
                    query_args[0] = middle;
                }
                if (method == 0)
                    CHECK(mesh_call_specialist(ctx, query_pin, &query, query_args, query_count, NULL, &result));
                else
                    CHECK(mesh_call(ctx, &query, query_args, query_count, NULL, &result));
                mesh_value_release(middle);
            }
            calls[method][r] = now() - t0;
            work[method] = mesh_context_usage(ctx).charged_work - before;
            MeshBlob blob = {0};
            t0 = now();
            CHECK(mesh_value_export(ctx, result, "text/canonical", NULL, 0, &blob));
            decode[method][r] = now() - t0;
            if (blob.size != output_bytes || memcmp(blob.data, expected, output_bytes)) {
                fprintf(stderr, "%s method %zu expected %s, saw %.*s\n", label, method, expected,
                        (int)blob.size, (const char *)blob.data);
                exit(2);
            }
            mesh_blob_release(ctx, &blob);
            mesh_value_release(result);
        }
    }
    const MeshAccounting usage = mesh_context_usage(ctx);
    if (source_bytes + usage.peak_bytes > LEGACY_DISCRETE_BYTES)
        exit(2);
    printf("%s assignments=2^%" PRIu64 " input_bytes=%zu stored_bytes=%zu peak_bytes=%zu cap_bytes=%u"
           " baseline_payload_bytes=%zu explicit_step_cap=%u output=canonical-symbolic:%zu result=\"%s\""
           " construction_us=%.3f import_us=%.3f plan_us=%.3f import_work=%zu plan_work=%zu"
           " direct_work=%zu routed_work=%zu reuse_work=%zu correctness=verified",
           label, fixture->width, source_bytes, stored_bytes, usage.peak_bytes, LEGACY_DISCRETE_BYTES,
           baseline_bytes, LEGACY_DISCRETE_STEPS, output_bytes, expected, construction * 1e6,
           imported * 1e6, planning * 1e6, import_work, plan_work, work[0], work[1], work[2]);
    if (affine)
        report("structured_encode", structured_encode);
    report("structured", structured);
    report("structured_decode", structured_decode);
    if (enumerate) {
        report("enumeration", explicit_time);
        report("enumeration_decode", explicit_decode);
    } else
        printf(" enumeration=not_run_analytic_assignment_or_step_limit");
    const char *methods[] = {"direct", "routed", "reuse"};
    const char *exports[] = {"direct_decode", "routed_decode", "reuse_decode"};
    for (size_t method = 0; method < 3; ++method) {
        report(methods[method], calls[method]);
        report(exports[method], decode[method]);
    }
    puts("");
    mesh_plan_release(plan);
    for (size_t i = 0; i < count; ++i)
        mesh_value_release(input[i]);
    CHECK(mesh_context_destroy(ctx));
}

static void legacy_affine_case(uint64_t width, size_t count, unsigned coefficient_bits, uint32_t seed)
{
    const double started = now();
    if (!count || count > LEGACY_DISCRETE_STAGES || coefficient_bits > 29)
        exit(2);
    MeshIntegerAffine *stages = malloc(count * sizeof *stages);
    if (!stages)
        exit(1);
    const unsigned valuation = 2 + 3 * seed;
    const uint64_t unit = UINT64_C(1) << valuation;
    const uint32_t bound = (UINT32_C(1) << coefficient_bits) - 1;
    uint32_t state = seed;
    int64_t at_zero = 0;
    for (size_t i = 0; i < count; ++i) {
        const uint32_t word = matrix_word(&state);
        const int64_t offset = (int64_t)((word & bound) * unit);
        stages[i] = (MeshIntegerAffine){word & UINT32_C(0x80000000) ? -1 : 1,
                                       word & UINT32_C(0x40000000) ? -offset : offset};
        at_zero = stages[i].scale * at_zero + stages[i].offset;
    }
    stages[0].scale *= (int64_t)unit;
    const LegacyDiscreteFixture fixture = {.kind = LEGACY_AFFINE, .width = width,
        .model.affine = {stages, count, {0, seed == 3 ? at_zero : seed == 2 ? 1 : 0}}};
    const double construction = now() - started;
    char label[168];
    snprintf(label, sizeof label, "legacy_affine specialist=S01 width=%" PRIu64
                                  " stages=%zu offset_base_bits=%u scale_shift=%u seed=%u",
             width, count, coefficient_bits, valuation, (unsigned)seed);
    legacy_discrete_case(label, &fixture, count * sizeof stages[0] + sizeof fixture.model.affine.reference,
                         construction);
    free(stages);
}

static void legacy_control_case(uint64_t width, unsigned changed, uint32_t seed)
{
    const double started = now();
    LegacyDiscreteFixture fixture = {.kind = LEGACY_CONTROL, .width = width};
    MeshNonlinearMap *maps = fixture.model.control;
    uint32_t state = seed;
    for (size_t i = 0; i < 16; ++i) {
        maps[0].mask[i] = (uint8_t)((matrix_word(&state) >> 20) & 15u);
        maps[1].mask[i] = (uint8_t)((matrix_word(&state) >> 20) & 15u);
    }
    for (unsigned c = 0; c < 16; ++c) {
        const uint64_t first = legacy_discrete_xor(&maps[0], c, 4);
        maps[2].mask[c] = (uint8_t)(c ^ legacy_discrete_xor(&maps[1], first, 4));
    }
    for (unsigned i = 0; i < changed; ++i)
        maps[2].mask[(7 * i + seed) & 15u] ^= (uint8_t)(1u + seed);
    const double construction = now() - started;
    char label[144];
    snprintf(label, sizeof label, "legacy_control specialist=S04 width=%" PRIu64
                                  " changed_control_rows=%u seed=%u", width, changed, (unsigned)seed);
    legacy_discrete_case(label, &fixture, sizeof fixture.model.control, construction);
}

static void legacy_event_case(uint64_t width, uint64_t horizon, unsigned topology, unsigned event_count, uint32_t seed)
{
    const double started = now();
    LegacyDiscreteFixture fixture = {.kind = LEGACY_EVENT, .width = width, .horizon = horizon};
    MeshDynamicsInput *model = &fixture.model.events;
    model->free_bits = width - 3;
    uint8_t order[8] = {0, 1, 2, 3, 4, 5, 6, 7};
    uint32_t state = seed;
    for (unsigned i = 7; i > 0; --i) {
        const unsigned j = (matrix_word(&state) >> 10) % (i + 1);
        const uint8_t swap = order[i];
        order[i] = order[j];
        order[j] = swap;
    }
    for (unsigned i = 0; i < 8; ++i) {
        const unsigned next = topology == 0 ? (i + 1) % 8 : topology == 1 ? (i < 6 ? i + 1 : 6) :
                              (i < 4 ? (i + 1) % 4 : 4 + (i + 1) % 4);
        model->next[order[i]] = order[next];
    }
    for (unsigned i = 0; i < event_count; ++i)
        model->events |= (uint8_t)(1u << order[(3 * i + seed) % 8]);
    const double construction = now() - started;
    char label[172];
    snprintf(label, sizeof label, "legacy_event specialist=S06 width=%" PRIu64 " free_bits=%" PRIu64
                                  " horizon=%" PRIu64 " topology=%u events=%u seed=%u",
             width, model->free_bits, horizon, topology, event_count, (unsigned)seed);
    legacy_discrete_case(label, &fixture, sizeof *model, construction);
}

static void legacy_discrete_sweeps(void)
{
    const uint64_t widths[] = {4, 8, 12, 16, 32, 64, 128, 1000000};
    const size_t stages[] = {1, 4, 32, 128};
    const unsigned offset_bits[] = {3, 11, 25};
    const unsigned changed[] = {0, 1, 8, 16};
    const uint64_t horizons[] = {0, 1, 8, 64, 1024, UINT64_MAX};
    const unsigned event_count[] = {0, 1, 4, 8};
    for (uint32_t seed = 1; seed <= 3; ++seed) {
        for (size_t i = 0; i < sizeof widths / sizeof *widths; ++i) {
            legacy_affine_case(widths[i], 8, 17, seed);
            legacy_control_case(widths[i], 4, seed);
            legacy_event_case(widths[i], 4, seed - 1, 2, seed);
        }
        for (size_t i = 0; i < sizeof stages / sizeof *stages; ++i)
            legacy_affine_case(8, stages[i], 17, seed);
        for (size_t i = 0; i < sizeof offset_bits / sizeof *offset_bits; ++i)
            legacy_affine_case(8, 8, offset_bits[i], seed);
        for (size_t i = 0; i < sizeof changed / sizeof *changed; ++i)
            legacy_control_case(8, changed[i], seed);
        for (size_t i = 0; i < sizeof horizons / sizeof *horizons; ++i)
            legacy_event_case(8, horizons[i], seed - 1, 2, seed);
        for (size_t i = 0; i < sizeof event_count / sizeof *event_count; ++i)
            legacy_event_case(8, 4, seed - 1, event_count[i], seed);
    }
}

#endif
