/* Conventional four-block decoder. Leading dimensions are explicit because
 * the four attention heads share rows, and decoding may append one row. */
#include "roundtrip.h"
#include <float.h>

/* LP64 CBLAS ABI. The reference also builds with runtime-only BLAS installs. */
enum { ROW=101, N=111, TR=112 };
extern void cblas_dgemm(int, int, int, int, int, int, double, const double *, int,
                        const double *, int, double, double *, int);

static void project(int n, int in, int out, const double *w, const double *x, double *y)
{
    cblas_dgemm(ROW,N,TR,n,out,in,1,x,in,w,in,0,y,out);
}

/* A fresh parameter gradient is written once. Activation cotangents may
 * combine several projections (notably Q, K and V). */
static void pull(int n, int in, int out, const double *w, const double *x, const double *dy,
                 double *dx, double *dw, int add)
{
    cblas_dgemm(ROW,N,N,n,in,out,1,dy,out,w,in,add,dx,in);
    cblas_dgemm(ROW,TR,N,out,in,n,1,dy,out,x,in,0,dw,in);
}

static void ordinary(int down, const double *w, const double *x, double *y, int n)
{
    int out=down ? D:F;
    project(n,down ? F:D,out,w,x,y);
    for (int i=0; i<n*out; ++i) {
        CHECK(isfinite(y[i]) && fabs(y[i])<=FLT_MAX);
        float stored=(float)y[i];
        y[i]=stored==0 ? 0:stored;
    }
}

static void ordinary_pull(int down, const double *w, const double *x, const double *dy,
                          double *dx, double *dw, int n)
{
    pull(n,down ? F:D,down ? D:F,w,x,dy,dx,dw,0);
}

const Maps dense={ordinary,ordinary_pull};

/* Keep earlier K,V rows when appending. No probability for a future byte
 * is ever read from the score matrix. Zero the masked range for GEMM. */
static void attend(BlockTape *a, int first, int n)
{
    int end=first+n;
    for (int h=0; h<4; ++h) {
        double *p=a->p[h]+first*T;
        cblas_dgemm(ROW,N,TR,n,end,H,1/sqrt(H),a->q+first*D+h*H,D,a->k+h*H,D,0,p,T);
        for (int t=0; t<n; ++t) {
            double *row=p+t*T;
            int count=first+t+1;
            CHECK(isfinite(softmax(row,count,row,-1)));
            memset(row+count,0,(end-count)*sizeof(double));
        }
        cblas_dgemm(ROW,N,N,n,H,end,1,p,T,a->v+h*H,D,0,a->mix+first*D+h*H,D);
    }
}

double decode(const Maps *maps, const Model *m, Tape *r, const Byte *text, int first,
              int n, int labels)
{
    CHECK(n>0 && n<=T && first>=0 && first<=T-n);
    const double *w=m->w;
    int j=first*D, f=first*F;
    for (int t=first; t<first+n; ++t)
        for (int i=0; i<D; ++i)
            r->x[0][t*D+i]=w[m->shape.token+text[t]*D+i]+w[m->shape.position+t*D+i];
    for (int l=0; l<L; ++l) {
        Block u=m->shape.block[l];
        BlockTape *a=r->block+l;
        for (int k=j; k<j+n*D; k+=D)
            norm(w+u.norm1,r->x[l]+k,a->a+k);
        project(n,D,D,w+u.query,a->a+j,a->q+j);
        project(n,D,D,w+u.key,a->a+j,a->k+j);
        project(n,D,D,w+u.value,a->a+j,a->v+j);
        attend(a,first,n);
        project(n,D,D,w+u.output,a->mix+j,a->mid+j);
        for (int k=j; k<j+n*D; ++k)
            a->mid[k]+=r->x[l][k];
        for (int k=j; k<j+n*D; k+=D)
            norm(w+u.norm2,a->mid+k,a->b+k);
        if (!l)
            maps->apply(0,w+u.up,a->b+j,a->pre+f,n);
        else
            project(n,D,F,w+u.up,a->b+j,a->pre+f);
        for (int k=f; k<f+n*F; ++k)
            a->post[k]=gelu(a->pre[k]);
        if (!l)
            maps->apply(1,w+u.down,a->post+f,a->down+j,n);
        else
            project(n,F,D,w+u.down,a->post+f,a->down+j);
        for (int k=j; k<j+n*D; ++k)
            r->x[l+1][k]=a->mid[k]+a->down[k];
    }
    for (int k=j; k<j+n*D; k+=D)
        norm(w+m->shape.final,r->x[L]+k,r->y+k);
    project(n,D,V,w+m->shape.token,r->y+j,r->scores+first*V);
    double sum=0;
    for (int t=first; t<first+n; ++t)
        sum+=softmax(r->scores+t*V,V,r->probs+t*V,labels ? text[t+1]:-1);
    CHECK(isfinite(sum));
    return sum/n;
}

