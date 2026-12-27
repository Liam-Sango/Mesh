# Box bounds

## S43 · Intersection and dot product

`bounds.box@1` is a Cartesian product of closed intervals with Q endpoints or
finite singleton binary64 interval endpoints. Use `bounds.endpoint` with
`axis` and the Boolean `upper` to read one endpoint. `bounds.intersect` computes
coordinatewise maximum lower and minimum upper bounds. If any lower exceeds
its upper, `bounds.is_empty` reports true and endpoint access is invalid.
`bounds.dot` returns a one-coordinate box. For each coordinate, it evaluates
all four endpoint products, adds their minima and maxima respectively, and
therefore gives the exact rational range for independent boxes. Interval mode
rounds each arithmetic operation outward and encloses that range.

## Affine images

`bounds.affine` takes an affine map followed by a box. Each output row sums
the minimum and maximum of coefficient times endpoint and the row bias.
The resulting Cartesian box is the hull of the affine image. It generally
loses correlations and must not be interpreted as the exact image set.
Empty input boxes yield empty output boxes. The bound is O(rows × columns)
scalar arithmetic, with coefficient widths, temporaries and outputs charged.

For example, the affine map `x ↦ (x,−x)` sends `[0,1]` to a line segment.
Its box is `[0,1] × [−1,0]`, which also contains `(1,0)`. No input maps
to that corner. This distinction matters when chaining bounds.
