#ifndef MESH_INTERNAL_API_METADATA_H
#define MESH_INTERNAL_API_METADATA_H

/* The kind selects the payload representation and the meaning of layout slots. Describe actual
 * values exactly where possible. During planning, bound fields must cover every result
 * accepted under the signature. */

#include <mesh/mesh.h>
#include <mesh/core/core.h>

/* Haar coefficient and accumulated error widths vary independently. */
enum { MESH_HAAR_SIZE, MESH_HAAR_COEFFICIENT_BITS, MESH_HAAR_ERROR_BITS };

typedef enum {
    MESH_KIND_AFFINE, MESH_KIND_MOMENTS_MODEL, MESH_KIND_LINEAR_MODEL,
    MESH_KIND_NONLINEAR, MESH_KIND_PARITY_MODEL, MESH_KIND_DYNAMICS_MODEL,
    MESH_KIND_DYNAMICS_SUMMARY, MESH_KIND_CALCULUS_MODEL,
    MESH_KIND_I64, MESH_KIND_COUNT, MESH_KIND_INTERVAL, MESH_KIND_TUPLE,
    MESH_KIND_MOD_AFFINE,
    MESH_KIND_NUM_Z, MESH_KIND_NUM_Q, MESH_KIND_NUM_NAT, MESH_KIND_NUM_BOOL,
    MESH_KIND_NUM_GF2, MESH_KIND_NUM_MINPLUS, MESH_KIND_COUNT_SPARSE, MESH_KIND_U64_VECTOR,
    MESH_KIND_UNARY, MESH_KIND_AFFINE_GF2, MESH_KIND_CONSTRAINTS, MESH_KIND_CONTROL_XOR,
    MESH_KIND_PRODUCT_SET, MESH_KIND_RELATION,
    MESH_KIND_CP, MESH_KIND_CP_TROPICAL, MESH_KIND_GROUPED_PRODUCT,
    MESH_KIND_POLY_BOOL, MESH_KIND_WALSH,
    MESH_KIND_NUM_VECTOR,
    MESH_KIND_KRONECKER, MESH_KIND_TT, MESH_KIND_MPO,
    MESH_KIND_LOW_RANK, MESH_KIND_CSR, MESH_KIND_BANDED, MESH_KIND_BOX, MESH_KIND_AFFINE_BOUNDS,
    MESH_KIND_RECURRENCE, MESH_KIND_AUTOMATON, MESH_KIND_DAG, MESH_KIND_MARKOV,
    MESH_KIND_PGF, MESH_KIND_STATS,
    MESH_KIND_UNIVARIATE, MESH_KIND_CONTINUOUS_CP,
    MESH_KIND_RANK1_FAMILY, MESH_KIND_RANK1_RESPONSE, MESH_KIND_RANK1_OBSERVABLE,
    MESH_KIND_NILPOTENT_FAMILY, MESH_KIND_POLYNOMIAL_VECTOR,
    MESH_KIND_WEIGHTED_DAG,
    MESH_KIND_BDD, MESH_KIND_FACTOR_GRAPH, MESH_KIND_GRAPH_CSR,
    MESH_KIND_WOODBURY, MESH_KIND_INTERPOLANT, MESH_KIND_FIELD_MOD,
    MESH_KIND_DESIGN_LOW_RANK, MESH_KIND_RIDGE_MODEL,
    MESH_KIND_PIECEWISE, MESH_KIND_AFFINE3, MESH_KIND_AFFINE3_INSTANCES, MESH_KIND_FIELD_CP_TT,
    MESH_KIND_EXPRESSION, MESH_KIND_GRID_STENCIL, MESH_KIND_SEPARABLE_FIELD, MESH_KIND_FILTER_KERNEL,
    MESH_KIND_INFERENCE_INPUT, MESH_KIND_DECOMPOSITION, MESH_KIND_MESSAGES,
    MESH_KIND_CIRCUIT, MESH_KIND_FRONTIER, MESH_KIND_ZDD, MESH_KIND_SAMPLER, MESH_KIND_ADD,
    MESH_KIND_HISTOGRAM, MESH_KIND_LUMPING, MESH_KIND_ACTION,
    MESH_KIND_POPULATION, MESH_KIND_MOMENTS, MESH_KIND_TRANSFER,
    MESH_KIND_BLOCKS, MESH_KIND_PATTERN, MESH_KIND_LDLT, MESH_KIND_BAREISS, MESH_KIND_SCHUR,
    MESH_KIND_QR_SCHEDULE, MESH_KIND_QR, MESH_KIND_INVERSE, MESH_KIND_LAPLACIAN,
    MESH_KIND_PRODUCT_TREE, MESH_KIND_JET, MESH_KIND_HAAR,
    MESH_KIND_SYLVESTER, MESH_KIND_ROUNDING, MESH_KIND_HMATRIX, MESH_KIND_REDUCED,
    MESH_KIND_SUPPORT,
    MESH_KIND_LIMIT,
} MeshKind;

