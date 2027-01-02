/* Project-local, context-scoped Mesh operations for the schedule witness.
 * The binary64 centre is a tape value. Only the endpoints certify a store. */
#ifndef GPT_TILES_H
#define GPT_TILES_H
#include "core.h"

typedef struct { double x, lo, hi; } Cell;
typedef enum { UP_MAP, DOWN_MAP, CAUSAL_ROW } Operation;
enum { MID = 192, K = 64, AXES = 4 };

void tiles_register(void);
MeshValue *tile_weights(Operation op, int rank, const double *w);
MeshBlob tile_execute(Operation op, int extent, const MeshValue *weights, const Cell *input);
MeshBlob tile_planned(MeshPlan **, Operation, int, const MeshValue *, const Cell *);
int tile_compatible(Operation op, int extent, const MeshValue *weights, const Cell *input);
void tile_points(Cell *out, const double *in, int count);

#endif
