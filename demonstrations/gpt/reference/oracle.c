/* Independent Standard fixture. Sparse matrices keep both positions in
 * span{1,e0-e1}. The oracle advances only their two scalar amplitudes.
 * It never reads activations or initialized weights to form expectations. */
#include "core.h"

_Static_assert(D==96 && H==24 && F==384 && L==4 && V==256 && T==256,
               "Re-derive the sparse oracle for a different shape");

static void expect(double actual, long double expected)
{
    if (!(isfinite(actual) && isfinite(expected) &&
          fabsl(actual-expected) <= 1e-12L*(1+fabsl(expected)))) {
        fprintf(stderr,"ordinary oracle: %.17g vs %.20Lg\n",actual,expected);
        exit(EXIT_FAILURE);
    }
}

/* Absolute offsets and a wide integer recurrence check the physical
 * layout, including the draws consumed before gains are set to one. */
static void seeded(const Model *m)
{
    const Layout *s=&m->shape;
    CHECK(s->family==STANDARD && s->count==493248 && s->token==0);
    CHECK(s->position==24576 && s->final==493056);
    CHECK(!m->step && !m->cursor && m->stream==17);
    for (int b=0; b<4; ++b) {
        int k=49152+110976*b;
        const Block *l=s->block+b;
        CHECK(l->norm1==k && l->query==k+192 && l->key==k+9408);
        CHECK(l->value==k+18624 && l->output==k+27840 && l->norm2==k+37056);
        CHECK(l->up==k+37248 && l->down==k+74112);
    }
    uint64_t state=17;
    for (int i=0; i<493248; ++i) {
        state=(state*1664525+1013904223)%UINT64_C(4294967296);
        if (!i)
            CHECK(state==1042201148);
        int j=i<49152 ? -1 : (i-49152)%110976;
        double x;
        if ((j>=0 && j<192) || (j>=37056 && j<37248))
            x=(j%192)<96;
        else {
            double radius=(j>=27840 && j<37056) || j>=74112 ? .02 : .04;
            x=(float)(((double)state-2147483648.)*(radius/2147483648.));
        }
        CHECK(m->w[i]==x && m->m[i]==0 && m->v[i]==0);
    }
    CHECK(state==3894219985U);
}

static const int qlane[4]={0,47,48,95}, vlane[4]={23,24,71,72};
static const double query[4]={1,-2,.5,1.5}, value[4]={1,-.5,.25,.75};
static const double output[4]={1,2,-1,4};

static void sparse_weights(Model *m)
{
    double *w=m->w;
    Layout s=m->shape;
    memset(w,0,s.count*sizeof *w);
    w[s.token]=.75;
    w[s.token+1]=-.75;
    w[s.token+255*D]=-.5;
    w[s.token+255*D+1]=.5;
    w[s.token+42*D+2]=.25;
    for (int i=0; i<D; ++i) {
        w[s.position+i]=.125;
        w[s.position+D+i]=-.25;
    }
    w[s.position]+=.25;
    w[s.position+1]-=.25;
    w[s.position+D]-=.5;
    w[s.position+D+1]+=.5;
    for (int b=0; b<L; ++b) {
        Block l=s.block[b];
        w[l.norm1]=.5;
        w[l.norm1+1]=1;
        w[l.norm1+D+1]=.25;
        w[l.norm1+D+2]=1;
        for (int h=0; h<4; ++h) {
            w[l.query+qlane[h]*D+2]=query[h];
            w[l.key+qlane[h]*D]=1;
            w[l.value+vlane[h]*D+1]=value[h];
            w[l.output+vlane[h]]=output[h]*(b+1)/64;
            w[l.output+D+vlane[h]]=-output[h]*(b+1)/64;
        }
        w[l.norm2]=.25;
        w[l.norm2+1]=1;
        w[l.norm2+D]=-.125;
        w[l.up]=.5;
        w[l.up+383*D+1]=.125;
        w[l.down]=.125;
        w[l.down+383]=-.0625;
        w[l.down+F]=-.125;
        w[l.down+F+383]=.0625;
    }
    w[s.final]=.5;
    w[s.final+1]=.25;
    w[s.final+D]=.25;
    w[s.final+D+1]=-.5;
    w[s.final+D+2]=.25;
}

