#ifndef GPT_ROUNDTRIP_EXPANDED_H
#define GPT_ROUNDTRIP_EXPANDED_H

#include <stdint.h>

enum { EXPANDED_WIDTH = 65536 };
typedef struct {
    double input[64];
    double features[EXPANDED_WIDTH];
} ExpandedQuery;

typedef struct {
    uint64_t query_lifts, key_lifts, scores, map_stores;
    uint64_t score_wider, score_refinements, map_refinements;
} ExpandedCounts;

/* Each score pairs all 16^4 features. The workspace is reusable across a
 * query's causal row. The evaluators assume round-to-nearest-even, finite
 * post-tanh scores' inputs in [-1,1], finite map activations, and finite
 * binary32 weights. Stores outside the finite binary32 range return NaN. */
void expanded_prepare(ExpandedQuery *query, const double *input);
double expanded_prepared_score(const ExpandedQuery *query, const double *key,
                               const double *factors);
double expanded_score(const double *query, const double *key, const double *factors);
void expanded_map(int down, const double *w, const double *x, double *y);

/* Cumulative work for the calling thread. */
ExpandedCounts expanded_counts(void);

#endif
