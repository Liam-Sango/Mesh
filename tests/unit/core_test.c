#include <mesh/core/core.h>
#include <mesh/families/non_linear.h>

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    uint8_t lo;
    uint8_t hi;
} Unary;

typedef struct {
    uint8_t factor[8][2];
} Separated;

static const MeshFormat unary_format = { "coordinate maps on eight bits" };
static const MeshFormat separated_format = { "separated function on eight bits" };
static const MeshFormat *const unary_pair[] = { &unary_format, &unary_format };
static const MeshFormat *const unary_single[] = { &unary_format };

static MeshStatus plan_unary_input(const void *params, const void *input, MeshCodePlan *plan)
{
    (void)params;
    if (input == NULL) {
        return MESH_STATUS_INVALID_ARGUMENT;
    }
    *plan = (MeshCodePlan){ .cost = { .work = 3, .scratch_bytes = 16 }, .code_bytes = sizeof(Unary) };
    return MESH_STATUS_OK;
}

static MeshStatus encode_unary(const void *params, const void *input,
                               MeshBuffer output, MeshBuffer scratch)
{
    (void)params;
    assert(scratch.size == 16);
    assert(output.size == sizeof(Unary));
    memcpy(scratch.data, input, output.size);
    memcpy(output.data, scratch.data, output.size);
    return MESH_STATUS_OK;
}

static const MeshEncoder unary_encoder = {
    .output_format = &unary_format,
    .planning_work = 2,
    .plan = plan_unary_input,
    .run = encode_unary,
};

static Unary read_unary(const MeshCode *code)
{
    assert(mesh_code_format(code) == &unary_format);
    assert(mesh_code_size(code) == sizeof(Unary));
    Unary unary;
    memcpy(&unary, mesh_code_data(code), sizeof unary);
    return unary;
}

static uint8_t eval_unary(Unary unary, uint8_t input)
{
    return (uint8_t)((unary.lo & ~input) | (unary.hi & input));
}

/* The oracle selects the truth-table entry one coordinate at a time. */
static uint8_t eval_reference(Unary unary, uint8_t input)
{
    unsigned output = 0;
    for (unsigned i = 0; i < 8; ++i) {
        const unsigned mask = 1u << i;
        output |= mask & ((input & mask) == 0 ? unary.lo : unary.hi);
    }
    return (uint8_t)output;
}

static MeshStatus plan_compose(const MeshOperation *operation, const MeshCode *const *inputs,
                               MeshCodePlan *plan)
{
    (void)operation;
    if (mesh_code_size(inputs[0]) != sizeof(Unary) || mesh_code_size(inputs[1]) != sizeof(Unary)) {
        return MESH_STATUS_INVALID_ARGUMENT;
    }
    *plan = (MeshCodePlan){ .cost = { .work = 8 }, .code_bytes = sizeof(Unary) };
    return MESH_STATUS_OK;
}

static MeshStatus compose(const MeshOperation *operation, const MeshCode *const *inputs,
                           MeshBuffer output, MeshBuffer scratch)
{
    (void)operation;
    assert(scratch.data == NULL);
    const Unary outer = read_unary(inputs[0]);
    const Unary inner = read_unary(inputs[1]);
    const Unary result = { eval_unary(outer, inner.lo), eval_unary(outer, inner.hi) };
    memcpy(output.data, &result, sizeof result);
    return MESH_STATUS_OK;
}

static const MeshOperation composition = {
    .input_formats = unary_pair,
    .input_count = 2,
    .output_format = &unary_format,
    .planning_work = 3,
    .plan = plan_compose,
    .run = compose,
};

static MeshStatus plan_indicator(const MeshOperation *operation, const MeshCode *const *inputs,
                                  MeshCodePlan *plan)
{
    if (operation->parameters == NULL || mesh_code_size(inputs[0]) != sizeof(Unary)) {
        return MESH_STATUS_INVALID_ARGUMENT;
    }
    *plan = (MeshCodePlan){ .cost = { .work = 48 }, .code_bytes = sizeof(Separated) };
    return MESH_STATUS_OK;
}

static MeshStatus make_indicator(const MeshOperation *operation, const MeshCode *const *inputs,
                                  MeshBuffer output, MeshBuffer scratch)
{
    (void)scratch;
    const Unary unary = read_unary(inputs[0]);
    const uint8_t target = *(const uint8_t *)operation->parameters;
    Separated result;
    for (unsigned i = 0; i < 8; ++i) {
        const unsigned mask = 1u << i;
        result.factor[i][0] = (unary.lo & mask) == (target & mask);
        result.factor[i][1] = (unary.hi & mask) == (target & mask);
    }
    memcpy(output.data, &result, sizeof result);
    return MESH_STATUS_OK;
}

