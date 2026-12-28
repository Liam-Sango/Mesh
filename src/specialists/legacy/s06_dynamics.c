/* S06 — eight context event count. */
/* Count inputs that first visit an event in steps 1 through the horizon. Three parity bits select
 * one of eight contexts. Transition destinations range from 0 to 7. Time zero is excluded. */
/* Summarizing takes 64 transition lookups. Each horizon query tests eight first-hit times. */

#include <mesh/families/dynamics.h>
#include "core/execution.h"

#include <string.h>

const MeshFamily mesh_family_dynamics = {
    .key = "dynamics",
    .name = "Dynamical systems",
};

/* Model layout: transitions, event mask, free-bit count.
 * Summary layout: first hits, lookup count, free-bit count. */
enum {
    EVENT_OFFSET = MESH_DYNAMICS_CONTEXTS,
    LOOKUP_OFFSET = MESH_DYNAMICS_CONTEXTS,
    FREE_BITS_OFFSET = MESH_DYNAMICS_CONTEXTS + 1,
    CODE_BYTES = FREE_BITS_OFFSET + sizeof(uint64_t),
    NO_HIT = MESH_DYNAMICS_CONTEXTS + 1,
};

static const MeshFormat dynamics_model = {"eight-context dynamics"};
static const MeshFormat dynamics_summary = {"eight-context first-hit summary"};
static const MeshFormat *const model_argument[] = {&dynamics_model};

static MeshStatus dynamics_plan_model(const void *parameters, const void *input, MeshCodePlan *plan)
{
    parameters = mesh_core_callback_meter(parameters);
    MESH_CORE_WORK(parameters, 1);
    if (input == NULL) {
        return MESH_STATUS_INVALID_ARGUMENT;
    }
    const MeshDynamicsInput *model = input;
    for (size_t s = 0; s < MESH_DYNAMICS_CONTEXTS; ++s) {
        MESH_CORE_WORK(parameters, 2);
        if (model->next[s] >= MESH_DYNAMICS_CONTEXTS) {
            return MESH_STATUS_INVALID_ARGUMENT;
        }
    }
    *plan = (MeshCodePlan){.cost = {.work = CODE_BYTES}, .code_bytes = CODE_BYTES};
    return MESH_STATUS_OK;
}

static MeshStatus dynamics_encode_model(const void *parameters, const void *input, MeshBuffer output,
                               MeshBuffer scratch)
{
    parameters = mesh_core_callback_meter(parameters);
    (void)scratch;
    const MeshDynamicsInput *model = input;
    uint8_t *data = output.data;
    MESH_CORE_COPY(parameters, CODE_BYTES);
    memcpy(data, model->next, sizeof model->next);
    data[EVENT_OFFSET] = model->events;
    memcpy(data + FREE_BITS_OFFSET, &model->free_bits, sizeof model->free_bits);
    return MESH_STATUS_OK;
}

const MeshEncoder mesh_dynamics_encoder = {
    .output_format = &dynamics_model,
    .planning_work = 5 * MESH_DYNAMICS_CONTEXTS + 8,
    .plan = dynamics_plan_model,
    .run = dynamics_encode_model,
};

static MeshStatus plan_summary(const MeshOperation *operation, const MeshCode *const *inputs,
                               MeshCodePlan *plan)
{
    const void *meter = mesh_core_callback_meter(operation->parameters);
    MESH_CORE_WORK(meter, 1);
    if (mesh_code_size(inputs[0]) != CODE_BYTES) {
        return MESH_STATUS_INVALID_ARGUMENT;
    }
    /* Fixed-width logical work including both loop schedules and the copies. */
    const size_t work =
        18 * MESH_DYNAMICS_CONTEXTS * MESH_DYNAMICS_CONTEXTS + 8 * MESH_DYNAMICS_CONTEXTS + 16;
    *plan = (MeshCodePlan){.cost = {.work = work}, .code_bytes = CODE_BYTES};
    return MESH_STATUS_OK;
}

