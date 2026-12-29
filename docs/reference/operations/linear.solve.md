# linear.solve

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S64.blocks.solve.v1

[S64](../../specialists/S64.md) · registry default exact · available

Solve through all verified blocks with a canonical rational right-hand side.

**Inputs in order**  `linear.blocks@1`, `vector.number@1`

**Nominal output**  `vector.number@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q, Q | `vector.number@1` | Q | exact | Both |

## S67.ldlt.solve.v1

[S67](../../specialists/S67.md) · registry default exact · available

Solve from the prepared LDLᵀ factor and return a rational vector in original order.

**Inputs in order**  `linear.ldlt@1`, `vector.number@1`

**Nominal output**  `vector.number@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q, Q | `vector.number@1` | Q | exact | Both |

## S71.bareiss.solve.v1

[S71](../../specialists/S71.md) · registry default exact · available

Solve a nonsingular rational system using the stored pivoted fraction-free factors.

**Inputs in order**  `linear.bareiss@1`, `vector.number@1`

**Nominal output**  `vector.number@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q, Q | `vector.number@1` | Q | exact | Both |
