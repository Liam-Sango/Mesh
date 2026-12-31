#ifndef ACOUSTICS_REFERENCE_CASES_H
#define ACOUSTICS_REFERENCE_CASES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Fixed reference fixtures only. Every pressure has denominator 8^step. */
enum { TAPE = 3, MAX_TILE = 64, STEPS = 10, MAX_DIM = 2 * MAX_TILE + TAPE };

typedef struct {
    int loss, wall, west, east, south, north, gain;
} Cell;

typedef struct {
    const char *name;
    size_t x, y, repeat_x, repeat_y;
    int drive[TAPE];
    bool mixed, channel;
} Case;

typedef struct {
    size_t nx, ny;
    Cell *medium;
    int64_t *now, *past;
} Grid;

bool initialize(const Case *c, Grid *g);
void advance_dense(Grid *g, int64_t source);
void release_grid(Grid *g);

#endif
