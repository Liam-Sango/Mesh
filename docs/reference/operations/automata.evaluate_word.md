# automata.evaluate_word

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S31.dfa.evaluate_word.v1

[S31](../../specialists/S31.md) · registry default exact · available

Follow the word from the start state for a deterministic machine. Weighted machines contract the ordered transition product with the start and end weights.

**Inputs in order**  `automata.weighted@1`

**Nominal output**  `scalar.by-domain`

**Attributes**  Required `word` (U64_LIST). A word in input order, with each symbol below the alphabet size. An empty word is valid.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| BOOL | `scalar.bool@1` | BOOL | exact | Both |
| BOOL | `scalar.natural@1` | NAT | exact | Both |
| MINPLUS | `scalar.minplus@1` | MINPLUS | exact | Both |
| NAT | `scalar.natural@1` | NAT | exact | Both |
| Q | `scalar.rational@1` | Q | exact | Both |
