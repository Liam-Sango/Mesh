# circuit.prepare

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S59.circuit.prepare.v1

[S59](../../specialists/S59.md) · registry default exact · available

Prepare conditional rational probabilities for repeated draws from a positive-mass circuit.

**Inputs in order**  `circuit@1`

**Nominal output**  `circuit.sampler@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q | `circuit.sampler@1` | Q | exact | Both |
