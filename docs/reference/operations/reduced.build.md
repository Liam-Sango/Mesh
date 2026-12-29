# reduced.build

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S85.reduced.build.v1

[S85](../../specialists/S85.md) · registry default exact · available

Validate the bases and prepare the reduced dynamics and defect.

**Inputs in order**  `linear.csr@1`, `linear.csr@1`, `linear.csr@1`

**Nominal output**  `linear.reduced@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q, Q, Q | `linear.reduced@1` | Q | exact | Both |
