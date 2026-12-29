# Apply a low-rank operator

```sh
make -j1 build/make/examples/workflows/low_rank_apply
./build/make/examples/workflows/low_rank_apply
```

Open [the low-rank application](../../examples/workflows/low_rank_apply.c). The operator has 1,024 rows and 1,024 columns. Its dense binary64 or 64-bit integer array alone would occupy 8 MiB. The example sets a 4 MiB live cap and checks a factored calculation against a direct low-rank loop.

Here U, V and x are all columns of ones. The inner product `Vᵀx` is
1,024, so every output entry must be 1,024. The program checks the whole
exported vector and repeats the test at order four against a dense row.
The cap covers the context. The host allocates its factor array separately.

## Work a smaller case first

For `U = [1,2]ᵀ`, `V = [3,4]ᵀ` and `x = [5,6]ᵀ` the intermediate is `Vᵀx = 39`. The answer `U × 39` is `[39,78]ᵀ`. The explicit matrix has rows `[3,4]` and `[6,8]`. Both rows give the same answers by direct multiplication.

1. Inspect [S20](../specialists/S20.md) for factor storage order. Check the vector labels and arithmetic domain.
2. Apply the operator with [linear.apply](../reference/operations/linear.apply.md). Decide whether the consumer requires the entire output vector.
3. Increase rank while holding dimensions fixed. Predict where the stored factor count exceeds the dense coefficient count.
4. Compare the same answer and include the host's factor construction in the measurement.

The success of this example establishes that the represented job fits a particular tracked limit. The host still owns buffers outside that limit. See [complexity](../concepts/computational-complexity.md).