static MeshStatus plan_selected(const MeshDecoder *decoder, const MeshCode *code,
                                 const void *query, MeshCost *cost)
{
    (void)decoder;
    if (query == NULL || mesh_code_size(code) != sizeof(Unary)) {
        return MESH_STATUS_INVALID_ARGUMENT;
    }
    *cost = (MeshCost){ .work = 4 };
    return MESH_STATUS_OK;
}

static MeshStatus select_unary(const MeshDecoder *decoder, const MeshCode *code,
                               const void *query, MeshBuffer answer, MeshBuffer scratch)
{
    (void)decoder;
    (void)scratch;
    *(uint8_t *)answer.data = eval_unary(read_unary(code), *(const uint8_t *)query);
    return MESH_STATUS_OK;
}

static const MeshDecoder selected_decoder = {
    .input_format = &unary_format,
    .answer_bytes = sizeof(uint8_t),
    .planning_work = 2,
    .plan = plan_selected,
    .run = select_unary,
};

static MeshStatus plan_aggregate(const MeshDecoder *decoder, const MeshCode *code,
                                  const void *query, MeshCost *cost)
{
    (void)decoder;
    (void)query;
    if (mesh_code_size(code) != sizeof(Separated)) {
        return MESH_STATUS_INVALID_ARGUMENT;
    }
    *cost = (MeshCost){ .work = 15 };
    return MESH_STATUS_OK;
}

static MeshStatus aggregate(const MeshDecoder *decoder, const MeshCode *code,
                             const void *query, MeshBuffer answer, MeshBuffer scratch)
{
    (void)decoder;
    (void)query;
    (void)scratch;
    Separated function;
    memcpy(&function, mesh_code_data(code), sizeof function);
    uint16_t sum = 1;
    for (unsigned i = 0; i < 8; ++i) {
        sum *= (uint16_t)(function.factor[i][0] + function.factor[i][1]);
    }
    memcpy(answer.data, &sum, sizeof sum);
    return MESH_STATUS_OK;
}

static const MeshDecoder aggregate_decoder = {
    .input_format = &separated_format,
    .answer_bytes = sizeof(uint16_t),
    .planning_work = 1,
    .plan = plan_aggregate,
    .run = aggregate,
};

static MeshExecution *start_execution(MeshLimits limits)
{
    MeshExecution *execution = NULL;
    assert(mesh_execution_create(limits, 12, &execution) == MESH_STATUS_OK);
    return execution;
}

static MeshCode *encode(MeshExecution *execution, Unary unary)
{
    MeshCode *code = NULL;
    assert(mesh_encode(execution, &unary_encoder, &unary, &code) == MESH_STATUS_OK);
    return code;
}

static uint8_t reference_pipeline(const Unary *maps, uint8_t input)
{
    const uint8_t shared = eval_reference(maps[1], eval_reference(maps[0], input));
    const uint8_t next = eval_reference(maps[2], shared);
    return eval_reference(maps[1], eval_reference(maps[0], next));
}

