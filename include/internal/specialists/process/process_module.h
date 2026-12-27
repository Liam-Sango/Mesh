#ifndef MESH_INTERNAL_PROCESS_MODULE_H
#define MESH_INTERNAL_PROCESS_MODULE_H

/* The recurrence, automaton and statistics formats each have multiple scalar encodings. Select
 * the encoding before interpreting a payload or estimating its arithmetic. */

#include "core/visibility.h"
#include "api/native.h"
#include "core/numeric.h"
#include "core/vector.h"
#include <mesh/formats/process.h>
#include <string.h>
#include <limits.h>

/* Layout indices are local to the indicated kind. Zero-filled recurrence
 * metadata selects the checked integer implementation. */
enum { MESH_RECURRENCE_ORDER = 0, MESH_RECURRENCE_ENCODING = 1 };
enum { MESH_AUTOMATON_STATES = 0, MESH_AUTOMATON_ALPHABET = 1, MESH_AUTOMATON_WEIGHTED = 2 };
enum { MESH_DAG_VERTICES = 0, MESH_DAG_EDGES = 1, MESH_DAG_SOURCES = 2, MESH_DAG_SINKS = 3 };
enum { MESH_STATS_DIMENSIONS = 0, MESH_STATS_NUMERIC = 1 };
enum { MESH_RECURRENCE_I64 = 0, MESH_RECURRENCE_NUMERIC = 1, MESH_RECURRENCE_MODULAR = 2 };

typedef struct {
    size_t d;
    bool generic;
    MeshDomain domain;
    int64_t data[];
} Recurrence;

typedef struct {
    size_t d;
    bool generic;
    MeshDomain domain;
    MeshNum data[];
} NumRecurrence;

typedef struct {
    size_t d;
    bool generic;
    MeshDomain domain;
    uint64_t modulus, data[];
} ModRecurrence;

typedef struct {
    size_t vertices, edges, source, sink;
    MeshDagEdge data[];
} Dag;

typedef struct {
    size_t states, alphabet, start;
    size_t data[];
} Automaton;

typedef struct {
    size_t n, alphabet, count;
    MeshDomain domain;
    MeshNum data[];
} WeightedAutomaton;

typedef struct {
    size_t d;
    int64_t data[];
} Stats;

typedef struct {
    size_t d;
    MeshDomain domain;
    MeshNum data[];
} NumericStats;

typedef struct {
    size_t n;
    MeshNum values[];
} Markov;

enum { MARKOV_INITIAL_DENOMINATOR = 2, MARKOV_TRANSITION_DENOMINATOR = 3 };

typedef struct {
    size_t squares, row_products, workspace;
} MarkovSchedule;

typedef struct {
    size_t groups;
    MeshBernoulliGroup data[];
} Pgf;

enum { PGF_GROUPS, PGF_RANDOM_TRIALS, PGF_INTERVAL_MODE, PGF_CERTAIN_SUCCESSES };

typedef struct {
    size_t groups;
    MeshBernoulliIntervalGroup data[];
} IntervalPgf;

