# mesh/mesh_extension.h

[Types and constants](index.md) · [Public API](../api/index.md)

## MeshKernelScope

Execution and validation share this reservation. Both must charge their work with
mesh_scope_charge() and use mesh_scope_alloc() for temporary storage. Outstanding
allocations stay live through validation and are freed when the scope ends.

```c
typedef struct MeshKernelScope MeshKernelScope;
```

## MeshMeta

Read-only metadata valid within a callback.

```c
typedef struct MeshMeta MeshMeta;
```

## MeshMetaWriter

Probe output builder. Set metadata only through the writer functions.

```c
typedef struct MeshMetaWriter MeshMetaWriter;
```

## MeshNativeView

Borrowed payload bytes and metadata valid during this callback.

```c
typedef struct {
    const void *data;
    size_t bytes;
    const MeshMeta *meta;
} MeshNativeView;
```

## MeshEnvelope

On a match, set bounded to true. Include validation and scratch bookkeeping in
work_upper (total units) and scratch_upper (peak bytes). Set payload_upper to the
exact payload size in bytes and extra_metadata_upper to zero. Mesh charges the
probe separately.

```c
typedef struct {
    bool bounded;
    size_t work_upper, scratch_upper, payload_upper, extra_metadata_upper;
} MeshEnvelope;
```

## MeshProbe

Return MESH_PROBE_MATCH after setting output info and the envelope. INCOMPATIBLE and
UNKNOWN decline the route. ERROR signals invalid input.

```c
typedef enum { MESH_PROBE_MATCH, MESH_PROBE_INCOMPATIBLE, MESH_PROBE_UNKNOWN, MESH_PROBE_ERROR } MeshProbe;
```

## MeshImportProbe

Inspect the borrowed typed input within probe_work_upper. On a match, call
mesh_meta_set_info() and fill the envelope without allocating the result.

```c
typedef MeshProbe (*MeshImportProbe)(const void *user, const void *typed, size_t typed_size,
                                     MeshMetaWriter *out_meta, MeshEnvelope *out);
```

## MeshImportRun

Encode exactly capacity bytes, initialize padding and report the byte count. Store no
external pointers.

```c
typedef MeshApiStatus (*MeshImportRun)(const void *user, MeshKernelScope *scope, const void *typed,
                                       size_t typed_size, void *payload, size_t capacity,
                                       size_t *bytes_written);
```

## MeshValidatePayload

Check every imported or computed payload against its metadata using the remaining
kernel reservation. Return MESH_OK to accept it. Any failure discards the value.

```c
typedef MeshApiStatus (*MeshValidatePayload)(const void *user, MeshKernelScope *scope,
                                             MeshNativeView value);
```

## MeshFormatRegistration

Set api_version to MESH_API_VERSION. Mesh checks typed_size against native_input_size
before charging probe_work_upper and invoking import_probe. All three callbacks are
required. Keep user and documentation alive for the context lifetime.

```c
typedef struct {
    uint32_t api_version;
    const char *format_id;
    const char *semantic_kind;
    size_t native_input_size;
    size_t probe_work_upper;
    const void *user;
    MeshImportProbe import_probe;
    MeshImportRun import_run;
    MeshValidatePayload validate;
    const char *documentation;
} MeshFormatRegistration;
```

## MeshOperationProbe

Infer output metadata and bounds from borrowed input metadata, attributes and policy.
Validate operation-specific attributes here. Mesh charges probe_work_upper per probe
and can probe again at execution. On a match, call mesh_meta_set_info() with the
registered guarantee and supply a complete envelope.

```c
typedef MeshProbe (*MeshOperationProbe)(const void *user, const MeshMeta *const *inputs, size_t input_count,
                                        const MeshAttr *attrs, size_t attr_count, const MeshPolicy *policy,
                                        MeshMetaWriter *out_meta, MeshEnvelope *out);
```

## MeshOperationRun

Read borrowed input views and initialize exactly capacity bytes including padding. Report
bytes written. Payloads must be self-contained.

```c
typedef MeshApiStatus (*MeshOperationRun)(const void *user, MeshKernelScope *scope,
                                          const MeshNativeView *inputs, size_t input_count,
                                          const MeshAttr *attrs, size_t attr_count, void *payload,
                                          size_t capacity, size_t *bytes_written);
```

## MeshRegistrationKind

Only unary conversions named with the convert. prefix may be registered as conversion
routes.

```c
typedef enum { MESH_REG_PRIMITIVE, MESH_REG_CONVERSION } MeshRegistrationKind;
```

## MeshOperationRegistration

Use MESH_API_VERSION and zero to three ordered input format IDs. All input and output
formats must be registered extensions. A specialist may have several implementations.
Each implementation ID must be unique and distinct from every specialist ID. Enclosed
extension routes reject enabled interval tolerances.

```c
typedef struct {
    uint32_t api_version;
    MeshRegistrationKind registration_kind;
    const char *specialist_id, *implementation_id, *operation_id;
    const char *const *input_format_ids;
    size_t input_count;
    const char *output_format_id;
    size_t probe_work_upper;
    MeshPrecision guarantee;
    const void *user;
    MeshOperationProbe probe;
    MeshOperationRun run;
    const char *signature; /* Descriptive only. The probe checks attributes. */
    const char *documentation;
} MeshOperationRegistration;
```

## MeshProbePricingV2

Probe pricing in a v2 context. Fixed probes are trusted services charged
their declared cost on every invocation. Metered probes charge through the
metadata writer before each event. Mesh charges one unit from probe_limit
before entering a metered probe, leaving probe_limit - 1 for its body.
Exceeding this allowance returns MESH_INTERNAL and prevents publication.

```c
typedef enum { MESH_PROBE_FIXED_V2 = 1, MESH_PROBE_METERED_V2 } MeshProbePricingV2;
```

## MeshCallbackContractV2

Explicit v2 callback contract. Set version to 2. The registered probe
limit must be positive. Execution and validation use mesh_scope_charge
under the v2 tariff. Their shared work_upper includes one unit on entry
to execution, one on entry to validation, and scratch allocation attempts.
The payload allocation is handled separately by Mesh.

```c
typedef struct {
    uint32_t version;
    MeshProbePricingV2 pricing;
    size_t probe_limit;
} MeshCallbackContractV2;
```
