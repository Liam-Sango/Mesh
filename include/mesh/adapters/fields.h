#ifndef MESH_ADAPTERS_FIELDS_H
#define MESH_ADAPTERS_FIELDS_H
#include <mesh/formats/grid.h>
#include <mesh/formats/bounds.h>
#include <mesh/formats/structured_fields.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Inputs and policies are borrowed for the call. Returned values belong to the
 * caller and must be released. On failure, output pointers are unchanged. */

/** Import `MeshGridKernelInput` as `signal.separable_kernel@1` with its local taps and boundary
 * mode. */
MESH_PUBLIC MeshApiStatus mesh_fields_kernel(MeshContext *, const MeshGridKernelInput *, MeshValue **);

/** Wrap the supplied same-context CP function as `field.separable_discrete@1`. The returned
 * field retains the function. */
MESH_PUBLIC MeshApiStatus mesh_fields_field(MeshContext *, const MeshSeparableFieldInput *, MeshValue **);

/** Request `signal.filter` with the kernel first and the compatible field or function second. */
MESH_PUBLIC MeshApiStatus mesh_fields_filter(MeshContext *, const MeshValue *, const MeshValue *, const MeshPolicy *, MeshValue **);

/** Request `function.sum` across the supplied field’s logical domain. */
MESH_PUBLIC MeshApiStatus mesh_fields_sum(MeshContext *, const MeshValue *, const MeshPolicy *, MeshValue **);

/** Request `field.project` with the axis IDs to sum over. The returned compact function
 * represents the retained axes. */
MESH_PUBLIC MeshApiStatus mesh_fields_project(MeshContext *, const MeshValue *, const uint64_t *, size_t, const MeshPolicy *, MeshValue **);

/** Request `field.materialize_tile` with starts and sizes in axis order. The explicit row-major
 * result is subject to the output cap. */
MESH_PUBLIC MeshApiStatus mesh_fields_tile(MeshContext *, const MeshValue *, const uint64_t *, const uint64_t *, size_t, const MeshPolicy *, MeshValue **);

/** Import a finite box with compatible endpoint arrays and the selected exact Q or interval
 * domain. */
MESH_PUBLIC MeshApiStatus mesh_fields_box(MeshContext *ctx, const MeshBoxInput *input, MeshValue **out);

/** Import a row-major three-dimensional affine transform with a three-entry bias. */
MESH_PUBLIC MeshApiStatus mesh_fields_affine3(MeshContext *ctx, const MeshAffine3Input *input, MeshValue **out);

/** Request the axis-aligned bounding box enclosing a three-dimensional box after the supplied
 * affine transform. Both values must use compatible arithmetic and three axes. */
MESH_PUBLIC MeshApiStatus mesh_fields_transform_box(MeshContext *ctx, const MeshValue *transform, const MeshValue *box,
                                        const MeshPolicy *policy, MeshValue **out);

/** Import a piecewise polynomial with increasing breakpoints and one polynomial per cell. */
MESH_PUBLIC MeshApiStatus mesh_fields_piecewise(MeshContext *ctx, const MeshPiecewisePolynomialInput *input,
                                    MeshValue **out);

/** Evaluate the piecewise field at a scalar coordinate in its declared domain. Queries must lie
 * in the field domain. */
MESH_PUBLIC MeshApiStatus mesh_fields_evaluate_piecewise(MeshContext *ctx, const MeshValue *field,
                                             const MeshValue *coordinate, const MeshPolicy *policy,
                                             MeshValue **out);
#ifdef __cplusplus
}
#endif
#endif
