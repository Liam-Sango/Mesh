#ifndef MESH_PUBLIC_V1_H
#define MESH_PUBLIC_V1_H
/** @file
 * Mesh v1 public C interface. Use each context serially.
 * Inputs are borrowed for the call. Use handles from the same context.
 * Successful handle producers return one owned reference per output slot.
 * Failure preserves output slots, but work already charged remains spent.
 * Release values with mesh_value_release() and blobs with mesh_blob_release().
 */
#include <mesh/export.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define MESH_API_VERSION 1u
#define MESH_VERSION_MAJOR 1u
#define MESH_VERSION_MINOR 0u
#define MESH_VERSION_PATCH 0u
#define MESH_VERSION_STRING "1.0.0"

/** Serial execution context. Keep it alive until all handles and blobs have been released. */
typedef struct MeshContext MeshContext;
/** Immutable reference-counted value owned by one context. */
typedef struct MeshValue MeshValue;
/** Mutable graph of input slots and requests in dependency order. */
typedef struct MeshGraph MeshGraph;
/** Reusable compiled graph tied to the creating context and registry generation. */
typedef struct MeshPlan MeshPlan;
/** Graph-local index returned when a node is appended. */
typedef uint32_t MeshNodeId;

/** Outcome of a facade operation. Only MESH_OK indicates success. */
typedef enum {
    MESH_OK = 0, MESH_INVALID, MESH_UNSUPPORTED, MESH_NO_ROUTE,
    MESH_BUDGET, MESH_RANGE, MESH_GUARANTEE, MESH_NOMEM,
    MESH_STALE_PLAN, MESH_BUFFER_SMALL, MESH_INTERNAL
} MeshApiStatus;
/** Numerical contract requested by the caller or delivered by a value. */
typedef enum {
    MESH_PRECISION_EXACT, MESH_PRECISION_ENCLOSED, MESH_PRECISION_IEEE64
} MeshPrecision;
/** Scalar domain used to interpret coefficients and choose arithmetic. */
typedef enum {
    MESH_DOMAIN_BOOL, MESH_DOMAIN_NAT, MESH_DOMAIN_GF2, MESH_DOMAIN_Z,
    MESH_DOMAIN_Q, MESH_DOMAIN_MODULAR, MESH_DOMAIN_MINPLUS,
    MESH_DOMAIN_INTERVAL, MESH_DOMAIN_IEEE64
} MeshDomain;

/** Resource ceilings. Work and emitted bytes accumulate across calls. Live bytes include
 * resident_bytes for caller storage plus tracked allocations. Metadata limits bound
 * coefficient width, terms, rank and context bits. During planning, max_plan_candidates
 * limits search, max_conversion_depth bounds automatic conversion chains and
 * max_plan_states limits the number of alternatives kept between graph steps.
 * Zero candidates or states blocks automatic route selection. Use one state
 * with a positive candidate limit for a single path. Zero conversion depth
 * still permits direct matches. Pinned calls bypass both search caps.
 * Start from mesh_config_default() before adjusting individual limits. */
typedef struct {
    size_t work_units, live_bytes, output_bytes, resident_bytes;
    size_t max_coefficient_bits, max_terms, max_rank, max_context_bits;
    size_t max_plan_candidates, max_conversion_depth, max_plan_states;
} MeshBudget;
/** Provide all three callbacks or none. The context copies this table and borrows user data.
 * Return suitably aligned memory or null on allocation failure. A failed reallocation
 * must preserve the original allocation. Use the matching free callback for both. */
typedef struct {
    void *user;
    void *(*alloc)(void *user, size_t bytes);
    void *(*realloc)(void *user, void *ptr, size_t bytes);
    void (*free)(void *user, void *ptr);
} MeshAllocator;
/** Context creation parameters. Use MESH_API_VERSION for api_version. */
typedef struct {
    uint32_t api_version;
    MeshBudget budget;
    MeshAllocator allocator;
} MeshConfig;

#define MESH_CONTEXT_CONFIG_V2_VERSION 1u
#define MESH_WORK_DIAGNOSTIC_V2_VERSION 1u
#define MESH_WORK_MODEL_V2 "mesh.work.v2"

