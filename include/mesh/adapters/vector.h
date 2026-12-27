#ifndef MESH_ADAPTERS_VECTOR_H
#define MESH_ADAPTERS_VECTOR_H
#include <mesh/formats/separated.h>
#include <mesh/formats/vector.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Inputs and policies are borrowed for the call. Returned values belong to the
 * caller and must be released. On failure, output pointers are unchanged. */

/** Import copied values and optional axis labels from `MeshNumericVectorInput` as
 * `vector.number@1`. */
MESH_PUBLIC MeshApiStatus mesh_vector_dense(MeshContext *, const MeshNumericVectorInput *, MeshValue **);

/** Import `MeshCpI64Input` through `function.cp@1/i64-input` to produce a canonical
 * `function.cp@1` value in Z. */
MESH_PUBLIC MeshApiStatus mesh_vector_factors(MeshContext *, const MeshCpI64Input *, MeshValue **);

/** Request `function.contract` on the two inputs. Numeric vectors require matching ordered
 * labels and compatible domains. Use `allow_dense = true` and `compact_only = false` for
 * the explicit numeric route. */
MESH_PUBLIC MeshApiStatus mesh_vector_dot(MeshContext *, const MeshValue *, const MeshValue *, const MeshPolicy *, MeshValue **);

/** Request `function.sum`. Use `allow_dense = true` and `compact_only = false` to sum an
 * explicitly stored numeric vector. */
MESH_PUBLIC MeshApiStatus mesh_vector_sum(MeshContext *, const MeshValue *, const MeshPolicy *, MeshValue **);

/** Request `linear.apply` with operator first and vector second. Operators and vectors must
 * satisfy the selected route’s shape and domain guards. */
MESH_PUBLIC MeshApiStatus mesh_vector_apply(MeshContext *, const MeshValue *operator_value, const MeshValue *vector,
                                const MeshPolicy *, MeshValue **);

/** Request `function.condition` on a CP or TT function. Provide `count` axis IDs and the
 * corresponding zero-based coordinates. The remaining axes retain their order. */
MESH_PUBLIC MeshApiStatus mesh_vector_condition(MeshContext *, const MeshValue *, const uint64_t *axes,
                                    const uint64_t *indices, size_t count, const MeshPolicy *, MeshValue **);
#ifdef __cplusplus
}
#endif
#endif
