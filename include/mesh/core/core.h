#ifndef MESH_CORE_CORE_H
#define MESH_CORE_CORE_H

#include <mesh/export.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Serial owner of the resource counters and all codes created under its limits. */
typedef struct MeshExecution MeshExecution;
/** Immutable encoded payload. Release each owned reference with mesh_code_destroy(). */
typedef struct MeshCode MeshCode;
/** Encode a borrowed typed input. Both callbacks receive the same parameters and input. */
typedef struct MeshEncoder MeshEncoder;
/** Plan and run on input_count borrowed codes after matching each input format by address. */
typedef struct MeshOperation MeshOperation;
/** Ordered steps and a selected result index. Inputs precede step results in node order. */
typedef struct MeshProgram MeshProgram;
/** Plan from a code and typed query. Run writes exactly answer_bytes into temporary
 * storage. The core copies that answer to the caller only on success. */
typedef struct MeshDecoder MeshDecoder;

/** Legacy execution status. Only MESH_STATUS_OK publishes a result. */
typedef enum {
    MESH_STATUS_OK = 0,
    MESH_STATUS_INVALID_ARGUMENT,
    MESH_STATUS_FORMAT_MISMATCH,
    MESH_STATUS_BUDGET_EXCEEDED,
    MESH_STATUS_OUT_OF_MEMORY,
    MESH_STATUS_ARITHMETIC_OVERFLOW,
    MESH_STATUS_UNSUPPORTED_ENVIRONMENT,
} MeshStatus;

/* Formats are identified by descriptor address. Keep descriptors and their
 * parameters alive throughout use. */
typedef struct {
    const char *name;
} MeshFormat;

/** Callback-local storage. Size is in bytes. Do not retain or free the supplied data. */
typedef struct {
    void *data;
    size_t size;
} MeshBuffer;

/** Work charged before run and temporary storage reserved for that callback. */
typedef struct {
    size_t work;
    size_t scratch_bytes;
} MeshCost;

/** Run cost and exact output payload size in bytes, excluding the core code header. */
typedef struct {
    MeshCost cost;
    size_t code_bytes;
} MeshCodePlan;

/* Plans validate parameters and input-dependent preconditions. They use local
 * storage only and run within the descriptor's planning_work bound. Run
 * callbacks use the supplied buffers and the plan's work bound. Successful
 * outputs must be self-contained, with every byte initialized. */
struct MeshEncoder {
    const MeshFormat *output_format;
    const void *parameters;
    size_t planning_work;
    MeshStatus (*plan)(const void *parameters, const void *input,
                       MeshCodePlan *plan);
    MeshStatus (*run)(const void *parameters, const void *input,
                      MeshBuffer output, MeshBuffer scratch);
};

struct MeshOperation {
    const MeshFormat *const *input_formats;
    size_t input_count;
    const MeshFormat *output_format;
    const void *parameters;
    size_t planning_work;
    MeshStatus (*plan)(const MeshOperation *operation,
                       const MeshCode *const *inputs, MeshCodePlan *plan);
    MeshStatus (*run)(const MeshOperation *operation,
                      const MeshCode *const *inputs,
                      MeshBuffer output, MeshBuffer scratch);
};

struct MeshDecoder {
    const MeshFormat *input_format;
    const void *parameters;
    size_t answer_bytes;
    size_t planning_work;
    MeshStatus (*plan)(const MeshDecoder *decoder, const MeshCode *code,
                       const void *query, MeshCost *cost);
    MeshStatus (*run)(const MeshDecoder *decoder, const MeshCode *code,
                      const void *query, MeshBuffer answer, MeshBuffer scratch);
};

/** Apply one operation to earlier nodes selected in operand order. */
typedef struct {
    const MeshOperation *operation;
    const size_t *input_indices;
} MeshStep;

/* Node indices start with the inputs, followed by steps in topological order.
 * Each step may use any earlier node. Any node can be the program result. */
struct MeshProgram {
    size_t input_count;
    size_t step_count;
    const MeshStep *steps;
    size_t output_index;
};

