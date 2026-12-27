# mesh/formats/process.h

[Types and constants](index.md) · [Public API](../api/index.md)

## MeshRecurrenceI64Input

sequence.linear_recurrence@1 accepts either recurrence descriptor by size.
For order d, supply d coefficients and d initial terms. The recurrence is
`a[n+d] = sum_j coefficients[j] * a[n+j]`. Queries term, prefix_sum and
advance take U64 n. The prefix excludes a[n].

```c
typedef struct {
    size_t order;
    const int64_t *coefficients;
    const int64_t *initial;
} MeshRecurrenceI64Input;
```

## MeshRecurrenceInput

Use Z, Q, GF2 or INTERVAL for sequence.linear_recurrence@1.
Both arrays have order entries.
Coefficient j multiplies a[n+j] when computing a[n+order].

```c
typedef struct {
    MeshDomain domain;
    size_t order;
    const MeshNumberInput *coefficients, *initial;
} MeshRecurrenceInput;
```

## MeshModularRecurrenceInput

selector sequence.linear_recurrence@1/modular-input; all residues must be
smaller than modulus, which must be at least 2.

```c
typedef struct {
    size_t order;
    uint64_t modulus;
    const uint64_t *coefficients, *initial;
} MeshModularRecurrenceInput;
```

## MeshDagEdge

Vertices 0..vertex_count-1 are in topological order. Edges are sorted by
source, with from < to; duplicate edges denote distinct paths.

```c
typedef struct { size_t from, to; int64_t weight; } MeshDagEdge;
```

## MeshDagInput

Single-source, single-sink graph.dag@1 with edge_count edges. Query path_total,
shortest_path or reachability.

```c
typedef struct {
    size_t vertex_count, edge_count, source, sink;
    const MeshDagEdge *edges;
} MeshDagInput;
```

## MeshDeterministicAutomatonInput

For automata.weighted@1, `transition[symbol * states + state]` gives the
destination. Accept flags are zero or one and state IDs are indices.
evaluate_word takes U64_LIST word. repeat_word adds U64 repeat.
total_length takes U64 length and counts accepting runs in NAT.

```c
typedef struct {
    size_t states, alphabet, start;
    const size_t *transition;
    const uint8_t *accept;
} MeshDeterministicAutomatonInput;
```

## MeshWeightedAutomatonInput

selector automata.weighted@1/numeric-input; start/end are length states,
transitions are symbol-major, then row-major matrices. Domains are BOOL,
NAT, nonnegative Q, and MINPLUS (finite rationals or positive infinity).
NAT totals count accepting runs; they count distinct words only for an
unambiguous automaton. Zero repetitions and length zero use the identity.

```c
typedef struct {
    MeshDomain domain;
    size_t states, alphabet;
    const MeshNumberInput *start, *end, *transitions;
} MeshWeightedAutomatonInput;
```

## MeshStatsInput

stats.weighted_summary@1 aggregates integer rows in group-major order.
Each row has dimensions entries. A zero weight or repeat count contributes
nothing. Query summarize, merge or moments12.

```c
typedef struct {
    size_t dimensions, groups;
    const int64_t *rows;
    const uint64_t *weights, *repeats;
} MeshStatsInput;
```

## MeshNumericStatsInput

selector stats.weighted_summary@1/numeric-input. Rational or interval
rows and weights; repeat counts are explicit, never expanded.

```c
typedef struct {
    MeshDomain domain;
    size_t dimensions, groups;
    const MeshNumberInput *rows, *weights;
    const uint64_t *repeats;
} MeshNumericStatsInput;
```

## MeshMarkovRationalInput

distribution.markov@1 uses nonnegative numerators and positive denominators.
The initial distribution and each row of the row-major transition matrix sum to
one. The /enclosed-input selector verifies these sums before enclosing the entries.
evolve takes U64 steps. expectation also takes U64_LIST numerators, denominators
and optional negative (0/1 signs). condition takes U64_LIST indices and optional
U64 steps (default zero).

```c
typedef struct {
    size_t states;
    const uint64_t *initial_numerators, *initial_denominators;
    const uint64_t *transition_numerators, *transition_denominators;
} MeshMarkovRationalInput;
```

## MeshBernoulliGroup

Repeat independent trials with a common rational probability in [0,1] and positive denominator.

```c
typedef struct { uint64_t repeat, numerator, denominator; } MeshBernoulliGroup;
```

## MeshBernoulliPgfInput

distribution.bernoulli_pgf@1 represents the total number of successes across
groups in exact Q. The queries prefix_pmf and cdf_prefix take an inclusive U64 k.
moments12 returns the mean and population variance.

```c
typedef struct { size_t groups; const MeshBernoulliGroup *group; } MeshBernoulliPgfInput;
```

## MeshBernoulliIntervalGroup

Repeat independent trials with probability enclosed in a subinterval of [0,1].

```c
typedef struct { uint64_t repeat; MeshInterval probability; } MeshBernoulliIntervalGroup;
```

## MeshBernoulliIntervalPgfInput

Use distribution.bernoulli_pgf@1/interval-input for enclosed probabilities.

```c
typedef struct { size_t groups; const MeshBernoulliIntervalGroup *group; } MeshBernoulliIntervalPgfInput;
```
