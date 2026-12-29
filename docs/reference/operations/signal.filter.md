# signal.filter

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S48.filter.cp.v1

[S48](../../specialists/S48.md) · registry default exact · available

apply axis convolutions to factors, preserve term count

**Inputs in order**  `signal.separable_kernel@1`, `function.cp@1`

**Nominal output**  `field.separable_discrete@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL, INTERVAL | `field.separable_discrete@1` | INTERVAL | enclosed | Both |
| Q, Q | `field.separable_discrete@1` | Q | exact | Both |

## S48.filter.field.v1

[S48](../../specialists/S48.md) · registry default exact · available

apply axis convolutions to factors, preserve term count

**Inputs in order**  `signal.separable_kernel@1`, `field.separable_discrete@1`

**Nominal output**  `field.separable_discrete@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL, INTERVAL | `field.separable_discrete@1` | INTERVAL | enclosed | Both |
| Q, Q | `field.separable_discrete@1` | Q | exact | Both |
