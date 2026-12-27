#include <mesh/families/dynamics.h>

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>

/* Compute the parity of every group from all the physical bits. */
static unsigned full_context(unsigned state, unsigned width)
{
    unsigned context = 0;
    for (unsigned i = 0; i < width; ++i) {
        context ^= ((state >> i) & 1u) << (i % 3);
    }
    return context;
}

static uint64_t enumerate(const MeshDynamicsInput *input, unsigned horizon)
{
    const unsigned width = 3u + (unsigned)input->free_bits;
    uint64_t hits = 0;
    for (unsigned initial = 0; initial < (1u << width); ++initial) {
        unsigned state = initial;
        for (unsigned t = 0; t < horizon; ++t) {
            const unsigned before = full_context(state, width);
            state ^= before ^ input->next[before];
            const unsigned after = full_context(state, width);
            if ((input->events & (1u << after)) != 0) {
                ++hits;
                break;
            }
        }
    }
    return hits;
}

static MeshCode *build_summary(MeshExecution *execution, const MeshDynamicsInput *input)
{
    MeshCode *model = NULL;
    assert(mesh_encode(execution, &mesh_dynamics_encoder, input, &model) == MESH_STATUS_OK);
    const MeshCode *const args[] = { model };
    MeshCode *summary = NULL;
    assert(mesh_apply(execution, &mesh_dynamics_summarize, args, 1, &summary) == MESH_STATUS_OK);
    mesh_code_destroy(execution, model);
    return summary;
}

static MeshDynamicsEventCount count_at(MeshExecution *execution, const MeshCode *summary,
                                      uint64_t horizon)
{
    MeshDynamicsEventCount count;
    assert(mesh_decode(execution, &mesh_dynamics_event_count, summary, &horizon, &count) == MESH_STATUS_OK);
    assert(count.transition_lookups == 64);
    return count;
}

int main(void)
{
    MeshDynamicsInput models[] = {
        { .next = { 1, 2, 1, 4, 5, 6, 7, 7 }, .events = (1u << 2) | (1u << 5) },
        { .next = { 1, 2, 3, 4, 5, 6, 7, 0 }, .events = 1 },
        { .next = { 0, 0, 0, 0, 0, 0, 0, 0 }, .events = 1u << 3 },
    };
    const unsigned horizons[] = { 0, 1, 2, 3, 7, 8, 9, 16 };
    const MeshLimits limits = { .work = SIZE_MAX, .live_bytes = 2048 };
    MeshExecution *execution = NULL;
    assert(mesh_execution_create(limits, 1024, &execution) == MESH_STATUS_OK);

    for (size_t i = 0; i < sizeof models / sizeof models[0]; ++i) {
        for (unsigned bits = 0; bits <= 6; ++bits) {
            models[i].free_bits = bits;
            MeshCode *summary = build_summary(execution, &models[i]);
            for (size_t t = 0; t < sizeof horizons / sizeof horizons[0]; ++t) {
                const MeshDynamicsEventCount count = count_at(execution, summary, horizons[t]);
                assert(count.free_bits == bits);
                assert((count.matching_contexts << bits) == enumerate(&models[i], horizons[t]));
            }
            const MeshDynamicsEventCount at_eight = count_at(execution, summary, 8);
            const MeshDynamicsEventCount at_max = count_at(execution, summary, UINT64_MAX);
            assert(at_eight.matching_contexts == at_max.matching_contexts);
            mesh_code_destroy(execution, summary);
        }
    }

    models[1].free_bits = UINT64_MAX;
    MeshCode *summary = build_summary(execution, &models[1]);
    assert(count_at(execution, summary, 0).matching_contexts == 0);
    assert(count_at(execution, summary, 7).matching_contexts == 7);
    const MeshDynamicsEventCount full_cycle = count_at(execution, summary, 8);
    assert(full_cycle.matching_contexts == 8 && full_cycle.free_bits == UINT64_MAX);
    mesh_code_destroy(execution, summary);

    models[0].next[0] = MESH_DYNAMICS_CONTEXTS;
    MeshCode *invalid = NULL;
    assert(mesh_encode(execution, &mesh_dynamics_encoder, &models[0], &invalid) == MESH_STATUS_INVALID_ARGUMENT);
    assert(invalid == NULL);
    assert(mesh_execution_destroy(execution) == MESH_STATUS_OK);
    puts("Dynamics tests passed (168 exhaustive cases, horizon boundary, invalid model).");
    return 0;
}
