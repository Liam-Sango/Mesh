/* Shared by the executable proofs only. One context per fixture. */
#ifndef ANALYTICS_SUPPORT_H
#define ANALYTICS_SUPPORT_H

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <mesh/mesh.h>
#include <mesh/formats/matrix.h>
#include <mesh/formats/vector.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"%s:%d failed %s\n", \
    __FILE__,__LINE__,#x); exit(EXIT_FAILURE); } } while (0)
#define OK(x) do { MeshApiStatus st_=(x); if (st_!=MESH_OK) { \
    fprintf(stderr,"%s:%d %s: %s\n",__FILE__,__LINE__,#x,mesh_status_string(st_)); \
    exit(EXIT_FAILURE); } } while (0)

typedef struct {
    MeshNumberInput *cells;
    uint32_t (*mag)[2];
} Numbers;
extern MeshContext *ctx;
void start(void);
void finish(void);
void *alloc_n(size_t n, size_t width);
Numbers numbers(size_t n, const int64_t *x);
void discard(Numbers);
MeshValue *load(const char *format, const void *in, size_t size);
MeshValue *pinned(const char *id, const char *op, const MeshValue **args,
                  size_t argc, const MeshAttr *attr, size_t count);
int64_t integer(MeshValue *);
MeshValue *csr(size_t rows, size_t columns, const size_t *offset,
               const size_t *col, const int64_t *data);
MeshValue *vector(size_t n, const int64_t *x);
void unpack(MeshValue *, size_t rows, int64_t *out);
void project(MeshValue *matrix, size_t rows, size_t n, const int64_t *x, int64_t *y);
void join_counts(size_t keys, const int64_t *left, const int64_t *right, int64_t out[4]);
#endif
