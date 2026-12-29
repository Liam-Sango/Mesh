# spectral.ntt

[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)

Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.

## S41.ntt.v1

[S41](../../specialists/S41.md) · registry default exact · available

Use the forward or inverse transform modulo 998244353 with generator 3.

**Inputs in order**  `signal.modular@1`

**Nominal output**  `signal.modular@1`

**Attributes**  Optional `inverse` (BOOL). Omitting `inverse` or passing false selects the forward transform. True selects the inverse. Signal length must be a power of two up to 2^23.

| Operand domains in order | Observed format | Result domain | Guarantee | Evidence |
| --- | --- | --- | --- | --- |
| MODULAR | `signal.modular@1` | MODULAR | exact | Both |