static void test_composition_and_aggregate(void)
{
    MeshExecution *execution = start_execution((MeshLimits){ SIZE_MAX, SIZE_MAX });
    const size_t base = mesh_execution_usage(execution).live_bytes;
    const Unary maps[] = { {0x09, 0xF2}, {0x36, 0xCB}, {0xA4, 0x5F} };
    MeshCode *first = encode(execution, maps[0]);
    MeshCode *second = encode(execution, maps[1]);
    MeshCode *third = encode(execution, maps[2]);
    const MeshCode *inputs[] = { first, second, third };
    const uint8_t target = reference_pipeline(maps, 0);
    const MeshOperation indicator = {
        .input_formats = unary_single,
        .input_count = 1,
        .output_format = &separated_format,
        .parameters = &target,
        .planning_work = 2,
        .plan = plan_indicator,
        .run = make_indicator,
    };
    const MeshStep steps[] = {
        { &composition, (const size_t[]){ 1, 0 } },
        { &composition, (const size_t[]){ 2, 3 } },
        { &composition, (const size_t[]){ 3, 4 } },
        { &indicator, (const size_t[]){ 5 } },
    };
    MeshProgram program = { .input_count = 3, .step_count = 4, .steps = steps, .output_index = 5 };
    MeshCode *composed = NULL;
    assert(mesh_execute(execution, &program, inputs, 3, &composed) == MESH_STATUS_OK);
    assert(mesh_code_size(composed) == sizeof(Unary));

    uint16_t expected_count = 0;
    for (unsigned i = 0; i <= UINT8_MAX; ++i) {
        const uint8_t input = (uint8_t)i;
        const uint8_t expected = reference_pipeline(maps, input);
        uint8_t answer = 0;
        assert(mesh_decode(execution, &selected_decoder, composed, &input, &answer) == MESH_STATUS_OK);
        assert(answer == expected);
        expected_count += expected == target;
    }
    assert(expected_count == 4);

    program.output_index = 6;
    MeshCode *observed = NULL;
    assert(mesh_execute(execution, &program, inputs, 3, &observed) == MESH_STATUS_OK);
    assert(mesh_code_format(observed) == &separated_format);
    uint16_t count = 0;
    assert(mesh_decode(execution, &aggregate_decoder, observed, NULL, &count) == MESH_STATUS_OK);
    assert(count == expected_count);
    const MeshCode *wrong_inputs[] = { observed, first };
    MeshCode *untouched = first;
    assert(mesh_apply(execution, &composition, wrong_inputs, 2, &untouched) == MESH_STATUS_FORMAT_MISMATCH);
    assert(untouched == first);
    assert(mesh_decode(execution, &aggregate_decoder, composed, NULL, &count) == MESH_STATUS_FORMAT_MISMATCH);

    mesh_code_destroy(execution, observed);
    mesh_code_destroy(execution, composed);
    mesh_code_destroy(execution, third);
    mesh_code_destroy(execution, second);
    mesh_code_destroy(execution, first);
    assert(mesh_execution_usage(execution).live_bytes == base);
    assert(mesh_execution_destroy(execution) == MESH_STATUS_OK);
}

static MeshStatus fail_operation(const MeshOperation *operation, const MeshCode *const *inputs,
                                 MeshBuffer output, MeshBuffer scratch)
{
    assert(compose(operation, inputs, output, scratch) == MESH_STATUS_OK);
    return MESH_STATUS_INVALID_ARGUMENT;
}

static MeshStatus fail_decode(const MeshDecoder *decoder, const MeshCode *code,
                              const void *query, MeshBuffer answer, MeshBuffer scratch)
{
    assert(select_unary(decoder, code, query, answer, scratch) == MESH_STATUS_OK);
    return MESH_STATUS_INVALID_ARGUMENT;
}

static void test_failure_and_ownership(void)
{
    MeshExecution *execution = start_execution((MeshLimits){ SIZE_MAX, SIZE_MAX });
    MeshCode *input = encode(execution, (Unary){ 0xCC, 0x33 });
    const size_t live = mesh_execution_usage(execution).live_bytes;
    const MeshCode *inputs[] = { input };
    const MeshProgram identity = { .input_count = 1 };
    MeshCode *result = NULL;
    assert(mesh_execute(execution, &identity, inputs, 1, &result) == MESH_STATUS_OK);
    assert(mesh_execution_usage(execution).live_bytes == live);
    mesh_code_destroy(execution, input);
    input = result;
    assert(mesh_execution_destroy(execution) == MESH_STATUS_INVALID_ARGUMENT);

    const MeshStep forward[] = { { &composition, (const size_t[]){ 1, 0 } } };
    const MeshProgram invalid = { .input_count = 1, .step_count = 1, .steps = forward, .output_index = 1 };
    assert(mesh_execute(execution, &invalid, inputs, 1, &result) == MESH_STATUS_INVALID_ARGUMENT);
    assert(result == input);

    MeshOperation failing = composition;
    failing.run = fail_operation;
    const MeshStep fail_steps[] = {
        { &composition, (const size_t[]){ 0, 0 } },
        { &failing, (const size_t[]){ 1, 1 } },
    };
    const MeshProgram fail = { .input_count = 1, .step_count = 2, .steps = fail_steps, .output_index = 2 };
    assert(mesh_execute(execution, &fail, inputs, 1, &result) == MESH_STATUS_INVALID_ARGUMENT);
    assert(result == input);
    assert(mesh_execution_usage(execution).live_bytes == live);

    MeshDecoder failing_decoder = selected_decoder;
    failing_decoder.run = fail_decode;
    const uint8_t query = 0;
    uint8_t answer = 0xAB;
    assert(mesh_decode(execution, &failing_decoder, input, &query, &answer) == MESH_STATUS_INVALID_ARGUMENT);
    assert(answer == 0xAB);
    assert(mesh_execution_usage(execution).live_bytes == live);
    assert(mesh_decode(execution, &selected_decoder, input, &query, &answer) == MESH_STATUS_OK);
    assert(answer == 0xCC);

    MeshExecution *other = start_execution((MeshLimits){ SIZE_MAX, SIZE_MAX });
    assert(mesh_execute(other, &identity, inputs, 1, &result) == MESH_STATUS_INVALID_ARGUMENT);
    assert(mesh_execution_destroy(other) == MESH_STATUS_OK);
    mesh_code_destroy(execution, input);
    assert(mesh_execution_destroy(execution) == MESH_STATUS_OK);
}

