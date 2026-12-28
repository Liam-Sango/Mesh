#ifndef MESH_FORMATS_LAPLACIAN_H
#define MESH_FORMATS_LAPLACIAN_H

#include <mesh/formats/arithmetic.h>

/* linear.laplacian@1. List each undirected edge once. Parallel edges
 * add conductance. Self-loops, nonpositive conductances and disconnected
 * graphs are rejected. Use vertices 0 through vertices-1, with at least
 * two vertices. Import grounds anchor and prepares one sparse factor.
 *
 * network.potential and network.energy take a canonical Q vector of
 * balanced injections, including the anchor. Select a potential with
 * vertex (U64). Energy is b^T x. network.resistance takes only the
 * prepared network and two U64 attributes, source and sink. */
typedef struct {
    size_t vertices, edges, anchor;
    const size_t *from, *to;
    const MeshNumberInput *conductance;
} MeshLaplacianInput;

#endif
