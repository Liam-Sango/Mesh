# population.moments

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S65.population.moments.v1

[S65](../../specialists/S65.md) · registry default exact · available

Construct all raw moments through the requested degree under sampling without replacement.

**Inputs in order**  `population@1`

**Nominal output**  `moments.raw@1`

**Attributes**  Required `order` (U64). Retain every raw mixed moment through this degree, at most the population size.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| NAT | `moments.raw@1` | Q | exact | Both |