/** Immutable execution policy for a v2 context. Guaranteed plans reserve
 * the complete run. Incremental calls may refuse after partial work. */
typedef enum {
    MESH_WORK_GUARANTEED = 1, MESH_WORK_INCREMENTAL = 2
} MeshWorkPolicy;

/** Development-only opt-in work model. Set version to MESH_CONTEXT_CONFIG_V2_VERSION
 * and work_model to MESH_WORK_MODEL_V2. work_limit is mandatory and overrides
 * config.budget.work_units. Zero is a valid configuration, but creation
 * requires work for allocation and initialization and returns MESH_BUDGET
 * when this allowance is insufficient. */
typedef struct {
    uint32_t version;
    MeshConfig config;
    const char *work_model;
    MeshWorkPolicy work_policy;
    size_t work_limit;
} MeshContextConfigV2;
/** Route selection and output requirements. Use mesh_policy_default() for compact exact
 * results. Materialized routes require compact_only false and allow_dense true.
 * Set prefer_memory to compare memory before work. Enabled interval tolerances must
 * be finite and nonnegative. Set disable_fusion to plan separate graph operations. */
typedef struct {
    MeshPrecision precision;
    bool compact_only, allow_dense, prefer_memory;
    bool use_abs_tolerance, use_rel_tolerance;
    double abs_tolerance, rel_tolerance;
    const char *result_format; /* NULL = choose; copied into plan */
    bool disable_fusion;
} MeshPolicy;
/** Snapshot of cumulative work and emission, current storage and peak storage in bytes. */
typedef struct {
    size_t charged_work, live_bytes, peak_bytes, emitted_bytes;
    const char *work_model; /* borrowed model identifier */
} MeshAccounting;
/** Closed interval including both endpoints. */
typedef struct { double lower, upper; } MeshInterval;
/** Format, shape and resource bounds. Check the known flags before relying on sizes. Strings
 * are borrowed from the value. Use the actual format and domain for decoding. A registry
 * signature can describe a different default, especially for scalar and vector results. */
typedef struct {
    const char *format_id; /* borrowed, canonical e.g. function.cp@1 */
    const char *semantic_kind;
    MeshDomain domain;
    MeshPrecision guarantee;
    uint64_t logical_axis_count; /* repeated-axis count, not dense entry count */
    size_t stored_bytes;
    size_t coefficient_bits_upper;
    size_t terms_upper, rank_upper, context_bits_upper;
    bool bounds_known; /* for actual imported values true if all applicable bounds known */
    bool logical_axis_count_known; /* false for query-sized or wider-than-u64 domains */
} MeshValueInfo;
/** Run of consecutive axis IDs with equal arity. */
typedef struct {
    uint64_t id_base, count, arity; /* consecutive axes [id_base,id_base+count) */
} MeshAxisGroup;
/** Last diagnostic. Copy borrowed text before another operation changes it. */
typedef struct {
    MeshApiStatus code;
    MeshNodeId node; /* UINT32_MAX when no graph node is associated. */
    const char *operation_id;
    const char *implementation_id;
    const char *message; /* borrowed until next mutating call */
} MeshDiagnostic;

/** Limiting resource in a work diagnostic. NONE means no specific
 * resource was identified. SEARCH denotes an incomplete route search. */
typedef enum {
    MESH_RESOURCE_NONE = 0, MESH_RESOURCE_WORK, MESH_RESOURCE_LIVE_MEMORY,
    MESH_RESOURCE_OUTPUT, MESH_RESOURCE_COEFFICIENT_WIDTH, MESH_RESOURCE_RANK,
    MESH_RESOURCE_TERMS, MESH_RESOURCE_CONTEXT_WIDTH, MESH_RESOURCE_CONVERSION_DEPTH,
    MESH_RESOURCE_SEARCH, MESH_RESOURCE_ARITHMETIC_RANGE
} MeshResourceKind;

