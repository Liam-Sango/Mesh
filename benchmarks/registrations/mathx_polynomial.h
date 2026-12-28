#ifndef MESH_REGISTRATION_MATHX_POLYNOMIAL_H
#define MESH_REGISTRATION_MATHX_POLYNOMIAL_H

#include "mathx.h"

static inline MathxRat mathx_direct_polynomial(const MathxRat *coefficients, size_t n, MathxRat x)
{
    MathxRat sum = mathx_int(0), power = mathx_int(1);
    for (size_t i = 0; i < n; ++i) {
        sum = mathx_add(sum, mathx_mul(coefficients[i], power));
        if (i + 1 < n)
            power = mathx_mul(power, x);
    }
    return sum;
}

/* Lagrange basis polynomials, formed one at a time in caller-owned scratch. */
static inline void mathx_lagrange(const MathxRat *nodes, const MathxRat *values, size_t n,
                                  MathxRat *basis, MathxRat *coefficients)
{
    for (size_t i = 0; i < n; ++i)
        coefficients[i] = mathx_int(0);
    for (size_t row = 0; row < n; ++row) {
        MathxRat divisor = mathx_int(1);
        basis[0] = mathx_int(1);
        size_t length = 1;
        for (size_t j = 0; j < n; ++j) {
            if (j == row)
                continue;
            divisor = mathx_mul(divisor, mathx_add(nodes[row], mathx_neg(nodes[j])));
            basis[length] = basis[length - 1];
            for (size_t k = length - 1; k > 0; --k)
                basis[k] = mathx_add(basis[k - 1], mathx_mul(mathx_neg(nodes[j]), basis[k]));
            basis[0] = mathx_mul(mathx_neg(nodes[j]), basis[0]);
            ++length;
        }
        const MathxRat weight = mathx_div(values[row], divisor);
        for (size_t k = 0; k < n; ++k)
            coefficients[k] = mathx_add(coefficients[k], mathx_mul(weight, basis[k]));
    }
}

static inline int64_t mathx_factorial(size_t n)
{
    int64_t factorial = 1;
    for (size_t i = 2; i <= n; ++i)
        factorial *= (int64_t)i;
    return factorial;
}

static inline int64_t mathx_choose(size_t n, size_t k)
{
    return k <= n ? mathx_factorial(n) / mathx_factorial(k) / mathx_factorial(n - k) : 0;
}

#endif
