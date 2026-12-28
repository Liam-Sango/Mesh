#ifndef MESH_INTERNAL_EXECUTION_H
#define MESH_INTERNAL_EXECUTION_H

/* A kernel pays its work ceiling once. Subsequent charges draw from that reservation.
 * Reservations cannot nest and ending one does not refund unused units. */

#include <mesh/core/core.h>
#include <mesh/mesh.h>

struct MeshExecution {
    MeshLimits limits;
    MeshUsage usage;
    size_t base_bytes;
    const MeshAllocator *allocator;
    size_t reserved_work;
    bool work_reserved;
    /* Completed reservation diagnostics. Both sums are bounded by usage.work.
     * A kernel can account for implicit loop costs without explicit debits. */
    size_t reserved_total, undebited_total;
};

/* The allocator descriptor outlives the execution. Managed jobs charge the
 * actual execution header and use this allocator for all owned memory. */
MeshStatus mesh_execution_create_managed(MeshLimits limits, size_t resident_bytes,
                                         const MeshAllocator *allocator, MeshExecution **out);
MeshStatus mesh_execution_charge(MeshExecution *execution, size_t work);
MeshStatus mesh_execution_begin_work(MeshExecution *execution, size_t ceiling);
void mesh_execution_end_work(MeshExecution *execution);
MeshStatus mesh_execution_allocate(MeshExecution *execution, size_t bytes, MeshBuffer *buffer);
void mesh_execution_free(MeshExecution *execution, MeshBuffer buffer);
bool mesh_execution_code_bytes(size_t payload, size_t *out);

#endif
