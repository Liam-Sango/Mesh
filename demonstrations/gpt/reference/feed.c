/* A term is A[c,a] followed by B[e,b], acting on a by b.
 * The down map has independently learned factors. */
#include "core.h"

typedef struct { int a,b,c,e; } Shape;

static Shape dims(int down)
{
    return down ? (Shape){16,24,8,12} : (Shape){8,12,16,24};
}

/* A cancellation at exact zero can span multiple binary32 cells.
 * The eighth-grid sweep has a separate exact integer certificate.
 * The learned path must certify the cell or stop. */
static int64_t eighth(double x)
{
    CHECK(fabs(x)<=4 && x*8==trunc(x*8));
    return (int64_t)(x*8);
}

static double refine(Shape d, int rank, const double *w, const double *x,
                     int u, int v, MeshInterval bound)
{
    int64_t t=0;
    for (int r=0; r<rank; ++r)
        for (int i=0; i<d.a; ++i)
            for (int j=0; j<d.b; ++j)
                t += eighth(w[r*416+u*d.a+i]) *
                     eighth(w[r*416+d.a*d.c+v*d.b+j]) * eighth(x[i*d.b+j]);
    double exact=t/512.0;
    CHECK(bound.lower<=exact && exact<=bound.upper);
    ++meter.refined;
    return (float)exact;
}

static void mesh_map(Shape d, int rank, const double *w, const double *x, double *y)
{
    /* X = sum_i e_i (row i)^T. Preserve all rows, including zero rows. */
    double rows[16*40] = {0};
    for (int i = 0; i < d.a; ++i) {
        double *term = rows + i*(d.a+d.b);
        term[i] = 1;
        memcpy(term+d.a, x+i*d.b, d.b*sizeof(double));
    }
    const uint64_t in[] = {d.a,d.b}, out[] = {d.c,d.e};
    MeshValue *op = matrix(w, 2, rank, out, in), *input = cp(rows, 2, d.a, in);
    MeshValue *result = apply(op, input);
    for (int i = 0; i < d.c; ++i)
        for (int j = 0; j < d.e; ++j) {
            uint64_t at[] = {i,j};
            MeshInterval bound = entry(result, 2, at);
            y[i*d.e+j] = fits_cell(bound) ? certified(bound)
                                           : refine(d,rank,w,x,i,j,bound);
        }
    mesh_value_release(result);
    mesh_value_release(input);
    mesh_value_release(op);
}

void ff(Family f, Backend mode, int rank, int down, const double *w,
        const double *x, double *y)
{
    Shape d = dims(down);
    int a=d.a, b=d.b, c=d.c, e=d.e;
    if (f != STRUCTURED) {
        linear(w, x, y, a*b, c*e);
        return;
    }
    CHECK(rank >= 1 && rank <= MAXR);
    if (mode == COMPACT) {
        mesh_map(d, rank, w, x, y);
        return;
    }
    for (int u = 0; u < c; ++u)
        for (int v = 0; v < e; ++v) {
            long double value = 0;
            for (int i = 0; i < a; ++i)
                for (int j = 0; j < b; ++j) {
                    long double entry_w = 0;
                    for (int r = 0; r < rank; ++r) {
                        const double *A = w+r*416, *B = A+c*a;
                        entry_w += (long double)A[u*a+i] * B[v*b+j];
                    }
                    value += entry_w * x[i*b+j];
                }
            y[u*e+v] = mode == DENSE ? (float)value : (double)value;
        }
}

/* Differentiate the smaller intermediate. The two loops correspond to
 * A (X B^T) on expansion and (A X) B^T on contraction. */
void ff_back(Family f, int rank, int down, const double *w, const double *x,
             const double *dy, double *dx, double *dw)
{
    Shape d = dims(down);
    int a=d.a, b=d.b, c=d.c, e=d.e;
    if (f != STRUCTURED) {
        linear_back(w, x, dy, dx, dw, a*b, c*e);
        return;
    }
    for (int r = 0; r < rank; ++r) {
        const double *A = w+r*416, *B = A+c*a;
        double *dA = dw+r*416, *dB = dA+c*a;
        double z[192] = {0}, dz[192] = {0};
        if (!down) {
            for (int i = 0; i < a; ++i)
                linear(B, x+i*b, z+i*e, b, e);
            for (int u = 0; u < c; ++u)
                for (int i = 0; i < a; ++i) {
                    dA[u*a+i] += dot(dy+u*e, z+i*e, e);
                    for (int v = 0; v < e; ++v)
                        dz[i*e+v] += A[u*a+i]*dy[u*e+v];
                }
            for (int i = 0; i < a; ++i)
                linear_back(B, x+i*b, dz+i*e, dx+i*b, dB, b, e);
        } else {
            for (int u = 0; u < c; ++u)
                for (int i = 0; i < a; ++i)
                    for (int j = 0; j < b; ++j)
                        z[u*b+j] += A[u*a+i]*x[i*b+j];
            for (int u = 0; u < c; ++u)
                linear_back(B, z+u*b, dy+u*e, dz+u*b, dB, b, e);
            for (int u = 0; u < c; ++u)
                for (int i = 0; i < a; ++i) {
                    dA[u*a+i] += dot(dz+u*b, x+i*b, b);
                    for (int j = 0; j < b; ++j)
                        dx[i*b+j] += A[u*a+i]*dz[u*b+j];
                }
        }
    }
}
