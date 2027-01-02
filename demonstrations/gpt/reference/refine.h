#ifndef GPT_REFINE_H
#define GPT_REFINE_H

#include <mesh/mesh.h>
#include <stddef.h>

/* Serial diagnostic counters, one outcome per valid route. Slots 0,1,2 are
 * the scaled score, rank-two up and rank-two down map respectively. */
typedef struct { size_t direct, wider, exact, refused; } RefineCounts;
extern RefineCounts refine_counts[3];

/* Scale finite endpoints from the unscaled causal tile, rounding out. */
MeshInterval score_box(double lo, double hi);

/* Precondition: box encloses the specified scalar, from the same checkpoint
 * and inputs. Success returns binary32 exactly widened, failure returns NAN.
 * A caller must reject nonfinite results before committing any state.
 * Score uses q[64], k[64], A[1024] and a box scaled by 1/256.
 * Map uses w[832], down=0 for 96->384 or down=1 for 384->96. */
double refine_score(const double *q, const double *k, const double *A, MeshInterval box);
double refine_map(int down, const double *w, const double *x, int index, MeshInterval box);
void refine_checks(void);

#endif
