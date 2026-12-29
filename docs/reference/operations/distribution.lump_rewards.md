# distribution.lump_rewards

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S62.lumping.rewards.v1

[S62](../../specialists/S62.md) · registry default exact · available

Verify lumpability and block-constant rewards. Return one exact reward per block.

**Inputs in order**  `markov.partition@1`

**Nominal output**  `vector.number@1`

**Attributes**  Required `numerators` (U64_LIST), `denominators` (U64_LIST). Optional `negative` (U64_LIST). One signed fraction per state. Use positive denominators and optional 0 or 1 signs. Rewards must agree within blocks.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q | `vector.number@1` | Q | exact | Both |
