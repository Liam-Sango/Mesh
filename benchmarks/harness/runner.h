#ifndef MESH_BENCH_RUNNER_H
#define MESH_BENCH_RUNNER_H

#include <stdbool.h>

int mesh_run_specialists(bool quick, bool extended_sweep, const char *selected);
int mesh_validated_scale(void);
int mesh_stress(void);
int mesh_workflows(void);

#endif
