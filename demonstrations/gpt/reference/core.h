/* Deterministic, bounded verification fixtures. No application ABI. */
#ifndef GPT_CORE_H
#define GPT_CORE_H

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <mesh/mesh.h>
#include <mesh/formats/tensor.h>
#include <mesh/formats/separated.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d failed %s\n", \
    __FILE__, __LINE__, #x); exit(EXIT_FAILURE); } } while (0)

enum { D = 96, V = 256, F = 384, H = 24, L = 4, T = 256, MAXQ = 136,
       MAXP = 501952, MAXR = 8 };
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
typedef struct {
    double a[D], q[MAXQ], k[MAXQ], v[D], z[64], att[D], prob[4][T];
    double mid[D], b[D], pre[F], post[F];
} Layer;
typedef struct {
    Layer layer[L];
    double x[L+1][D], y[D], logits[V], p[V];
} Token;
typedef struct { double x[L+1][D], y[D], p[V]; } Boundary;
typedef struct {
    Model *model;
    struct Schedule *schedule;
    Backend backend;
    double *matrix, *keys, *query;
    long double *wide_keys, *wide_query;
    MeshValue *weight, *cache[T];
    int count, limit;
    Token *tokens;
    Boundary *saved;
    Layer *pool;
} Run;
typedef struct {
    MeshContext *ctx;
    size_t baseline, registration, tiles, applied, contracted, evaluated, rounded, refined;
    size_t tile_stores, wider[2], terms[2];
    double max_width, tile_width, tile_error;
} Meter;
extern Meter meter;
void start_meter(void);
void stop_meter(void);
MeshValue *matrix(const double *, int axes, int terms, const uint64_t *, const uint64_t *);
MeshValue *cp(const double *, int axes, int terms, const uint64_t *);
MeshValue *apply(MeshValue *, MeshValue *);
MeshInterval contract(MeshValue *, MeshValue *);
MeshInterval entry(MeshValue *, int axes, const uint64_t *);
int fits_cell(MeshInterval);
double certified(MeshInterval);
void *space(size_t count, size_t width);
double dot(const double *, const double *, int);
uint32_t draw(uint32_t *);
Layout layout_for(double *weights, Family, int, int, unsigned);
void initialize(Model *, Family, int n, int rank, unsigned seed);
void begin(Run *, Model *, Backend, int capacity);
void end(Run *);
double forward(Run *, int input, int target);
double checkpointed(Model *, Backend, const unsigned char *, int, double *, double);
void reverse(Run *, const unsigned char *labels, double *grad, double scale);
double step(Model *, double *);
double step_prefix(Model *, double *, int trainable);
void norm(const double *, const double *, double *);
void norm_back(const double *, const double *, const double *, double *, double *);
int sample(const double *, int size, int k, double temp, uint32_t ticket);
void snapshot(Model *, const Model *, const unsigned char *, unsigned, unsigned char *);
void check_schedules(const unsigned char *);
void schedule_open(Run *);
void schedule_close(Run *);
int schedule_current(const Run *);
void schedule_ff(Run *, int t, int down, const double *, double *);
void schedule_scores(Run *, Layer *, int t, double *);
const double *saved_row(const Run *, int t, int slot);
void head_open(Run *);
double feature_probe(const Layer *query, const Layer *key);
void head_close(Run *);
void transform(Run *, Layer *, int t);
double score(Run *, Layer *, Layer *, int s, MeshValue *);
void pull_scores(const Model *, Layer *, Layer *, double bar,
                 double *dq, double *dz, const double *saved);
void pull_key(const Model *, Layer *, double *dz, double *dk, double *dw);
double ff_refine(int rank, int down, const double *, const double *, int index,
                 MeshInterval bound, int tiled);
void ff(Family, Backend, int r, int down, const double *, const double *, double *);
void ff_back(Family, int r, int down, const double *, const double *,
             const double *, double *, double *, const double *saved);
void linear(const double *, const double *, double *, int in, int out);
void linear_back(const double *, const double *, const double *,
                 double *, double *, int in, int out);
double gelu(double);
double dgelu(double);
double softmax(const double *, int, double *, int target);
void inspect_ffn(const Model *, const Model *);
void ordinary_oracle(void);
void inspect_trained(const Model *, const double *);
int choose(const double *, int, int, double, uint32_t *);
void continuation(Model *, Model *, Backend, double);
void studies(void);
#endif