/** Allocation-free snapshot of the development work model. Direct and scoped work are
 * cumulative and sum to charged_work. opaque_work is already included in that sum.
 * charged_delta measures work since the last outer diagnostic reset. Copy the
 * borrowed failure phase before the next operation. requested and remaining
 * use the limiting resource's units. available_work excludes reserved_work.
 * issued_work and released_work count root reservations and unused returns.
 * Their overflow flags indicate saturation, which never affects admission.
 * largest_phase counts the largest accepted debit or indivisible kernel
 * reservation, excluding the whole-plan reservation. broken_proof means
 * execution violated an admitted bound or a callback contract. */
typedef struct {
    uint32_t version;
    MeshApiStatus code;
    MeshWorkPolicy policy;
    MeshResourceKind resource;
    MeshNodeId node;
    const char *phase;
    size_t requested, remaining;
    size_t work_limit, charged_delta, direct_work, scoped_work, opaque_work;
    size_t available_work, reserved_work, peak_reserved_work, issued_work, released_work;
    size_t largest_reservation, largest_phase;
    size_t resident_bytes, owned_live_bytes;
    bool broken_proof, issued_work_overflow, released_work_overflow;
} MeshWorkDiagnosticV2;
/** Owned export buffer. Initialize to zero and release with the creating context. A text
 * terminator is excluded from size. */
typedef struct {
    const void *data;
    size_t size;
    void *_owned; /* implementation-private; initialize {0}, release once */
} MeshBlob;

/** Discriminant selecting the active attribute union member. */
typedef enum { MESH_ATTR_U64, MESH_ATTR_I64, MESH_ATTR_BOOL,
    MESH_ATTR_F64, MESH_ATTR_STRING, MESH_ATTR_U64_LIST } MeshAttrKind;
/** Named operation parameter. Use distinct keys in one request. Keep keys, strings and
 * lists valid through the call. A U64 list length counts elements. */
typedef struct {
    const char *key;
    MeshAttrKind kind;
    union {
        uint64_t u64;
        int64_t i64;
        bool boolean;
        double f64;
        const char *string;
        struct { const uint64_t *data; size_t length; } u64_list;
    } as;
} MeshAttr;

/** Use a nonempty operation ID and distinct nonempty attribute keys. Graph insertion copies
 * all referenced data. Operation IDs, keys and string attributes are limited to 4096 bytes
 * each, excluding the terminating null. */
typedef struct {
    const char *operation_id;
    const MeshAttr *attrs;
    size_t attr_count;
} MeshRequest;

/** Integer CP factors stored term by term, then by axis and coordinate. */
typedef struct {
    const uint64_t *axis_ids;
    const uint64_t *arities;
    size_t axis_count;
    size_t term_count;
    const int64_t *coefficients;
    size_t coefficient_count; /* R * sum arities; zero-dimensional uses R scalars */
} MeshCpI64Input;
/** One group of independent Bernoulli trials with a common weight and probability. */
typedef struct { uint64_t count; double weight, probability; } MeshGroupedBernoulli;
/** Weighted sum with a constant offset and a borrowed array of independent groups. */
typedef struct {
    double bias;
    const MeshGroupedBernoulli *groups;
    size_t group_count;
} MeshGroupedBernoulliInput;

/** Return the current API version and finite default budgets by value. A context created with
 * this configuration uses the library allocator unless supplied with all three custom
 * callbacks. */
MESH_PUBLIC MeshConfig mesh_config_default(void);

/** Return a policy requesting exact results and compact routes. Dense fallback, explicit
 * tolerances, and the requested result format are opt-in. */
MESH_PUBLIC MeshPolicy mesh_policy_default(void);

/** Create one owned context. A null config uses defaults. Supply either all three allocator
 * callbacks or none. Keep the allocator user data valid until destruction. An incompatible
 * API version or incomplete allocator returns `MESH_INVALID`. Initial storage can return
 * `MESH_BUDGET` or `MESH_NOMEM`. */
MESH_PUBLIC MeshApiStatus mesh_context_create(const MeshConfig *config, MeshContext **out);

/** Create a context with the explicitly selected development accounting model and policy.
 * Unknown versions, models and policies return MESH_INVALID. The output is unchanged
 * on failure. Only routes enrolled in the development model are
 * eligible. Enrollment does not imply independent verification of every bound. */
