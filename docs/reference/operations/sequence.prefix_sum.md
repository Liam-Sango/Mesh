# sequence.prefix_sum

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S30.recurrence.prefix_sum.v1

[S30](../../specialists/S30.md) · registry default exact · available

augmented recurrence returning sum of first n terms

**Inputs in order**  `sequence.linear_recurrence@1`

**Nominal output**  `scalar.bigint@1`

**Attributes**  Required `n` (U64). Use the zero-based term index, transition count, or number of terms in the prefix. The prefix excludes the term at `n`. Growing coefficient bounds require `n < SIZE_MAX`. GF(2), interval and modular routes accept the full U64 index range subject to work and storage limits.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| GF2 | `scalar.gf2@1` | GF2 | exact | Both |
| MODULAR | `scalar.natural@1` | NAT | exact | Both |
| Z | `scalar.bigint@1` | Z | exact | Benchmark |
