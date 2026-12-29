# function.condition

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S15.cp.condition.v1

[S15](../../specialists/S15.md) · registry default exact · available

fix axes, fold scalar factors

**Inputs in order**  `function.cp@1`

**Nominal output**  `function.cp@1`

**Attributes**  Required `axes` (U64_LIST), `indices` (U64_LIST). Use equally long lists. Each axis ID must be present and distinct, and each coordinate is zero-based and below its arity. Both lists can be empty.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| BOOL | `function.cp@1` | BOOL | exact | Both |
| INTERVAL | `function.cp@1` | INTERVAL | enclosed | Both |
| Z | `function.cp@1` | Z | exact | Both |

## S18.tt.condition.v1

[S18](../../specialists/S18.md) · registry default exact · available

contract fixed cores into neighbors

**Inputs in order**  `function.tt@1`

**Nominal output**  `function.tt@1`

**Attributes**  Required `axes` (U64_LIST), `indices` (U64_LIST). Use equally long lists. Each axis ID must be present and distinct, and each coordinate is zero-based and below its arity. Both lists can be empty.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| BOOL | `function.tt@1` | BOOL | exact | Both |
| INTERVAL | `function.tt@1` | INTERVAL | enclosed | Both |
| NAT | `function.tt@1` | NAT | exact | Both |
| Q | `function.tt@1` | Q | exact | Both |
| Z | `function.tt@1` | Z | exact | Both |

## S32.robdd.condition.v1

[S32](../../specialists/S32.md) · registry default exact · available

restrict variable

**Inputs in order**  `bool.robdd@1`

**Nominal output**  `bool.robdd@1`

**Attributes**  Required `axis` (U64), `value` (BOOL). Select an existing Boolean axis ID and the value to which it is fixed.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| BOOL | `bool.robdd@1` | BOOL | exact | Both |

## S34.tropical.condition.v1

[S34](../../specialists/S34.md) · registry default exact · available

restrict allowed axes

**Inputs in order**  `function.cp_tropical@1`

**Nominal output**  `function.cp_tropical@1`

**Attributes**  Required `axes` (U64_LIST), `indices` (U64_LIST). Use equally long lists. Each axis ID must be present and distinct, and each coordinate is zero-based and below its arity. Both lists can be empty.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| MINPLUS | `function.cp_tropical@1` | MINPLUS | exact | Both |