/* Private interface between the module dispatcher and its kernels. */
MESH_PRIVATE size_t mesh_process_width(int64_t v);
MESH_PRIVATE MeshApiStatus mesh_process_import_recurrence(MeshContext *ctx, const char *id, const void *input,
                                                          size_t size, MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_process_import_num_recurrence(MeshContext *ctx, const void *input,
                                                              size_t size, MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_process_import_mod_recurrence(MeshContext *ctx, const void *input,
                                                              size_t size, MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_process_import_dag(MeshContext *ctx, const void *input, size_t size,
                                                   MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_process_import_automaton(MeshContext *ctx, const void *input, size_t size,
                                                         MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_process_import_weighted_automaton(MeshContext *ctx, const void *input,
                                                                  size_t size, MeshValue **out);
MESH_PRIVATE bool mesh_process_stats_size(size_t d, size_t *count, size_t *bytes);
MESH_PRIVATE MeshApiStatus mesh_process_import_stats(MeshContext *ctx, const void *input, size_t size,
                                                     MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_process_import_numeric_stats(MeshContext *ctx, const void *input, size_t size,
                                                             MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_process_rational_u64(MeshContext *ctx, uint64_t a, uint64_t b, MeshNum *out);
MESH_PRIVATE size_t mesh_process_uw(uint64_t x);
MESH_PRIVATE MeshApiStatus mesh_process_import_markov(MeshContext *ctx, const void *input, size_t size,
                                                      MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_process_import_enclosed_markov(MeshContext *ctx, const void *input,
                                                               size_t size, MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_process_import_pgf(MeshContext *ctx, const void *input, size_t size,
                                                   MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_process_import_interval_pgf(MeshContext *ctx, const void *input, size_t size,
                                                            MeshValue **out);
MESH_PRIVATE size_t mesh_process_pgf_active_prefix(const MeshMetadata *meta, size_t length);
MESH_PRIVATE bool mesh_process_pgf_prefix_covers_support(const MeshMetadata *meta, size_t active_length);
MESH_PRIVATE MeshApiStatus mesh_process_probe_markov(const MeshBuiltinRoute *route, const MeshMetadata *input,
                                                     const MeshRequest *request, MeshMetadata *out,
                                                     MeshApiBound *bound);
MESH_PRIVATE MeshApiStatus mesh_process_probe(const MeshBuiltinRoute *r, const MeshMetadata *const *in,
                                              const MeshRequest *req, MeshMetadata *out, MeshApiBound *b);
MESH_PRIVATE bool mesh_process_plus(int64_t a, int64_t b, int64_t *o);
MESH_PRIVATE bool mesh_process_times(int64_t a, int64_t b, int64_t *o);
MESH_PRIVATE bool mesh_process_product(const int64_t *a, const int64_t *b, int64_t *c, size_t d);
MESH_PRIVATE void mesh_process_clear_nums(MeshContext *ctx, MeshNum *v, size_t n);
MESH_PRIVATE MeshApiStatus mesh_process_nmatmul_rows(MeshContext *ctx, MeshDomain domain, const MeshNum *a,
                                                     const MeshNum *b, MeshNum *out, size_t rows, size_t n);
MESH_PRIVATE MeshApiStatus mesh_process_nmatmul(MeshContext *ctx, MeshDomain domain, const MeshNum *a,
                                                const MeshNum *b, MeshNum *out, size_t n);
MESH_PRIVATE MeshApiStatus mesh_process_run_weighted_automaton(MeshContext *ctx, const MeshBuiltinRoute *r,
                                                               const MeshValue *const *in,
                                                               const MeshRequest *req, MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_process_run_mod_recurrence(MeshContext *ctx, const MeshBuiltinRoute *r,
                                                           const MeshValue *const *in, const MeshRequest *req,
                                                           MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_process_run_num_recurrence(MeshContext *ctx, const MeshBuiltinRoute *r,
                                                           const MeshValue *const *in, const MeshRequest *req,
                                                           MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_process_run_pgf(MeshContext *ctx, const MeshBuiltinRoute *r,
                                                const MeshValue *const *in, const MeshRequest *req,
                                                MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_process_run_markov(MeshContext *ctx, const MeshBuiltinRoute *r,
                                                   const MeshValue *const *in, const MeshRequest *req,
                                                   MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_process_run_numeric_stats(MeshContext *ctx, const MeshBuiltinRoute *r,
                                                          const MeshValue *const *in, const MeshRequest *req,
                                                          MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_process_run_stats(MeshContext *ctx, const MeshBuiltinRoute *r,
                                                  const MeshValue *const *in, const MeshRequest *req,
                                                  MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_process_run_automaton(MeshContext *ctx, const MeshBuiltinRoute *r,
                                                      const MeshValue *const *in, const MeshRequest *req,
                                                      MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_process_run_dag(MeshContext *ctx, const MeshBuiltinRoute *r,
                                                const MeshValue *const *in, const MeshRequest *req,
                                                MeshValue **out);

/* Dispatch only after matching the registered operand kind. The concrete
 * input encoding determines which bounds and payload accessors are valid. */
MESH_PRIVATE MeshApiStatus mesh_process_probe_pgf(const MeshBuiltinRoute *r, const MeshMetadata *const *in,
                                                  const MeshRequest *req, MeshMetadata *out, MeshApiBound *b);
MESH_PRIVATE MeshApiStatus mesh_process_probe_stats(const MeshBuiltinRoute *r, const MeshMetadata *const *in,
                                                    const MeshRequest *req, MeshMetadata *out,
                                                    MeshApiBound *b);
MESH_PRIVATE MeshApiStatus mesh_process_probe_automaton(const MeshBuiltinRoute *r,
                                                        const MeshMetadata *const *in, const MeshRequest *req,
                                                        MeshMetadata *out, MeshApiBound *b);
MESH_PRIVATE MeshApiStatus mesh_process_probe_dag(const MeshBuiltinRoute *r, const MeshMetadata *const *in,
                                                  const MeshRequest *req, MeshMetadata *out, MeshApiBound *b);
MESH_PRIVATE MeshApiStatus mesh_process_probe_recurrence(const MeshBuiltinRoute *r,
                                                         const MeshMetadata *const *in,
                                                         const MeshRequest *req, MeshMetadata *out,
                                                         MeshApiBound *b);
MESH_PRIVATE MeshApiStatus mesh_process_run_recurrence(MeshContext *ctx, const MeshBuiltinRoute *r,
                                                       const MeshValue *const *in, const MeshRequest *req,
                                                       MeshValue **out);

#endif
