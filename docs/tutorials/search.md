# Count solutions and validate a witness

```sh
make -j1 build/make/examples/workflows/constraint_search
./build/make/examples/workflows/constraint_search
```

The [search client](../../examples/workflows/constraint_search.c) checks a small constraint count by enumeration and separately validates a decision diagram over 16 assignments. Both report four solutions. A count and a witness answer different questions. Validate the returned assignment against the original predicate.

The two packed rows are 3 and 4. The set bits of 3 select variables 0
and 1, and the set bit of 4 selects variable 2. The right-hand side word 1
sets only the first equation. Thus `x₀ XOR x₁ = 1` has two choices,
`x₂ = 0` has one and `x₃` is free. Their product is four. The decision
diagram uses the same two predicates and combines them with `predicate.and`.

## Scale the equation

In `large_search` the descriptor has one binary equation with 128 variables. Its packed row selects the first bit and the right-hand side is one. Exactly one bit is fixed, leaving 127 free. The solution count is `2^127`. Enumerating assignments would require a search space of `2^128`.

Import the constraints with `mesh_int_constraints`, call `mesh_int_count`, and export the symbolic answer with `text/canonical`. Call `mesh_int_witness` independently and export with `array/row-major-u64`. The 128 entries occupy 128 separate `uint64_t` slots. Check that the first is one. The final line reports the symbolic count and a valid witness.

[Binary constraints](../specialists/S11.md) · [Decision diagrams](../specialists/S32.md) · [Symbolic counts](../guides/extracting-results.md)
