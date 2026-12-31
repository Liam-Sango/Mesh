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
    Q dt, h;
} Scene;
typedef struct {
    Q p[SITES], v[SITES][4];
} Frame;
typedef struct {
    Q stored, work, bulk, boundary;
} Ledger;

Ledger direct(const Scene *scene, Frame *f, int t);
bool spectra(const Q screen[STEPS], const Q open[STEPS], const Q quiet[STEPS]);
#endif
