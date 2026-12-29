# sequence.advance

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S30.recurrence.advance.v1

[S30](../../specialists/S30.md) · registry default exact · available

Return the next state starting at index n as a numeric vector, or a U64 vector for modular input.

**Inputs in order**  `sequence.linear_recurrence@1`

**Nominal output**  `vector.number@1`

**Attributes**  Required `n` (U64). Use the zero-based term index, transition count, or number of terms in the prefix. The prefix excludes the term at `n`. Growing coefficient bounds require `n < SIZE_MAX`. GF(2), interval and modular routes accept the full U64 index range subject to work and storage limits.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| GF2 | `vector.number@1` | GF2 | exact | Both |
| MODULAR | `vector.u64@1` | NAT | exact | Both |
| Z | `vector.number@1` | Z | exact | Benchmark |