static inline bool mesh_inference_kind(MeshKind kind)
{
    return kind == MESH_KIND_INFERENCE_INPUT || kind == MESH_KIND_DECOMPOSITION ||
           kind == MESH_KIND_MESSAGES;
}

static inline bool mesh_source_bound_kind(MeshKind kind)
{
    return mesh_inference_kind(kind) || kind == MESH_KIND_SCHUR;
}

/* Interpret layout slots only after checking the kind. For the formats sharing
 * slot zero in signature_spaces(), it counts stored axis groups. Usually each
 * group represents one axis. A grouped product can repeat it many times. */
enum { MESH_AXIS_COUNT = 0, MESH_AXIS_GROUP_COUNT = 0 };
enum { MESH_AFFINE_WORDS = 2 };
enum { MESH_PRODUCT_AXES = 0, MESH_PRODUCT_TERMS = 1, MESH_PRODUCT_CAPACITY = 2, MESH_PRODUCT_STRIDE = 3 };
enum { MESH_CONTROL_AXES = 0, MESH_CONTROL_BITS = 1, MESH_CONTROL_WORDS = 2, MESH_CONTROL_CONTEXTS = 3 };
enum { MESH_RELATION_ROWS = 0, MESH_RELATION_COLUMNS = 1 };
enum { MESH_SET_AXES = 0, MESH_SET_CAPACITY = 1, MESH_SET_ARITY_SUM = 2, MESH_SET_ARITY_OVERFLOW = 3 };
enum {
    MESH_CONTINUOUS_AXES = 0,
    MESH_CONTINUOUS_RANK = 1,
    MESH_CONTINUOUS_TERMS = 2, /* Maximum terms in any one univariate factor. */
    MESH_CONTINUOUS_FACTORS = 3
};
enum { MESH_EXPR_NODES = 0, MESH_EXPR_INPUTS = 1, MESH_EXPR_VALUE_WIDTH = 2, MESH_EXPR_DERIVATIVE_WIDTH = 3 };
/* For a box, the row count is its dimension. Affine maps also use the column count. */
enum { MESH_BOUNDS_ROWS = 0, MESH_BOUNDS_COLUMNS = 1, MESH_BOUNDS_EMPTY = 2, MESH_BOUNDS_CELLS = 3 };
enum { MESH_GRID_AXES = 0, MESH_GRID_LENGTH_SUM = 1, MESH_GRID_MAX_TAPS = 2, MESH_GRID_DENSE_CELLS = 3 };
enum { MESH_POLYNOMIAL_TERMS = 0 };
/* Woodbury and low-rank design payloads store the number of MeshNum cells here. */
enum { MESH_NUMERIC_CELLS = 3 };

/* Coordinate vectors store their length in the same slot across domains. */
enum { MESH_VECTOR_LENGTH = 0 };

typedef struct {
    MeshKind kind;
    bool unit_mass; /* Certified exact nonnegative weights of total mass one. */
    bool normalized_enclosure; /* Contains a family of verified normalizations, not an independent coefficient box of unit mass. */
    bool integer_entries; /* Exact entries with unit denominators. */
    union {
        size_t layout[4];
        /* The plan retains the owner of the variable-length partition. */
        struct {
            size_t boundary, blocks, dimension;
            const size_t *sizes;
        } schur;
        /* Borrowed from an immutable inference input retained by the value or plan. */
        const struct MeshInferenceModel *inference;
    };
    MeshValueInfo info;
    MeshAxisGroup axis;
    uint64_t axis_count_high;
    uint64_t exponent_upper;
    size_t group_count;
    size_t retained_bytes;
    /* Sum of rational entry widths for factor graphs, the lifted width of a
     * CP with a certified single non-unit coefficient per term, or the
     * common-denominator width bound for rational symbolic coefficients.
     * Expression DAGs use this for the S86 directional adjoint width multiplier. */
    size_t factor_table_bits_upper;
} MeshMetadata;

#define MESH_UNIT_MASS_EXPECTATION "distribution.expectation_unit_mass"

static inline bool mesh_api_certified_unit_mass(const MeshMetadata *meta)
{
    return (meta->info.domain == MESH_DOMAIN_Q && meta->unit_mass) ||
           (meta->info.domain == MESH_DOMAIN_INTERVAL && meta->normalized_enclosure);
}

MeshMetadata mesh_api_metadata(MeshKind kind, size_t payload_bytes, uint64_t logical_axes,
                               size_t group_count);
bool mesh_api_same_metadata(const MeshMetadata *a, const MeshMetadata *b);
MeshApiStatus mesh_api_check_metadata(const MeshContext *ctx, const MeshMetadata *meta);

#endif