MESH_PUBLIC MeshApiStatus mesh_context_create_v2(const MeshContextConfigV2 *config,
                                               MeshContext **out);

/** Release the context and its registry. A null context or live value, graph, plan, or blob
 * returns `MESH_INVALID`. Release owned handles before retrying. */
MESH_PUBLIC MeshApiStatus mesh_context_destroy(MeshContext *ctx);

/** Return cumulative charged work, current and peak tracked bytes, emitted bytes, and the
 * borrowed work model name. A null context yields zero counters. */
MESH_PUBLIC MeshAccounting mesh_context_usage(const MeshContext *ctx);

/** Copy the current diagnostic by value. Strings are borrowed until the next call that replaces
 * the diagnostic. A null context yields a diagnostic with `MESH_INVALID`. */
MESH_PUBLIC MeshDiagnostic mesh_context_diagnostic(const MeshContext *ctx);

/** Read the work ledger and refusal information. A null or v1 context returns MESH_INVALID. */
MESH_PUBLIC MeshWorkDiagnosticV2 mesh_context_work_diagnostic_v2(const MeshContext *ctx);

/** Borrow a typed descriptor and its arrays for the call. Pass the byte size of the descriptor
 * for the selected format. Mesh copies imported data or retains documented nested value
 * handles. Success returns one owned value. An unrecognized format or unsupported domain
 * returns `MESH_UNSUPPORTED`. Invalid descriptors can return `MESH_INVALID`, and checked
 * extents can return `MESH_RANGE` or `MESH_BUDGET`. */
MESH_PUBLIC MeshApiStatus mesh_value_import(MeshContext *ctx, const char *format_id,
    const void *typed_input, size_t typed_size, MeshValue **out);

/** Acquire one more owned reference to the same immutable value. A null value returns
 * `MESH_INVALID`, and reference count overflow returns `MESH_RANGE`. */
MESH_PUBLIC MeshApiStatus mesh_value_retain(MeshValue *v);

/** Release one owned reference and free the value on its final release. A null value is
 * accepted. */
MESH_PUBLIC void mesh_value_release(MeshValue *v);

/** Copy metadata from a borrowed value. Its format and semantic strings remain borrowed. A null
 * value or destination returns `MESH_INVALID`. */
MESH_PUBLIC MeshApiStatus mesh_value_describe(const MeshValue *v, MeshValueInfo *out);

/** Copy the indexed axis group from the chosen `domain`, `input`, or `output` space. Supported
 * spaces and groups depend on format. Unknown or unrepresentable axis layouts can return
 * `MESH_UNSUPPORTED` or `MESH_RANGE`. */
MESH_PUBLIC MeshApiStatus mesh_value_axis_group(const MeshValue *v, const char *axis_space,
    size_t group_index, MeshAxisGroup *out);

/** Write one context-local exact integral result and charge `sizeof(int64_t)` emitted bytes. A
 * fraction, infinity, or value outside int64_t can return `MESH_RANGE`. Unsupported scalar
 * domains return `MESH_UNSUPPORTED`, and materialization or emission can return
 * `MESH_BUDGET`. */
MESH_PUBLIC MeshApiStatus mesh_value_get_i64(MeshContext *ctx, const MeshValue *v, int64_t *out);

/** Copy the two endpoints of a context-local interval and charge their emitted bytes. Other
 * value kinds return `MESH_UNSUPPORTED`. Use an explicit conversion to enclose an exact
 * value. */
MESH_PUBLIC MeshApiStatus mesh_value_get_interval(MeshContext *ctx, const MeshValue *v, MeshInterval *out);

/** Write the tuple element count. The handle remains borrowed. A null argument or a non-tuple
 * returns `MESH_INVALID`. */
MESH_PUBLIC MeshApiStatus mesh_tuple_size(const MeshValue *tuple, size_t *out);

/** Acquire one owned reference to a zero-based tuple element. The caller releases that
 * reference even if the tuple remains live. A wrong context, wrong value kind, or
 * out-of-range index returns `MESH_INVALID`. */
