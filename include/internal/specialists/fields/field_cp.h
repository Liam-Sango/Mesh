#ifndef MESH_API_FIELD_CP_H
#define MESH_API_FIELD_CP_H

/* CP field queries retain the factored representation until the requested samples or tile must be
 * emitted. Bound the explicit result as well as contraction scratch. */

#include "api/native.h"
MeshApiStatus mesh_field_cp_probe(MeshContext *, const MeshBuiltinRoute *, const MeshMetadata *const *,
                                  const MeshRequest *, MeshMetadata *, MeshApiBound *);
MeshApiStatus mesh_field_cp_run(MeshContext *, const MeshBuiltinRoute *, const MeshValue *const *,
                                const MeshRequest *, MeshValue **);
MeshApiStatus mesh_field_tile_probe(MeshContext *, const MeshBuiltinRoute *, const MeshMetadata *const *,
                                    const MeshRequest *, MeshMetadata *, MeshApiBound *);
MeshApiStatus mesh_field_tile_run(MeshContext *, const MeshBuiltinRoute *, const MeshValue *const *,
                                  const MeshRequest *, MeshValue **);
MeshApiStatus mesh_field_sample_probe(MeshContext *, const MeshBuiltinRoute *, const MeshMetadata *const *,
                                      const MeshRequest *, MeshMetadata *, MeshApiBound *);
MeshApiStatus mesh_field_sample_run(MeshContext *, const MeshBuiltinRoute *, const MeshValue *const *,
                                    const MeshRequest *, MeshValue **);

#endif
