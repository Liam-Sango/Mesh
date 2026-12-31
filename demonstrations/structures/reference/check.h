#ifndef STRUCTURES_CHECK_H
#define STRUCTURES_CHECK_H
#include <mesh/formats/blocks.h>
#include <mesh/formats/matrix.h>
#include <mesh/formats/schur.h>
#include <mesh/formats/simulation.h>
#include <mesh/formats/structured_numeric.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define COUNT(x) (sizeof(x)/sizeof((x)[0]))
#define CHECK(x) do { if (!(x)) { \
    fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); exit(EXIT_FAILURE); \
} } while (0)
#define OK(x) do { MeshApiStatus result_ = (x); if (result_ != MESH_OK) { \
    fprintf(stderr, "%s:%d: %s: %s\n", __FILE__, __LINE__, #x, mesh_status_string(result_)); \
    exit(EXIT_FAILURE); } } while (0)

extern MeshContext *ctx;
void begin(void);
void finish(void);
MeshNumberInput ratio(int a, unsigned b);
MeshValue *import_value(const char *format, const void *raw, size_t size);
MeshValue *vector(const int *a, size_t n);
MeshValue *run(const char *id, const char *op, MeshValue *a, MeshValue *b,
               const MeshAttr *attr, const char *format);
void scalar(MeshValue *x, const char *expected);
void entries(MeshValue *x, size_t n, const char *const *expected);
MeshValue *csr(const int *a, size_t n);
MeshValue *ldlt(MeshValue *mat, size_t n, MeshValue **pattern);
MeshValue *solve(MeshValue *factor, MeshValue *load);
MeshValue *family(const MeshRankOneFamilyInput *model);
MeshValue *observe(MeshValue *response, MeshValue *row);
MeshValue *evaluate(MeshValue *v, const uint64_t *z, size_t n, bool probe);
void mechanical(void);
void studies(void);
void campaign(void);
void sensitivity(void);
#endif
