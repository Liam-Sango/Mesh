/* Route process requests by representation. The selector determines the payload encoding even
 * when several encodings share one operation ID. */
#include "specialists/process/process_module.h"

size_t mesh_process_width(int64_t v)
{
    uint64_t x = v < 0 ? (uint64_t)(-(v + 1)) + 1 : (uint64_t)v;
    size_t n = 0;
    while (x) {
        n++;
        x >>= 1;
    }
    return n ? n : 1;
}

static void process_destroy(MeshValue *v)
{
    if (v->meta.kind == MESH_KIND_RECURRENCE &&
        v->meta.layout[MESH_RECURRENCE_ENCODING] == MESH_RECURRENCE_NUMERIC) {
        NumRecurrence *p = v->data.native.payload;
        for (size_t i = 0; i < 2 * p->d; i++)
            mesh_num_clear(v->context, &p->data[i]);
    }
    if (v->meta.kind == MESH_KIND_AUTOMATON && v->meta.layout[MESH_AUTOMATON_WEIGHTED]) {
        WeightedAutomaton *p = v->data.native.payload;
        for (size_t i = 0; i < p->count; i++)
            mesh_num_clear(v->context, &p->data[i]);
    }
    if (v->meta.kind == MESH_KIND_STATS && v->meta.layout[MESH_STATS_NUMERIC]) {
        NumericStats *p = v->data.native.payload;
        for (size_t i = 0; i < 1 + p->d + p->d * p->d; i++)
            mesh_num_clear(v->context, &p->data[i]);
    }
    if (v->meta.kind == MESH_KIND_MARKOV) {
        Markov *p = v->data.native.payload;
        for (size_t i = 0; i < p->n * (p->n + 1); i++)
            mesh_num_clear(v->context, &p->values[i]);
    }
}

MeshApiStatus mesh_process_rational_u64(MeshContext *ctx, uint64_t a, uint64_t b, MeshNum *out)
{
    if (!b)
        return MESH_INVALID;
    MeshNum x = {0}, y = {0};
    MeshApiStatus s = mesh_num_u64(ctx, MESH_DOMAIN_Q, a, &x);
    if (s == MESH_OK)
        s = mesh_num_u64(ctx, MESH_DOMAIN_Q, b, &y);
    if (s == MESH_OK)
        s = mesh_num_div(ctx, MESH_DOMAIN_Q, &x, &y, out);
    mesh_num_clear(ctx, &x);
    mesh_num_clear(ctx, &y);
    return s;
}

size_t mesh_process_uw(uint64_t x)
{
    size_t n = 0;
    while (x) {
        x >>= 1;
        n++;
    }
    return n ? n : 1;
}

static MeshApiStatus process_import(MeshContext *ctx, const char *id, const void *input, size_t size,
                                    MeshValue **out)
{
    if (!strcmp(id, "distribution.markov@1/enclosed-input"))
        return mesh_process_import_enclosed_markov(ctx, input, size, out);
    if (!strcmp(id, "distribution.bernoulli_pgf@1/interval-input"))
        return mesh_process_import_interval_pgf(ctx, input, size, out);
    if (!strcmp(id, "stats.weighted_summary@1/numeric-input"))
        return mesh_process_import_numeric_stats(ctx, input, size, out);
    if (!strcmp(id, "automata.weighted@1/numeric-input"))
        return mesh_process_import_weighted_automaton(ctx, input, size, out);
    if (!strcmp(id, "sequence.linear_recurrence@1/modular-input"))
        return mesh_process_import_mod_recurrence(ctx, input, size, out);
    if (!strcmp(id, "distribution.bernoulli_pgf@1"))
        return mesh_process_import_pgf(ctx, input, size, out);
    if (!strcmp(id, "distribution.markov@1"))
        return mesh_process_import_markov(ctx, input, size, out);
    if (!strcmp(id, "stats.weighted_summary@1"))
        return mesh_process_import_stats(ctx, input, size, out);
    if (!strcmp(id, "graph.dag@1"))
        return mesh_process_import_dag(ctx, input, size, out);
    if (!strcmp(id, "automata.weighted@1"))
        return mesh_process_import_automaton(ctx, input, size, out);
    if (!strcmp(id, "sequence.linear_recurrence@1") && size == sizeof(MeshRecurrenceInput))
        return mesh_process_import_num_recurrence(ctx, input, size, out);
    return mesh_process_import_recurrence(ctx, id, input, size, out);
}

#define R(op, output)                                                                                        \
    {"S30",  "S30.recurrence." op ".v1", "sequence." op,       1,    {MESH_KIND_RECURRENCE, 0, 0},           \
     output, MESH_PRECISION_EXACT,       &mesh_process_module, false}
