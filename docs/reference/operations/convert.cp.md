# convert.cp

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## B09.boolean.cp.v1

[S23](../../specialists/S23.md) · registry default exact · available

Encode each sparse Boolean monomial as a separated term.

**Inputs in order**  `polynomial.boolean_sparse@1`

**Nominal output**  `function.cp@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q | `function.cp@1` | Q | exact | Both |
| Z | `function.cp@1` | Z | exact | Both |

## B10.separable.cp.v1

[S48](../../specialists/S48.md) · registry default exact · available

Retain the separated CP function represented by the field.

**Inputs in order**  `field.separable_discrete@1`

**Nominal output**  `function.cp@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL | `function.cp@1` | INTERVAL | enclosed | Both |
| Q | `function.cp@1` | Q | exact | Both |
