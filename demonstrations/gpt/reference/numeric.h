/* Shared byte decoder shapes and host arithmetic. No Mesh dependency. */
#ifndef GPT_NUMERIC_H
#define GPT_NUMERIC_H
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d failed %s\n", \
    __FILE__, __LINE__, #x); exit(EXIT_FAILURE); } } while (0)

enum { D = 96, V = 256, F = 384, H = 24, L = 4, T = 256, MAXQ = 136,
       MAXP = 501952, MAXR = 8 };
enum { MID = 192, K = 64, AXES = 4 };
typedef struct { double x[L+1][D], y[D], p[V]; } Boundary;
typedef enum { STANDARD, EXPANDED, STRUCTURED, COMBINED } Family;
typedef enum { DENSE, COMPACT, SMOOTH, FEATURES, HOST, SCHEDULED, WIDE } Backend;
typedef struct {
    int norm1, query, key, value, output, norm2, up, down;
} Block;
typedef struct {
    Family family;
    int n, rank, count, token, position, final, factor;
    Block block[L];
} Layout;
/* Ordered pre-softmax and pre-residual stores for paired trials.
 * A diagnostic buffer belongs to the caller, never to a checkpoint. */
typedef struct { size_t used; double values[2*T*(D+F)]; } Trace;
int trace_equal(const Trace *, const Trace *);
typedef struct {
    Trace *trace;
    Layout shape;
    unsigned step, cursor;
    uint32_t stream;
    double w[MAXP], m[MAXP], v[MAXP];
} Model;
double dot(const double *, const double *, int);
uint32_t draw(uint32_t *);
Layout layout_for(double *weights, Family, int, int, unsigned);
void initialize(Model *, Family, int n, int rank, unsigned seed);
double step(Model *, double *);
double adam_update(Model *, const double *, int, double);
double step_prefix(Model *, double *, int trainable);
void norm(const double *, const double *, double *);
void norm_back(const double *, const double *, const double *, double *, double *);
int sample(const double *, int size, int k, double temp, uint32_t ticket);
void linear(const double *, const double *, double *, int in, int out);
double gelu(double);
double dgelu(double);
double softmax(const double *, int, double *, int target);
int choose(const double *, int, int, double, uint32_t *);
void linear_back(const double *, const double *, const double *,
                 double *, double *, int in, int out);
void ff_back(Family, int r, int down, const double *, const double *,
             const double *, double *, double *, const double *saved);
#endif
