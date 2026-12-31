/* The conventional small head expands W once per checkpoint. For
 * n=16 form every entry of each transformed key instead of allocating
 * W. This second oracle checks the readout, not a dense timing. */
#include "core.h"

static double lift(const double *v, int n, int i)
{
    double p = 1;
    for (int a = 3; a >= 0; --a, i /= n)
        p *= v[a*n + i%n];
    return p;
}

/* Reuse partial products across adjacent explicit feature columns. */
static void materialize(const double *x, double *out, int n)
{
    for (int i=0; i<n; ++i)
        for (int j=0; j<n; ++j)
            for (int k=0; k<n; ++k) {
                double abc=x[i]*x[n+j]*x[2*n+k];
                for (int h=0; h<n; ++h)
                    *out++=abc*x[3*n+h];
            }
}

void head_open(Run *r)
{
    Model *m = r->model;
    if (m->shape.family != EXPANDED)
        return;
    int n = m->shape.n, N = n*n*n*n;
    const double *a = m->w + m->shape.factor;
    if (r->backend == COMPACT) {
        const uint64_t dims[] = {n,n,n,n};
        r->weight = matrix(a, 4, 1, dims, dims);
    } else if (r->backend == FEATURES) {
        r->query = space(N,sizeof(double));
        r->keys = space((size_t)N * r->limit, sizeof(double));
    } else if (r->backend == DENSE) {
        r->keys = space((size_t)N * r->limit, sizeof(double));
        if (n <= 8) {
            r->matrix = space((size_t)N * N, sizeof(double));
            /* Block recursion in row-major Cartesian order, last axis fastest. */
            for (int i = 0; i < N; ++i) {
                double *row = r->matrix + i*N;
                const double *p = a + i/(n*n*n)*n;
                const double *q = a + n*n + i/(n*n)%n*n;
                const double *u = a + 2*n*n + i/n%n*n;
                const double *v = a + 3*n*n + i%n*n;
                for (int j = 0; j < n; ++j)
                    for (int k = 0; k < n; ++k)
                        for (int l = 0; l < n; ++l)
                            for (int h = 0; h < n; ++h)
                                *row++ = p[j]*q[k]*u[l]*v[h];
            }
        }
    }
}

void head_close(Run *r)
{
    for (int i = 0; i < r->count; ++i)
        mesh_value_release(r->cache[i]);
    mesh_value_release(r->weight);
    free(r->query);
    free(r->matrix);
    free(r->keys);
}

void transform(Run *r, Layer *l, int t)
{
    Model *m = r->model;
    int n = m->shape.n, N = n*n*n*n;
    for (int i = 0; i < 4*n; ++i) {
        l->q[i] = tanh(l->q[i]);
        l->k[i] = tanh(l->k[i]);
    }
    /* Retained factors for the common backward pass. Mesh owns the
     * actual score cache. The dense comparator stores all N coordinates. */
    for (int a = 0; a < 4; ++a)
        linear(m->w + m->shape.factor + a*n*n, l->k+a*n, l->z+a*n, n, n);
    if (r->backend == COMPACT) {
        const uint64_t dims[] = {n,n,n,n};
        MeshValue *key = cp(l->k, 4, 1, dims);
        r->cache[t] = apply(r->weight, key);
        mesh_value_release(key);
    } else if (r->backend == FEATURES) {
        materialize(l->q,r->query,n);
        materialize(l->z,r->keys+t*N,n);
    } else if (r->backend == DENSE) {
        double *y = r->keys + t*N;
        if (r->matrix) {
            double *x = space(N, sizeof *x);
            for (int i = 0; i < N; ++i)
                x[i] = lift(l->k, n, i);
            linear(r->matrix, x, y, N, N);
            free(x);
        } else {
            for (int i = 0; i < N; ++i)
                y[i] = lift(l->z, n, i);
        }
    }
}

double score(Run *r, Layer *l, Layer *k, int s, MeshValue *q)
{
    int n = r->model->shape.n, N = n*n*n*n;
    if (r->backend == COMPACT) {
        MeshInterval b = contract(q, r->cache[s]);
        /* All n are powers of two. No underflow on these fixtures. */
        double lo=b.lower/(n*n), hi=b.upper/(n*n);
        CHECK(lo*(n*n)==b.lower && hi*(n*n)==b.upper);
        return certified((MeshInterval){lo,hi});
    }
    if (r->backend == FEATURES)
        return (float)(dot(r->query,r->keys+s*N,N)/(n*n));
    if (r->backend == DENSE) {
        long double z = 0;
        for (int i = 0; i < N; ++i)
            z += (long double)lift(l->q, n, i) * r->keys[s*N+i];
        return (float)(z/(n*n));
    }
    double y = 1.0/(n*n);
    for (int a = 0; a < 4; ++a)
        y *= dot(l->q+a*n, k->z+a*n, n);
    return r->backend == HOST ? (float)y : y;
}

void pull_scores(const Model *m, Layer *l, Layer *k, double bar,
                 double *dq, double *dz)
{
    int n = m->shape.n;
    double b[4], prefix[5] = {1}, suffix = 1;
    for (int a = 0; a < 4; ++a) {
        b[a] = dot(l->q+a*n, k->z+a*n, n);
        prefix[a+1] = prefix[a] * b[a];
    }
    /* Never divide by a dot product. A single zero can have nonzero adjoint. */
    for (int a = 3; a >= 0; --a) {
        double g = (bar/(n*n)) * prefix[a] * suffix;
        suffix *= b[a];
        for (int j = a*n; j < (a+1)*n; ++j) {
            dq[j] += g * k->z[j];
            dz[j] += g * l->q[j];
        }
    }
}

void pull_key(const Model *m, Layer *k, double *dz, double *dk, double *dw)
{
    int n = m->shape.n;
    for (int a = 0; a < 4; ++a) {
        int start = m->shape.factor + a*n*n;
        linear_back(m->w+start, k->k+a*n, dz+a*n, dk+a*n, dw+start, n, n);
    }
}
