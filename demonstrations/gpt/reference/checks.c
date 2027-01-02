/* Oracles intentionally do not rely on agreement of the two host
 * backpropagators. Expand the score polynomial and differentiate each
 * monomial. Probe the entire smooth training objective independently. */
#include "core.h"
#include <float.h>

static void close_to(double a, double b, double tol)
{
    if (!(isfinite(a) && isfinite(b) && fabs(a-b)<=tol*(1+fabs(b)))) {
        fprintf(stderr,"%.17g != %.17g, tol %g\n",a,b,tol);
        exit(EXIT_FAILURE);
    }
}

static void polynomial(int zeros)
{
    Model *m=space(1,sizeof *m);
    initialize(m,EXPANDED,2,2,17);
    int offset=m->shape.factor;
    double *w=m->w+offset, *g=space(m->shape.count,sizeof *g);
    Layer l={0};
    for (int i=0; i<8; ++i) {
        l.q[i]=i/2<zeros ? 0 : (i%3+1)*.5;
        l.k[i]=(i%5+1)*.25;
        w[2*i]=(i%4+1)*.25;
        w[2*i+1]=(i%3+1)*.25;
    }
    for (int j=0; j<4; ++j)
        linear(w+4*j,l.k+2*j,l.z+2*j,2,2);
    double direct[32]={0}, value=0;
    for (int u=0; u<16; ++u)
        for (int v=0; v<16; ++v) {
            int indices[12];
            double term[12], p=.25;
            for (int a=0; a<4; ++a) {
                int i=(u>>(3-a))&1, j=(v>>(3-a))&1;
                indices[3*a]=2*a+i;
                indices[3*a+1]=8+2*a+j;
                indices[3*a+2]=16+4*a+2*i+j;
                term[3*a]=l.q[2*a+i];
                term[3*a+1]=l.k[2*a+j];
                term[3*a+2]=w[4*a+2*i+j];
            }
            for (int a=0; a<12; ++a)
                p*=term[a];
            value+=p;
            for (int a=0; a<12; ++a) {
                p=.25;
                for (int j=0; j<12; ++j)
                    if (j!=a)
                        p*=term[j];
                direct[indices[a]]+=p;
            }
        }
    double dq[8]={0}, dz[8]={0}, dk[8]={0};
    pull_scores(m,&l,&l,1,dq,dz,NULL);
    pull_key(m,&l,dz,dk,g);
    for (int i=0; i<16; ++i) {
        CHECK(direct[i]==(i<8 ? dq[i] : dk[i-8]));
        CHECK(direct[i+16]==g[offset+i]);
    }
    Run r={.model=m,.backend=SMOOTH};
    CHECK(score(&r,&l,&l,0,NULL)==value);
    CHECK((zeros==0)==(value!=0));
    CHECK((zeros<2)==(dot(dq,dq,8)>0));
    free(g);
    free(m);
}

static double objective(Model *m, double *grad)
{
    unsigned char text[]={'a',0,'a',255};
    Run r;
    begin(&r,m,SMOOTH,3);
    double loss = 0;
    for (int i=0; i<3; ++i)
        loss+=forward(&r,text[i],text[i+1]);
    if (grad)
        reverse(&r,text,grad,1.0/3);
    end(&r);
    return loss/3;
}

static void directions(Family f)
{
    Model *m=space(1,sizeof *m);
    initialize(m,f,16,2,31);
    int n=m->shape.count;
    double *g=space(n,sizeof *g), *x=space(n,sizeof *x);
    objective(m,g);
    memcpy(x,m->w,n*sizeof *x);
    double worst=0;
    for (int test=0; test<4; ++test) {
        uint32_t s=71+test;
        double *p=space(n,sizeof *p);
        for (int j=0; j<n; ++j) {
            int active=test<2 || (f==EXPANDED ? j>=m->shape.factor :
                   (j>=m->shape.block[0].up && j<m->shape.block[1].norm1));
            p[j]=active ? draw(&s)*0x1p-31-1 : 0;
        }
        double h=0x1p-20;
        for (int j=0; j<n; ++j)
            m->w[j]=x[j]+h*p[j];
        double plus=objective(m,NULL);
        for (int j=0; j<n; ++j)
            m->w[j]=x[j]-h*p[j];
        double fd=(plus-objective(m,NULL))/(2*h), actual=dot(p,g,n);
        close_to(actual,fd,2e-7);
        if (test>=2)
            CHECK(fabs(actual)>1e-8);
        worst=fmax(worst,fabs(actual-fd));
        free(p);
    }
    printf("family=%d full_and_local_directions=4 max_abs=%.9g\n",f,worst);
    free(x);
    free(g);
    free(m);
}

