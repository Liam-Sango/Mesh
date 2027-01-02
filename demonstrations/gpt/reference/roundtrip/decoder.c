/* Four-layer Combined pretrainer. A full batch here is one causal text
 * window. Batch the common projections and edge dots with LP64 CBLAS.
 * No Mesh dependency or free 65536-square operator in the optimizer. */
#include "train.h"
#include <float.h>

enum { ROW=101, N=111, TR=112 };
extern void cblas_dgemm(int, int, int, int, int, int, double, const double *, int,
                        const double *, int, double, double *, int);

static void project(int n,int in,int out,const double *w,const double *x,double *y)
{
    cblas_dgemm(ROW,N,TR,n,out,in,1,x,in,w,in,0,y,out);
}

static void pull(int n,int in,int out,const double *w,const double *x,const double *dy,
                 double *dx,double *dw,int add)
{
    cblas_dgemm(ROW,N,N,n,in,out,1,dy,out,w,in,add,dx,in);
    cblas_dgemm(ROW,TR,N,out,in,n,1,dy,out,x,in,0,dw,in);
}

static double store(double x)
{
    CHECK(isfinite(x) && fabs(x)<=FLT_MAX);
    float y=(float)x;
    return y==0 ? 0:y;
}

/* Same order and 192-cell retained middles as tiles.c rectangular.
 * Up computes X B^T before A, down computes A X before B^T. */
static void pair_map(int down,const double *w,const double *x,double *y,double *saved)
{
    int a=down ? 16:8, b=down ? 24:12, c=down ? 8:16, e=down ? 12:24;
    memset(y,0,c*e*sizeof *y);
    for (int r=0; r<2; ++r) {
        const double *left=w+r*416, *right=left+a*c;
        double *z=saved+192*r;
        if (!down) {
            for (int i=0; i<a; ++i)
                linear(right,x+i*b,z+i*e,b,e);
            for (int u=0; u<c; ++u)
                for (int i=0; i<a; ++i)
                    for (int v=0; v<e; ++v)
                        y[u*e+v]+=left[u*a+i]*z[i*e+v];
        } else {
            memset(z,0,192*sizeof *z);
            for (int u=0; u<c; ++u)
                for (int i=0; i<a; ++i)
                    for (int j=0; j<b; ++j)
                        z[u*b+j]+=left[u*a+i]*x[i*b+j];
            for (int u=0; u<c; ++u)
                for (int v=0; v<e; ++v)
                    for (int j=0; j<b; ++j)
                        y[u*e+v]+=z[u*b+j]*right[v*b+j];
        }
    }
    for (int j=0; j<c*e; ++j)
        y[j]=store(y[j]);
}

static int wide(int block) { return block ? 2:3; }
static int ordinal(int block,int h) { return (block ? 1+2*block:0)+h; }
static int width(int block) { return wide(block)*LIFT+(4-wide(block))*H; }

static void attend(const Model *m,Tape *r,int l,int n)
{
    BlockTape *a=r->block+l;
    int stride=width(l), special=wide(l)*LIFT;
    for (int t=0; t<n; ++t)
        for (int i=t*stride; i<t*stride+special; ++i) {
            a->q[i]=tanh(a->q[i]);
            a->k[i]=tanh(a->k[i]);
        }
    for (int h=0; h<4; ++h) {
        double *p=a->p[h];
        Tails *low=a->tails+h;
        if (h<wide(l)) {
            int id=ordinal(l,h);
            double (*z)[T*T]=r->dots[id];
            for (int axis=0; axis<4; ++axis) {
                int j=h*LIFT+axis*AXIS;
                const double *factor=m->w+m->shape.factor+1024*id+256*axis;
                cblas_dgemm(ROW,N,TR,n,AXIS,AXIS,1,a->k+j,stride,factor,AXIS,0,a->z+j,stride);
                cblas_dgemm(ROW,N,TR,n,n,AXIS,1,a->q+j,stride,a->z+j,stride,0,z[axis],n);
            }
            for (int t=0; t<n; ++t)
                for (int k=t*n; k<=t*n+t; ++k)
                    p[k]=store(z[0][k]*z[1][k]*z[2][k]*z[3][k]/256);
        } else {
            int j=special+(h-wide(l))*H;
            cblas_dgemm(ROW,N,TR,n,n,H,1/sqrt(H),a->q+j,stride,a->k+j,stride,0,p,n);
        }
        for (int t=0; t<n; ++t) {
            attention_mass(p+t*n,t+1,p+t*n,low);
            memset(p+t*n+t+1,0,(n-t-1)*sizeof(double));
        }
        cblas_dgemm(ROW,N,N,n,H,n,1,p,n,a->v+h*H,D,0,a->mix+h*H,D);
        if (low->end[n])
            for (int t=0; t<n; ++t)
                for (size_t k=low->end[t]; k<low->end[t+1]; ++k) {
                    const Tail *v=low->data+k;
                    for (int i=h*H; i<(h+1)*H; ++i)
                        a->mix[t*D+i]+=weighted(v,a->v[v->column*D+i]);
                }
    }
}

