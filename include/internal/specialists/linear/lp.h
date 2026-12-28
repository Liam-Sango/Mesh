#ifndef MESH_LINEAR_LP_H
#define MESH_LINEAR_LP_H

#include "specialists/linear/dense_q.h"

/* Shared by bounded optimization and support observations. The caller
 * admits the complete bound, including its own result. A successful solve
 * transfers an exact value and optionally writes the attaining vertex. */
typedef struct {
    size_t dimension, rows, cells, bits, steps;
} MeshLpPlan;

MeshApiStatus mesh_lp_plan(const MeshMetadata *problem, const MeshMetadata *direction, MeshLpPlan *);
MeshApiStatus mesh_lp_solve(MeshContext *, const MeshLpPlan *, const MeshValue *problem,
                            const MeshNum *direction, MeshNum *value, MeshNum *vertex);

#endif
