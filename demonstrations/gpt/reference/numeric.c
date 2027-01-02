/* Common M02–04 host operations and M09 update, also used by the standalone decoder. */
#include "numeric.h"
#ifdef GPT_ROUNDTRIP
#include "roundtrip/trace.h"
#endif

uint32_t draw(uint32_t *s)
{
    return *s = *s * UINT32_C(1664525) + UINT32_C(1013904223);
}

double dot(const double *x, const double *y, int n)
{
    double v = 0;
    for (int i = 0; i < n; ++i)
        v += x[i]*y[i];
    return v;
}

void linear(const double *a, const double *x, double *y, int in, int out)
{
    for (int i = 0; i < out; ++i)
        y[i] = dot(a+i*in, x, in);
}

void linear_back(const double *a, const double *x, const double *dy,
                 double *dx, double *da, int in, int out)
{
    for (int i = 0; i < out; ++i)
        for (int j = 0; j < in; ++j) {
            dx[j] += dy[i]*a[i*in+j];
            da[i*in+j] += dy[i]*x[j];
        }
}

/* Loading an inference image needs only the layout. A null destination
 * computes the same offsets without drawing weights or creating moments. */
typedef struct { Layout shape; double *w; } Builder;

static int reserve(Builder *m, int n, double radius, uint32_t *seed)
{
    int base = m->shape.count;
    CHECK(n > 0 && n <= MAXP-base);
    for (int i = 0; m->w && i < n; ++i)
        m->w[base+i] = (float)(radius*(draw(seed)*0x1p-31 - 1));
    m->shape.count += n;
    return base;
}

static int affine(Builder *m, uint32_t *seed)
{
    int base = reserve(m, 2*D, 0, seed);
    for (int i = 0; m->w && i < D; ++i)
        m->w[base+i] = 1;
    return base;
}

Layout layout_for(double *weights, Family f, int n, int rank, unsigned seed)
{
    CHECK((n==2 || n==4 || n==8 || n==16) && rank>0 && rank<=MAXR);
    CHECK(f!=COMBINED || (n==16 && rank==2));
    Builder builder={.w=weights}, *m=&builder;
    uint32_t s = seed;
    Layout *p = &m->shape;
    p->family = f;
    p->n = n;
    p->rank = rank;
    p->token = reserve(m, V*D, .04, &s);
    p->position = reserve(m, T*D, .04, &s);
    for (int b = 0; b < L; ++b) {
        Block *u = &p->block[b];
        int wide = f==COMBINED ? (b ? 2:3) : (b==0 && f==EXPANDED);
        int structured = b==0 && (f==STRUCTURED || f==COMBINED);
        int q = wide*4*n+(4-wide)*H;
        u->norm1 = affine(m, &s);
        u->query = reserve(m, D*q, wide ? .175 : .04, &s);
        u->key = reserve(m, D*q, wide ? .175 : .04, &s);
        u->value = reserve(m, D*D, .04, &s);
        u->output = reserve(m, D*D, .02, &s);
        u->norm2 = affine(m, &s);
        int slots = structured ? rank*416 : D*F;
        u->up = reserve(m, slots, structured ? .24 : .04, &s);
        u->down = reserve(m, slots, structured ? .18 : .02, &s);
    }
    p->final = affine(m, &s);
    if (f==EXPANDED || f==COMBINED) {
        int rows = (f==COMBINED ? 9:1)*4*n;
        p->factor = reserve(m, rows*n, .125, &s);
        for (int j = 0; m->w && j < rows; ++j) {
            double *v = m->w+p->factor+j*n+j%n;
            *v = (float)(1+*v);
        }
    }
    return *p;
}

void initialize(Model *m, Family f, int n, int rank, unsigned seed)
{
    memset(m, 0, sizeof *m);
    m->stream = seed;
    m->shape = layout_for(m->w,f,n,rank,seed);
}

static double normalize(const double *x, double *z)
{
    double mean = 0;
    for (int i = 0; i < D; ++i)
        mean += x[i];
    for (int i = 0; i < D; ++i)
        z[i] = x[i] - mean/D;
    double inv = 1/sqrt(dot(z,z,D)/D+1e-5);
    for (int i = 0; i < D; ++i)
        z[i] *= inv;
    return inv;
}

void norm(const double *w, const double *x, double *y)
{
    normalize(x,y);
    for (int i = 0; i < D; ++i)
        y[i] = y[i]*w[i]+w[D+i];
}