MESH_PUBLIC MeshApiStatus mesh_tuple_get(MeshContext *ctx, const MeshValue *tuple, size_t index, MeshValue **out);

/** Return an owned blob. Targets depend on the format and include `text/canonical`,
 * `array/row-major-i64`, and `array/row-major-f64`. For CP blocks supply U64 `offset`
 * and `length`. Binary64 export requires the string attribute `rounding="nearest-even"`.
 * Entries must fit in finite binary64 and intervals must be points. Export extension
 * payloads with `application/octet-stream` and no attributes. All targets consume
 * output budget. Release the blob with `mesh_blob_release`. */
MESH_PUBLIC MeshApiStatus mesh_value_export(MeshContext *ctx, const MeshValue *v,
    const char *target, const MeshAttr *attrs, size_t attr_count, MeshBlob *out);

/** Release the blob with its creating context and clear the caller’s blob structure. A null
 * context or blob, an empty blob, or a different context leaves it untouched. */
MESH_PUBLIC void mesh_blob_release(MeshContext *ctx, MeshBlob *blob);

/** Route one request using the supplied policy or defaults. Supply up to three borrowed inputs
 * from the same context. Success publishes an owned value. Ineligible routes can return
 * `MESH_NO_ROUTE`, and resource or guarantee failures retain their status. Direct calls
 * build a temporary graph and use the same planner as mesh_plan_compile(). Release the
 * result with mesh_value_release(). A null policy selects the defaults. Failure leaves
 * the output slot unchanged. Work spent planning or executing can still be charged. */
MESH_PUBLIC MeshApiStatus mesh_call(MeshContext *ctx, const MeshRequest *req,
    const MeshValue *const *inputs, size_t input_count, const MeshPolicy *policy,
    MeshValue **out);

/** Call one request with a nonempty specialist or implementation ID. Supply input handles in
 * the selected registration’s format order. A pin uses direct matches and skips automatic
 * input conversions and automatic candidate and state limits. A null policy selects the
 * defaults. Failure leaves the output slot unchanged. Input guards, precision and bounds
 * remain enforced. Success publishes one owned value, including a retained alias. */
MESH_PUBLIC MeshApiStatus mesh_call_specialist(MeshContext *ctx, const char *specialist_or_impl_id,
    const MeshRequest *req, const MeshValue *const *inputs, size_t input_count,
    const MeshPolicy *policy, MeshValue **out);

/** Create an owned empty graph tied to the context. Release it with `mesh_graph_release`.
 * Allocation failure can return `MESH_NOMEM` or `MESH_BUDGET`. */
MESH_PUBLIC MeshApiStatus mesh_graph_create(MeshContext *ctx, MeshGraph **out);

/** Append an input and write its node ID. Add slots consecutively starting at zero. A skipped
 * or repeated slot returns `MESH_INVALID`. */
MESH_PUBLIC MeshApiStatus mesh_graph_input(MeshGraph *graph, size_t slot, MeshNodeId *out);

/** Append an operation with up to three earlier operand node IDs and write its node ID. The
 * graph copies the request, including attribute strings and lists. Invalid node references
 * or duplicate attribute keys return `MESH_INVALID`. */
MESH_PUBLIC MeshApiStatus mesh_graph_add(MeshGraph *graph, const MeshRequest *req,
    const MeshNodeId *inputs, size_t input_count, MeshNodeId *out);

/** Copy a nonempty list of valid node IDs in caller order and replace the previous outputs.
 * Repeated IDs are legal. A failed replacement preserves the prior list. */
MESH_PUBLIC MeshApiStatus mesh_graph_set_outputs(MeshGraph *graph, const MeshNodeId *outputs, size_t count);

/** Release the graph and its copied descriptors. Compiled plans can outlive the graph. A null
 * graph is accepted. */
MESH_PUBLIC void mesh_graph_release(MeshGraph *graph);

