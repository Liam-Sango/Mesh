# convert.affine

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## B03.unary.affine.v1

[S09](../../specialists/S09.md) · registry default exact · available

Encode each coordinate truth table as a diagonal affine Boolean map.

**Inputs in order**  `bool.unary_product@1`

**Nominal output**  `bool.affine@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| GF2 | `bool.affine@1` | GF2 | exact | Both |
