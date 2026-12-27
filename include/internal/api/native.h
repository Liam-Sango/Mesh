#ifndef MESH_INTERNAL_API_NATIVE_H
#define MESH_INTERNAL_API_NATIVE_H

/* Native constructors publish an owned value on success. Tuple construction retains its children,
 * so callers still release their own references. Attribute lookups borrow request storage. */

#include "api/value.h"
#include "registry/modules.h"

MeshApiStatus mesh_native_new(MeshContext *, const MeshMetadata *, size_t, MeshValue **);
MeshApiStatus mesh_native_u64_vector(MeshContext *, const uint64_t *, size_t, MeshValue **);
MeshApiStatus mesh_native_count_pow2(MeshContext *, uint64_t exponent, uint64_t coefficient, MeshValue **);
MeshApiStatus mesh_native_count_metadata(size_t terms, size_t bits, uint64_t exponent, MeshMetadata *);
MeshApiStatus mesh_native_count_i64(MeshContext *, const MeshValue *, int64_t *);
/* Tuple layout bounds visits to its values and explicit interval entries.
 * Zero retains the default envelope for up to three flat children. */
enum { MESH_TUPLE_TOLERANCE_ITEMS = 0 };
bool mesh_native_tolerance_items(const MeshMetadata *, size_t *);
MeshApiStatus mesh_native_tuple(MeshContext *, MeshValue *const *, size_t, MeshValue **);
const MeshAttr *mesh_native_attr(const MeshRequest *, const char *, MeshAttrKind);
bool mesh_native_nearest_even(const MeshRequest *);

#endif
