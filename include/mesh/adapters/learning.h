#ifndef MESH_ADAPTERS_LEARNING_H
#define MESH_ADAPTERS_LEARNING_H
#include <mesh/formats/expression.h>
#include <mesh/formats/matrix.h>
#include <mesh/formats/structured_numeric.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Inputs and policies are borrowed for the call. Returned values belong to the
 * caller and must be released. On failure, output pointers are unchanged. */

/** Import `MeshLowRankInput` as `linear.low_rank@1` with a supplied pair of factors. */
MESH_PUBLIC MeshApiStatus mesh_learning_low_rank(MeshContext *, const MeshLowRankInput *, MeshValue **);

/** Apply the supplied operator to the vector through `mesh_vector_apply`, with the same shape
 * and policy checks. */
MESH_PUBLIC MeshApiStatus mesh_learning_apply(MeshContext *, const MeshValue *operator_value, const MeshValue *vector,
                                  const MeshPolicy *, MeshValue **);

/** Import `MeshExpressionInput` as `expression.dag@1` for a scalar Q or interval DAG. */
MESH_PUBLIC MeshApiStatus mesh_learning_expression(MeshContext *, const MeshExpressionInput *, MeshValue **);

/** Request `expression.evaluate` at a numeric point whose ordered labels match the expression’s
 * input slots. */
MESH_PUBLIC MeshApiStatus mesh_learning_evaluate(MeshContext *, const MeshValue *expression, const MeshValue *point,
                                     const MeshPolicy *, MeshValue **);

/** Request `calculus.directional_derivative` from the expression, labelled point and tangent.
 * The tuple holds the scalar value first and the directional derivative second. */
MESH_PUBLIC MeshApiStatus mesh_learning_directional_derivative(MeshContext *, const MeshValue *expression,
                                                   const MeshValue *point, const MeshValue *tangent,
                                                   const MeshPolicy *, MeshValue **);

/** Request `calculus.gradient` at the labelled point. The result is a numeric vector in the
 * expression’s input slot order. */
MESH_PUBLIC MeshApiStatus mesh_learning_gradient(MeshContext *, const MeshValue *expression, const MeshValue *point,
                                     const MeshPolicy *, MeshValue **);

/** Request `calculus.vjp` using expression, labelled point, and a compatible scalar cotangent.
 * The numeric vector contains the input adjoints. */
MESH_PUBLIC MeshApiStatus mesh_learning_vjp(MeshContext *, const MeshValue *expression, const MeshValue *point,
                                const MeshValue *cotangent, const MeshPolicy *, MeshValue **);

/** Import `MeshRidgeDesignInput` as `linear.design_low_rank@1` with a positive regularization
 * coefficient. */
MESH_PUBLIC MeshApiStatus mesh_learning_ridge(MeshContext *, const MeshRidgeDesignInput *, MeshValue **);

/** Request `optimization.ridge_solve` for the design and return one weight per feature.
 * Uncertified elimination pivots can return `MESH_GUARANTEE`. */
MESH_PUBLIC MeshApiStatus mesh_learning_solve(MeshContext *, const MeshValue *, const MeshPolicy *, MeshValue **);

/** Request `optimization.loss` with design first and compatible weights second. The scalar is
 * the squared residual plus the regularized weight penalty. */
MESH_PUBLIC MeshApiStatus mesh_learning_loss(MeshContext *, const MeshValue *, const MeshValue *, const MeshPolicy *, MeshValue **);
#ifdef __cplusplus
}
#endif
#endif
