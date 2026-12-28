#include "workflow.h"
#include "../harness/timing.h"

#include <inttypes.h>
#include <mesh/formats/vector.h>
#include <stdio.h>

static void observe(const char *name, size_t scale, size_t dataset, const char *registration,
                    MeshRequest request, const WfFraction *a, size_t na, const WfFraction *b, size_t nb,
                    size_t length)
{
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    config.budget.resident_bytes = (na + nb) * sizeof(WfFraction) +
        (na > nb ? na : nb) * (sizeof(MeshNumberInput) + 2 * sizeof(uint32_t));
    MeshContext *context = NULL;
    wf_check(NULL, mesh_context_create(&config, &context), "create numerical observation context");
    MeshValue *input[2] = {wf_import(context, (WfInput){a, na}),
                           wf_import(context, (WfInput){b, nb})};
    const MeshValue *borrowed[] = {input[0], input[1]};
    MeshValue *result = NULL;
    const uint64_t start = bench_time_ns();
    wf_check(context, mesh_call_specialist(context, registration, &request, borrowed, 2, NULL, &result),
             request.operation_id);
    const uint64_t elapsed = bench_time_ns() - start;
    MeshValueInfo info;
    wf_check(context, mesh_value_describe(result, &info), "describe numerical output");
    wf_require(info.domain == MESH_DOMAIN_Q && info.guarantee == MESH_PRECISION_EXACT &&
               info.logical_axis_count_known && info.logical_axis_count == length,
               "unexpected numerical output shape or precision");
    const MeshAccounting usage = mesh_context_usage(context);
    printf("numerical %s %zu %zu %" PRIu64 " %zu %zu %zu %zu", name, scale, dataset, elapsed,
           usage.charged_work, usage.peak_bytes, info.stored_bytes, info.coefficient_bits_upper);
    for (size_t i = 0; i < length; ++i) {
        char text[256];
        wf_export(context, result, i, text, sizeof text);
        printf(" %s", text);
    }
    putchar('\n');
    mesh_value_release(result);
    mesh_value_release(input[1]);
    mesh_value_release(input[0]);
    wf_check(context, mesh_context_destroy(context), "destroy numerical observation context");
}

static void taylor_flow(void)
{
    const WfFraction field[] = {{1, 1}, {1, 1}, {1, 1}, {0, 1}};
    for (size_t steps = 1; steps <= 8; steps *= 2) {
        const WfFraction initial[] = {{1, (int64_t)(4 * steps)}, {0, 1}, {1, 1}, {4, 1}};
        const MeshAttr count = {"steps", MESH_ATTR_U64, {.u64 = steps}};
        const MeshRequest request = {"taylor.advance", &count, 1};
        observe("taylor-flow", steps, 0, "S98.taylor.advance.v1", request, initial, 4, field, 4, 2);
    }
}

static uint32_t next_word(uint32_t x)
{
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return x;
}

static void monte_carlo(void)
{
    const MeshAttr iid = {"iid", MESH_ATTR_U64, {.u64 = 1}};
    const MeshRequest request = {"monte.estimate", &iid, 1};
    for (size_t draws = 16, epsilon_den = 2; draws <= 256; draws *= 4, epsilon_den *= 2) {
        const WfFraction model[] = {{1, (int64_t)epsilon_den}, {1, 16},
                                    {0, 1}, {1, 9}, {4, 9}, {1, 1}};
        for (size_t seed = 0; seed < 8; ++seed) {
            uint32_t state = UINT32_C(0x9e3779b9) * (uint32_t)(seed + 1);
            WfFraction tape[512];
            for (size_t i = 0; i < 2 * draws; ++i) {
                state = next_word(state);
                tape[i] = (WfFraction){state >> 31, 1};
            }
            observe("monte-carlo", draws, seed, "S100.monte.estimate.v1", request,
                    model, 6, tape, 2 * draws, 4);
        }
    }
}

void wf_numerical(void)
{
    taylor_flow();
    monte_carlo();
}