typedef struct {
    double dx[T*D], da[T*D], dq[T*D], dk[T*D], dv[T*D], dp[T*T], tmp[T*F];
} Adjoint;

static void pull_heads(const BlockTape *a, Adjoint *d, int n)
{
    for (int h=0; h<4; ++h) {
        const double *p=a->p[h];
        int j=h*H;
        cblas_dgemm(ROW,TR,N,n,H,n,1,p,T,d->da+j,D,0,d->dv+j,D);
        cblas_dgemm(ROW,N,TR,n,n,H,1,d->da+j,D,a->v+j,D,0,d->dp,n);
        for (int t=0; t<n; ++t) {
            double *dp=d->dp+t*n;
            double mean=dot(dp,p+t*T,t+1);
            for (int s=0; s<n; ++s)
                dp[s]=p[t*T+s]*(dp[s]-mean);
        }
        cblas_dgemm(ROW,N,N,n,H,n,1/sqrt(H),d->dp,n,a->k+j,D,0,d->dq+j,D);
        cblas_dgemm(ROW,TR,N,n,H,n,1/sqrt(H),d->dp,n,a->q+j,D,0,d->dk+j,D);
    }
}

/* Reverse one complete window. The readout and input table share one
 * gradient. Keep the residual contribution in dx through both sublayers. */
void gradient(const Maps *maps, const Model *m, const Tape *r, const Byte *text,
              int n, double *g)
{
    CHECK(n>0 && n<=T);
    Adjoint *d=calloc(1,sizeof *d);
    CHECK(d);
    const double *w=m->w;
    memset(g,0,WEIGHTS*sizeof *g);
    for (int t=0; t<n; ++t)
        for (int i=0; i<V; ++i)
            d->tmp[t*V+i]=(r->probs[t*V+i]-(text[t+1]==i))/n;
    pull(n,D,V,w+m->shape.token,r->y,d->tmp,d->da,g+m->shape.token,0);
    for (int k=0; k<n*D; k+=D)
        norm_back(w+m->shape.final,r->x[L]+k,d->da+k,d->dx+k,g+m->shape.final);
    for (int l=L-1; l>=0; --l) {
        const BlockTape *a=r->block+l;
        Block u=m->shape.block[l];
        if (!l)
            maps->pull(1,w+u.down,a->post,d->dx,d->tmp,g+u.down,n);
        else
            pull(n,F,D,w+u.down,a->post,d->dx,d->tmp,g+u.down,0);
        for (int i=0; i<n*F; ++i)
            d->tmp[i]*=dgelu(a->pre[i]);
        if (!l)
            maps->pull(0,w+u.up,a->b,d->tmp,d->da,g+u.up,n);
        else
            pull(n,D,F,w+u.up,a->b,d->tmp,d->da,g+u.up,0);
        for (int k=0; k<n*D; k+=D)
            norm_back(w+u.norm2,a->mid+k,d->da+k,d->dx+k,g+u.norm2);
        pull(n,D,D,w+u.output,a->mix,d->dx,d->da,g+u.output,0);
        pull_heads(a,d,n);
        pull(n,D,D,w+u.query,a->a,d->dq,d->da,g+u.query,0);
        pull(n,D,D,w+u.key,a->a,d->dk,d->da,g+u.key,1);
        pull(n,D,D,w+u.value,a->a,d->dv,d->da,g+u.value,1);
        for (int k=0; k<n*D; k+=D)
            norm_back(w+u.norm1,r->x[l]+k,d->da+k,d->dx+k,g+u.norm1);
    }
    for (int t=0; t<n; ++t)
        for (int i=0; i<D; ++i) {
            g[m->shape.token+text[t]*D+i]+=d->dx[t*D+i];
            g[m->shape.position+t*D+i]+=d->dx[t*D+i];
        }
    free(d);
}
