# circuit.witness

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S56.circuit.witness.v1

[S56](../../specialists/S56.md) · registry default exact · available

Return a positive-mass assignment in axis order. Reject zero total mass.

**Inputs in order**  `circuit@1`

**Nominal output**  `vector.u64@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q | `vector.u64@1` | NAT | exact | Both |