static void check_budget(MeshLimits limits, size_t expected_work, size_t expected_live)
{
    MeshExecution *execution = start_execution(limits);
    const Unary unary = { 0, 255 };
    MeshCode *code = NULL;
    assert(mesh_encode(execution, &unary_encoder, &unary, &code) == MESH_STATUS_BUDGET_EXCEEDED);
    assert(code == NULL);
    const MeshUsage usage = mesh_execution_usage(execution);
    assert(usage.work == expected_work);
    assert(usage.live_bytes == expected_live);
    assert(usage.peak_bytes <= limits.live_bytes);
    assert(mesh_execution_destroy(execution) == MESH_STATUS_OK);
}

static MeshStatus plan_storage(const void *params, const void *input, MeshCodePlan *plan)
{
    (void)params;
    *plan = *(const MeshCodePlan *)input;
    return MESH_STATUS_OK;
}

static MeshStatus check_storage(const void *params, const void *input,
                                MeshBuffer output, MeshBuffer scratch)
{
    (void)params;
    const MeshCodePlan *plan = input;
    assert(output.size == plan->code_bytes && scratch.size == plan->cost.scratch_bytes);
    assert((output.data != NULL) == (output.size != 0));
    assert((scratch.data != NULL) == (scratch.size != 0));
    if (output.size) {
        assert(output.size == sizeof(uint64_t) && (uintptr_t)output.data % _Alignof(uint64_t) == 0);
        *(uint64_t *)output.data = UINT64_MAX;
    }
    return MESH_STATUS_OK;
}

static void test_code_storage(void)
{
    MeshExecution *execution = start_execution((MeshLimits){SIZE_MAX, SIZE_MAX});
    const MeshEncoder encoder = {.output_format = &unary_format, .plan = plan_storage, .run = check_storage};
    const size_t base = mesh_execution_usage(execution).live_bytes;
    MeshCodePlan plan = {.code_bytes = sizeof(uint64_t)};
    MeshCode *sentinel = NULL;
    assert(mesh_encode(execution, &encoder, &plan, &sentinel) == MESH_STATUS_OK);
    assert(*(const uint64_t *)mesh_code_data(sentinel) == UINT64_MAX);
    const size_t live = mesh_execution_usage(execution).live_bytes;
    MeshCode *out = sentinel;
    plan.code_bytes = SIZE_MAX;
    assert(mesh_encode(execution, &encoder, &plan, &out) == MESH_STATUS_BUDGET_EXCEEDED);
    assert(out == sentinel && mesh_execution_usage(execution).live_bytes == live);
    plan.code_bytes = 0;
    plan.cost.scratch_bytes = SIZE_MAX;
    assert(mesh_encode(execution, &encoder, &plan, &out) == MESH_STATUS_BUDGET_EXCEEDED);
    assert(out == sentinel && mesh_execution_usage(execution).live_bytes == live);
    plan.cost.scratch_bytes = 0;
    assert(mesh_encode(execution, &encoder, &plan, &out) == MESH_STATUS_OK);
    assert(mesh_code_size(out) == 0 && !mesh_code_data(out));
    mesh_code_destroy(execution, out);
    mesh_code_destroy(execution, sentinel);
    assert(mesh_execution_usage(execution).live_bytes == base);
    assert(mesh_execution_destroy(execution) == MESH_STATUS_OK);
}

static void test_limits(void)
{
    MeshExecution *execution = start_execution((MeshLimits){ SIZE_MAX, SIZE_MAX });
    const size_t base = mesh_execution_usage(execution).live_bytes;
    MeshCode *code = encode(execution, (Unary){ 0, 255 });
    const MeshUsage encoded = mesh_execution_usage(execution);
    assert(encoded.work == 6);
    assert(encoded.peak_bytes == encoded.live_bytes + 16);
    mesh_code_destroy(execution, code);
    assert(mesh_execution_destroy(execution) == MESH_STATUS_OK);

    check_budget((MeshLimits){ 5, SIZE_MAX }, 3, base);
    check_budget((MeshLimits){ SIZE_MAX, encoded.peak_bytes - 1 }, 3, base);

    execution = start_execution((MeshLimits){ 6, encoded.peak_bytes });
    code = encode(execution, (Unary){ 0, 255 });
    const uint8_t query = 0;
    uint8_t answer = 42;
    assert(mesh_decode(execution, &selected_decoder, code, &query, &answer) == MESH_STATUS_BUDGET_EXCEEDED);
    assert(answer == 42);
    mesh_code_destroy(execution, code);
    assert(mesh_execution_destroy(execution) == MESH_STATUS_OK);
}