double combined_forward(const Model *m,Tape *r,const Byte *text,int n)
{
    CHECK(n>0 && n<=T && m->shape.family==COMBINED && m->shape.count==ROUNDTRIP_WEIGHTS);
    const double *w=m->w;
    for (int t=0; t<n; ++t)
        for (int i=0; i<D; ++i)
            r->x[0][t*D+i]=w[m->shape.token+text[t]*D+i]+w[m->shape.position+t*D+i];
    for (int l=0; l<L; ++l) {
        Block u=m->shape.block[l];
        BlockTape *a=r->block+l;
        for (int k=0; k<n*D; k+=D)
            norm(w+u.norm1,r->x[l]+k,a->a+k);
        project(n,D,width(l),w+u.query,a->a,a->q);
        project(n,D,width(l),w+u.key,a->a,a->k);
        project(n,D,D,w+u.value,a->a,a->v);
        attend(m,r,l,n);
        project(n,D,D,w+u.output,a->mix,a->mid);
        for (int k=0; k<n*D; ++k)
            a->mid[k]+=r->x[l][k];
        for (int k=0; k<n*D; k+=D)
            norm(w+u.norm2,a->mid+k,a->b+k);
        if (l)
            project(n,D,F,w+u.up,a->b,a->pre);
        else
            for (int t=0; t<n; ++t)
                pair_map(0,w+u.up,a->b+t*D,a->pre+t*F,r->saved[0][t]);
        for (int k=0; k<n*F; ++k)
            a->post[k]=gelu(a->pre[k]);
        if (l)
            project(n,F,D,w+u.down,a->post,a->down);
        else
            for (int t=0; t<n; ++t)
                pair_map(1,w+u.down,a->post+t*F,a->down+t*D,r->saved[1][t]);
        for (int k=0; k<n*D; ++k)
            r->x[l+1][k]=a->mid[k]+a->down[k];
    }
    for (int k=0; k<n*D; k+=D)
        norm(w+m->shape.final,r->x[L]+k,r->y+k);
    project(n,D,V,w+m->shape.token,r->y,r->scores);
    double sum=0;
    for (int t=0; t<n; ++t)
        sum+=softmax(r->scores+t*V,V,r->probs+t*V,text[t+1]);
    CHECK(isfinite(sum));
    return sum/n;
}

/* The product adjoint has no division by a dot. Once its four
 * coefficients are available, replace the saved dots with their bars. */
static void reverse_heads(const Model *m,Tape *r,int l,int n,double *g)
{
    BlockTape *a=r->block+l;
    Adjoint *d=&r->back;
    int stride=width(l), special=wide(l)*LIFT;
    for (int h=0; h<4; ++h) {
        const double *p=a->p[h];
        const Tails *low=a->tails+h;
        int j=h*H;
        cblas_dgemm(ROW,TR,N,n,H,n,1,p,n,d->da+j,D,0,d->dv+j,D);
        cblas_dgemm(ROW,N,TR,n,n,H,1,d->da+j,D,a->v+j,D,0,d->dp,n);
        for (int t=0; t<n; ++t) {
            double *dp=d->dp+t*n;
            double mean=dot(dp,p+t*n,t+1);
            for (size_t k=low->end[t]; k<low->end[t+1]; ++k) {
                const Tail *v=low->data+k;
                mean+=weighted(v,dp[v->column]);
                for (int i=h*H; i<(h+1)*H; ++i)
                    d->dv[v->column*D+i]+=weighted(v,d->da[t*D+i]);
            }
            for (int s=0; s<n; ++s)
                dp[s]-=mean;
            for (size_t k=low->end[t]; k<low->end[t+1]; ++k) {
                const Tail *v=low->data+k;
                dp[v->column]=weighted(v,dp[v->column]);
            }
            for (int s=0; s<n; ++s)
                if (p[t*n+s] || s>t)
                    dp[s]*=p[t*n+s];
        }
        if (h<wide(l)) {
            int id=ordinal(l,h);
            double (*z)[T*T]=r->dots[id];
            for (int k=0; k<n*n; ++k) {
                double x=z[0][k], y=z[1][k], u=z[2][k], v=z[3][k], b=d->dp[k]/256;
                z[0][k]=b*((v*u)*y);
                z[1][k]=(b*x)*(v*u);
                z[2][k]=(b*(x*y))*v;
                z[3][k]=b*(x*y*u);
            }
            for (int axis=0; axis<4; ++axis) {
                j=h*LIFT+axis*AXIS;
                int off=m->shape.factor+1024*id+256*axis;
                cblas_dgemm(ROW,N,N,n,AXIS,n,1,z[axis],n,a->z+j,stride,0,d->dq+j,stride);
                cblas_dgemm(ROW,TR,N,n,AXIS,n,1,z[axis],n,a->q+j,stride,0,d->dz+j,stride);
                cblas_dgemm(ROW,N,N,n,AXIS,AXIS,1,d->dz+j,stride,m->w+off,AXIS,0,d->dk+j,stride);
                cblas_dgemm(ROW,TR,N,AXIS,AXIS,n,1,d->dz+j,stride,a->k+j,stride,0,g+off,AXIS);
            }
        } else {
            j=special+(h-wide(l))*H;
            cblas_dgemm(ROW,N,N,n,H,n,1/sqrt(H),d->dp,n,a->k+j,stride,0,d->dq+j,stride);
            cblas_dgemm(ROW,TR,N,n,H,n,1/sqrt(H),d->dp,n,a->q+j,stride,0,d->dk+j,stride);
        }
    }
    for (int t=0; t<n; ++t)
        for (int i=t*stride; i<t*stride+special; ++i) {
            d->dq[i]*=1-a->q[i]*a->q[i];
            d->dk[i]*=1-a->k[i]*a->k[i];
        }
}

