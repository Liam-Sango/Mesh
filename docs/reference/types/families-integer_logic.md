# mesh/families/integer_logic.h

[Types and constants](index.md) · [Public API](../api/index.md)

## MeshIntegerAffine

Signed affine map x ↦ scale * x + offset. Composition checks both coefficients.

```c
typedef struct {
    int64_t scale;
    int64_t offset;
} MeshIntegerAffine;
```

## MeshIntegerAgreement

The agreement count is zero or 2^agreement_exponent. Subtract it from
2^input_bits for the disagreement count. A counterexample is 0 or 1.

```c
typedef struct {
    uint64_t input_bits;
    uint64_t agreement_exponent;
    uint8_t counterexample;
    bool has_agreement;
    bool has_counterexample;
} MeshIntegerAgreement;
```
