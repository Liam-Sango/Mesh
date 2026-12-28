#ifndef MESH_INTERNAL_EXPRESSION_MODULE_H
#define MESH_INTERNAL_EXPRESSION_MODULE_H

/* Nodes refer to earlier operands. Evaluate primal values in dependency order before propagating
 * slopes. Multiple paths to the same input contribute additively. */

#include "core/visibility.h"
#include "api/native.h"
#include "core/vector.h"

#include <mesh/formats/expression.h>
#include <string.h>

typedef struct {
    MeshExpressionOp op;
    size_t first, second;
    int64_t exponent;
    bool used;
    MeshNum constant;
} ExprNode;

typedef struct {
    size_t root;
    bool unit_power;
    ExprNode *nodes;
    uint64_t *labels;
} Expression;

typedef struct {
    size_t value, first, second, forward, adjoint;
} Growth;

typedef enum { EVALUATE, FORWARD, GRADIENT, VJP } ExprMode;

/* Private interface between the module dispatcher and its kernels. */
MESH_PRIVATE MeshApiStatus mesh_expression_primal(MeshContext *, MeshDomain, const ExprNode *,
                                                  const MeshNum *, const MeshNum *, MeshNum *);
MESH_PRIVATE MeshApiStatus mesh_expression_labelled(const MeshValue *, const Expression *, const MeshNum **);
MESH_PRIVATE bool mesh_expression_is_binary(MeshExpressionOp op);
MESH_PRIVATE bool mesh_expression_has_child(MeshExpressionOp op);
MESH_PRIVATE MeshApiStatus mesh_expression_slopes(MeshContext *ctx, MeshDomain d, const ExprNode *node,
                                                  const MeshNum *values, size_t at, MeshNum *first,
                                                  MeshNum *second);
MESH_PRIVATE MeshApiStatus mesh_expression_accumulate(MeshContext *ctx, MeshDomain d, MeshNum *out,
                                                      const MeshNum *increment);
MESH_PRIVATE MeshApiStatus mesh_expression_accumulate_product(MeshContext *ctx, MeshDomain d, MeshNum *out,
                                                              const MeshNum *x, const MeshNum *y);
MESH_PRIVATE MeshApiStatus mesh_expression_propagate_forward(MeshContext *ctx, MeshDomain d,
                                                             const ExprNode *node, const MeshNum *values,
                                                             const MeshNum *direction, size_t i,
                                                             MeshNum *tangents);
MESH_PRIVATE MeshApiStatus mesh_expression_propagate_reverse(MeshContext *ctx, MeshDomain d,
                                                             const Expression *code, size_t n,
                                                             const MeshNum *values, const MeshNum *seed,
                                                             MeshNum *adjoints, MeshNum *gradient);
MESH_PRIVATE MeshApiStatus mesh_expression_make_dual(MeshContext *ctx, MeshDomain d, const MeshNum *value,
                                                     const MeshNum *tangent, MeshValue **out);

#endif
