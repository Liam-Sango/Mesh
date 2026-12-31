#ifndef ACOUSTICS_REFERENCE_STRIP_H
#define ACOUSTICS_REFERENCE_STRIP_H

#include <mesh/formats/arithmetic.h>

/* Fixed fixtures. Each output row has its own contiguous group of
 * operand columns. This keeps even coincident face taps distinct. */
enum { CENTER, HISTORY, WEST, EAST, SOUTH, NORTH, BELOW, ABOVE, DRIVE, LANES };
enum { MAX_WIDTH = 1024, MAX_INPUT = MAX_WIDTH * LANES };

typedef int64_t Row[MAX_WIDTH][LANES];
typedef struct {
    MeshNumberInput values[MAX_INPUT];
    uint32_t limbs[MAX_INPUT][2];
    size_t offsets[MAX_WIDTH + 1], columns[MAX_INPUT];
    Row row;
} Scratch;

bool strip_matrix(MeshContext *ctx, Scratch *s, size_t width, MeshValue **out);
bool strip_apply(MeshContext *ctx, Scratch *s, size_t width, const MeshValue *matrix,
                 int64_t *next);

#endif
