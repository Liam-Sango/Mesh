# mesh/formats/expression.h

[Types and constants](index.md) · [Public API](../api/index.md)

## MeshExpressionOp

Select the operands and arithmetic used by one expression node.

```c
typedef enum {
    MESH_EXPR_INPUT,
    MESH_EXPR_CONSTANT,
    MESH_EXPR_ADD,
    MESH_EXPR_SUBTRACT,
    MESH_EXPR_MULTIPLY,
    MESH_EXPR_DIVIDE,
    MESH_EXPR_POWER
} MeshExpressionOp;
```

## MeshExpressionNode

Inputs use slot. Constants use constant. Binary operations reference
earlier nodes by left/right. Power uses left and the signed exponent.
The convention for exponent zero is the constant function 1.

```c
typedef struct {
    MeshExpressionOp op;
    size_t slot, left, right;
    int64_t exponent;
    MeshNumberInput constant;
} MeshExpressionNode;
```

## MeshExpressionInput

expression.dag@1. Scalar Q or interval expressions. Input labels are
distinct and ordered; NULL denotes 0 through input_count-1.
expression.evaluate and calculus.gradient take the DAG and a labelled
numeric point. calculus.directional_derivative also takes a labelled
tangent vector and returns (value, tangent). calculus.vjp takes a scalar
output cotangent as its third operand and returns the input adjoints.

```c
typedef struct {
    MeshDomain domain;
    size_t input_count, node_count, root;
    const uint64_t *input_ids;
    const MeshExpressionNode *nodes;
} MeshExpressionInput;
```
