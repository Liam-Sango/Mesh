# monte.estimate

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S100.monte.estimate.v1

[S100](../../specialists/S100.md) · registry default exact · available

Set iid to one to attest fresh independent fair bits and a prespecified sample count. Compute exact rational statistics with a conditional Hoeffding guarantee.

**Inputs in order**  `vector.number@1`, `vector.number@1`

**Nominal output**  `vector.number@1`

**Attributes**  Required `iid` (U64). Set iid to one to attest fresh independent fair bits and a prespecified sample count. Compute exact rational statistics with a conditional Hoeffding guarantee.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q, Q | `vector.number@1` | Q | exact | Both |
