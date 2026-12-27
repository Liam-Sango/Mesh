# mesh/core/core.h

[Types and constants](index.md) · [Public API](../api/index.md)

## MeshExecution

Serial owner of the resource counters and all codes created under its limits.

```c
typedef struct MeshExecution MeshExecution;
```

## MeshCode

Immutable encoded payload. Release each owned reference with mesh_code_destroy().

```c
typedef struct MeshCode MeshCode;
```

## MeshEncoder

Encode a borrowed typed input. Both callbacks receive the same parameters and input.

```c
typedef struct MeshEncoder MeshEncoder;

struct MeshEncoder {
    const MeshFormat *output_format;
    const void *parameters;
    size_t planning_work;
    MeshStatus (*plan)(const void *parameters, const void *input,
                       MeshCodePlan *plan);
    MeshStatus (*run)(const void *parameters, const void *input,
                      MeshBuffer output, MeshBuffer scratch);
};
```

## MeshOperation

Plan and run on input_count borrowed codes after matching each input format by address.

```c
typedef struct MeshOperation MeshOperation;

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
```

## MeshProgram

Ordered steps and a selected result index. Inputs precede step results in node order.

```c
typedef struct MeshProgram MeshProgram;

struct MeshProgram {
    size_t input_count;
    size_t step_count;
    const MeshStep *steps;
    size_t output_index;
};
```

## MeshDecoder

Plan from a code and typed query. Run writes exactly answer_bytes into temporary
storage. The core copies that answer to the caller only on success.

```c
typedef struct MeshDecoder MeshDecoder;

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
```

## MeshStatus

Legacy execution status. Only MESH_STATUS_OK publishes a result.

```c
typedef enum {
    MESH_STATUS_OK = 0,
    MESH_STATUS_INVALID_ARGUMENT,
    MESH_STATUS_FORMAT_MISMATCH,
    MESH_STATUS_BUDGET_EXCEEDED,
    MESH_STATUS_OUT_OF_MEMORY,
    MESH_STATUS_ARITHMETIC_OVERFLOW,
    MESH_STATUS_UNSUPPORTED_ENVIRONMENT,
} MeshStatus;
```

## MeshFormat

Formats are identified by descriptor address. Keep descriptors and their
parameters alive throughout use.

```c
typedef struct {
    const char *name;
} MeshFormat;
```

## MeshBuffer

Callback-local storage. Size is in bytes. Do not retain or free the supplied data.

```c
typedef struct {
    void *data;
    size_t size;
} MeshBuffer;
```

## MeshCost

Work charged before run and temporary storage reserved for that callback.

```c
typedef struct {
    size_t work;
    size_t scratch_bytes;
} MeshCost;
```

## MeshCodePlan

Run cost and exact output payload size in bytes, excluding the core code header.

```c
typedef struct {
    MeshCost cost;
    size_t code_bytes;
} MeshCodePlan;
```

## MeshStep

Apply one operation to earlier nodes selected in operand order.

```c
typedef struct {
    const MeshOperation *operation;
    const size_t *input_indices;
} MeshStep;
```

## MeshLimits

Maximum cumulative work and simultaneous storage, including caller-declared bytes.

```c
typedef struct {
    size_t work;
    size_t live_bytes;
} MeshLimits;
```

## MeshUsage

Cumulative work and current and peak live storage since execution creation.

```c
typedef struct {
    size_t work;
    size_t live_bytes;
    size_t peak_bytes;
} MeshUsage;
```
