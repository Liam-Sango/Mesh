# mesh/adapters/simulation.h

[API index](index.md) · [Status and ownership](../errors.md) · [Types](../types/index.md)

Adapters borrow inputs and policies for the call. For routed adapters, a null policy selects the library defaults. A successful result is owned and released with `mesh_value_release`, and failure leaves the output pointer unchanged. Invalid required arguments return `MESH_INVALID`. Import or execution status follows the underlying format, route, numerical policy, and budget.

[Host integration](../../guides/application-adapter.md) · [Calls and pins](../../guides/calling-operations.md)

## mesh_simulation_family

```c
MeshApiStatus mesh_simulation_family(MeshContext *, const MeshRankOneFamilyInput *, MeshValue **);
```

Import `MeshRankOneFamilyInput` as `system.rank1_family@1` with its base and parametric update data.

## mesh_simulation_solve

```c
MeshApiStatus mesh_simulation_solve(MeshContext *, const MeshValue *, const MeshPolicy *, MeshValue **);
```

Request `system.solve_family` for a supported structured family and receive a compact response. A failed family certificate can return `MESH_GUARANTEE`.

## mesh_simulation_observe

```c
MeshApiStatus mesh_simulation_observe(MeshContext *, const MeshValue *, const MeshValue *, const MeshPolicy *, MeshValue **);
```

Request `system.observe` with a response and compatible observation vector. The operation follows the selected response format’s output contract.

## mesh_simulation_stencil

```c
MeshApiStatus mesh_simulation_stencil(MeshContext *ctx, const MeshGridKernelInput *input, MeshValue **out);
```

Import a product grid stencil with labelled axes, local taps and an explicit boundary mode.

## mesh_simulation_apply

```c
MeshApiStatus mesh_simulation_apply(MeshContext *ctx, const MeshValue *operator_value,
                                    const MeshValue *vector, const MeshPolicy *policy, MeshValue **out);
```

Apply a structured operator to a compatible vector. A grid stencil accepts CP or TT vectors with matching ordered axis metadata.

## mesh_simulation_rayleigh

```c
MeshApiStatus mesh_simulation_rayleigh(MeshContext *ctx, const MeshValue *stencil,
                                       const MeshValue *function, const MeshPolicy *policy, MeshValue **out);
```

Return the Rayleigh quotient of a grid stencil and a compatible nonzero structured function. The arithmetic domain determines the result guarantee.

## mesh_simulation_response_at

```c
MeshApiStatus mesh_simulation_response_at(MeshContext *ctx, const MeshValue *response,
                                          const uint64_t *configuration, size_t count,
                                          const MeshPolicy *policy, MeshValue **out);
```

Evaluate a rank-one response or observable at a binary configuration in parameter order. Zero selects −1 and one selects +1.

## mesh_simulation_energy

```c
MeshApiStatus mesh_simulation_energy(MeshContext *ctx, const MeshValue *response,
                                     const MeshValue *quadratic_form, const MeshPolicy *policy,
                                     MeshValue **out);
```

Build a quadratic energy observable from a rank-one response and a compatible row-major symmetric matrix stored as a numeric vector.

## mesh_simulation_extrema

```c
MeshApiStatus mesh_simulation_extrema(MeshContext *ctx, const MeshValue *observable, const char *mode,
                                      const MeshPolicy *policy, MeshValue **out);
```

Find supported minima or maxima of a rank-one observable. Modes include min, max, both and witness variants. The energy route requires a certified positive semidefinite form and a maximum mode.

## mesh_simulation_woodbury

```c
MeshApiStatus mesh_simulation_woodbury(MeshContext *ctx, const MeshWoodburyInput *input, MeshValue **out);
```

Import an exact Q Woodbury system with its verified base solves.

## mesh_simulation_solve_updated

```c
MeshApiStatus mesh_simulation_solve_updated(MeshContext *ctx, const MeshValue *system,
                                            const MeshPolicy *policy, MeshValue **out);
```

Solve a certified low-rank update of a base system. An uncertifiable pivot can return MESH_GUARANTEE.

## mesh_simulation_layered

```c
MeshApiStatus mesh_simulation_layered(MeshContext *ctx, const MeshNilpotentFamilyInput *input,
                                      MeshValue **out);
```

Import a nilpotent layered system with Boolean parameters. Use `mesh_simulation_solve` to compute its compact response.

## mesh_simulation_layered_at

```c
MeshApiStatus mesh_simulation_layered_at(MeshContext *ctx, const MeshValue *response,
                                         const uint64_t *indices, size_t count,
                                         const MeshPolicy *policy, MeshValue **out);
```

Evaluate a solved layered response at the given Boolean parameter values in declaration order.

## mesh_simulation_layered_expectation

```c
MeshApiStatus mesh_simulation_layered_expectation(MeshContext *ctx, const MeshValue *response,
                                                  const uint64_t *numerators, const uint64_t *denominators,
                                                  size_t count, const MeshPolicy *policy, MeshValue **out);
```

Evaluate the mean response under independent Bernoulli parameters. Supply one rational probability per parameter in declaration order.
