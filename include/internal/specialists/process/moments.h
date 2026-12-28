#ifndef MESH_INTERNAL_PROCESS_MOMENTS_H
#define MESH_INTERNAL_PROCESS_MOMENTS_H

#include "api/native.h"
#include "core/numeric.h"
#include <mesh/formats/moments.h>

static inline size_t moment_add(size_t a, size_t b)
{
    return a > SIZE_MAX - b ? SIZE_MAX : a + b;
}

static inline size_t moment_mul(size_t a, size_t b)
{
    return b && a > SIZE_MAX / b ? SIZE_MAX : a * b;
}

/* Graded, descending lex within each degree. Start from all zero. */
size_t mesh_multi_index_count(size_t dimensions, size_t order);
void mesh_multi_index_next(uint64_t *alpha, size_t dimensions);

/* Count all shorter suffixes before the given one. Callers first bound
 * the dimension and total degree by a representable basis size. */
static inline size_t mesh_multi_index_rank(const uint64_t *alpha, size_t d)
{
    size_t suffix = 0, index = 0;
    for (size_t i = d; i; ) {
        suffix += alpha[--i];
        if (suffix)
            index += mesh_multi_index_count(d - i, suffix - 1);
    }
    return index;
}

MeshApiStatus moment_metadata(MeshKind, size_t, size_t, size_t, size_t, MeshMetadata *);
MeshApiStatus moment_bound(const MeshMetadata *, size_t, size_t, size_t, MeshApiBound *);
MeshApiStatus moment_begin(MeshContext *, const MeshMetadata *, const MeshApiBound *);
MeshApiStatus moment_accumulate(MeshContext *, MeshNum *, const MeshNum *, const MeshNum *);
void moment_clear(MeshContext *, MeshNum *, size_t);
#endif
