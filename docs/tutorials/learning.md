# Solve a ridge model and check a gradient

```sh
make -j1 build/make/examples/workflows/ridge_fit build/make/examples/workflows/expression_loss
./build/make/examples/workflows/ridge_fit
./build/make/examples/workflows/expression_loss
```

The [ridge fit](../../examples/workflows/ridge_fit.c) uses a rank-one design, response `[1,2]` and unit regularization. The [loss calculation](../../examples/workflows/expression_loss.c) uses an expression graph. A separate example applies a [large low-rank matrix](linear-algebra.md).

## Verify the ridge loss

With both columns equal to `[1,2]ᵀ`, the objective is `5(w₁+w₂−1)² + w₁² + w₂²`. Symmetry gives `w₁=w₂=5/11`. Substitution gives the printed minimum `5/11`. The code solves for the weights, asks for loss and exports the exact scalar.

## Verify the gradient

At `x=2, y=3` the prediction `xy+x²` is 10. The squared error against 12 is 4. Differentiate the loss to get `2(xy+x²−12)(y+2x, x)`, which evaluates to `(−28,−8)`. In the loss calculation, node 4 is the prediction and node 7 is the squared
error. The program imports the same node array twice, changing the selected
root between imports. It checks the two primal values with
`mesh_learning_evaluate` and calls `mesh_learning_gradient` on the loss.
The exported gradient is in input-slot order. The example does not need
a separate tangent vector.

[Structured least squares](../specialists/S50.md) · [Forward differentiation](../specialists/S45.md) · [Reverse differentiation](../specialists/S46.md)
