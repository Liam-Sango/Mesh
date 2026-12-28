#ifndef MESH_WEIGHTED_DAG_STORAGE_H
#define MESH_WEIGHTED_DAG_STORAGE_H

#include "core/numeric.h"

typedef struct {
    size_t from, to;
    MeshNum weight;
} MeshWeightedDagEdge;

/* An aligned edge array follows the header, with sources and sinks packed
 * after the edges. Each edge owns its weight. Storage includes alignment
 * padding before the first edge. Only logical bytes enter the scan tariff. */
typedef struct {
    size_t n, e, ns, nt;
    MeshDomain domain;
} MeshWeightedDag;

static inline size_t mesh_weighted_dag_edges_offset(void)
{
    const size_t header = sizeof(MeshWeightedDag), alignment = _Alignof(MeshWeightedDagEdge);
    return header + (alignment - header % alignment) % alignment;
}

#endif
