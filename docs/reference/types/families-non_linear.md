# mesh/families/non_linear.h

[Types and constants](index.md) · [Public API](../api/index.md)

## MeshNonlinearMap

A map on bit strings of width >= 4: x -> x XOR mask[L(x)].
L(x) has four bits: bit j is the XOR of all input bits at positions
congruent to j modulo 4. Each mask fits in four bits and acts on the
first four input bits. Thus L(x XOR mask) = L(x) XOR mask.

```c
typedef struct { uint8_t mask[16]; } MeshNonlinearMap;
```

## MeshNonlinearAgreement

Comparison at input_bits width. Read counterexample only when has_counterexample
is true. The witness uses the low four bits.

```c
typedef struct {
    uint64_t input_bits;
    /* Exact agreement count is matching_controls * 2^free_bits. */
    uint8_t matching_controls;
    uint64_t free_bits;
    bool has_counterexample;
    uint8_t counterexample;
} MeshNonlinearAgreement;
```
