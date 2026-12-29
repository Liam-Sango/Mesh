# function.extrema

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S27.extrema.v1

[S27](../../specialists/S27.md) · registry default exact · available

Return a scalar for min or max, a pair for both, or a value and sign configuration for a witness. Energy supports a maximum with a positive semidefinite form.

**Inputs in order**  `function.rank1_observable@1`

**Nominal output**  `scalar.rational@1`

**Attributes**  Required `mode` (STRING). Linear observations support `min`, `max`, `both`, `min_with_witness`, and `max_with_witness`. A quadratic energy supports `max` and `max_with_witness` and requires a positive semidefinite form.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL | `tuple@1` | INTERVAL | enclosed | Both |
| Q | `tuple@1` | Q | exact | Both |
| INTERVAL | `scalar.interval@1` | INTERVAL | enclosed | Benchmark |

## S34.tropical.extrema.v1

[S34](../../specialists/S34.md) · registry default exact · available

Return the min-plus minimum alone or a tuple of minimum, winning term and minimizing coordinates for a finite witness.

**Inputs in order**  `function.cp_tropical@1`

**Nominal output**  `tuple@1`

**Attributes**  Required `mode` (STRING). Use `min` or `min_with_witness`.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| MINPLUS | `scalar.minplus@1` | MINPLUS | exact | Test |
| MINPLUS | `tuple@1` | Z | exact | Both |
