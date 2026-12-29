# mesh/core/core.h

[API index](index.md) · [Status and ownership](../errors.md) · [Types](../types/index.md)

A code belongs to its execution. Code producers transfer one owned reference on success, and code outputs remain unchanged on failure. Codec callbacks report `MeshStatus`. Admitted work stays charged. Declared resource limits cover both the reported resident data and tracked allocations.

[Legacy mathematics](../../mathematics/legacy.md)

## mesh_execution_create

```c
MeshStatus mesh_execution_create(MeshLimits limits, size_t resident_bytes,
                                 MeshExecution **output);
```

Create one owned legacy execution under the supplied limits, including the resident byte allowance. A null output returns `MESH_STATUS_INVALID_ARGUMENT`. Insufficient storage returns `MESH_STATUS_BUDGET_EXCEEDED` or `MESH_STATUS_OUT_OF_MEMORY`.

## mesh_execution_usage

```c
MeshUsage mesh_execution_usage(const MeshExecution *execution);
```

Copy work and storage counters from a live, nonnull execution.

## mesh_execution_destroy

```c
MeshStatus mesh_execution_destroy(MeshExecution *execution);
```

Release the execution after all owned codes have been destroyed. A null execution or remaining tracked allocations returns `MESH_STATUS_INVALID_ARGUMENT`.

## mesh_code_format

```c
const MeshFormat *mesh_code_format(const MeshCode *code);
```

Read the borrowed format descriptor from a live, nonnull code. The descriptor address is the format identity.

## mesh_code_size

```c
size_t mesh_code_size(const MeshCode *code);
```

Return the payload size of a live, nonnull code in bytes.

## mesh_code_data

```c
const void *mesh_code_data(const MeshCode *code);
```

Return a borrowed immutable payload pointer valid during the lifetime of the code. A zero-byte payload yields null.

## mesh_encode

```c
MeshStatus mesh_encode(MeshExecution *execution, const MeshEncoder *encoder,
                       const void *input, MeshCode **output);
```

Borrow an encoder and its typed input, plan bounded storage and work, and return one owned code. Invalid descriptors return `MESH_STATUS_INVALID_ARGUMENT`. Encoder validation, arithmetic and resource errors propagate.

## mesh_apply

```c
MeshStatus mesh_apply(MeshExecution *execution, const MeshOperation *operation,
                      const MeshCode *const *inputs, size_t input_count,
                      MeshCode **output);
```

Borrow ordered input codes belonging to the execution and return one owned code. Format address mismatch returns `MESH_STATUS_FORMAT_MISMATCH`. Invalid arity or code ownership returns `MESH_STATUS_INVALID_ARGUMENT`.

## mesh_execute

```c
MeshStatus mesh_execute(MeshExecution *execution, const MeshProgram *program,
                        const MeshCode *const *inputs, size_t input_count,
                        MeshCode **output);
```

Borrow a topologically ordered program and its input codes for the call. Return one owned result, retaining an input when selected as output. Invalid references and mismatched formats are rejected before execution.

## mesh_decode

```c
MeshStatus mesh_decode(MeshExecution *execution, const MeshDecoder *decoder,
                       const MeshCode *code, const void *query, void *answer);
```

Borrow a code and decoder query and write the typed answer into caller storage on success. The caller supplies room for `answer_bytes`. Wrong formats return `MESH_STATUS_FORMAT_MISMATCH`. Failure preserves the answer and keeps charged work.

## mesh_code_destroy

```c
void mesh_code_destroy(MeshExecution *execution, MeshCode *code);
```

Release an owned code with its creating execution. A null code or different execution is ignored.

Destroy each owned reference once. A result from `mesh_execute` can alias an input code.
