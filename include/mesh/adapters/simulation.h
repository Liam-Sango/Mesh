#ifndef MESH_ADAPTERS_SIMULATION_H
#define MESH_ADAPTERS_SIMULATION_H
#include <mesh/formats/simulation.h>
#include <mesh/formats/grid.h>
#include <mesh/formats/structured_numeric.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Inputs and policies are borrowed for the call. Returned values belong to the
 * caller and must be released. On failure, output pointers are unchanged. */

/** Import `MeshRankOneFamilyInput` as `system.rank1_family@1` with its base and parametric
 * update data. */
MESH_PUBLIC MeshApiStatus mesh_simulation_family(MeshContext *, const MeshRankOneFamilyInput *, MeshValue **);

/** Request `system.solve_family` for a supported structured family and receive a compact
 * response. A failed family certificate can return `MESH_GUARANTEE`. */
MESH_PUBLIC MeshApiStatus mesh_simulation_solve(MeshContext *, const MeshValue *, const MeshPolicy *, MeshValue **);

/** Request `system.observe` with a response and compatible observation vector. The operation
 * follows the selected response format’s output contract. */
MESH_PUBLIC MeshApiStatus mesh_simulation_observe(MeshContext *, const MeshValue *, const MeshValue *, const MeshPolicy *, MeshValue **);

/** Import a product grid stencil with labelled axes, local taps and an explicit boundary mode. */
MESH_PUBLIC MeshApiStatus mesh_simulation_stencil(MeshContext *ctx, const MeshGridKernelInput *input, MeshValue **out);

/** Apply a structured operator to a compatible vector. A grid stencil accepts CP or TT vectors
 * with matching ordered axis metadata. */
MESH_PUBLIC MeshApiStatus mesh_simulation_apply(MeshContext *ctx, const MeshValue *operator_value,
                                    const MeshValue *vector, const MeshPolicy *policy, MeshValue **out);

/** Return the Rayleigh quotient of a grid stencil and a compatible nonzero structured function.
 * The arithmetic domain determines the result guarantee. */
MESH_PUBLIC MeshApiStatus mesh_simulation_rayleigh(MeshContext *ctx, const MeshValue *stencil,
                                       const MeshValue *function, const MeshPolicy *policy, MeshValue **out);

/** Evaluate a rank-one response or observable at a binary configuration in parameter order.
 * Zero selects −1 and one selects +1. */
MESH_PUBLIC MeshApiStatus mesh_simulation_response_at(MeshContext *ctx, const MeshValue *response,
                                          const uint64_t *configuration, size_t count,
                                          const MeshPolicy *policy, MeshValue **out);

/** Build a quadratic energy observable from a rank-one response and a compatible row-major
 * symmetric matrix stored as a numeric vector. */
MESH_PUBLIC MeshApiStatus mesh_simulation_energy(MeshContext *ctx, const MeshValue *response,
                                     const MeshValue *quadratic_form, const MeshPolicy *policy,
                                     MeshValue **out);

/** Find supported minima or maxima of a rank-one observable. Modes include min, max, both and
 * witness variants. The energy route requires a certified positive semidefinite form and a
 * maximum mode. */
MESH_PUBLIC MeshApiStatus mesh_simulation_extrema(MeshContext *ctx, const MeshValue *observable, const char *mode,
                                      const MeshPolicy *policy, MeshValue **out);

/** Import an exact Q Woodbury system with its verified base solves. */
MESH_PUBLIC MeshApiStatus mesh_simulation_woodbury(MeshContext *ctx, const MeshWoodburyInput *input, MeshValue **out);

/** Solve a certified low-rank update of a base system. An uncertifiable pivot can return
 * MESH_GUARANTEE. */
MESH_PUBLIC MeshApiStatus mesh_simulation_solve_updated(MeshContext *ctx, const MeshValue *system,
                                            const MeshPolicy *policy, MeshValue **out);

/** Import a nilpotent layered system with Boolean parameters. Use `mesh_simulation_solve` to
 * compute its compact response. */
MESH_PUBLIC MeshApiStatus mesh_simulation_layered(MeshContext *ctx, const MeshNilpotentFamilyInput *input,
                                      MeshValue **out);

/** Evaluate a solved layered response at the given Boolean parameter values in declaration
 * order. */
MESH_PUBLIC MeshApiStatus mesh_simulation_layered_at(MeshContext *ctx, const MeshValue *response,
                                         const uint64_t *indices, size_t count,
                                         const MeshPolicy *policy, MeshValue **out);

/** Evaluate the mean response under independent Bernoulli parameters. Supply one rational
 * probability per parameter in declaration order. */
MESH_PUBLIC MeshApiStatus mesh_simulation_layered_expectation(MeshContext *ctx, const MeshValue *response,
                                                  const uint64_t *numerators, const uint64_t *denominators,
                                                  size_t count, const MeshPolicy *policy, MeshValue **out);
#ifdef __cplusplus
}
#endif
#endif