/** Maximum cumulative work and simultaneous storage, including caller-declared bytes. */
typedef struct {
    size_t work;
    size_t live_bytes;
} MeshLimits;

/** Cumulative work and current and peak live storage since execution creation. */
typedef struct {
    size_t work;
    size_t live_bytes;
    size_t peak_bytes;
} MeshUsage;

/* An execution is used serially. Work is counted in declared kernel units
 * plus logical dispatch and graph bookkeeping units. Live bytes cover core
 * allocations and resident_bytes, the caller's allowance for program data, inputs, queries, answer storage,
 * and any other storage outside those allocations. A limit of SIZE_MAX
 * (from <stdint.h>) imposes no smaller cap. */

/** Create one owned legacy execution under the supplied limits, including the resident byte
 * allowance. A null output returns `MESH_STATUS_INVALID_ARGUMENT`. Insufficient storage
 * returns `MESH_STATUS_BUDGET_EXCEEDED` or `MESH_STATUS_OUT_OF_MEMORY`. */
MESH_PUBLIC MeshStatus mesh_execution_create(MeshLimits limits, size_t resident_bytes,
                                 MeshExecution **output);

/** Copy work and storage counters from a live, nonnull execution. */
MESH_PUBLIC MeshUsage mesh_execution_usage(const MeshExecution *execution);

/** Release the execution after all owned codes have been destroyed. A null execution or
 * remaining tracked allocations returns `MESH_STATUS_INVALID_ARGUMENT`. */
MESH_PUBLIC MeshStatus mesh_execution_destroy(MeshExecution *execution);

/** Read the borrowed format descriptor from a live, nonnull code. The descriptor address is the
 * format identity. */
MESH_PUBLIC const MeshFormat *mesh_code_format(const MeshCode *code);

/** Return the payload size of a live, nonnull code in bytes. */
MESH_PUBLIC size_t mesh_code_size(const MeshCode *code);

/** Return a borrowed immutable payload pointer valid during the lifetime of the code. A
 * zero-byte payload yields null. */
MESH_PUBLIC const void *mesh_code_data(const MeshCode *code);

/* Codes belong to the execution that created them. On success, each code
 * producer transfers one owned reference to the caller. Outputs stay
 * unchanged on failure. Admitted work stays charged, including failed calls. */

/** Borrow an encoder and its typed input, plan bounded storage and work, and return one owned
 * code. Invalid descriptors return `MESH_STATUS_INVALID_ARGUMENT`. Encoder validation,
 * arithmetic and resource errors propagate. */
MESH_PUBLIC MeshStatus mesh_encode(MeshExecution *execution, const MeshEncoder *encoder,
                       const void *input, MeshCode **output);

/** Borrow ordered input codes belonging to the execution and return one owned code. Format
 * address mismatch returns `MESH_STATUS_FORMAT_MISMATCH`. Invalid arity or code ownership
 * returns `MESH_STATUS_INVALID_ARGUMENT`. */
MESH_PUBLIC MeshStatus mesh_apply(MeshExecution *execution, const MeshOperation *operation,
                      const MeshCode *const *inputs, size_t input_count,
                      MeshCode **output);

/** Borrow a topologically ordered program and its input codes for the call. Return one owned
 * result, retaining an input when selected as output. Invalid references and mismatched
 * formats are rejected before execution. */
MESH_PUBLIC MeshStatus mesh_execute(MeshExecution *execution, const MeshProgram *program,
                        const MeshCode *const *inputs, size_t input_count,
                        MeshCode **output);

/** Borrow a code and decoder query and write the typed answer into caller storage on success.
 * The caller supplies room for `answer_bytes`. Wrong formats return
 * `MESH_STATUS_FORMAT_MISMATCH`. Failure preserves the answer and keeps charged work. */
MESH_PUBLIC MeshStatus mesh_decode(MeshExecution *execution, const MeshDecoder *decoder,
                       const MeshCode *code, const void *query, void *answer);

/** Release an owned code with its creating execution. A null code or different execution is
 * ignored. */
MESH_PUBLIC void mesh_code_destroy(MeshExecution *execution, MeshCode *code);

#ifdef __cplusplus
}
#endif
#endif
