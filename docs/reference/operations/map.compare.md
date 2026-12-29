# map.compare

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S01.affine.compare.v1

[S01](../../specialists/S01.md) · registry default exact · available

two maps; bits=n -> exact agreement/disagreement as symbolic counts and witness when different

**Inputs in order**  `legacy.integer_affine@1`, `legacy.integer_affine@1`

**Nominal output**  `tuple@1`

**Attributes**  Required `bits` (U64). Width of the modular arithmetic, including zero.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| MODULAR, MODULAR | `tuple@1` | Z | exact | Both |

## S01.modular.compare.v1

[S01](../../specialists/S01.md) · registry default exact · available

Compare maps at their shared, stored modular width and return symbolic counts and a witness when different.

**Inputs in order**  `map.modular_affine@1`, `map.modular_affine@1`

**Nominal output**  `tuple@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| MODULAR, MODULAR | `tuple@1` | Z | exact | Both |

## S04.xor.compare.v1

[S04](../../specialists/S04.md) · registry default exact · available

bits=n -> agreement contexts \* 2^(n-4), disagreement, witness

**Inputs in order**  `legacy.nonlinear_map@1`, `legacy.nonlinear_map@1`

**Nominal output**  `tuple@1`

**Attributes**  Required `bits` (U64). Explicit comparison width. Use at least four bits.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| GF2, GF2 | `tuple@1` | Z | exact | Both |

## S12.control.compare.v1

[S12](../../specialists/S12.md) · registry default exact · available

shared L -> equal rows\*2^(n-k), witness via constraints

**Inputs in order**  `bool.control_xor@1`, `bool.control_xor@1`

**Nominal output**  `tuple@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| GF2, GF2 | `tuple@1` | Z | exact | Both |