static void finite_rank(void)
{
    const int ranks[]={1,2,4,6,8};
    for (int h=0; h<5; ++h) {
        int r=ranks[h];
        double w[416*MAXR], x[F], y[F], z[F], b[F], dx[F], dw[416*MAXR];
        for (int j=0; j<416*r; ++j)
            w[j]=(j%7-3)*.125;
        for (int i=0; i<F; ++i) {
            x[i]=(i*5%17-8)*.125;
            b[i]=(i*3%13-6)*.125;
        }
        for (int down=0; down<2; ++down) {
            int a=down?16:8, c=down?8:16, e=down?12:24, width=down?24:12;
            ff(STRUCTURED,COMPACT,r,down,w,x,y);
            ff(STRUCTURED,DENSE,r,down,w,x,z);
            memset(dx,0,sizeof dx);
            memset(dw,0,sizeof dw);
            ff_back(STRUCTURED,r,down,w,x,b,dx,dw,NULL);
            double dx2[F]={0}, dw2[416*MAXR]={0}, tmp[192]={0}, out[F]={0};
            for (int t=0; t<r; ++t) {
                double *A=w+416*t, *B=A+a*c;
                memset(tmp,0,sizeof tmp);
                /* Independent optimal host schedule. */
                if (down) {
                    for (int u=0; u<c; ++u)
                        for (int j=0; j<width; ++j)
                            for (int i=0; i<a; ++i)
                                tmp[u*width+j]+=A[u*a+i]*x[i*width+j];
                } else {
                    for (int i=0; i<a; ++i)
                        linear(B,x+i*width,tmp+i*e,width,e);
                }
                for (int u=0; u<c; ++u)
                    for (int v=0; v<e; ++v) {
                        int p=u*e+v;
                        for (int i=0; i<(down?width:a); ++i)
                            out[p]+=down ? tmp[u*width+i]*B[v*width+i]
                                        : A[u*a+i]*tmp[i*e+v];
                        for (int i=0; i<a; ++i)
                            for (int j=0; j<width; ++j) {
                                int q=i*width+j, ai=u*a+i, bj=v*width+j;
                                dx2[q]+=b[p]*A[ai]*B[bj];
                                dw2[t*416+ai]+=b[p]*x[q]*B[bj];
                                dw2[t*416+a*c+bj]+=b[p]*x[q]*A[ai];
                            }
                    }
            }
            for (int i=0; i<c*e; ++i)
                CHECK(y[i]==z[i] && out[i]==z[i]);
            for (int i=0; i<a*width; ++i)
                CHECK(dx[i]==dx2[i]);
            for (int i=0; i<416*r; ++i)
                CHECK(dw[i]==dw2[i]);
        }
        printf("FFN up+down r=%d dense_mult/map=36864 host_mult/map=%d "
               "weights/map=%d CP_terms=%d,%d gradients=equal\n",r,r*5376,r*416,8*r,16*r);
    }
}

