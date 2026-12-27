# Forward and reverse differentiation

## S45 and S46 · Shared scalar expressions

A typed scalar expression is a topologically ordered DAG. Nodes reference
earlier operands. The importer marks ancestors of the selected root, and
execution computes each marked primal once. Reverse mode combines adjoints
from all nodes that reference a variable slot.

For example, set `u = x+y` and `f = u × u`. At `(2,3)`, `u = 5`.
A tangent of `(1,0)` gives `calculus.directional_derivative` the result
`(25,10)`. In reverse, each use of `u` contributes 5 to its adjoint.
`calculus.gradient` returns `(10,10)`, and `calculus.vjp` with scalar seed
3 returns `(30,30)`.

## Local slopes and domain checks

For addition and subtraction the local slopes are `(1, ±1)`. For a
product they are `(b, a)`, and for a quotient they are
`(1/b, -a/b²)`. Integer power `x^e` has local slope `e x^(e-1)`.
Exponent zero denotes the constant one, with zero slope. Negative powers
require a base bounded away from zero, and the derivative uses the already
computed `x^e` divided by `x`. A quotient requires a denominator with
a certified sign or a nonzero exact rational value. Its second local slope
uses the computed quotient divided by `-b`, avoiding the range changes of
forming `b²` in binary64 intervals.

## Propagation and resource bounds

Forward mode multiplies each input tangent by its local slope and adds
the contributions. Reverse mode seeds the root and visits nodes in reverse
topological order, adding each contribution to the operand's adjoint.
Gradient uses seed one and VJP uses the supplied scalar seed. The primal
and adjoint arrays take `O(n)` cells for `n` nodes. Each active addition,
subtraction, multiplication and division takes a constant number of scalar
operations. Binary powering takes `O(log(1+|e|))` per power node.
The importer bounds scalar operations from the marked nodes and exponent
bit lengths. In exact arithmetic those bounds include the width of each
local slope and the adjoints merged along all uses. Integer exponent
magnitude contributes its actual bit length when scaling a slope.
Coefficient and allocation costs are charged separately. The interval
routes evaluate the same formulas with outward primitives.

At unit rational points a single power uses the magnitude and parity
identities directly. For the reverse query `d(x^e)/dx` at `x = 1`, the
power is one and the derivative is `e`. The tested signed-exponent range
fits in 64 bits, so the charged envelope can stay fixed while
the exponent grows.
