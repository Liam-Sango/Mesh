# circuit.sample

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S59.circuit.sample.v1

[S59](../../specialists/S59.md) · registry default exact · available

Use supplied bits for one exact draw. Return consumption, an expected bit bound and coordinates.

**Inputs in order**  `circuit.sampler@1`

**Nominal output**  `vector.u64@1`

**Attributes**  Required `bits` (U64_LIST). Supply one word per bit, each 0 or 1. Candidates use most significant bit first. On MESH_BUFFER_SMALL replay the entire prefix and append fair independent bits. Discarding incomplete draws can bias the distribution. The result starts with consumed bits and an upper bound on expected consumption, followed by one value per axis.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q | `vector.u64@1` | NAT | exact | Both |
