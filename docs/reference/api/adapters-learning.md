# mesh/adapters/learning.h

[API index](index.md) · [Status and ownership](../errors.md) · [Types](../types/index.md)

Adapters borrow inputs and policies for the call. For routed adapters, a null policy selects the library defaults. A successful result is owned and released with `mesh_value_release`, and failure leaves the output pointer unchanged. Invalid required arguments return `MESH_INVALID`. Import or execution status follows the underlying format, route, numerical policy, and budget.

[Host integration](../../guides/application-adapter.md) · [Calls and pins](../../guides/calling-operations.md)

## mesh_learning_low_rank

```c
MeshApiStatus mesh_learning_low_rank(MeshContext *, const MeshLowRankInput *, MeshValue **);
```

Import `MeshLowRankInput` as `linear.low_rank@1` with a supplied pair of factors.

## mesh_learning_apply

```c
MeshApiStatus mesh_learning_apply(MeshContext *, const MeshValue *operator_value, const MeshValue *vector,
                                  const MeshPolicy *, MeshValue **);
```

Apply the supplied operator to the vector through `mesh_vector_apply`, with the same shape and policy checks.

## mesh_learning_expression

```c
MeshApiStatus mesh_learning_expression(MeshContext *, const MeshExpressionInput *, MeshValue **);
```

Import `MeshExpressionInput` as `expression.dag@1` for a scalar Q or interval DAG.

## mesh_learning_evaluate

```c
MeshApiStatus mesh_learning_evaluate(MeshContext *, const MeshValue *expression, const MeshValue *point,
                                     const MeshPolicy *, MeshValue **);
```

Request `expression.evaluate` at a numeric point whose ordered labels match the expression’s input slots.

## mesh_learning_directional_derivative

```c
MeshApiStatus mesh_learning_directional_derivative(MeshContext *, const MeshValue *expression,
                                                   const MeshValue *point, const MeshValue *tangent,
                                                   const MeshPolicy *, MeshValue **);
```

Request `calculus.directional_derivative` from the expression, labelled point and tangent. The tuple holds the scalar value first and the directional derivative second.

## mesh_learning_gradient

```c
MeshApiStatus mesh_learning_gradient(MeshContext *, const MeshValue *expression, const MeshValue *point,
                                     const MeshPolicy *, MeshValue **);
```

Request `calculus.gradient` at the labelled point. The result is a numeric vector in the expression’s input slot order.

## mesh_learning_vjp

```c
MeshApiStatus mesh_learning_vjp(MeshContext *, const MeshValue *expression, const MeshValue *point,
                                const MeshValue *cotangent, const MeshPolicy *, MeshValue **);
```

Request `calculus.vjp` using expression, labelled point, and a compatible scalar cotangent. The numeric vector contains the input adjoints.

## mesh_learning_ridge

```c
MeshApiStatus mesh_learning_ridge(MeshContext *, const MeshRidgeDesignInput *, MeshValue **);
```

Import `MeshRidgeDesignInput` as `linear.design_low_rank@1` with a positive regularization coefficient.

## mesh_learning_solve

```c
MeshApiStatus mesh_learning_solve(MeshContext *, const MeshValue *, const MeshPolicy *, MeshValue **);
```

Request `optimization.ridge_solve` for the design and return one weight per feature. Uncertified elimination pivots can return `MESH_GUARANTEE`.

## mesh_learning_loss

```c
MeshApiStatus mesh_learning_loss(MeshContext *, const MeshValue *, const MeshValue *, const MeshPolicy *, MeshValue **);
```

Request `optimization.loss` with design first and compatible weights second. The scalar is the squared residual plus the regularized weight penalty.
