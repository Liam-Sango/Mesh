/* Batched CPU evaluation of the Combined graph for the long training run.
 * The explicit oracle and the Mesh reader instead use the scalar reference. */
#ifndef GPT_COMBINED_TRAIN_H
#define GPT_COMBINED_TRAIN_H
#include "images.h"
#include "mass.h"

enum { HELDOUT=1003854, SEED=17, ADAPT=8, PASS=(HELDOUT-1)/T-ADAPT, EPOCHS=4, VALID=4,
       QUERY=216, AXIS=16, LIFT=64, HEADS=9 };
typedef struct {
    double a[T*D], q[T*QUERY], k[T*QUERY], z[T*QUERY], v[T*D], mix[T*D], p[4][T*T];
    Tails tails[4];
    double mid[T*D], b[T*D], pre[T*F], post[T*F], down[T*D];
} BlockTape;
typedef struct {
    double dx[T*D], da[T*D], dq[T*QUERY], dk[T*QUERY], dz[T*QUERY], dv[T*D];
    double dp[T*T], tmp[T*F];
} Adjoint;
typedef struct {
    BlockTape block[L];
    double x[L+1][T*D], y[T*D], scores[T*V], probs[T*V];
    double dots[HEADS][4][T*T], saved[2][T][2*192];
    Adjoint back;
} Tape;

void release_tape(Tape *);
double combined_forward(const Model *, Tape *, const Byte *, int);
void combined_reverse(const Model *, Tape *, const Byte *, int, double *);
#endif
