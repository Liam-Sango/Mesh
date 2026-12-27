#ifndef MESH_INTERNAL_VISIBILITY_H
#define MESH_INTERNAL_VISIBILITY_H

/* A helper shared by two translation units still belongs to the library.
 * Keep these declarations out of the dynamic symbol table where supported. */
#if (defined(__GNUC__) || defined(__clang__)) && !defined(_WIN32)
#define MESH_PRIVATE __attribute__((visibility("hidden")))
#else
#define MESH_PRIVATE
#endif

#endif
