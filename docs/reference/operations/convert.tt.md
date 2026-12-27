# convert.tt

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## B05.cp_to_tt.v1

[S18](../../specialists/S18.md) · registry default exact · available

Encode a Boolean, natural, Z, Q or interval CP sum with tensor-train bonds.

**Inputs in order**  `function.cp@1`

**Nominal output**  `function.tt@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee |
| --- | --- | --- | --- |
| BOOL | `function.tt@1` | BOOL | exact |
| INTERVAL | `function.tt@1` | INTERVAL | enclosed |
| NAT | `function.tt@1` | NAT | exact |
| Q | `function.tt@1` | Q | exact |
| Z | `function.tt@1` | Z | exact |