static void prefix(void)
{
    Model *m=space(1,sizeof *m);
    initialize(m,EXPANDED,16,2,17);
    Trace *trace=space(2,sizeof *trace);
    m->trace=trace;
    Run stream;
    begin(&stream,m,COMPACT,8);
    unsigned char token[]={0,1,2,255,3,2,1,0,7};
    for (int i=0; i<8; ++i) {
        forward(&stream,token[i],0);
        Run fresh;
        trace[1].used=0;
        m->trace=trace+1;
        begin(&fresh,m,DENSE,i+1);
        for (int t=0; t<=i; ++t)
            forward(&fresh,token[t],0);
        CHECK(!memcmp(fresh.tokens,stream.tokens,(i+1)*sizeof(Token)));
        end(&fresh);
        CHECK(trace_equal(trace,trace+1));
        m->trace=trace;
    }
    end(&stream);
    /* Positions reset after eviction. Reusing earlier contextual keys
     * would silently compute another model. */
    trace[0].used=trace[1].used=0;
    Run a,b;
    begin(&a,m,DENSE,8);
    begin(&b,m,COMPACT,8);
    for (int i=1; i<=8; ++i) {
        m->trace=trace;
        double v=forward(&a,token[i],0);
        m->trace=trace+1;
        CHECK(v==forward(&b,token[i],0));
    }
    CHECK(trace_equal(trace,trace+1));
    free(trace);
    CHECK(!memcmp(a.tokens,b.tokens,8*sizeof(Token)));
    end(&b);
    end(&a);
    free(m);
}

static void decisions(void)
{
    double ties[]={2,2,1}, near[]={1,nextafter(1,2),0}, bad[]={1,NAN};
    CHECK(sample(ties,3,2,0,17)==0 && sample(near,3,3,0,0)==1);
    CHECK(sample(ties,3,2,1,0x7fffffff)==0);
    CHECK(sample(ties,3,2,1,0x80000000)==1);
    CHECK(sample(ties,3,0,1,0)==-1 && sample(bad,2,2,1,0)==-1);
    CHECK(sample(ties,3,3,-1,0)==-1);
    CHECK(sample((double[]){0,-1},2,2,1e-6,0)==-1);
    uint32_t state=123;
    CHECK(choose((double[]){0,-1},2,2,1e-6,&state)==-1 && state==123);
    CHECK(choose(ties,3,2,0,&state)==0 && state==123);
    double discarded[2];
    CHECK(isnan(softmax((double[]){0,-1e6},2,discarded,0)));
    double lo=1, hi=1+0x1p-23;
    CHECK(!fits_cell((MeshInterval){lo,hi}) && !fits_cell((MeshInterval){lo,DBL_MAX}));
    double p[3], z=softmax((double[]){1001,1001,1001},3,p,1);
    close_to(z,log(3),1e-12);
    close_to(p[0],1.0/3,1e-15);
    /* The offset disappears from all differences, including a target
     * below the maximum. The oracle reads the normalized probability. */
    const double offset = 0x1p50;
    double plain = softmax((double[]){2,0,-1},3,p,2);
    double translated = softmax((double[]){offset+2,offset,offset-1},3,p,2);
    CHECK(plain == translated);
    close_to(translated,-log(p[2]),1e-14);
    for (int i=-10; i<=10; ++i) {
        double x=i/3.0, h=1e-5;
        close_to(dgelu(x),(gelu(x+h)-gelu(x-h))/(2*h),1e-9);
    }
    Model *m=space(1,sizeof *m);
    initialize(m,STANDARD,16,1,17);
    double *grad=space(m->shape.count,sizeof *grad);
    grad[0]=3;
    grad[1]=4;
    double old=m->w[0];
    CHECK(step(m,grad)==5);
    close_to(m->m[0],.06,1e-15);
    close_to(m->v[0],.00036,1e-15);
    CHECK(m->w[0]==(float)(old*(1-.001*.01)-.001*.6/(.6+1e-8)));
    grad[0]=grad[1]=0;
    CHECK(step(m,grad)==0);
    close_to(m->m[0],.054,1e-15);
    close_to(m->v[0],.999*.00036,1e-15);
    free(grad);
    free(m);
}

void studies(void)
{
    decisions();
    ordinary_oracle();
    for (int i=0; i<3; ++i)
        polynomial(i);
    directions(STANDARD);
    directions(EXPANDED);
    directions(STRUCTURED);
    finite_rank();
    prefix();
    printf("dyadic_refinements=%zu\n",meter.refined);
    puts("polynomial_zeros=0,1,2 prefix=8 eviction=rebuild clip=both decisions=pass");
}
