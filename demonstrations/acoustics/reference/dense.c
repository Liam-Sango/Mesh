/* The oracle walks every physical cell. Only fixture generation knows the
 * proposed period. The step reads neither the tile nor its sparse matrix. */
#include "cases.h"

#include <stdlib.h>

void release_grid(Grid *g)
{
    free(g->now);
    free(g->past);
    free(g->medium);
    *g = (Grid){0};
}

bool initialize(const Case *c, Grid *g)
{
    g->nx = c->x * c->repeat_x;
    g->ny = c->y * c->repeat_y;
    const size_t count = g->nx * g->ny;
    g->now = calloc(count, sizeof *g->now);
    g->past = calloc(count, sizeof *g->past);
    g->medium = calloc(count, sizeof *g->medium);
    if (!g->now || !g->past || !g->medium) {
        release_grid(g);
        return false;
    }
    for (size_t y = 0; y < g->ny; ++y) {
        for (size_t x = 0; x < g->nx; ++x) {
            const size_t i = y * g->nx + x;
            const size_t a = x % c->x, b = y % c->y;
            const int horizontal = 1 + (c->mixed && b == 1);
            const int vertical = 1 + (c->mixed && a == 1);
            const int loss = c->mixed && a == 0 && b != 0;
            /* Rigid bottom, fixed-zero exterior at the top. */
            const bool bottom = c->channel && y == 0;
            const bool top = c->channel && y + 1 == g->ny;
            g->medium[i] = (Cell){loss, top ? vertical : 0, horizontal, horizontal,
                                  bottom ? 0 : vertical, top ? 0 : vertical, !a && !b};
            g->now[i] = c->mixed && a == 0 && b == 1;
            g->past[i] = -(int)(c->mixed && a + 1 == c->x && b == 0);
        }
    }
    return true;
}

void advance_dense(Grid *g, int64_t source)
{
    for (size_t y = 0; y < g->ny; ++y) {
        for (size_t x = 0; x < g->nx; ++x) {
            const size_t i = y * g->nx + x;
            const Cell c = g->medium[i];
            const int64_t u = g->now[i], v = g->past[i];
            const int64_t left = g->now[x ? i - 1 : i + g->nx - 1];
            const int64_t right = g->now[x + 1 == g->nx ? i + 1 - g->nx : i + 1];
            const int64_t below = g->now[y ? i - g->nx : (g->ny - 1) * g->nx + x];
            const int64_t above = g->now[y + 1 == g->ny ? x : i + g->nx];
            const int64_t flux = c.west * (left - u) + c.east * (right - u) +
                                 c.south * (below - u) + c.north * (above - u) - c.wall * u;
            /* Overwrite past only after its one local read. */
            g->past[i] = 8 * (2 * u - v + c.gain * source) + flux - 2 * c.loss * (u - v);
        }
    }
    int64_t *old = g->now;
    g->now = g->past;
    g->past = old;
    for (size_t i = 0; i < g->nx * g->ny; ++i)
        g->past[i] *= 8;
}
