# mesh/formats/inverse.h

[Types and constants](index.md) · [Public API](../api/index.md)

## MeshInverseInput

linear.inverse@1 stores a nonempty square rational system A and an
equally sized approximate left inverse M. linear.certify_inverse
takes this pair, a right-hand side b and a candidate x, with labels
0..n-1. The rational report contains x followed by ||b-Ax||_inf,
q = ||I-MA||_inf and ||M(b-Ax)||_inf / (1-q). Requires q < 1.

```c
typedef struct {
    MeshCsrInput a, m;
} MeshInverseInput;
```
