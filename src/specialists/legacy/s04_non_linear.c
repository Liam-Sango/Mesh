/* S04 — four control xor. */
/* Use four parity bits to select one of 16 masks and XOR it into the first four bits. Each mask
 * fits four bits. Comparison requires a width of at least four. */
/* Compose or compare 16 rows. Agreement counts keep the free dimensions symbolic. */

#include <mesh/families/non_linear.h>
#include "core/execution.h"
#include <string.h>

const MeshFamily mesh_family_non_linear = {.key = "non_linear", .name = "Nonlinear mathematics"};
static const MeshFormat map_format = {"four-control XOR mask map"};
static const MeshFormat profile_format = {"four-control agreement profile"};
static const MeshFormat *const pair[] = {&map_format, &map_format};

typedef struct {
    uint8_t count, witness;
} Profile;

static MeshStatus plan_map(const void *parameters, const void *input, MeshCodePlan *plan)
{
    parameters = mesh_core_callback_meter(parameters);
    MESH_CORE_WORK(parameters, 1);
    if (input == NULL) {
        return MESH_STATUS_INVALID_ARGUMENT;
    }
    const MeshNonlinearMap *map = input;
    for (unsigned i = 0; i < 16; ++i) {
        MESH_CORE_WORK(parameters, 2);
        if (map->mask[i] > 15) {
            return MESH_STATUS_INVALID_ARGUMENT;
        }
    }
    *plan = (MeshCodePlan){.cost = {.work = 16}, .code_bytes = 16};
    return MESH_STATUS_OK;
}
static MeshStatus encode_map(const void *parameters, const void *input, MeshBuffer output, MeshBuffer scratch)
{
    parameters = mesh_core_callback_meter(parameters);
    (void)scratch;
    MESH_CORE_COPY(parameters, 16);
    memcpy(output.data, ((const MeshNonlinearMap *)input)->mask, 16);
    return MESH_STATUS_OK;
}
const MeshEncoder mesh_nonlinear_map_encoder = {
    .output_format = &map_format,
    .planning_work = 32,
    .plan = plan_map,
    .run = encode_map,
};
static MeshStatus plan_pair(const MeshOperation *operation, const MeshCode *const *inputs, MeshCodePlan *plan)
{
    const void *meter = mesh_core_callback_meter(operation->parameters);
    MESH_CORE_WORK(meter, 1);
    if (mesh_code_size(inputs[0]) != 16) {
        return MESH_STATUS_INVALID_ARGUMENT;
    }
    MESH_CORE_WORK(meter, 1);
    if (mesh_code_size(inputs[1]) != 16) {
        return MESH_STATUS_INVALID_ARGUMENT;
    }
    MESH_CORE_WORK(meter, 1);
    *plan = (MeshCodePlan){.cost = {.work = 64},
                           .code_bytes = operation->output_format == &map_format ? 16 : sizeof(Profile)};
    return MESH_STATUS_OK;
}
static MeshStatus compose(const MeshOperation *operation, const MeshCode *const *inputs, MeshBuffer output,
                          MeshBuffer scratch)
{
    const void *meter = mesh_core_callback_meter(operation->parameters);
    (void)scratch;
    const uint8_t *outer = mesh_code_data(inputs[0]), *inner = mesh_code_data(inputs[1]);
    uint8_t *result = output.data;
    /* The inner mask changes the control bits seen by the outer map. Index the outer table with that
     * updated context before combining the two masks. */
    for (unsigned c = 0; c < 16; ++c) {
        MESH_CORE_WORK(meter, 4); /* Visit, outer lookup and two XORs. */
        result[c] = inner[c] ^ outer[c ^ inner[c]];
    }
    return MESH_STATUS_OK;
}
const MeshOperation mesh_nonlinear_compose = {
    .input_formats = pair,
    .input_count = 2,
    .output_format = &map_format,
    .planning_work = 8,
    .plan = plan_pair,
    .run = compose,
};
static MeshStatus compare(const MeshOperation *operation, const MeshCode *const *inputs, MeshBuffer output,
                          MeshBuffer scratch)
{
    const void *meter = mesh_core_callback_meter(operation->parameters);
    (void)scratch;
    const uint8_t *a = mesh_code_data(inputs[0]), *b = mesh_code_data(inputs[1]);
    Profile p = {0, 0};
    bool found = false;
    for (unsigned c = 0; c < 16; ++c) {
        MESH_CORE_WORK(meter, 2);
        if (a[c] == b[c]) {
            MESH_CORE_WORK(meter, 1);
            ++p.count;
        } else if (!found) {
            p.witness = (uint8_t)c;
            found = true;
        }
    }
    MESH_CORE_COPY(meter, sizeof p);
    memcpy(output.data, &p, sizeof p);
    return MESH_STATUS_OK;
}
const MeshOperation mesh_nonlinear_compare = {
    .input_formats = pair,
    .input_count = 2,
    .output_format = &profile_format,
    .planning_work = 8,
    .plan = plan_pair,
    .run = compare,
};
static MeshStatus plan_agreement(const MeshDecoder *decoder, const MeshCode *code, const void *query,
                                 MeshCost *cost)
{
    const void *meter = mesh_core_callback_meter(decoder->parameters);
    MESH_CORE_WORK(meter, 1);
    if (!query) {
        return MESH_STATUS_INVALID_ARGUMENT;
    }
    MESH_CORE_WORK(meter, 1);
    if (*(const uint64_t *)query < 4) {
        return MESH_STATUS_INVALID_ARGUMENT;
    }
    MESH_CORE_WORK(meter, 1);
    if (mesh_code_size(code) != sizeof(Profile)) {
        return MESH_STATUS_INVALID_ARGUMENT;
    }
    *cost = (MeshCost){.work = 16 + sizeof(MeshNonlinearAgreement)};
    return MESH_STATUS_OK;
}
static MeshStatus agreement(const MeshDecoder *decoder, const MeshCode *code, const void *query,
                            MeshBuffer answer, MeshBuffer scratch)
{
    const void *meter = mesh_core_callback_meter(decoder->parameters);
    (void)scratch;
    Profile p;
    MESH_CORE_COPY(meter, sizeof p);
    memcpy(&p, mesh_code_data(code), sizeof p);
    MeshNonlinearAgreement *result = answer.data;
    MESH_CORE_COPY(meter, sizeof *result);
    memset(result, 0, sizeof *result);
    MESH_CORE_WORK(meter, 2);
    result->input_bits = *(const uint64_t *)query;
    result->free_bits = result->input_bits - 4;
    result->matching_controls = p.count;
    result->has_counterexample = p.count != 16;
    result->counterexample = p.witness;
    return MESH_STATUS_OK;
}
const MeshDecoder mesh_nonlinear_agreement = {
    .input_format = &profile_format,
    .answer_bytes = sizeof(MeshNonlinearAgreement),
    .planning_work = 8,
    .plan = plan_agreement,
    .run = agreement,
};