static MeshStatus summarize(const MeshOperation *operation, const MeshCode *const *inputs, MeshBuffer output,
                            MeshBuffer scratch)
{
    const void *meter = mesh_core_callback_meter(operation->parameters);
    (void)scratch;
    const uint8_t *model = mesh_code_data(inputs[0]);
    uint8_t *summary = output.data;
    const unsigned events = model[EVENT_OFFSET];
    unsigned lookups = 0;

    for (unsigned start = 0; start < MESH_DYNAMICS_CONTEXTS; ++start) {
        MESH_CORE_WORK(meter, 1);
        unsigned context = start;
        unsigned first = NO_HIT;
        /* Start at time 1. After eight post-step states, a deterministic
         * trajectory on eight contexts can only revisit a state already seen. */
        for (unsigned step = 1; step <= MESH_DYNAMICS_CONTEXTS; ++step) {
            /* Visit, lookup, increment and nine scalar events. */
            MESH_CORE_WORK(meter, 12);
            context = model[context];
            ++lookups;
            const unsigned hit = (events >> context) & 1u;
            /* The mask is all ones exactly on the first hit. */
            const unsigned take = 0u - (hit & (unsigned)(first == NO_HIT));
            first = (first & ~take) | (step & take);
        }
        summary[start] = (uint8_t)first;
    }
    MESH_CORE_COPY(meter, sizeof(uint64_t));
    summary[LOOKUP_OFFSET] = (uint8_t)lookups;
    memcpy(summary + FREE_BITS_OFFSET, model + FREE_BITS_OFFSET, sizeof(uint64_t));
    return MESH_STATUS_OK;
}

const MeshOperation mesh_dynamics_summarize = {
    .input_formats = model_argument,
    .input_count = 1,
    .output_format = &dynamics_summary,
    .planning_work = 8,
    .plan = plan_summary,
    .run = summarize,
};

static MeshStatus plan_count(const MeshDecoder *decoder, const MeshCode *code, const void *query,
                             MeshCost *cost)
{
    const void *meter = mesh_core_callback_meter(decoder->parameters);
    MESH_CORE_WORK(meter, 1);
    if (query == NULL) {
        return MESH_STATUS_INVALID_ARGUMENT;
    }
    MESH_CORE_WORK(meter, 1);
    if (mesh_code_size(code) != CODE_BYTES) {
        return MESH_STATUS_INVALID_ARGUMENT;
    }
    *cost = (MeshCost){.work = 8 * MESH_DYNAMICS_CONTEXTS + 16 + sizeof(MeshDynamicsEventCount)};
    return MESH_STATUS_OK;
}

static MeshStatus count_events(const MeshDecoder *decoder, const MeshCode *code, const void *query,
                               MeshBuffer answer, MeshBuffer scratch)
{
    const void *meter = mesh_core_callback_meter(decoder->parameters);
    (void)scratch;
    const uint8_t *summary = mesh_code_data(code);
    const uint64_t horizon = *(const uint64_t *)query;
    uint64_t count = 0;
    for (size_t s = 0; s < MESH_DYNAMICS_CONTEXTS; ++s) {
        MESH_CORE_WORK(meter, 5); /* Visit, two comparisons, AND and add. */
        const uint64_t first = summary[s];
        count += (unsigned)(first <= horizon) & (unsigned)(first != NO_HIT);
    }

    MeshDynamicsEventCount *result = answer.data;
    MESH_CORE_COPY(meter, sizeof *result);
    memset(result, 0, sizeof *result);
    result->matching_contexts = count;
    result->transition_lookups = summary[LOOKUP_OFFSET];
    MESH_CORE_COPY(meter, sizeof result->free_bits);
    memcpy(&result->free_bits, summary + FREE_BITS_OFFSET, sizeof result->free_bits);
    return MESH_STATUS_OK;
}

const MeshDecoder mesh_dynamics_event_count = {
    .input_format = &dynamics_summary,
    .answer_bytes = sizeof(MeshDynamicsEventCount),
    .planning_work = 8,
    .plan = plan_count,
    .run = count_events,
};
