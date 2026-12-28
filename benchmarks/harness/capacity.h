#ifndef MESH_BENCH_CAPACITY_H
#define MESH_BENCH_CAPACITY_H

#include <mesh/mesh.h>

void bench_capacity_configure(size_t work, size_t bytes);
bool bench_fixed_limits(size_t *work, size_t *bytes);
MeshApiStatus bench_destroy(MeshContext *ctx);
void bench_finish_probe(void);

#endif
