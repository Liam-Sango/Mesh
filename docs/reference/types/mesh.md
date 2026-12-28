# mesh/mesh.h

[Types and constants](index.md) · [Public API](../api/index.md)

## MESH_API_VERSION

```c
#define MESH_API_VERSION 1u
```

## MESH_VERSION_MAJOR

```c
#define MESH_VERSION_MAJOR 1u
```

## MESH_VERSION_MINOR

```c
#define MESH_VERSION_MINOR 0u
```

## MESH_VERSION_PATCH

```c
#define MESH_VERSION_PATCH 0u
```

## MESH_VERSION_STRING

```c
#define MESH_VERSION_STRING "1.0.0"
```

## MESH_CONTEXT_CONFIG_V2_VERSION

```c
#define MESH_CONTEXT_CONFIG_V2_VERSION 1u
```

## MESH_WORK_DIAGNOSTIC_V2_VERSION

```c
#define MESH_WORK_DIAGNOSTIC_V2_VERSION 1u
```

## MESH_WORK_MODEL_V2

```c
#define MESH_WORK_MODEL_V2 "mesh.work.v2"
```

## MeshContext

Serial execution context. Keep it alive until all handles and blobs have been released.

```c
typedef struct MeshContext MeshContext;
```

## MeshValue

Immutable reference-counted value owned by one context.

```c
typedef struct MeshValue MeshValue;
```

## MeshGraph

Mutable graph of input slots and requests in dependency order.

```c
typedef struct MeshGraph MeshGraph;
```

## MeshPlan

Reusable compiled graph tied to the creating context and registry generation.

```c
typedef struct MeshPlan MeshPlan;
```

## MeshNodeId

Graph-local index returned when a node is appended.

```c
typedef uint32_t MeshNodeId;
```

## MeshApiStatus

Outcome of a facade operation. Only MESH_OK indicates success.

```c
typedef enum {
    MESH_OK = 0, MESH_INVALID, MESH_UNSUPPORTED, MESH_NO_ROUTE,
    MESH_BUDGET, MESH_RANGE, MESH_GUARANTEE, MESH_NOMEM,
    MESH_STALE_PLAN, MESH_BUFFER_SMALL, MESH_INTERNAL
} MeshApiStatus;
```

## MeshPrecision

Numerical contract requested by the caller or delivered by a value.

```c
typedef enum {
    MESH_PRECISION_EXACT, MESH_PRECISION_ENCLOSED, MESH_PRECISION_IEEE64
} MeshPrecision;
```

## MeshDomain

Scalar domain used to interpret coefficients and choose arithmetic.

```c
typedef enum {
    MESH_DOMAIN_BOOL, MESH_DOMAIN_NAT, MESH_DOMAIN_GF2, MESH_DOMAIN_Z,
    MESH_DOMAIN_Q, MESH_DOMAIN_MODULAR, MESH_DOMAIN_MINPLUS,
    MESH_DOMAIN_INTERVAL, MESH_DOMAIN_IEEE64
} MeshDomain;
```

## MeshBudget

Resource ceilings. Work and emitted bytes accumulate across calls. Live bytes include
resident_bytes for caller storage plus tracked allocations. Metadata limits bound
coefficient width, terms, rank and context bits. During planning, max_plan_candidates
limits search, max_conversion_depth bounds automatic conversion chains and
max_plan_states limits the number of alternatives kept between graph steps.
Zero candidates or states blocks automatic route selection. Use one state
with a positive candidate limit for a single path. Zero conversion depth
still permits direct matches. Pinned calls bypass both search caps.
Start from mesh_config_default() before adjusting individual limits.

```c
typedef struct {
    size_t work_units, live_bytes, output_bytes, resident_bytes;
    size_t max_coefficient_bits, max_terms, max_rank, max_context_bits;
    size_t max_plan_candidates, max_conversion_depth, max_plan_states;
} MeshBudget;
```

## MeshAllocator

Provide all three callbacks or none. The context copies this table and borrows user data.
Return suitably aligned memory or null on allocation failure. A failed reallocation
must preserve the original allocation. Use the matching free callback for both.

```c
typedef struct {
    void *user;
    void *(*alloc)(void *user, size_t bytes);
    void *(*realloc)(void *user, void *ptr, size_t bytes);
    void (*free)(void *user, void *ptr);
} MeshAllocator;
```

## MeshConfig

Context creation parameters. Use MESH_API_VERSION for api_version.

```c
typedef struct {
    uint32_t api_version;
    MeshBudget budget;
    MeshAllocator allocator;
} MeshConfig;
```

## MeshWorkPolicy

Immutable execution policy for a v2 context. Guaranteed plans reserve
the complete run. Incremental calls may refuse after partial work.

```c
typedef enum {
    MESH_WORK_GUARANTEED = 1, MESH_WORK_INCREMENTAL = 2
} MeshWorkPolicy;
```

## MeshContextConfigV2

Development-only opt-in work model. Set version to MESH_CONTEXT_CONFIG_V2_VERSION
and work_model to MESH_WORK_MODEL_V2. work_limit is mandatory and overrides
config.budget.work_units. Zero is a valid configuration, but creation
requires work for allocation and initialization and returns MESH_BUDGET
when this allowance is insufficient.

```c
typedef struct {
    uint32_t version;
    MeshConfig config;
    const char *work_model;
    MeshWorkPolicy work_policy;
    size_t work_limit;
} MeshContextConfigV2;
```

## MeshPolicy

