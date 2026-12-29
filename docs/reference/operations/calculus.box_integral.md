# calculus.box_integral

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S23.boolean.box_integral.v1

[S23](../../specialists/S23.md) · registry default exact · available

continuous extension over rational box

**Inputs in order**  `polynomial.boolean_sparse@1`

**Nominal output**  `scalar.rational@1`

**Attributes**  Required `lower_numerators` (U64_LIST), `lower_denominators` (U64_LIST), `upper_numerators` (U64_LIST), `upper_denominators` (U64_LIST). One signed rational endpoint per axis in both bounds. Numerators use zigzag encoding (0, 1, 2, 3 represent 0, −1, 1, −2). Denominators are positive and each lower bound is at most its upper bound. Boolean-polynomial coefficients use Z or Q.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| Q | `scalar.rational@1` | Q | exact | Both |
| Z | `scalar.rational@1` | Q | exact | Both |

## S26.cp.integral.v1

[S26](../../specialists/S26.md) · registry default exact · available

Sum products of local definite integrals over the box. Use ordered endpoint vectors over Q, Z or NAT for Q functions and interval vectors for interval functions.

**Inputs in order**  `function.continuous_cp@1`, `vector.number@1`, `vector.number@1`

**Nominal output**  `scalar.rational@1`

**Attributes**  No attributes.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| INTERVAL, INTERVAL, INTERVAL | `scalar.interval@1` | INTERVAL | enclosed | Test |
| Q, Q, Q | `scalar.rational@1` | Q | exact | Both |
| Q, Z, NAT | `scalar.rational@1` | Q | exact | Both |
