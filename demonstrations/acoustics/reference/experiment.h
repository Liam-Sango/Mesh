#ifndef ACOUSTICS_REFERENCE_EXPERIMENT_H
#define ACOUSTICS_REFERENCE_EXPERIMENT_H

#include "exact.h"
#include "strip.h"

/* Two-dimensional ACP data in SI units. Faces follow the strip order. */
enum { WIDTH = 8, HEIGHT = 4, SITES = WIDTH * HEIGHT, TILE = 4, STEPS = 4 };
typedef enum { LINK, RIGID, ZERO, IMP } Face;
typedef struct {
    Q rho, speed, damping, z, mask[2];
    Face face[4];
} Site;
typedef struct {
    Site site[SITES];
    Q dt, h, pulse, table[STEPS];
    int period, phase;
} Scene;
typedef struct {
    Q p[SITES], v[SITES][4];
} Frame;
typedef struct {
    Q stored, work, bulk, boundary;
} Ledger;

Ledger direct(const Scene *scene, Frame *f, int t, Q tone);
typedef struct {
    Q pressure[STEPS], input[STEPS], dt;
} Window;

enum { MAX_HALF = 4 };
typedef struct { Q c[MAX_HALF]; } Poly;
bool spectra(const Window *screen, const Window *open, const Window *quiet);
bool square_bin(const Window *w, int k);
bool weighted_bin(const Window *w, const Window *oracle);
bool preview_check(Poly n, Poly d, int w, Q re, Q im);
bool preview_edges(Poly p, Poly norm);
#endif
