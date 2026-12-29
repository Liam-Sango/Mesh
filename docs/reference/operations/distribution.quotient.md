# distribution.quotient

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S62.lumping.quotient.v1

[S62](../../specialists/S62.md) · registry default exact · available

Verify strong lumpability and construct a Markov chain on the supplied blocks.

**Inputs in order**  `markov.partition@1`

**Nominal output**  `distribution.markov@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q | `distribution.markov@1` | Q | exact | Both |
