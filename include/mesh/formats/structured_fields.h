#ifndef MESH_FORMATS_STRUCTURED_FIELDS_H
#define MESH_FORMATS_STRUCTURED_FIELDS_H
#include <mesh/formats/polynomial.h>

/* geometry.affine3@1: matrix is row-major and bias has three entries.
 * Column-vector convention: y = matrix*x + bias. Inputs and outputs use
 * axis labels 0, 1, 2, with units checked by the caller's adapter. */
typedef struct {
    MeshDomain domain;
    MeshNumberInput matrix[9];
    MeshNumberInput bias[3];
} MeshAffine3Input;
/* field.piecewise_polynomial@1: cell i uses cells[i] on
 * [breakpoints[i],breakpoints[i+1]); the final endpoint is included.
 * Breakpoints are strictly increasing; interval breakpoints must be singleton.
 * Polynomial coordinates use the global axis, not an offset from the cell.
 * Evaluation and integration accept a scalar Q/interval with the same domain;
 * interval query points and integration bounds must be singleton.
 * calculus.partial has one input and no attributes. Successive requests
 * differentiate within each cell. Evaluating the derivative of order k at
 * an interior breakpoint requires certified agreement of the one-sided
 * values and all derivatives through order k. */
typedef struct {
    MeshDomain domain;
    size_t cell_count;
    const MeshNumberInput *breakpoints; /* cell_count + 1 */
    const MeshUnivariateInput *cells;   /* cell_count */
} MeshPiecewisePolynomialInput;
/* One labelled scalar component. Values are retained, share a context and must
 * be function.cp@1 or function.tt@1. Units are validated in the adapter. */
typedef struct {
    uint64_t component_id;
    const MeshValue *values;
} MeshStructuredFieldInput;
/* Import a vector with field.cp_or_tt@1/vector-input. The resulting value has
 * format field.cp_or_tt@1. Component labels are unique and all functions must
 * use the same format, domain and axes. The base selector also accepts this
 * schema on ABIs where its size differs from MeshStructuredFieldInput. */
typedef struct {
    size_t component_count;
    const uint64_t *component_ids;
    const MeshValue *const *components;
} MeshStructuredVectorFieldInput;
/* convert.field takes CP/TT and a U64 component attribute; convert.function
 * takes this field and the same component label. Both preserve the function. */
/* geometry.affine3_instances@1: one transformed box per group, with a
 * positive repeat count. Repeats share the same transform and box. */
typedef struct {
    const MeshValue *transform;
    const MeshValue *box;
    uint64_t repeats;
} MeshAffine3InstanceGroup;
/** Group transformed boxes by shared transform and bounds. Each group has a positive multiplicity. */
typedef struct {
    size_t group_count;
    const MeshAffine3InstanceGroup *groups;
} MeshAffine3InstancesInput;
#endif
