# population.factorial

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S65.population.factorial.v1

[S65](../../specialists/S65.md) · registry default exact · available

Compute the expectation of the product of falling factorials at the requested orders.

**Inputs in order**  `population@1`

**Nominal output**  `scalar.rational@1`

**Attributes**  Required `orders` (U64_LIST). Supply one order per category. Total order must not exceed the population.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| NAT | `scalar.rational@1` | Q | exact | Both |
