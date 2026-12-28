#ifndef MESH_BENCHMARK_REGISTRATION_PROBE_H
#define MESH_BENCHMARK_REGISTRATION_PROBE_H
#define MESH_BENCH_PROBE 1

#include <stdbool.h>
#include <mesh/mesh.h>

/* Borrowed until replaced. NULL restores the process environment label. */
void mesh_bench_variant(const char *label);
bool mesh_bench_pin_requested(const char *pin);

MeshApiStatus mesh_bench_call_specialist(MeshContext *ctx, const char *pin,
    const MeshRequest *request, const MeshValue *const *inputs, size_t arity,
    const MeshPolicy *policy, MeshValue **out);

#ifndef MESH_BENCH_PROBE_IMPLEMENTATION
#define mesh_call_specialist mesh_bench_call_specialist
#endif

#endif
