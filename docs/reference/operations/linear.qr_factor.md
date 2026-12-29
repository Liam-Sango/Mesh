# linear.qr_factor

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S68.qr.factor.v1

[S68](../../specialists/S68.md) · registry default exact · available

Factor a rational CSR design with a verified sparse column assembly schedule.

**Inputs in order**  `linear.csr@1`, `linear.qr_schedule@1`

**Nominal output**  `linear.qr@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q, NAT | `linear.qr@1` | Q | exact | Both |
