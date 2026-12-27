#ifndef MESH_ADAPTERS_TENSOR_H
#define MESH_ADAPTERS_TENSOR_H
#include <mesh/formats/separated.h>
#include <mesh/formats/tensor.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Inputs and policies are borrowed for the call. Returned values belong to the
 * caller and must be released. On failure, output pointers are unchanged. */

/** Import `MeshCpInput` as a separated CP function in its declared arithmetic domain. */
MESH_PUBLIC MeshApiStatus mesh_tensor_cp(MeshContext *, const MeshCpInput *, MeshValue **);

/** Import `MeshTtInput` as a tensor train, with one supplied bond rank at each core boundary. */
MESH_PUBLIC MeshApiStatus mesh_tensor_tt(MeshContext *, const MeshTtInput *, MeshValue **);

/** Import `MeshMpoInput` as a matrix product operator with labelled row and column axes. */
MESH_PUBLIC MeshApiStatus mesh_tensor_mpo(MeshContext *, const MeshMpoInput *, MeshValue **);

/** Request `function.contract` on compatible structured functions. Arithmetic and domain are
 * checked by the selected route. */
MESH_PUBLIC MeshApiStatus mesh_tensor_contract(MeshContext *, const MeshValue *, const MeshValue *, const MeshPolicy *, MeshValue **);

/** Request `function.sum` across all axes in the function’s supported semiring. */
MESH_PUBLIC MeshApiStatus mesh_tensor_sum(MeshContext *, const MeshValue *, const MeshPolicy *, MeshValue **);

/** Fix the supplied CP or TT axis IDs at the corresponding zero-based coordinates using
 * `mesh_vector_condition`. The remaining axes retain their order. */
MESH_PUBLIC MeshApiStatus mesh_tensor_slice(MeshContext *, const MeshValue *, const uint64_t *axes,
                                const uint64_t *indices, size_t count, const MeshPolicy *, MeshValue **);
#ifdef __cplusplus
}
#endif
#endif
