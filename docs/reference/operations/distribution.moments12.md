# distribution.moments12

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S02.moments.v1

[S02](../../specialists/S02.md) · registry default enclosed · available

groups -> (mean,variance) enclosure; mean=bias+sum m\*w\*p, variance=sum m\*w^2\*p\*(1-p)

**Inputs in order**  `legacy.fp_groups@1`

**Nominal output**  `tuple@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q | `tuple@1` | INTERVAL | enclosed | Both |

## S38.pgf.moments12.v1

[S38](../../specialists/S38.md) · registry default exact · available

Return mean and variance in that order. The tuple has domain Z. Its two scalar children are rational for Q input and enclosed for interval input.

**Inputs in order**  `distribution.bernoulli_pgf@1`

**Nominal output**  `tuple@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL | `tuple@1` | Z | enclosed | Both |
| Q | `tuple@1` | Z | exact | Both |

## S39.stats.moments12.v1

[S39](../../specialists/S39.md) · registry default exact · available

Return the mean vector and row-major population covariance vector. The Z tuple holds Q vectors for integer or Q input and interval vectors for interval input.

**Inputs in order**  `stats.weighted_summary@1`

**Nominal output**  `tuple@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL | `tuple@1` | Z | enclosed | Both |
| Q | `tuple@1` | Z | exact | Both |
| Z | `tuple@1` | Z | exact | Both |
