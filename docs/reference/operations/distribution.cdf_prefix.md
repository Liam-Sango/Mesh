# distribution.cdf_prefix

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S38.pgf.cdf_prefix.v1

[S38](../../specialists/S38.md) · registry default exact · available

Return cumulative probability through k. Certain successes shift the cutoff. Outside the possible count range the CDF can return zero or one without polynomial scratch.

**Inputs in order**  `distribution.bernoulli_pgf@1`

**Nominal output**  `scalar.rational@1`

**Attributes**  Required `k` (U64). Inclusive count cutoff. `k + 1` must fit size_t. Prefix PMF returns entries 0 through `k`. CDF returns cumulative mass through `k`.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL | `scalar.interval@1` | INTERVAL | enclosed | Both |
| Q | `scalar.rational@1` | Q | exact | Both |
