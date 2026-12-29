# constraints.witness

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S11.constraints.witness.v1

[S11](../../specialists/S11.md) · registry default exact · available

one solution by back substitution

**Inputs in order**  `bool.constraints@1`

**Nominal output**  `vector.u64@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| GF2 | `vector.u64@1` | NAT | exact | Both |

## S32.robdd.witness.v1

[S32](../../specialists/S32.md) · registry default exact · available

deterministic satisfying path

**Inputs in order**  `bool.robdd@1`

**Nominal output**  `vector.u64@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| BOOL | `vector.u64@1` | NAT | exact | Both |

## S33.factor_graph.witness.v1

[S33](../../specialists/S33.md) · registry default exact · available

min-plus argmin traceback or Boolean witness

**Inputs in order**  `factor.graph@1`

**Nominal output**  `vector.u64@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| BOOL | `vector.u64@1` | NAT | exact | Both |
| MINPLUS | `vector.u64@1` | NAT | exact | Both |
