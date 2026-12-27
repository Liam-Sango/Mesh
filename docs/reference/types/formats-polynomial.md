# mesh/formats/polynomial.h

[Types and constants](index.md) · [Public API](../api/index.md)

## MeshPolynomialTermInput

One monomial with a nonzero coefficient in the polynomial’s declared domain.

```c
typedef struct {
    uint64_t exponent;
    MeshNumberInput coefficient;
} MeshPolynomialTermInput;
```

## MeshUnivariateInput

polynomial.univariate@1. Terms have strictly increasing exponents
and nonzero coefficients. The empty array represents zero.

polynomial.evaluate takes the polynomial and a scalar point.
math.add and math.multiply take two polynomials of the same domain.
calculus.partial takes just the polynomial.
calculus.definite_integral takes polynomial, lower scalar, upper scalar.
Exact evaluation and integration accept rational scalar operands.
Interval operations accept interval operands under the enclosing policy.

```c
typedef struct {
    MeshDomain domain;
    size_t term_count;
    const MeshPolynomialTermInput *terms;
} MeshUnivariateInput;
```

## MeshContinuousCpInput

function.continuous_cp@1. Factors are term-major and each term has
one univariate factor per axis. A zero-axis term uses a constant factor.
Bounds are optional together and define the admitted closed box.

function.evaluate takes a labelled point (vector.number@1).
calculus.box_integral takes labelled lower and upper vectors.
calculus.partial selects the axis with a U64 'axis' attribute.

```c
typedef struct {
    MeshDomain domain;
    size_t axis_count, term_count;
    const uint64_t *axis_ids;
    const MeshUnivariateInput *factors;
    size_t factor_count;
    const MeshNumberInput *lower_bounds, *upper_bounds;
} MeshContinuousCpInput;
```