static void test_program_limits(void)
{
    const MeshStep steps[] = {
        { &composition, (const size_t[]){ 0, 0 } },
        { &composition, (const size_t[]){ 1, 0 } },
    };
    const MeshProgram program = { .input_count = 1, .step_count = 2, .steps = steps, .output_index = 2 };
    MeshExecution *execution = start_execution((MeshLimits){ SIZE_MAX, SIZE_MAX });
    MeshCode *input = encode(execution, (Unary){ 255, 0 });
    const MeshCode *inputs[] = { input };
    MeshCode *result = NULL;
    assert(mesh_execute(execution, &program, inputs, 1, &result) == MESH_STATUS_OK);
    const MeshUsage completed = mesh_execution_usage(execution);
    mesh_code_destroy(execution, result);
    mesh_code_destroy(execution, input);
    assert(mesh_execution_destroy(execution) == MESH_STATUS_OK);

    const MeshLimits cases[] = {
        { completed.work, completed.peak_bytes },
        { completed.work - 1, completed.peak_bytes },
        { completed.work, completed.peak_bytes - 1 },
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        execution = start_execution(cases[i]);
        input = encode(execution, (Unary){ 255, 0 });
        inputs[0] = input;
        const size_t live_with_input = mesh_execution_usage(execution).live_bytes;
        result = NULL;
        const MeshStatus status = mesh_execute(execution, &program, inputs, 1, &result);
        if (i == 0) {
            assert(status == MESH_STATUS_OK);
            assert(mesh_execution_usage(execution).work == completed.work);
            assert(mesh_execution_usage(execution).peak_bytes == completed.peak_bytes);
            mesh_code_destroy(execution, result);
        } else {
            assert(status == MESH_STATUS_BUDGET_EXCEEDED);
            assert(result == NULL);
        }
        assert(mesh_execution_usage(execution).live_bytes == live_with_input);
        assert(mesh_execution_usage(execution).peak_bytes <= cases[i].live_bytes);
        mesh_code_destroy(execution, input);
        assert(mesh_execution_destroy(execution) == MESH_STATUS_OK);
    }
}

/* Standalone users may copy the built-in descriptors. Their opaque pointers
 * must never select facade billing or be dereferenced as a context. */
static void test_builtin_parameters(void)
{
    const uint8_t marker = 23;
    MeshEncoder encoder = mesh_nonlinear_map_encoder;
    MeshOperation operation = mesh_nonlinear_compare;
    MeshDecoder decoder = mesh_nonlinear_agreement;
    encoder.parameters = operation.parameters = decoder.parameters = &marker;
    MeshExecution *execution = start_execution((MeshLimits){ SIZE_MAX, SIZE_MAX });
    const MeshNonlinearMap map = {0};
    MeshCode *input = NULL, *profile = NULL;
    assert(mesh_encode(execution, &encoder, &map, &input) == MESH_STATUS_OK);
    const MeshCode *inputs[] = { input, input };
    assert(mesh_apply(execution, &operation, inputs, 2, &profile) == MESH_STATUS_OK);
    const uint64_t width = 8;
    MeshNonlinearAgreement answer;
    assert(mesh_decode(execution, &decoder, profile, &width, &answer) == MESH_STATUS_OK);
    assert(answer.matching_controls == 16 && !answer.has_counterexample);
    const size_t encode_work = 1 + 32 + 16;
    const size_t apply_work = 1 + 2 + 8 + 64;
    const size_t decode_work = 1 + 8 + 16 + 2 * sizeof answer;
    assert(mesh_execution_usage(execution).work == encode_work + apply_work + decode_work);
    mesh_code_destroy(execution, profile);
    mesh_code_destroy(execution, input);
    assert(mesh_execution_destroy(execution) == MESH_STATUS_OK);
}

int main(void)
{
    test_builtin_parameters();
    test_composition_and_aggregate();
    test_failure_and_ownership();
    test_code_storage();
    test_limits();
    test_program_limits();
    puts("Mesh core tests passed (256 selected outputs, aggregate, failures, and budgets).");
    return 0;
}
