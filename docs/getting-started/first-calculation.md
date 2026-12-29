# Calculate a dot product

Two vectors each describe a two-by-two grid. The first has factors `[1, 2]` and `[3, 4]`, giving the four entries `[3, 4, 6, 8]`. The second has all-one factors. Their dot product is `3 + 4 + 6 + 8 = 21`. The product representation also gives `(1 + 2)(3 + 4) = 21` without listing the entries.

## Run the program

```sh
make -j1 build/make/examples/getting_started/vector_quickstart
./build/make/examples/getting_started/vector_quickstart
```

Expected output is `dot = 21`. Open the [complete C program](../../examples/getting_started/vector_quickstart.c). It checks both the status and the result and returns failure if either check fails.

## Follow the data

1. The two labels identify the axes. Their lengths are both two. For one term, concatenate the first axis's factor and then the second. The four coefficients `[1, 2, 3, 4]` store those two factors. Multiplying one entry from each gives a sample.
2. `mesh_context_create(NULL, &ctx)` selects the defaults. The two `mesh_vector_factors` calls import the descriptors and return owned values.
3. `mesh_vector_dot` requests [function.contract](../reference/operations/function.contract.md). With compatible product inputs the separated-function route can combine the local dot products.
4. `mesh_value_get_i64` extracts the small exact answer. An exact result can still be too large for this accessor.
5. Release every acquired value and then destroy the context. The example initializes handles to `NULL` so a failed import can share the cleanup path.

## Check your understanding

In a copy of the example, change the second factor of the first vector from `[3, 4]` to `[3, 5]`. Update the expected value in the return condition to `24`. The calculation is now `(1 + 2)(3 + 5)`. Compile the copy with the same include directory, static archive and math library as the [application integration](integration.md).

[Choose a representation](../guides/choosing-representations.md) · [Write an adapter](../guides/application-adapter.md)
