#ifndef MESH_CORE_INTERVAL_H
#define MESH_CORE_INTERVAL_H

/** Closed floating-point enclosure used by the lower-level execution API. */
typedef struct {
    double lower;
    double upper;
} MeshFpInterval;

#endif
