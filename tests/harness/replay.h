/* Include the public declarations before redirecting test calls. The three
 * wrappers live in the executable and must never inherit DLL imports. */
#ifndef MESH_TEST_REPLAY_H
#define MESH_TEST_REPLAY_H
#include <mesh/mesh.h>

MeshApiStatus mesh_test_call_specialist(MeshContext *, const char *, const MeshRequest *,
                                        const MeshValue *const *, size_t, const MeshPolicy *, MeshValue **);
MeshApiStatus mesh_test_value_import(MeshContext *, const char *, const void *, size_t, MeshValue **);
MeshApiStatus mesh_test_value_export(MeshContext *, const MeshValue *, const char *,
                                     const MeshAttr *, size_t, MeshBlob *);

#ifndef MESH_TEST_REPLAY_IMPLEMENTATION
#define mesh_call_specialist mesh_test_call_specialist
#define mesh_value_import mesh_test_value_import
#define mesh_value_export mesh_test_value_export
#endif
#endif