static long double standardized(long double a)
{
    /* Exactly two nonzero deviations, a and -a, among 96 channels. */
    return a/sqrtl(a*a/48+1e-5L);
}

static long double gate(long double x)
{
    /* The logistic identity avoids calling the implementation's tanh. */
    return x/(1+expl(-1.5957691216057308L*x*(1+.044715L*x*x)));
}

static void check_row(const double *row, int t, long double a)
{
    long double c=t ? -.25L : .125L;
    for (int i=0; i<D; ++i)
        expect(row[i],c+(i==0 ? a : i==1 ? -a : 0));
}

static void sparse_case(Model *m, Backend mode)
{
    const unsigned char bytes[3]={0,255,0};
    Run run;
    begin(&run,m,mode,2);
    double loss[2];
    for (int t=0; t<2; ++t)
        loss[t]=forward(&run,bytes[t],bytes[t+1]);
    CHECK(run.count==2);
    long double a[2]={1,-1};
    for (int b=0; b<L; ++b) {
        long double z[2]={standardized(a[0]),standardized(a[1])};
        for (int t=0; t<2; ++t) {
            const Token *p=run.tokens+t;
            const Layer *l=p->layer+b;
            check_row(p->x[b],t,a[t]);
            long double mix[4];
            for (int h=0; h<4; ++h) {
                long double left=t ? 1/(1+expl(query[h]*(z[1]-z[0])/(2*sqrtl(24)))) : 1;
                expect(l->prob[h][0],left);
                expect(l->prob[h][1],1-left);
                mix[h]=value[h]*(t ? .25L-z[1]+left*(z[1]-z[0]) : .25L-z[0]);
            }
            long double u=a[t]+(b+1)*(mix[0]+2*mix[1]-mix[2]+4*mix[3])/64;
            check_row(l->mid,t,u);
            long double y=standardized(u);
            for (int i=0; i<D; ++i) {
                int h=i/24;
                expect(l->a[i],i==0 ? z[t]/2 : i==1 ? .25L-z[t] : i==2);
                expect(l->q[i],i==qlane[h] ? query[h] : 0);
                expect(l->k[i],i==qlane[h] ? z[t]/2 : 0);
                expect(l->v[i],i==vlane[h] ? value[h]*(.25L-z[t]) : 0);
                expect(l->att[i],i==vlane[h] ? mix[h] : 0);
                expect(l->b[i],i==0 ? y/4-.125L : i==1 ? -y : 0);
            }
            long double x=y/8-1.L/16, v=-y/8, gx=gate(x), gv=gate(v);
            for (int i=0; i<F; ++i) {
                expect(l->pre[i],i==0 ? x : i==383 ? v : 0);
                expect(l->post[i],i==0 ? gx : i==383 ? gv : 0);
            }
            a[t]=u+(gx-gv/2)/8;
            check_row(p->x[b+1],t,a[t]);
        }
    }

    /* Only three logits can be nonzero. Direct unshifted normalization
     * also gives independent output-table and final affine gradients. */
    long double gain=0, bias=0, bias2=0, table[3]={0};
    for (int t=0; t<2; ++t) {
        const Token *p=run.tokens+t;
        long double z=standardized(a[t]);
        long double y[3]={z/2+.25L,-z/4-.5L,.25L};
        long double d=.75L*(z+1), l0=.75L*d, l255=-.5L*d;
        long double e0=expl(l0), e255=expl(l255), e42=expl(1.L/16);
        long double den=253+e0+e255+e42;
        for (int i=0; i<D; ++i)
            expect(p->y[i],i<3 ? y[i] : 0);
        for (int j=0; j<V; ++j) {
            expect(p->logits[j],j==0 ? l0 : j==255 ? l255 : j==42 ? 1.L/16 : 0);
            expect(p->p[j],(j==0 ? e0 : j==255 ? e255 : j==42 ? e42 : 1)/den);
        }
        expect(loss[t],logl(den)-(t ? l0 : l255));
        long double dy=(.75L*(e0/den-t)-.5L*(e255/den-(1-t)))/2;
        gain+=dy*z;
        bias+=dy;
        bias2+=e42/(8*den);
        for (int i=0; i<3; ++i)
            table[i]+=y[i]*e42/(2*den);
    }
    double *g=space(m->shape.count,sizeof *g);
    reverse(&run,bytes,g,.5);
    for (int i=0; i<D; ++i) {
        expect(g[m->shape.final+i],i<2 ? gain : 0);
        expect(g[m->shape.final+D+i],i==0 ? bias : i==1 ? -bias : i==2 ? bias2 : 0);
        expect(g[m->shape.token+42*D+i],i<3 ? table[i] : 0);
    }
    free(g);
    end(&run);
}

