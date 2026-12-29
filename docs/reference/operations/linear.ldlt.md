# linear.ldlt

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S67.ldlt.factor.v1

[S67](../../specialists/S67.md) · registry default exact · available

Prepare a reusable positive-pivot LDLᵀ factor using the supplied symbolic pattern.

**Inputs in order**  `linear.csr@1`, `linear.pattern@1`

**Nominal output**  `linear.ldlt@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q, Z | `linear.ldlt@1` | Q | exact | Both |
