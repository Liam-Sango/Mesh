#ifndef MESH_INTERNAL_EXECUTION_H
#define MESH_INTERNAL_EXECUTION_H

/* A v1 kernel pays its work ceiling once. Subsequent charges draw from that reservation.
 * Reservations cannot nest and ending one does not refund unused units. */

#include <stddef.h>
#include <mesh/core/core.h>
#include <mesh/mesh.h>

/* MSVC's C headers omit max_align_t. Cover the scalar and pointer types
 * stored after allocation headers without requiring over-aligned storage. */
#ifdef _MSC_VER
typedef union {
    long double floating;
    uint64_t integer;
    void *pointer;
    void (*function)(void);
} MeshMaxAlign;
#else
typedef max_align_t MeshMaxAlign;
#endif

struct MeshWorkLedger;

struct MeshExecution {
    MeshLimits limits;
    MeshUsage usage;
    size_t base_bytes;
    const MeshAllocator *allocator;
    union {
        size_t reserved_work;
        struct MeshWorkLedger *facade_ledger;
    };
    bool work_reserved;
    bool facade_work_v2;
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

/* Built-in callbacks must resolve opaque descriptor parameters before metering.
 * Standalone descriptors can carry arbitrary application pointers. */
MeshContext *mesh_core_callback_meter(const void *parameters);
MeshStatus mesh_core_facade_plan_encoder(MeshContext *ctx, const MeshEncoder *encoder,
                                         const void *input, MeshCodePlan *plan);
MeshContext *mesh_core_facade_context(const MeshExecution *execution);
MeshStatus mesh_core_facade_charge(const void *parameters, size_t units);
MeshStatus mesh_core_facade_copy(const void *parameters, size_t bytes);

#define MESH_CORE_TRY(expression) do { \
    const MeshStatus core_work_status = (expression); \
    if (core_work_status != MESH_STATUS_OK) return core_work_status; \
} while (0)
#define MESH_CORE_WORK(parameters, units) do { \
    const void *core_work_meter = (parameters); \
    if (core_work_meter != NULL) \
        MESH_CORE_TRY(mesh_core_facade_charge(core_work_meter, (units))); \
} while (0)
#define MESH_CORE_COPY(parameters, bytes) do { \
    const void *core_copy_meter = (parameters); \
    if (core_copy_meter != NULL) \
        MESH_CORE_TRY(mesh_core_facade_copy(core_copy_meter, (bytes))); \
} while (0)

#endif
