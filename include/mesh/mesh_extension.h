#ifndef MESH_EXTENSION_V1_H
#define MESH_EXTENSION_V1_H
/** @file
 * Trusted compiled C extensions. Register on each context that uses them.
 * Identifiers use 1–39 ASCII letters, digits, dots, underscores, hyphens or @ signs.
 * Mesh copies identifiers. Keep the user data and the optional signature and
 * documentation strings alive until that context is destroyed. Do not reenter the
 * same context or release borrowed handles from a callback. */
#include "mesh.h"
#ifdef __cplusplus
extern "C" {
#endif

/** Execution and validation share this reservation. Both must charge their work with
 * mesh_scope_charge() and use mesh_scope_alloc() for temporary storage. Outstanding
 * allocations stay live through validation and are freed when the scope ends. */
typedef struct MeshKernelScope MeshKernelScope;
/** Read-only metadata valid within a callback. */
typedef struct MeshMeta MeshMeta;
/** Probe output builder. Set metadata only through the writer functions. */
typedef struct MeshMetaWriter MeshMetaWriter;
/** Borrowed payload bytes and metadata valid during this callback. */
typedef struct {
    const void *data;
    size_t bytes;
    const MeshMeta *meta;
} MeshNativeView;
/** On a match, set bounded to true. Include validation and scratch bookkeeping in
 * work_upper (total units) and scratch_upper (peak bytes). Set payload_upper to the
 * exact payload size in bytes and extra_metadata_upper to zero. Mesh charges the
 * probe separately. */
typedef struct {
    bool bounded;
    size_t work_upper, scratch_upper, payload_upper, extra_metadata_upper;
} MeshEnvelope;

/** Return MESH_PROBE_MATCH after setting output info and the envelope. INCOMPATIBLE and
 * UNKNOWN decline the route. ERROR signals invalid input. */
typedef enum { MESH_PROBE_MATCH, MESH_PROBE_INCOMPATIBLE, MESH_PROBE_UNKNOWN, MESH_PROBE_ERROR } MeshProbe;

/** Inspect the borrowed typed input within probe_work_upper. On a match, call
 * mesh_meta_set_info() and fill the envelope without allocating the result. */
typedef MeshProbe (*MeshImportProbe)(const void *user, const void *typed, size_t typed_size,
                                     MeshMetaWriter *out_meta, MeshEnvelope *out);
/** Encode exactly capacity bytes, initialize padding and report the byte count. Store no
 * external pointers. */
typedef MeshApiStatus (*MeshImportRun)(const void *user, MeshKernelScope *scope, const void *typed,
                                       size_t typed_size, void *payload, size_t capacity,
                                       size_t *bytes_written);
/** Check every imported or computed payload against its metadata using the remaining
 * kernel reservation. Return MESH_OK to accept it. Any failure discards the value. */
typedef MeshApiStatus (*MeshValidatePayload)(const void *user, MeshKernelScope *scope,
                                             MeshNativeView value);
/** Set api_version to MESH_API_VERSION. Mesh checks typed_size against native_input_size
 * before charging probe_work_upper and invoking import_probe. All three callbacks are
 * required. Keep user and documentation alive for the context lifetime. */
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

/** Infer output metadata and bounds from borrowed input metadata, attributes and policy.
 * Validate operation-specific attributes here. Mesh charges probe_work_upper per probe
 * and can probe again at execution. On a match, call mesh_meta_set_info() with the
 * registered guarantee and supply a complete envelope. */
typedef MeshProbe (*MeshOperationProbe)(const void *user, const MeshMeta *const *inputs, size_t input_count,
                                        const MeshAttr *attrs, size_t attr_count, const MeshPolicy *policy,
                                        MeshMetaWriter *out_meta, MeshEnvelope *out);
/** Read borrowed input views and initialize exactly capacity bytes including padding. Report
 * bytes written. Payloads must be self-contained. */
typedef MeshApiStatus (*MeshOperationRun)(const void *user, MeshKernelScope *scope,
                                          const MeshNativeView *inputs, size_t input_count,
                                          const MeshAttr *attrs, size_t attr_count, void *payload,
                                          size_t capacity, size_t *bytes_written);

/** Only unary conversions named with the convert. prefix may be registered as conversion
 * routes. */
typedef enum { MESH_REG_PRIMITIVE, MESH_REG_CONVERSION } MeshRegistrationKind;
/** Use MESH_API_VERSION and zero to three ordered input format IDs. All input and output
 * formats must be registered extensions. A specialist may have several implementations.
 * Each implementation ID must be unique and distinct from every specialist ID. Enclosed
 * extension routes reject enabled interval tolerances. */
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

/** Probe pricing in a v2 context. Fixed probes are trusted services charged
 * their declared cost on every invocation. Metered probes charge through the
 * metadata writer before each event. Mesh charges one unit from probe_limit
 * before entering a metered probe, leaving probe_limit - 1 for its body.
 * Exceeding this allowance returns MESH_INTERNAL and prevents publication. */
typedef enum { MESH_PROBE_FIXED_V2 = 1, MESH_PROBE_METERED_V2 } MeshProbePricingV2;

/** Explicit v2 callback contract. Set version to 2. The registered probe
 * limit must be positive. Execution and validation use mesh_scope_charge
 * under the v2 tariff. Their shared work_upper includes one unit on entry
 * to execution, one on entry to validation, and scratch allocation attempts.
 * The payload allocation is handled separately by Mesh. */
typedef struct {
    uint32_t version;
    MeshProbePricingV2 pricing;
    size_t probe_limit;
} MeshCallbackContractV2;

/** Register v2 import, execution and validation callbacks. The registration
 * supplies the callback signatures and metadata. Set its v1 probe_work_upper
 * to zero. Mesh copies the separate contract and borrows the usual user data. */
MESH_PUBLIC MeshApiStatus mesh_register_format_v2(MeshContext *ctx, const MeshFormatRegistration *registration,
                                                  const MeshCallbackContractV2 *contract);

/** Register a v2 primitive or conversion. Requires a v2 context and a
 * separate pricing declaration. Set the registration's probe_work_upper
 * to zero. Successful registration invalidates existing plans. */
MESH_PUBLIC MeshApiStatus mesh_register_operation_v2(MeshContext *ctx, const MeshOperationRegistration *registration,
                                                     const MeshCallbackContractV2 *contract);

/** Charge a metered v2 probe before work. Failure is sticky and prevents
 * publication even if the callback subsequently reports a match. */
MESH_PUBLIC MeshApiStatus mesh_meta_charge_v2(MeshMetaWriter *writer, size_t units);

/** Register a format on one context. Identifiers are copied. Borrowed user data and
 * documentation remain live until context destruction. Missing callbacks, conflicting IDs,
 * or a wrong API version return `MESH_INVALID`. Registry capacity can return `MESH_BUDGET`.
 * Success invalidates existing plans in this context. */
MESH_PUBLIC MeshApiStatus mesh_register_format(MeshContext *ctx, const MeshFormatRegistration *registration);

/** Register a context-local primitive or conversion. The route IDs are copied and the context
 * borrows user data, signature, and documentation. Unregistered extension formats return
 * `MESH_UNSUPPORTED`. Duplicate or conflicting IDs and invalid registrations return
 * `MESH_INVALID`. Success invalidates existing plans in the context. Automatic fusion
 * patterns are built in. Request custom fused operations explicitly. */
MESH_PUBLIC MeshApiStatus mesh_register_operation(MeshContext *ctx, const MeshOperationRegistration *registration);

/** Copy metadata from a callback’s borrowed input view. Metadata strings are borrowed. A null
 * view or destination returns `MESH_INVALID`. */
MESH_PUBLIC MeshApiStatus mesh_meta_describe(const MeshMeta *meta, MeshValueInfo *out);

/** Copy the extension input’s optional group at index zero in the `domain` axis space. An
 * absent group, other index, or unsupported space returns `MESH_INVALID`. */
MESH_PUBLIC MeshApiStatus mesh_meta_axis_group(const MeshMeta *meta, const char *axis_space, size_t index,
                                   MeshAxisGroup *out);

/** Read the metadata value stored under `tag0` through `tag3`. A different key or invalid
 * argument returns `MESH_INVALID`. */
MESH_PUBLIC MeshApiStatus mesh_meta_get_u64(const MeshMeta *meta, const char *key, uint64_t *out);

/** Copy the supplied metadata into the probe’s writer, preserving the registered format ID and
 * semantic kind. Set `bounds_known` and pair the interval domain with enclosed precision,
 * IEEE64 with IEEE64 precision, and all other domains with exact precision. Inconsistent
 * metadata returns `MESH_INVALID`. Mesh derives `stored_bytes` from the envelope. */
MESH_PUBLIC MeshApiStatus mesh_meta_set_info(MeshMetaWriter *writer, const MeshValueInfo *info);

/** Copy one contiguous `domain` axis group into the writer. Zero count or arity, an overflowing
 * ID range, or a second group returns `MESH_INVALID`. Before returning a match, set
 * a known logical axis count equal to the group count. */
MESH_PUBLIC MeshApiStatus mesh_meta_add_axis_group(MeshMetaWriter *writer, const char *axis_space, MeshAxisGroup group);

/** Write one metadata tag in `tag0` through `tag3`. Unknown keys return `MESH_INVALID`, and
 * values exceeding size_t return `MESH_RANGE`. */
MESH_PUBLIC MeshApiStatus mesh_meta_set_u64(MeshMetaWriter *writer, const char *key, uint64_t value);

/** Charge work inside the callback’s admitted allowance. An overrun records `MESH_BUDGET`
 * under v1 or a broken proof (`MESH_INTERNAL`) under v2. Later charges return the first failure. */
MESH_PUBLIC MeshApiStatus mesh_scope_charge(MeshKernelScope *scope, size_t work_units);

/** Allocate positive-sized scratch tied to the callback scope. The scratch charge includes
 * bookkeeping. V1 charges one unit per allocated byte including overhead. V2 charges
 * one allocation attempt and two visits for linking and reclamation. A scratch limit
 * refusal returns `MESH_BUDGET`. Work overruns follow mesh_scope_charge. Allocation failure returns
 * `MESH_NOMEM`. A null output or zero size records `MESH_INVALID` on a live scope.
 * Failed requests leave the output unchanged. The first recorded scope failure
 * prevents publication, even if a callback ignores it. Use `mesh_scope_free`
 * to release scratch before validation. */
MESH_PUBLIC MeshApiStatus mesh_scope_alloc(MeshKernelScope *scope, size_t bytes, void **out);

/** Release scratch allocated on this scope. Null arguments are accepted. An unrecognized
 * pointer records `MESH_INVALID`. An exhausted scan follows mesh_scope_charge. The
 * search costs one work unit per allocation visited, starting with the newest. */
MESH_PUBLIC void mesh_scope_free(MeshKernelScope *scope, void *ptr);

#ifdef __cplusplus
}
#endif
#endif
