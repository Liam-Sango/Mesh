#ifndef MESH_EXPORT_H
#define MESH_EXPORT_H

/* The CMake target propagates MESH_SHARED to DLL consumers. Static archives
 * need neither import thunks nor export directives. */
#if defined(_WIN32) && defined(MESH_SHARED)
#  if defined(MESH_BUILDING_LIBRARY)
#    define MESH_PUBLIC __declspec(dllexport)
#  else
#    define MESH_PUBLIC __declspec(dllimport)
#  endif
#elif defined(MESH_SHARED) && (defined(__GNUC__) || defined(__clang__))
#  define MESH_PUBLIC __attribute__((visibility("default")))
#else
#  define MESH_PUBLIC
#endif

#endif