void combined_reverse(const Model *m,Tape *r,const Byte *text,int n,double *g)
{
    Adjoint *d=&r->back;
    const double *w=m->w;
    memset(d->dx,0,n*D*sizeof(double));
    memset(g,0,ROUNDTRIP_WEIGHTS*sizeof *g);
    for (int t=0; t<n; ++t)
        for (int i=0; i<V; ++i)
            d->tmp[t*V+i]=(r->probs[t*V+i]-(text[t+1]==i))/n;
    pull(n,D,V,w+m->shape.token,r->y,d->tmp,d->da,g+m->shape.token,0);
    for (int k=0; k<n*D; k+=D)
        norm_back(w+m->shape.final,r->x[L]+k,d->da+k,d->dx+k,g+m->shape.final);
    for (int l=L-1; l>=0; --l) {
        BlockTape *a=r->block+l;
        Block u=m->shape.block[l];
        if (l) {
            pull(n,F,D,w+u.down,a->post,d->dx,d->tmp,g+u.down,0);
            for (int i=0; i<n*F; ++i)
                d->tmp[i]*=dgelu(a->pre[i]);
            pull(n,D,F,w+u.up,a->b,d->tmp,d->da,g+u.up,0);
        } else {
            memset(d->da,0,n*D*sizeof(double));
            for (int t=0; t<n; ++t) {
                double post[F]={0};
                ff_back(STRUCTURED,2,1,w+u.down,a->post+t*F,d->dx+t*D,post,g+u.down,r->saved[1][t]);
                for (int i=0; i<F; ++i)
                    post[i]*=dgelu(a->pre[t*F+i]);
                ff_back(STRUCTURED,2,0,w+u.up,a->b+t*D,post,d->da+t*D,g+u.up,r->saved[0][t]);
            }
        }
        for (int k=0; k<n*D; k+=D)
            norm_back(w+u.norm2,a->mid+k,d->da+k,d->dx+k,g+u.norm2);
        pull(n,D,D,w+u.output,a->mix,d->dx,d->da,g+u.output,0);
        reverse_heads(m,r,l,n,g);
        pull(n,D,width(l),w+u.query,a->a,d->dq,d->da,g+u.query,0);
        pull(n,D,width(l),w+u.key,a->a,d->dk,d->da,g+u.key,1);
        pull(n,D,D,w+u.value,a->a,d->dv,d->da,g+u.value,1);
        for (int k=0; k<n*D; k+=D)
            norm_back(w+u.norm1,r->x[l]+k,d->da+k,d->dx+k,g+u.norm1);
    }
    for (int t=0; t<n; ++t)
        for (int i=0; i<D; ++i) {
            g[m->shape.token+text[t]*D+i]+=d->dx[t*D+i];
            g[m->shape.position+t*D+i]+=d->dx[t*D+i];
        }
}

void release_tape(Tape *r)
{
    for (int b=0; b<L; ++b)
        for (int h=0; h<4; ++h)
            free(r->block[b].tails[h].data);
    free(r);
}