static const MeshBuiltinRoute routes[] = {
    R("term", MESH_KIND_NUM_Z),
    R("prefix_sum", MESH_KIND_NUM_Z),
    R("advance", MESH_KIND_NUM_VECTOR),
    {"S38",
     "S38.pgf.prefix_pmf.v1",
     "distribution.prefix_pmf",
     1,
     {MESH_KIND_PGF, 0, 0},
     MESH_KIND_NUM_VECTOR,
     MESH_PRECISION_EXACT,
     &mesh_process_module,
     false},
    {"S38",
     "S38.pgf.cdf_prefix.v1",
     "distribution.cdf_prefix",
     1,
     {MESH_KIND_PGF, 0, 0},
     MESH_KIND_NUM_Q,
     MESH_PRECISION_EXACT,
     &mesh_process_module,
     false},
    {"S38",
     "S38.pgf.moments12.v1",
     "distribution.moments12",
     1,
     {MESH_KIND_PGF, 0, 0},
     MESH_KIND_TUPLE,
     MESH_PRECISION_EXACT,
     &mesh_process_module,
     false},
    {"S37",
     "S37.markov.evolve.v1",
     "distribution.evolve",
     1,
     {MESH_KIND_MARKOV, 0, 0},
     MESH_KIND_NUM_VECTOR,
     MESH_PRECISION_EXACT,
     &mesh_process_module,
     false},
    {"S37",
     "S37.markov.expectation.v1",
     "distribution.expectation",
     1,
     {MESH_KIND_MARKOV, 0, 0},
     MESH_KIND_NUM_Q,
     MESH_PRECISION_EXACT,
     &mesh_process_module,
     false},
    {"S37",
     "S37.markov.condition.v1",
     "distribution.condition",
     1,
     {MESH_KIND_MARKOV, 0, 0},
     MESH_KIND_NUM_VECTOR,
     MESH_PRECISION_EXACT,
     &mesh_process_module,
     false},
    {"S39",
     "S39.stats.summarize.v1",
     "stats.summarize",
     1,
     {MESH_KIND_STATS, 0, 0},
     MESH_KIND_STATS,
     MESH_PRECISION_EXACT,
     &mesh_process_module,
     false},
    {"S39",
     "S39.stats.merge.v1",
     "stats.merge",
     2,
     {MESH_KIND_STATS, MESH_KIND_STATS, 0},
     MESH_KIND_STATS,
     MESH_PRECISION_EXACT,
     &mesh_process_module,
     false},
    {"S39",
     "S39.stats.moments12.v1",
     "distribution.moments12",
     1,
     {MESH_KIND_STATS, 0, 0},
     MESH_KIND_TUPLE,
     MESH_PRECISION_EXACT,
     &mesh_process_module,
     false},
    {"S31",
     "S31.dfa.evaluate_word.v1",
     "automata.evaluate_word",
     1,
     {MESH_KIND_AUTOMATON, 0, 0},
     MESH_KIND_NUM_NAT,
     MESH_PRECISION_EXACT,
     &mesh_process_module,
     false},
    {"S31",
     "S31.dfa.total_length.v1",
     "automata.total_length",
     1,
     {MESH_KIND_AUTOMATON, 0, 0},
     MESH_KIND_NUM_NAT,
     MESH_PRECISION_EXACT,
     &mesh_process_module,
     false},
    {"S31",
     "S31.dfa.repeat_word.v1",
     "automata.repeat_word",
     1,
     {MESH_KIND_AUTOMATON, 0, 0},
     MESH_KIND_NUM_NAT,
     MESH_PRECISION_EXACT,
     &mesh_process_module,
     false},
    {"S35",
     "S35.dag.path_total.v1",
     "graph.path_total",
     1,
     {MESH_KIND_DAG, 0, 0},
     MESH_KIND_NUM_NAT,
     MESH_PRECISION_EXACT,
     &mesh_process_module,
     false},
    {"S35",
     "S35.dag.reachability.v1",
     "graph.reachability",
     1,
     {MESH_KIND_DAG, 0, 0},
     MESH_KIND_NUM_BOOL,
     MESH_PRECISION_EXACT,
     &mesh_process_module,
     false},
    {"S35",
     "S35.dag.shortest_path.v1",
     "graph.shortest_path",
     1,
     {MESH_KIND_DAG, 0, 0},
     MESH_KIND_TUPLE,
     MESH_PRECISION_EXACT,
     &mesh_process_module,
     false},
};