Route selection and output requirements. Use mesh_policy_default() for compact exact
results. Materialized routes require compact_only false and allow_dense true.
Set prefer_memory to compare memory before work. Enabled interval tolerances must
be finite and nonnegative. Set disable_fusion to plan separate graph operations.

```c
typedef struct {
    MeshPrecision precision;
    bool compact_only, allow_dense, prefer_memory;
    bool use_abs_tolerance, use_rel_tolerance;
    double abs_tolerance, rel_tolerance;
    const char *result_format; /* NULL = choose; copied into plan */
    bool disable_fusion;
} MeshPolicy;
```

## MeshAccounting

Snapshot of cumulative work and emission, current storage and peak storage in bytes.

```c
typedef struct {
    size_t charged_work, live_bytes, peak_bytes, emitted_bytes;
    const char *work_model; /* borrowed model identifier */
} MeshAccounting;
```

## MeshInterval

Closed interval including both endpoints.

```c
typedef struct { double lower, upper; } MeshInterval;
```

## MeshValueInfo

Format, shape and resource bounds. Check the known flags before relying on sizes. Strings
are borrowed from the value. Use the actual format and domain for decoding. A registry
signature can describe a different default, especially for scalar and vector results.

```c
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
```

## MeshAxisGroup

Run of consecutive axis IDs with equal arity.

```c
typedef struct {
    uint64_t id_base, count, arity; /* consecutive axes [id_base,id_base+count) */
} MeshAxisGroup;
```

## MeshDiagnostic

Last diagnostic. Copy borrowed text before another operation changes it.

```c
typedef struct {
    MeshApiStatus code;
    MeshNodeId node; /* UINT32_MAX when no graph node is associated. */
    const char *operation_id;
    const char *implementation_id;
    const char *message; /* borrowed until next mutating call */
} MeshDiagnostic;
```

## MeshResourceKind

Limiting resource in a work diagnostic. NONE means no specific
resource was identified. SEARCH denotes an incomplete route search.

```c
typedef enum {
    MESH_RESOURCE_NONE = 0, MESH_RESOURCE_WORK, MESH_RESOURCE_LIVE_MEMORY,
    MESH_RESOURCE_OUTPUT, MESH_RESOURCE_COEFFICIENT_WIDTH, MESH_RESOURCE_RANK,
    MESH_RESOURCE_TERMS, MESH_RESOURCE_CONTEXT_WIDTH, MESH_RESOURCE_CONVERSION_DEPTH,
    MESH_RESOURCE_SEARCH, MESH_RESOURCE_ARITHMETIC_RANGE
} MeshResourceKind;
```

## MeshWorkDiagnosticV2

Allocation-free snapshot of the development work model. Direct and scoped work are
cumulative and sum to charged_work. opaque_work is already included in that sum.
charged_delta measures work since the last outer diagnostic reset. Copy the
borrowed failure phase before the next operation. requested and remaining
use the limiting resource's units. available_work excludes reserved_work.
issued_work and released_work count root reservations and unused returns.
Their overflow flags indicate saturation, which never affects admission.
largest_phase counts the largest accepted debit or indivisible kernel
reservation, excluding the whole-plan reservation. broken_proof means
execution violated an admitted bound or a callback contract.

```c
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
```

## MeshBlob

Owned export buffer. Initialize to zero and release with the creating context. A text
terminator is excluded from size.

```c
typedef struct {
    const void *data;
    size_t size;
    void *_owned; /* implementation-private; initialize {0}, release once */
} MeshBlob;
```

## MeshAttrKind

Discriminant selecting the active attribute union member.

```c
typedef enum { MESH_ATTR_U64, MESH_ATTR_I64, MESH_ATTR_BOOL,
    MESH_ATTR_F64, MESH_ATTR_STRING, MESH_ATTR_U64_LIST } MeshAttrKind;
```

## MeshAttr

Named operation parameter. Use distinct keys in one request. Keep keys, strings and
lists valid through the call. A U64 list length counts elements.

```c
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
```

## MeshRequest

Use a nonempty operation ID and distinct nonempty attribute keys. Graph insertion copies
all referenced data. Operation IDs, keys and string attributes are limited to 4096 bytes
each, excluding the terminating null.

```c
typedef struct {
    const char *operation_id;
    const MeshAttr *attrs;
    size_t attr_count;
} MeshRequest;
```

## MeshCpI64Input

Integer CP factors stored term by term, then by axis and coordinate.

```c
typedef struct {
    const uint64_t *axis_ids;
    const uint64_t *arities;
    size_t axis_count;
    size_t term_count;
    const int64_t *coefficients;
    size_t coefficient_count; /* R * sum arities; zero-dimensional uses R scalars */
} MeshCpI64Input;
```

## MeshGroupedBernoulli

One group of independent Bernoulli trials with a common weight and probability.

```c
typedef struct { uint64_t count; double weight, probability; } MeshGroupedBernoulli;
```

## MeshGroupedBernoulliInput

Weighted sum with a constant offset and a borrowed array of independent groups.

```c
typedef struct {
    double bias;
    const MeshGroupedBernoulli *groups;
    size_t group_count;
} MeshGroupedBernoulliInput;
```

## MeshRandomBit

Supply one independent fair bit (0 or 1) on MESH_OK. Return MESH_BUFFER_SMALL
for exhaustion or another failure status to stop the draw. The callback must
not reenter this context. Mesh does not retain the callback or its user data.

```c
typedef MeshApiStatus (*MeshRandomBit)(void *user, uint8_t *bit);
```