void norm_back(const double *w, const double *x, const double *g, double *dx, double *dw)
{
    double z[D], dz[D], sum = 0;
    double inv = normalize(x,z);
    for (int i = 0; i < D; ++i) {
        dw[i] += g[i]*z[i];
        dw[D+i] += g[i];
        dz[i] = g[i]*w[i];
        sum += dz[i];
    }
    double cov = dot(dz,z,D)/D;
    for (int i = 0; i < D; ++i)
        dx[i] += inv*(dz[i] - sum/D - z[i]*cov);
}

/* Return the shifted log partition for attention (target = -1).
 * For a supervised row form the target gap before adding log(z).
 * Restoring a large common shift first can erase the entire loss. */
double softmax(const double *a, int n, double *p, int target)
{
    CHECK(n > 0 && target >= -1 && target < n);
    double hi = a[0], z = 0;
    for (int j = 1; j < n; ++j)
        hi = fmax(hi, a[j]);
    for (int j = 0; j < n; ++j) {
        if (!isfinite(a[j]-hi) || !((p[j]=exp(a[j]-hi))>0))
            return NAN;
        z += p[j];
    }
    CHECK(z >= 1 && isfinite(z));
    for (int j = 0; j < n; ++j) {
        p[j] /= z;
        if (!(p[j]>0))
            return NAN;
    }
    return target < 0 ? log(z) : (hi - a[target]) + log(z);
}

double gelu(double x)
{
    return .5*x*(1+tanh(.7978845608028654*(x+.044715*x*x*x)));
}

double dgelu(double x)
{
    double t = tanh(.7978845608028654*(x+.044715*x*x*x));
    return .5*(1+t+x*(1-t*t)*.7978845608028654*(1+3*.044715*x*x));
}

/* For the freeze control all attention factors form a suffix. Exclude
 * them from the norm, moments, decay and parameter updates together. */
double step_prefix(Model *m, double *g, int n)
{
    CHECK(n>0 && n<=m->shape.count);
    return adam_update(m,g,n,sqrt(dot(g,g,n)));
}

/* The caller supplies the norm over the active, ordered parameter vector. */
double adam_update(Model *m, const double *g, int n, double len)
{
    CHECK(n>0 && n<=m->shape.count && isfinite(len) && len>=0);
    double scale = len > 1 ? 1/len : 1;
    ++m->step;
    double a = 1-pow(.9,m->step), b = 1-pow(.999,m->step);
    for (int i = 0; i < n; ++i) {
        double v = g[i]*scale;
        m->m[i] = .9*m->m[i] + .1*v;
        m->v[i] = .999*m->v[i] + .001*v*v;
        double delta = m->m[i]/a/(sqrt(m->v[i]/b)+1e-8) + .01*m->w[i];
        m->w[i] = (float)(m->w[i]-.001*delta);
        CHECK(isfinite(m->w[i]));
    }
    return len;
}

double step(Model *m, double *g)
{
    return step_prefix(m,g,m->shape.count);
}

/* Differentiate the smaller intermediate. The two loops correspond to
 * A (X B^T) on expansion and (A X) B^T on contraction. */
void ff_back(Family f, int rank, int down, const double *w, const double *x,
             const double *dy, double *dx, double *dw, const double *saved)
{
    int a=down ? 16:8, b=down ? 24:12, c=down ? 8:16, e=down ? 12:24;
    if (f != STRUCTURED) {
        linear_back(w, x, dy, dx, dw, a*b, c*e);
        return;
    }
    for (int r = 0; r < rank; ++r) {
        const double *A = w+r*416, *B = A+c*a;
        double *dA = dw+r*416, *dB = dA+c*a;
        double tmp[192] = {0}, dz[192] = {0};
        const double *z=saved ? saved+192*r : tmp;
#ifdef GPT_ROUNDTRIP
        trace_middle(saved!=NULL);
#endif
        if (!down) {
            if (!saved)
                for (int i = 0; i < a; ++i)
                    linear(B, x+i*b, tmp+i*e, b, e);
            for (int u = 0; u < c; ++u)
                for (int i = 0; i < a; ++i) {
                    dA[u*a+i] += dot(dy+u*e, z+i*e, e);
                    for (int v = 0; v < e; ++v)
                        dz[i*e+v] += A[u*a+i]*dy[u*e+v];
                }
            for (int i = 0; i < a; ++i)
                linear_back(B, x+i*b, dz+i*e, dx+i*b, dB, b, e);
        } else {
            if (!saved)
                for (int u = 0; u < c; ++u)
                    for (int i = 0; i < a; ++i)
                        for (int j = 0; j < b; ++j)
                            tmp[u*b+j] += A[u*a+i]*x[i*b+j];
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
