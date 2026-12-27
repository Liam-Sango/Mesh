# Reduce the cost of a calculation

1. **Choose the output first.** Replace an internal full export followed by a host reduction with an equivalent registered reduction when one exists. Confirm that both versions return the same quantity.
2. **Measure conversion costs.** Check the plan explanation for inserted conversions. Compare the original route with directly supplying the downstream representation if the host already has it.
3. **Reuse stable data.** Retain unchanged imported operands. Compile once and run with compatible input signatures. Measure how many executions amortize preparation.
4. **Check intermediate size.** Vary the rank, support count and coefficient width independently. Compare work bounds with changes in charged work. For memory, record the peak in a fresh context for each variant.
5. **Check lifetime.** Release diagnostic blobs and obsolete values. Inspect the live total after each phase. A previous high-water mark cannot show whether a particular run released everything.
6. **Revisit the baseline.** An optimized structured loop can beat a generic library call. Compare the same arithmetic guarantee, materialization and storage accounting.

For a reproducible test, change one policy field at a time. Try `prefer_memory`, then compare with fusion disabled. Preserve the input and reference result, record the selected implementations and check the output again.

[Graph inspection](../guides/graphs-and-plans.md) · [Measurement](methodology.md)
