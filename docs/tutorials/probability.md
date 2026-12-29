# Compute moments of repeated trials

```sh
make -j1 build/make/examples/getting_started/probability_request build/make/examples/getting_started/probability_adapter
./build/make/examples/getting_started/probability_request
./build/make/examples/getting_started/probability_adapter
```

In [probability_request.c](../../examples/getting_started/probability_request.c) the random variable is one plus twice the number of successes among three independent trials, each with probability 1/4. Supply one group with count three, weight two and probability 0.25, then set bias one.

- The mean is `1 + 3 × 2 × 0.25 = 2.5`.
- The variance is `3 × 2² × 0.25 × 0.75 = 2.25`. A constant shift changes the mean alone.

Import `legacy.fp_groups@1` and request [distribution.moments12](../reference/operations/distribution.moments12.md) with enclosed precision. Decode the mean and variance at tuple positions zero and one. Each lookup acquires a reference. The intervals printed in hexadecimal floating-point notation should contain the two values above.

[probability_adapter.c](../../examples/getting_started/probability_adapter.c) shows the application-facing version. Its `mesh_probability_groups` and `mesh_probability_moments` calls wrap the import and operation. The tuple layout and ownership are the same.

## Choose a probability query

For the unweighted count of successes, [S38](../specialists/S38.md)
can return a probability prefix or its cumulative mass. In this example
the count is at most one with probability
`(3/4)³ + 3(1/4)(3/4)² = 27/32`. The original biased, weighted variable
is then at most three. Use `k = 1` for the count query. This translation
depends on every trial having the same positive weight.

[Grouped moments](../specialists/S02.md) · [Interval policy](../guides/precision.md)
