# signal.convolve

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S41.convolve.v1

[S41](../../specialists/S41.md) · registry default exact · available

For nonempty signals use direct products when the lengths multiply to at most 64. Otherwise pad for two forward transforms and one inverse transform.

**Inputs in order**  `signal.modular@1`, `signal.modular@1`

**Nominal output**  `signal.modular@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| MODULAR, MODULAR | `signal.modular@1` | MODULAR | exact | Both |
