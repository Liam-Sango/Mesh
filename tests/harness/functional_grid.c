/* Link this observer instead of the benchmark probe for functional runs.
 * Each single-threaded grid still owns all handles and checks its reference
 * answer. A receipt records dispatch, so consume it only if the grid passes. */
#define MESH_BENCH_PROBE_IMPLEMENTATION
#include "registrations/probe.h"

#include <stdio.h>
#include <stdlib.h>

/* A scale can label several consecutive calls, e.g. in the spectral grid. */
static const char *active_scale;

void mesh_bench_variant(const char *label)
{
    active_scale = label;
}

bool mesh_bench_pin_requested(const char *pin)
{
    return pin && *pin;
}

MeshApiStatus mesh_bench_call_specialist(MeshContext *ctx, const char *pin,
    const MeshRequest *request, const MeshValue *const *inputs, size_t arity,
    const MeshPolicy *policy, MeshValue **out)
{
    /* The largest current comparison has three operands. Capture metadata
     * before the call since its output slot can alias an input slot. */
    enum { MAX_OPERANDS = 3 };
    MeshValueInfo operands[MAX_OPERANDS];
    if (arity > MAX_OPERANDS) {
        fprintf(stderr, "Increase the functional grid operand capacity for %s\n", pin);
        exit(EXIT_FAILURE);
    }
    for (size_t i = 0; i < arity; ++i) {
        if (mesh_value_describe(inputs[i], &operands[i]) != MESH_OK || !operands[i].format_id) {
            fprintf(stderr, "Cannot describe operand %zu for %s\n", i, pin);
            exit(EXIT_FAILURE);
        }
    }
    const MeshApiStatus status = mesh_call_specialist(ctx, pin, request, inputs, arity, policy, out);
    if (status != MESH_OK || !active_scale || !*active_scale || !mesh_bench_pin_requested(pin))
        return status;

    /* A generic registration can produce several concrete result formats.
     * Keep enclosed answers distinct from exact ones in the evidence. */
    MeshValueInfo info;
    if (!out || !*out || mesh_value_describe(*out, &info) != MESH_OK || !info.format_id ||
        !request || !request->operation_id) {
        fprintf(stderr, "Cannot describe functional grid result for %s (%s)\n", pin, active_scale);
        exit(EXIT_FAILURE);
    }
    if (printf("mesh_functional %s %s %s %s %d %d", pin, active_scale,
               request->operation_id, info.format_id, (int)info.domain, (int)info.guarantee) < 0)
        exit(EXIT_FAILURE);
    for (size_t i = 0; i < arity; ++i)
        if (printf(" %s %d", operands[i].format_id, (int)operands[i].domain) < 0)
            exit(EXIT_FAILURE);
    if (putchar('\n') == EOF)
        exit(EXIT_FAILURE);
    return status;
}