/* A constant row keeps every normalized activation zero. Two nonzero
 * branches in block zero test both normalization adjoints as well as the
 * final one. The single visible value has probability one. */
static void constant_case(Model *m, Backend mode)
{
    const unsigned char bytes[2]={0,255};
    Layout s=m->shape;
    Block l=s.block[0];
    memset(m->w,0,s.count*sizeof *m->w);
    for (int i=0; i<D; ++i) {
        m->w[s.position+i]=2;
        m->w[s.final+i]=i ? 1 : 2;
        for (int b=0; b<L; ++b) {
            m->w[s.block[b].norm1+i]=1;
            m->w[s.block[b].norm2+i]=1;
        }
    }
    m->w[s.token+255*D]=1;
    m->w[l.value]=1;
    m->w[l.output]=1./256;
    m->w[l.up]=1;
    m->w[l.down]=1./128;
    Run run;
    begin(&run,m,mode,1);
    expect(forward(&run,0,255),logl(256));
    const Token *p=run.tokens;
    for (int i=0; i<D; ++i) {
        CHECK(p->y[i]==0 && p->x[0][i]==2);
        for (int b=0; b<L; ++b) {
            CHECK(p->layer[b].a[i]==0 && p->layer[b].b[i]==0);
            CHECK(p->layer[b].mid[i]==2 && p->x[b+1][i]==2);
        }
    }
    for (int j=0; j<V; ++j)
        CHECK(p->logits[j]==0 && p->p[j]==1./256);
    double *g=space(s.count,sizeof *g);
    reverse(&run,bytes,g,1);
    /* With r=1/sqrt(eps), each residual Jacobian transpose multiplies
     * the centered e0 direction by 1+r*(95/96)/256. */
    long double r=sqrtl(100000), bar=-255.L/256, factor=1+r*95/(96*256);
    long double g0=2*bar*r*95/96;
    for (int k=0; k<s.count; ++k) {
        long double want=0;
        if (k==s.final+D)
            want=bar;
        if (k==l.norm2+D)
            want=g0/256;
        if (k==l.norm1+D)
            want=g0*factor/256;
        if (k<D || (k>=s.position && k<s.position+D))
            want=2*bar*r*((k%D==0)-1.L/96)*factor*factor;
        if (want==0)
            CHECK(g[k]==0);
        else
            expect(g[k],want);
    }
    free(g);
    end(&run);
}

void ordinary_oracle(void)
{
    Model *m=space(1,sizeof *m);
    initialize(m,STANDARD,16,1,17);
    seeded(m);
    const Backend modes[2]={DENSE,COMPACT};
    for (int i=0; i<2; ++i) {
        sparse_weights(m);
        sparse_case(m,modes[i]);
        constant_case(m,modes[i]);
        CHECK(!m->step && !m->cursor && m->stream==17);
    }
    free(m);
    puts("ordinary_oracle seed=17 slots=493248 layers=4 targets=255,0 constant_grad=all routes=2 pass");
}
