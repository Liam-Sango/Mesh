#ifndef MESH_INTERNAL_API_CONTEXT_H
#define MESH_INTERNAL_API_CONTEXT_H

/* Context-local handles, diagnostics and cumulative accounting. Admission checks available
 * capacity without spending it. A successful kernel reservation must be paired with end_kernel
 * even on failure. */

#include <mesh/mesh.h>
#include <mesh/core/core.h>
#include "core/execution.h"

typedef struct MeshExtensionRegistry MeshExtensionRegistry;

/* Callers initialize scopes to zero and retain them until the matching close.
 * Explicit scopes can nest; every close must be in reverse opening order. */
typedef struct MeshWorkScope {
    struct MeshWorkScope *parent;
    size_t balance;
    bool active;
} MeshWorkScope;

/* Sum of active balances == reserved. Until a reporting counter saturates,
 * issued == released + scoped + reserved. Nested transfers never change
 * issued or released. A refusal outside a scope is a budget failure, but
 * exhausting an admitted scope breaks the proof and poisons this operation.
 * Only the outermost diagnostic reset may start another operation. */
typedef struct MeshWorkLedger {
    MeshContext *owner;
    MeshWorkPolicy policy;
    MeshWorkScope *scope;
    MeshWorkScope kernel;
    size_t reserved, peak_reserved, issued, released, largest_reservation, largest_phase, scoped, opaque;
    size_t entry_work;
    size_t operation_depth;
    MeshApiStatus failure_code;
    MeshResourceKind resource;
    MeshNodeId node, failure_node;
    const char *phase, *failure_phase;
    size_t requested, remaining;
    bool issued_overflow, released_overflow, broken_proof, running;
    /* Optional benchmark trace of the order and sizes of successful debits. */
    uint64_t *debit_fingerprint;
    /* Observe positive root gates under either policy. Only incremental
     * fault injection may reduce headroom by returning true. */
    bool (*observe_gate)(void *user, const struct MeshWorkLedger *ledger,
                         const char *gate, size_t committed, size_t work);
    void *observe_gate_user;
} MeshWorkLedger;

struct MeshContext {
    MeshExecution *execution;
    MeshConfig config;
    size_t emitted_bytes;
    size_t handles;
    uint64_t generation;
    MeshExtensionRegistry *extensions;
    MeshDiagnostic diagnostic;
    char diagnostic_operation[128];
    char diagnostic_implementation[128];
    char diagnostic_message[192];
};

typedef struct {
    size_t work;
    /* Peak extra storage includes the retained result and temporary buffers. */
    size_t live_bytes;
} MeshApiBound;

bool mesh_api_add_size(size_t a, size_t b, size_t *out);
bool mesh_api_mul_size(size_t a, size_t b, size_t *out);
static inline size_t mesh_api_ceil_log2(size_t count)
{
    size_t bits = 0;
    for (size_t n = count ? count - 1 : 0; n; n >>= 1)
        ++bits;
    return bits;
}
MeshApiStatus mesh_api_from_core(MeshStatus status);
MeshApiStatus mesh_api_alloc(MeshContext *ctx, size_t size, void **out);
void mesh_api_free(MeshContext *ctx, void *data, size_t bytes);

/* Assign the return value to a fresh typed pointer. C converts void * to
 * object pointers, but writing through a cast from T ** to void ** would
 * access an incompatible pointer object. Zero bytes also return NULL, so
 * use the status to distinguish that case from a refused allocation. */
static inline void *mesh_api_alloc_storage(MeshContext *ctx, size_t bytes, MeshApiStatus *status)
{
    void *storage = NULL;
    *status = mesh_api_alloc(ctx, bytes, &storage);
    return storage;
}

#ifdef MESH_BENCH_RECOUNT
/* Static development build only. The independent observer lives in the
 * registration harness and never contributes to the enforcement ledger. */
MeshApiStatus mesh_recount_charge(MeshContext *ctx, size_t work, const char *file, unsigned line);
#define mesh_api_charge(ctx, work) mesh_recount_charge((ctx), (work), __FILE__, __LINE__)
void mesh_recount_expected(size_t expected);
void mesh_recount_debit(size_t work, const char *file, unsigned line);
void mesh_recount_scope(const MeshWorkScope *scope, size_t amount, bool opening);
void mesh_recount_price(char primitive, size_t left, size_t right, size_t charged);
#else
MeshApiStatus mesh_api_charge(MeshContext *ctx, size_t work);
#endif
MeshApiStatus mesh_api_charge_opaque(MeshContext *ctx, size_t work);
static inline bool mesh_api_v2(const MeshContext *ctx)
{
    return ctx != NULL && ctx->execution->facade_work_v2;
}

static inline bool mesh_api_incremental(const MeshContext *ctx)
{
    return mesh_api_v2(ctx) && ctx->execution->facade_ledger->policy == MESH_WORK_INCREMENTAL;
}
/* Only context creation and isolated accounting fixtures attach or detach a ledger.
 * The caller owns storage and may detach only with no open scopes. */
void mesh_api_work_enter(MeshContext *ctx);
MeshApiStatus mesh_api_work_leave(MeshContext *ctx, MeshApiStatus status);
size_t mesh_api_byte_work(size_t bytes);
size_t mesh_api_work_available(const MeshContext *ctx);
MeshApiStatus mesh_api_reserve_work(MeshContext *ctx, MeshWorkScope *scope, size_t work);
void mesh_api_release_work(MeshContext *ctx, MeshWorkScope *scope);
/* Phase must be static text or NULL. Set resource details only for definitive refusals. */
void mesh_api_work_phase(MeshContext *ctx, MeshNodeId node, const char *phase);
void mesh_api_work_stage(MeshContext *ctx, const char *phase);
void mesh_api_resource_failure(MeshContext *ctx, MeshResourceKind resource,
                              size_t requested, size_t remaining);
MeshApiStatus mesh_api_begin_kernel(MeshContext *ctx, size_t work);
void mesh_api_end_kernel(MeshContext *ctx);
MeshApiStatus mesh_api_check_admit(const MeshContext *ctx, size_t work, size_t extra_bytes);
MeshApiStatus mesh_api_admit(MeshContext *ctx, size_t work, size_t extra_bytes);
/* For routes whose smallest initial step is one metered event. */
MeshApiStatus mesh_api_admit_phase(MeshContext *ctx, size_t work, size_t extra_bytes);
MeshApiStatus mesh_api_emit(MeshContext *ctx, size_t bytes);
MeshApiStatus mesh_api_fail(MeshContext *ctx, MeshApiStatus status, MeshNodeId node,
                            const char *operation, const char *implementation, const char *message);
void mesh_api_clear_diagnostic(MeshContext *ctx);

#endif
