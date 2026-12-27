# Sparse polynomial and continuous CP kernels

## S25 · Sparse powers

The univariate descriptor stores strictly increasing exponents with nonzero
coefficients. Addition merges exponent lists, multiplication adds exponents
and merges equal output exponents, and differentiation replaces each positive
exponent `j` with `j−1` and scales its coefficient by `j`. Multiplication
admits at most `s × t` candidate products from the two inputs. The current
ordered insertion also charges a worst-case bound on moving those candidates.

Evaluation sums `c_j x^j` using exact powers of a rational point or outward
interval powers. The antiderivative difference for a term is
`c_j (b^(j+1)−a^(j+1))/(j+1)`. Each exponent increment is checked. Unit
rational powers at `x = 0, 1, −1` use the exponent's zero test or parity, so
evaluation at those points can keep the same work while exponents increase.
General exact evaluation admits coefficient growth based on the operand bit
widths and exponent. Interval arithmetic requires a finite enclosure.

## S26 · Continuous separated functions

A continuous CP represents `Σᵣ ∏ᵢ pᵣᵢ(xᵢ)`. Evaluation uses
one local evaluation per factor. Addition concatenates terms and
multiplication pairs terms and multiplies local polynomials. Partial
differentiation changes only the selected local factor in each term. Over a
finite axis-aligned box, the integral is the sum of products of local
univariate integrals by separability. For example, integrating `(1+x)(1+y²)` over the unit square
gives `(3/2)(4/3) = 2`.

For evaluation and integration, the
work bound uses the local polynomial width for each factor, the endpoint
width for checking the box, and the wider result bound for rank products and
sums. The accumulator may remain live while a factor is computed, so the
live-byte bound includes scratch for both. Transforms charge for rank,
retained polynomials, sparse fill and numeric width. Explicit optional
bounds constrain which points and sub-boxes the model accepts.
