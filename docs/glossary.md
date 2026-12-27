# Glossary and notation

| Term | Meaning in Mesh |
| --- | --- |
| Adapter | A typed public C wrapper for a request or import. |
| Axis | A labelled coordinate dimension. Its arity counts local choices. |
| Bond rank | The size of a connection between neighboring tensor-train cores. |
| Bridge | A supported conversion between representations. Some require explicit attributes. |
| Compact | A structured result that avoids a particular expansion. A compact result can still be expensive. |
| Context | The owner of allocation, accounting, diagnostics and registrations for a calculation. |
| CP | Canonical polyadic representation, a sum of products of one factor per axis. |
| CSR | Compressed sparse row storage using row offsets, column indices and values. |
| Descriptor | The public typed input record given to an import. |
| Domain | The arithmetic used by values, for example integers, rationals or intervals. |
| Enclosure | An interval guaranteed to contain the mathematical result subject to the operation's assumptions. |
| Format | Versioned identifier for the stored representation. An import selector can have an additional suffix. |
| Fusion | A registered planner alternative that computes the effect of matching operations together. |
| GF(2) | Arithmetic on the two-element field. Addition is XOR and multiplication is AND. |
| Handle | An opaque pointer to a context-owned object with an explicit lifetime. |
| MPO | Matrix product operator, a chain of cores carrying paired input and output coordinates. |
| Operation | The host's requested action, such as `function.sum`. |
| Pin | A restriction to a named specialist or implementation for a call. |
| Plan | A compiled decision about how to execute a graph for compatible input signatures. |
| Rank | A representation-specific size parameter. CP term count and TT bond width are different quantities. |
| Route | A registered implementation with ordered formats, guards and a declared guarantee. |
| Specialist | An algorithm family identified by a stable short ID in the current registry. |
| TT | Tensor train, an ordered chain of local cores with internal bonds. |
| Witness | A concrete assignment or coordinate that demonstrates the requested property. |
| Work unit | A quantity charged by the Mesh work model, distinct from elapsed time. |

[Mathematical notes](mathematics/index.md) · [Manual](index.md)
