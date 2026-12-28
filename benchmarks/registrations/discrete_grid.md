# S32 and S33 discrete grid

Each of the seven S32 pins and seven S33 pins is called directly at three sizes.

| Size | Decision axes | Boolean assignments | Factor chain axes | Local pair factors | Mixed-radix assignments |
| --- | ---: | ---: | ---: | ---: | ---: |
| Small | 4 | 16 | 4 | 3 | 36 |
| Medium | 8 | 256 | 6 | 5 | 216 |
| Large | 12 | 4,096 | 8 | 7 | 1,296 |

The decision inputs use distinct, nonconsecutive axis labels. One diagram
requires at least one true member per adjacent pair. The other requires the
first member of each pair to imply the second. The input diagrams have two
nodes per pair. The conventional references traverse them by explicit
assignment and produce a truth table, a point value, a count, or the first
satisfying assignment as appropriate. The independent oracle evaluates the
pair formulas directly. For compact Boolean outputs the benchmark checks all
truth table entries as well as the retained labels and arities. Condition
fixes an interior decision to false while preserving the input axis list.

The factor chain alternates binary and ternary axes, joins adjacent pairs, and
uses nonnegative exact rational weights with structural zeros. Expectations
use a signed observable on the first edge. The unit-mass expectation reuses
the normalization result. Marginalization eliminates interior axes and
retains the two endpoint labels in order. Witness uses a separate Boolean
evidence chain on those same axes.

Conventional factor references enumerate mixed-radix assignments and multiply
their local table entries. Normalization returns explicit integer numerators
and a shared denominator. Expectation and reduction use exact integer
accumulators, and the unit-mass reference reuses the known denominator. The
independent recursive oracle carries prefix products into each leaf. It
checks every normalized or marginalized output entry, the total mass and
expectations, and whether the witness is feasible. The conventional Boolean
factor witness is the first feasible assignment in row order. Mesh may
return any feasible assignment.

Input construction, oracle construction, and Mesh result validation are
outside the reference timing. The truth table and normalized table scopes
describe dense equivalents to compact Mesh outputs. Single-assignment
references time only evaluation of the selected assignment.
