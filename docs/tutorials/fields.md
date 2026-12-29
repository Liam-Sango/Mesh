# Filter a volume and extract four pixels

## Start with the output

Suppose an application needs four pixels from a filtered volume. A dense
pipeline would build a volume, filter every cell, sum along depth and crop the
image. With Mesh, first ask which inputs are already factored and which
intermediates the application must actually read.

Compare [three exact plans](../../examples/execution/plan_outputs.c), run a
[large interval calculation](../../examples/workflows/large_field.c) and check
[output admission](../../examples/resources/output_refusal.c). Build from the source root.

```sh
make -j1 build/make/examples/workflows/large_field build/make/examples/execution/plan_outputs build/make/examples/resources/output_refusal
./build/make/examples/workflows/large_field
./build/make/examples/execution/plan_outputs
./build/make/examples/resources/output_refusal
```

## Start with a two-axis check

The small rational case filters `[1,2] ⊗ [3,4]` using unit taps at offsets 0
and 1. With zero padding, each output entry adds the current and previous
input entries. The filtered factors are `[1,3]` and `[3,7]`. Summing the
second axis multiplies the first factor by ten, giving the two entries
`[10,30]` that the program checks by integer export.

This case wraps the CP value as `field.separable_discrete@1`. The large
case passes a CP value directly. Both are accepted by
[signal.filter](../reference/operations/signal.filter.md).

## Trace the large example

1. Import a rank-one field as `function.cp@1`. CP represents a sum of products
   of one-dimensional factors. Here there is one product. Each factor contains
   ones, so the input needs 8192 + 8192 + 2048 coefficients. The logical
   volume has 8192 × 8192 × 2048 cells.
2. Import a two-tap filter per axis as `signal.separable_kernel@1`. The kernel
   and field share axis IDs 10, 20 and 30. Pass the kernel first to
   `signal.filter`. Input order matters.
3. Add `field.project` with the list attribute `axes = [30]`. This sums over
   depth. Axis 30 is a label, independent of its position in the array.
4. Add `field.materialize_tile` with `starts = [0, 1]` and `sizes = [2, 2]`.
   Set the tile as the graph's only output. This leaves the planner free to
   combine earlier operations where a compatible route exists.
5. Request enclosed arithmetic. The small tile is dense, so explicitly set
   `compact_only = false` and `allow_dense = true`. This example sets the work allowance
   to 600,000,000 units in `MeshConfig` before creating the context. Live
   memory and output limits still apply.
6. Compile and run. Read each tile entry using `vector.entry` and
   `mesh_value_get_interval`. Release each acquired value after use.

## Check the answer independently

Zero padding and the two unit taps transform each factor to
`[1, 2, 2, …]`. The depth sum is `1 + 2047 × 2 = 4095`. The requested
rows contribute 1 and 2. Both selected columns contribute 2. In row-major
order the four intervals must contain **8190, 8190, 16380, 16380**.
The program also checks that each interval has width below 0.000001.

This is a deliberately structured input. If the application starts from
dense samples, account for any factorization cost and approximation error.
An enclosure for the supplied factors alone cannot account for an earlier
lossy conversion.

## Compare execution plans

The smaller example requests the tile with fusion enabled, with fusion
disabled and with the projection also exposed. It checks that only the first
plan reports `fusion=F06` in `mesh_plan_explain`, and that all three return
`[10,30]`. A requested
intermediate must be available as an output. Releasing the explanation blob
returns its storage to the context. See the [annotated plan](../guides/graphs-and-plans.md#reading-a-projected-tile-plan).

## Check refusal before publication

The output admission example gives a separate context one byte of output budget,
then asks for a two-entry tile. The call returns `MESH_BUDGET`, leaves the
destination unchanged and emits zero bytes. Releasing the input is still
the caller’s responsibility.

[Combine operations](../guides/combining-specialists.md) · [More tutorials](index.md)
