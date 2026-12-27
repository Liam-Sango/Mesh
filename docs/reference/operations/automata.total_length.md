# automata.total_length

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S31.dfa.total_length.v1

[S31](../../specialists/S31.md) · registry default exact · available

Count accepted words of the specified length for a deterministic machine. For weighted input, power the sum of symbol matrices and contract the endpoints.

**Inputs in order**  `automata.weighted@1`

**Nominal output**  `scalar.by-domain`

**Attributes**  Required `length` (U64). Exact length of the words to aggregate. Zero uses the empty word.

| Operand domains in order | Observed format | Result domain | Guarantee |
| --- | --- | --- | --- |
| BOOL | `scalar.bool@1` | BOOL | exact |
| BOOL | `scalar.natural@1` | NAT | exact |
| MINPLUS | `scalar.minplus@1` | MINPLUS | exact |
| NAT | `scalar.natural@1` | NAT | exact |
| Q | `scalar.rational@1` | Q | exact |
