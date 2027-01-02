/* Fixed Shakespeare interoperability experiment. Private to the C reference. */
#ifndef GPT_ROUNDTRIP_H
#define GPT_ROUNDTRIP_H
#include "../numeric.h"

enum { WEIGHTS=493248, SIZE=1115394, SPLIT=1003854, SEED=17,
       ADAPT=8, PASS=(SPLIT-1)/T-ADAPT, EPOCHS=4, VALID=4 };
typedef unsigned char Byte;
typedef struct {
    double a[T*D], q[T*D], k[T*D], v[T*D], mix[T*D], p[4][T*T];
    double mid[T*D], b[T*D], pre[T*F], post[T*F], down[T*D];
} BlockTape;
typedef struct {
    BlockTape block[L];
    double x[L+1][T*D], y[T*D], scores[T*V], probs[T*V];
} Tape;
/* Override only the two first-block maps. All other host operations,
 * including the residual after the second store, use the same schedule. */
typedef struct {
    void (*apply)(int down, const double *w, const double *x, double *y, int n);
    void (*pull)(int down, const double *w, const double *x, const double *dy,
                 double *dx, double *dw, int n);
} Maps;
extern const Maps dense;
double decode(const Maps *, const Model *, Tape *, const Byte *, int start, int n, int labels);
void gradient(const Maps *, const Model *, const Tape *, const Byte *, int n, double *);
Byte *corpus(const char *);
void write_model(const char *, const Model *, int packed);
Model *read_model(const char *, int packed);
void separate_files(char **paths, int n);
void profile(void);
void report_usage(void);
#endif