MeshApiStatus mesh_process_probe(const MeshBuiltinRoute *r, const MeshMetadata *const *in,
                                 const MeshRequest *req, MeshMetadata *out, MeshApiBound *b)
{
    switch (r->inputs[0]) {
    case MESH_KIND_PGF:
        return mesh_process_probe_pgf(r, in, req, out, b);
    case MESH_KIND_STATS:
        return mesh_process_probe_stats(r, in, req, out, b);
    case MESH_KIND_AUTOMATON:
        return mesh_process_probe_automaton(r, in, req, out, b);
    case MESH_KIND_DAG:
        return mesh_process_probe_dag(r, in, req, out, b);
    case MESH_KIND_RECURRENCE:
        return mesh_process_probe_recurrence(r, in, req, out, b);
    case MESH_KIND_MARKOV:
        return mesh_process_probe_markov(r, in[0], req, out, b);
    default:
        return MESH_UNSUPPORTED;
    }
}

bool mesh_process_plus(int64_t a, int64_t b, int64_t *o)
{
    if ((b > 0 && a > INT64_MAX - b) || (b < 0 && a < INT64_MIN - b))
        return false;
    *o = a + b;
    return true;
}

bool mesh_process_times(int64_t a, int64_t b, int64_t *o)
{
    if (!a || !b) {
        *o = 0;
        return true;
    }
    if (a == INT64_MIN || b == INT64_MIN)
        return false;
    uint64_t x = a < 0 ? (uint64_t)-a : (uint64_t)a, y = b < 0 ? (uint64_t)-b : (uint64_t)b;
    if (x > (uint64_t)INT64_MAX / y)
        return false;
    int64_t z = (int64_t)(x * y);
    *o = ((a < 0) != (b < 0)) ? -z : z;
    return true;
}

void mesh_process_clear_nums(MeshContext *ctx, MeshNum *v, size_t n)
{
    for (size_t i = 0; i < n; i++)
        mesh_num_clear(ctx, &v[i]);
}

MeshApiStatus mesh_process_nmatmul_rows(MeshContext *ctx, MeshDomain domain, const MeshNum *a,
                                        const MeshNum *b, MeshNum *out, size_t rows, size_t n)
{
    for (size_t i = 0; i < rows; i++)
        for (size_t j = 0; j < n; j++) {
            MeshNum sum = {0};
            MeshApiStatus s =
                domain == MESH_DOMAIN_MINPLUS
                    ? mesh_num_import(ctx, domain, &(MeshNumberInput){.positive_infinity = true}, &sum)
                    : mesh_num_i64(ctx, domain, 0, &sum);
            for (size_t k = 0; s == MESH_OK && k < n; k++) {
                MeshNum term = {0}, z = {0};
                s = mesh_num_mul(ctx, domain, &a[i * n + k], &b[k * n + j], &term);
                if (s == MESH_OK)
                    s = mesh_num_add(ctx, domain, &sum, &term, &z);
                mesh_num_clear(ctx, &term);
                mesh_num_clear(ctx, &sum);
                sum = z;
            }
            if (s != MESH_OK) {
                mesh_num_clear(ctx, &sum);
                return s;
            }
            out[i * n + j] = sum;
        }
    return MESH_OK;
}

MeshApiStatus mesh_process_nmatmul(MeshContext *ctx, MeshDomain domain, const MeshNum *a, const MeshNum *b,
                                   MeshNum *out, size_t n)
{
    return mesh_process_nmatmul_rows(ctx, domain, a, b, out, n, n);
}

static MeshApiStatus process_run(MeshContext *ctx, const MeshBuiltinRoute *r, const MeshValue *const *in,
                                 const MeshRequest *req, MeshValue **out)
{
    if (r->inputs[0] == MESH_KIND_PGF)
        return mesh_process_run_pgf(ctx, r, in, req, out);
    if (r->inputs[0] == MESH_KIND_MARKOV)
        return mesh_process_run_markov(ctx, r, in, req, out);
    if (r->inputs[0] == MESH_KIND_STATS && in[0]->meta.layout[MESH_STATS_NUMERIC])
        return mesh_process_run_numeric_stats(ctx, r, in, req, out);
    if (r->inputs[0] == MESH_KIND_STATS)
        return mesh_process_run_stats(ctx, r, in, req, out);
    if (r->inputs[0] == MESH_KIND_AUTOMATON && in[0]->meta.layout[MESH_AUTOMATON_WEIGHTED])
        return mesh_process_run_weighted_automaton(ctx, r, in, req, out);
    if (r->inputs[0] == MESH_KIND_AUTOMATON)
        return mesh_process_run_automaton(ctx, r, in, req, out);
    if (r->inputs[0] == MESH_KIND_DAG)
        return mesh_process_run_dag(ctx, r, in, req, out);
    if (r->inputs[0] == MESH_KIND_RECURRENCE)
        return mesh_process_run_recurrence(ctx, r, in, req, out);
    return MESH_UNSUPPORTED;
}

const MeshNativeModule mesh_process_module = {routes,         sizeof routes / sizeof routes[0],
                                              process_import, mesh_process_probe,
                                              process_run,    NULL,
                                              NULL,           process_destroy, NULL};
