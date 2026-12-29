# map.compose

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S01.affine.compose.v1

[S01](../../specialists/S01.md) · registry default exact · available

outer(c,d), inner(a,b) -> (c\*a,c\*b+d), checked i64

**Inputs in order**  `legacy.integer_affine@1`, `legacy.integer_affine@1`

**Nominal output**  `legacy.integer_affine@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| MODULAR, MODULAR | `legacy.integer_affine@1` | MODULAR | exact | Both |

## S01.modular.compose.v1

[S01](../../specialists/S01.md) · registry default exact · available

Compose outer after inner at their shared, stored modular width with checked i64 coefficients.

**Inputs in order**  `map.modular_affine@1`, `map.modular_affine@1`

**Nominal output**  `map.modular_affine@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| MODULAR, MODULAR | `map.modular_affine@1` | MODULAR | exact | Both |

## S04.xor.compose.v1

[S04](../../specialists/S04.md) · registry default exact · available

shared parity layout -> H(s) xor G(s xor H(s))

**Inputs in order**  `legacy.nonlinear_map@1`, `legacy.nonlinear_map@1`

**Nominal output**  `legacy.nonlinear_map@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| GF2, GF2 | `legacy.nonlinear_map@1` | GF2 | exact | Both |

## S09.unary.compose.v1

[S09](../../specialists/S09.md) · registry default exact · available

coordinatewise truth-table composition

**Inputs in order**  `bool.unary_product@1`, `bool.unary_product@1`

**Nominal output**  `bool.unary_product@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| GF2, GF2 | `bool.unary_product@1` | GF2 | exact | Both |

## S10.affine.compose.v1

[S10](../../specialists/S10.md) · registry default exact · available

outer and inner -> matrix product and shifted bias

**Inputs in order**  `bool.affine@1`, `bool.affine@1`

**Nominal output**  `bool.affine@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| GF2, GF2 | `bool.affine@1` | GF2 | exact | Both |

## S12.control.compose.v1

[S12](../../specialists/S12.md) · registry default exact · available

shared L -> J(s)=H(s) xor G(s xor LH(s))

**Inputs in order**  `bool.control_xor@1`, `bool.control_xor@1`

**Nominal output**  `bool.control_xor@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| GF2, GF2 | `bool.control_xor@1` | GF2 | exact | Both |

## S44.affine3.compose.v1

[S44](../../specialists/S44.md) · registry default exact · available

affine transform composition

**Inputs in order**  `geometry.affine3@1`, `geometry.affine3@1`

**Nominal output**  `geometry.affine3@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL, INTERVAL | `geometry.affine3@1` | INTERVAL | enclosed | Both |
| Q, Q | `geometry.affine3@1` | Q | exact | Both |