/** Compile a graph using representative borrowed values in input slot order and the supplied
 * policy or defaults. The owned plan copies request and shape metadata, including the
 * requested output format, and pins the registry generation. Inference and Schur matrix inputs are retained and
 * must be supplied by identity on each run. The graph can be released after compilation.
 * Planning can fail with route, guarantee, budget,
 * or allocation errors. */
MESH_PUBLIC MeshApiStatus mesh_plan_compile(MeshContext *ctx, const MeshGraph *graph,
    const MeshValue *const *inputs, size_t input_count, const MeshPolicy *policy,
    MeshPlan **out);

/** Return the number of output positions in the plan. A null plan yields zero. */
MESH_PUBLIC size_t mesh_plan_output_count(const MeshPlan *plan);

/** Execute with borrowed inputs under the current context budgets. Publish one owned reference
 * per output position only after success, including repeated outputs. Insufficient capacity
 * returns `MESH_BUFFER_SMALL`. A changed registry generation or incompatible input can
 * return `MESH_STALE_PLAN`. On failure the output slots and emitted byte counter are
 * unchanged. Work already charged and the high-water memory mark persist. Release each
 * successful output reference separately with mesh_value_release(). */
MESH_PUBLIC MeshApiStatus mesh_plan_run(MeshContext *ctx, const MeshPlan *plan,
    const MeshValue *const *inputs, size_t input_count, MeshValue **outputs,
    size_t output_capacity);

/** Return an owned text blob with route, fusion, conversion, and resource details. A wrong
 * context returns `MESH_INVALID`. Release the blob with `mesh_blob_release`. */
MESH_PUBLIC MeshApiStatus mesh_plan_explain(MeshContext *ctx, const MeshPlan *plan, MeshBlob *out);

/** Release the plan and its copied data. A null plan is accepted. */
MESH_PUBLIC void mesh_plan_release(MeshPlan *plan);

/** Supply one independent fair bit (0 or 1) on MESH_OK. Return MESH_BUFFER_SMALL
 * for exhaustion or another failure status to stop the draw. The callback must
 * not reenter this context. Mesh does not retain the callback or its user data. */
typedef MeshApiStatus (*MeshRandomBit)(void *user, uint8_t *bit);

/** Draw from a prepared circuit.sampler@1 using up to bit_limit callback reads.
 * The limit contributes to work admission before any reads. The returned U64 vector
 * contains the number of bits consumed, an upper bound on the expected number of
 * bits for an unlimited stream, then one coordinate per axis. Rejection may need
 * arbitrarily many reads. Exhaustion returns MESH_BUFFER_SMALL without an assignment.
 * Failed draws leave the output slot untouched. Already consumed bits stay consumed.
 * Record reads. On exhaustion replay the entire prefix from bit zero and append
 * independent fair bits. Discarding exhausted draws can bias the distribution. */
MESH_PUBLIC MeshApiStatus mesh_sampler_draw(MeshContext *ctx, const MeshValue *sampler,
    MeshRandomBit read_bit, void *user, size_t bit_limit, MeshValue **out);

/** Count registered specialist IDs in the context. An extension implementation under an
 * existing ID leaves the count unchanged. A null context yields zero. */
MESH_PUBLIC size_t mesh_registry_specialist_count(const MeshContext *ctx);

/** Return a borrowed stable identifier by index. A null context or out-of-range index returns
 * null. Keep the context live while using extension identifiers. */
MESH_PUBLIC const char *mesh_registry_specialist_id(const MeshContext *ctx, size_t index);

/** Return an owned text blob of the matching routes, formats, guarantees, availability, and
 * contracts. Accept either a specialist or implementation ID. Unknown IDs return
 * `MESH_UNSUPPORTED`. Release the blob on the creating context. */
MESH_PUBLIC MeshApiStatus mesh_registry_describe(MeshContext *ctx, const char *id, MeshBlob *out);

/** Return a static status description. Values outside the known enumeration return an
 * unknown-status string. The caller has no release obligation. */
MESH_PUBLIC const char *mesh_status_string(MeshApiStatus status);

/** Return the linked library’s version as a static string. The caller has no release
 * obligation. */
MESH_PUBLIC const char *mesh_version(void);
#ifdef __cplusplus
}
#endif
#endif
