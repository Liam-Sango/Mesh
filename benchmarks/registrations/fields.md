# S49 structured fields

The benchmark calls each of the 21 S49 implementation IDs directly on three sizes.
Each CP fixture stores signed factors in term-major order. Each TT fixture has two
nontrivial bonds and independently generated signed cores, including off-diagonal
entries in its middle core. Both use nonconsecutive axis labels in storage order.

| Size | Field extents | CP terms or TT bond ranks | Scatter points | Component labels | Projected or fixed axis |
| --- | --- | ---: | ---: | ---: | --- |
| Small | 7 × 8 × 5 | 2 | 12 | 8 | Middle |
| Medium | 12 × 13 × 10 | 3 | 48 | 32 | First |
| Large | 21 × 22 × 19 | 4 | 192 | 128 | Middle |

Sampling gathers scattered coordinates and tile extraction uses a nonzero
origin. Slicing fixes a coordinate near the middle of the selected axis.
Projection sums that axis, including in the bounded projected tile. Component
operations select the final label in a descending label list. The earlier
labels share a distinct decoy function with the same format and shape.

The conventional references use signed 64-bit CP point evaluation and TT
matrix-vector contraction. Projection repeats point evaluation along the summed
axis. The compact slice and projection results are compared to an explicit
dense grid of equivalent values. Their reference timings represent dense
equivalent work with a different output representation. Component extraction
references time the numerical query on the selected factors. The corresponding
Mesh measurements include component selection.

Conversion into a field has a conventional allocated label-and-pointer wrapper,
whose elapsed time is expected to be independent of the source storage size.
Conversion out of a field uses a conventional linear label lookup, with the
target at the end of the list. Conversion checks verify format, axes, retained
function identity, and numeric values at coordinates spanning the source.

The independent oracle expands CP outer products and enumerates TT bond paths
over the full original grid. Each reference batch is checked against the oracle
or the known conversion identity. Every returned vector entry or compact output
grid coordinate is checked against the oracle. Input construction, dense oracle
construction, Mesh output export, and validation are outside the reported
reference timings. The signed integer fixtures fit in 64 bits throughout.
