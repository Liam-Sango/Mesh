# Discrete comparisons

Six grids exercise 81 registrations at three levels each. The reference
starts from decoded operands and returns the observable result named in
each row. The small domains allow direct enumeration. Their timings do
not estimate the performance of optimized solvers on larger instances.

| Grid | Levels | Reference and verification |
| --- | --- | --- |
| `dsc_legacy_grid` | 5, 7, 9 bits or active inner masks, 9, 10, 11 for the affine scale, 2, 4, 6 stages or steps, 3, 5, 7 states in the event cycle | Interpolate affine coefficients, enumerate residues and binary states, or simulate the first event from each of eight contexts. Check the dynamics summary through event counts for every horizon from zero through eight. |
| `dsc_maps_grid` | 4, 6, 8 binary axes or 3, 4, 5 ternary axes | Evaluate maps, parity constraints and Cartesian membership directly. Verify each represented map and set over its domain. For projected and intersected constraints, verify all expected points and the total cardinality. |
| `dsc_inference_grid` | 3, 5, 7 binary axes | Check running intersection by graph reachability, compute bag sizes directly, and enumerate complete assignments for masses, minima and ranked results. Check every bag marginal after preparation. Cached observations start with independently prepared arrays. |
| `dsc_diagrams_grid` | 4, 6, 8 binary axes | Enumerate assignments, subsets or leaf values. For a compiled circuit, weighting assignment x by 2^x encodes every truth value in the exact total. For independent sampling, compare rational marginal thresholds using supplied bit tapes, including rejections. |
| `dsc_combinatorial_grid` | 3, 5, 7 letters or set elements, 5, 7, 9 positions or ground elements | Enumerate labelled words, scan histogram entries, mark coloring orbits, sum over submasks or search all independent sets. Use graph connectivity or Gram determinants to test independence. |
| `dsc_parsing_grid` | 3, 5, 7 tokens or 3, 7, 11 tree nodes | Enumerate binary derivations of the fixed grammar or all binary state assignments of the supplied tree. Check optimal witnesses by feasibility and achieved score when more than one answer is valid. |

Affine and XOR composition have fixed-size Mesh operands. XOR composition
changes how many entries in the inner control table are nonzero and checks
the result at every point of a domain with the corresponding bit width.
The dynamics event query, cached inference observations and individual
membership queries can also have constant work as the context grows.

`reference_bytes` counts active result and working array elements during
one reference call, using their C element sizes. It excludes unused capacity,
read-only operands, prepared caches supplied to observation calls, scalar temporaries,
call frames, timing and verification buffers. The separate capacity trial
dispatches one reference call if these bytes fit the selected limit.
Support calls to pinned specialists prepare handles or inspect results
outside the timed calls and the unpinned routing totals.
