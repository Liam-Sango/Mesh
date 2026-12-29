# function.evaluate_counts

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S16.grouped.evaluate_counts.v1

[S16](../../specialists/S16.md) · registry default exact · available

query multiplicities for each local value -> product of powers

**Inputs in order**  `function.grouped_product@1`

**Nominal output**  `scalar.bigint@1`

**Attributes**  Required `counts` (U64_LIST). One multiplicity per stored factor entry. Use group order, with one multiplicity per local coordinate, summing to the group repeat count.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| BOOL | `scalar.bool@1` | BOOL | exact | Both |
| INTERVAL | `scalar.interval@1` | INTERVAL | enclosed | Both |
| NAT | `scalar.natural@1` | NAT | exact | Both |
| Q | `scalar.rational@1` | Q | exact | Both |
| Z | `scalar.bigint@1` | Z | exact | Both |
