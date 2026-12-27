#ifndef MESH_FORMATS_PROCESS_H
#define MESH_FORMATS_PROCESS_H
#include <mesh/formats/arithmetic.h>

/** sequence.linear_recurrence@1 accepts either recurrence descriptor by size.
 * For order d, supply d coefficients and d initial terms. The recurrence is
 * `a[n+d] = sum_j coefficients[j] * a[n+j]`. Queries term, prefix_sum and
 * advance take U64 n. The prefix excludes a[n]. */
typedef struct {
    size_t order;
    const int64_t *coefficients;
    const int64_t *initial;
} MeshRecurrenceI64Input;
/** Use Z, Q, GF2 or INTERVAL for sequence.linear_recurrence@1.
 * Both arrays have order entries.
 * Coefficient j multiplies a[n+j] when computing a[n+order]. */
typedef struct {
    MeshDomain domain;
    size_t order;
    const MeshNumberInput *coefficients, *initial;
} MeshRecurrenceInput;
/* selector sequence.linear_recurrence@1/modular-input; all residues must be
 * smaller than modulus, which must be at least 2. */
typedef struct {
    size_t order;
    uint64_t modulus;
    const uint64_t *coefficients, *initial;
} MeshModularRecurrenceInput;
/* Vertices 0..vertex_count-1 are in topological order. Edges are sorted by
 * source, with from < to; duplicate edges denote distinct paths. */
typedef struct { size_t from, to; int64_t weight; } MeshDagEdge;
/** Single-source, single-sink graph.dag@1 with edge_count edges. Query path_total,
 * shortest_path or reachability. */
typedef struct {
    size_t vertex_count, edge_count, source, sink;
    const MeshDagEdge *edges;
} MeshDagInput;
/** For automata.weighted@1, `transition[symbol * states + state]` gives the
 * destination. Accept flags are zero or one and state IDs are indices.
 * evaluate_word takes U64_LIST word. repeat_word adds U64 repeat.
 * total_length takes U64 length and counts accepting runs in NAT. */
typedef struct {
    size_t states, alphabet, start;
    const size_t *transition;
    const uint8_t *accept;
} MeshDeterministicAutomatonInput;
/* selector automata.weighted@1/numeric-input; start/end are length states,
 * transitions are symbol-major, then row-major matrices. Domains are BOOL,
 * NAT, nonnegative Q, and MINPLUS (finite rationals or positive infinity).
 * NAT totals count accepting runs; they count distinct words only for an
 * unambiguous automaton. Zero repetitions and length zero use the identity. */
typedef struct {
    MeshDomain domain;
    size_t states, alphabet;
    const MeshNumberInput *start, *end, *transitions;
} MeshWeightedAutomatonInput;
/** stats.weighted_summary@1 aggregates integer rows in group-major order.
 * Each row has dimensions entries. A zero weight or repeat count contributes
 * nothing. Query summarize, merge or moments12. */
typedef struct {
    size_t dimensions, groups;
    const int64_t *rows;
    const uint64_t *weights, *repeats;
} MeshStatsInput;
/* selector stats.weighted_summary@1/numeric-input. Rational or interval
 * rows and weights; repeat counts are explicit, never expanded. */
typedef struct {
    MeshDomain domain;
    size_t dimensions, groups;
    const MeshNumberInput *rows, *weights;
    const uint64_t *repeats;
} MeshNumericStatsInput;
/** distribution.markov@1 uses nonnegative numerators and positive denominators.
 * The initial distribution and each row of the row-major transition matrix sum to
 * one. The /enclosed-input selector verifies these sums before enclosing the entries.
 * evolve takes U64 steps. expectation also takes U64_LIST numerators, denominators
 * and optional negative (0/1 signs). condition takes U64_LIST indices and optional
 * U64 steps (default zero). */
typedef struct {
    size_t states;
    const uint64_t *initial_numerators, *initial_denominators;
    const uint64_t *transition_numerators, *transition_denominators;
} MeshMarkovRationalInput;
/** Repeat independent trials with a common rational probability in [0,1] and positive denominator. */
typedef struct { uint64_t repeat, numerator, denominator; } MeshBernoulliGroup;
/** distribution.bernoulli_pgf@1 represents the total number of successes across
 * groups in exact Q. The queries prefix_pmf and cdf_prefix take an inclusive U64 k.
 * moments12 returns the mean and population variance. */
typedef struct { size_t groups; const MeshBernoulliGroup *group; } MeshBernoulliPgfInput;
/** Repeat independent trials with probability enclosed in a subinterval of [0,1]. */
typedef struct { uint64_t repeat; MeshInterval probability; } MeshBernoulliIntervalGroup;
/** Use distribution.bernoulli_pgf@1/interval-input for enclosed probabilities. */
typedef struct { size_t groups; const MeshBernoulliIntervalGroup *group; } MeshBernoulliIntervalPgfInput;
#endif
