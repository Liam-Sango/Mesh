# parse.minimum

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S92.parse.minimum.v1

[S92](../../specialists/S92.md) · registry default exact · available

Minimize the sum of production costs over derivations.

**Inputs in order**  `vector.number@1`, `vector.number@1`

**Nominal output**  `scalar.rational@1`

**Attributes**  Required `nonterminals` (U64). Minimize the sum of production costs over derivations.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q, Q | `scalar.rational@1` | Q | exact | Both |
