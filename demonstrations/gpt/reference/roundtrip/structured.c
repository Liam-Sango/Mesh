/* M06 with four fixed selectors. Only the corresponding panel is trainable.
 * Keep the two public weight handles until this revision is retired. */
#include "../core.h"
#include "panels.h"
#include <float.h>

static MeshValue *map[2];
static size_t rows, imports;

static MeshValue *bind(int in, int out, const double *w)
{
    double *data=space(4*(PANEL+4),sizeof *data);
    for (int r=0; r<4; ++r) {
        double *term=data+r*(PANEL+4);
        term[r]=1;
        memcpy(term+4,w+r*PANEL,PANEL*sizeof *w);
    }
    uint64_t x[]={2,in/2}, y[]={2,out/2};
    MeshValue *weight=matrix(data,2,4,y,x);
    free(data);
    ++imports;
    return weight;
}

static void retire(void)
{
    for (int i=0; i<2; ++i) {
        mesh_value_release(map[i]);
        map[i]=NULL;
    }
}

/* A straddling cell gets a wider enclosure of that dot only. Read from
 * the panels directly. Refuse if the intersection still has two stores. */
static double refine(int in, int out, int row, const double *w,
                     const double *x, MeshInterval box)
{
    long double lo=0, hi=0;
    CHECK(LDBL_MANT_DIG>=64 && isfinite(box.lower) && isfinite(box.upper));
    for (int i=0; i<in; ++i) {
        long double p=(long double)w[panel_index(in,out,row,i)]*x[i];
        lo=nextafterl(lo+nextafterl(p,-INFINITY),-INFINITY);
        hi=nextafterl(hi+nextafterl(p,INFINITY),INFINITY);
    }
    lo=fmaxl(lo,box.lower);
    hi=fminl(hi,box.upper);
    CHECK(lo<=hi && lo>=-FLT_MAX && hi<=FLT_MAX && (float)lo==(float)hi);
    ++meter.refined;
    return (float)lo==0 ? 0:(float)lo;
}

static void project(int down, const double *w, const double *x, double *y, int n)
{
    int in=down ? F:D, out=down ? D:F;
    if (!map[down])
        map[down]=bind(in,out,w);
    uint64_t dims[]={2,in/2};
    for (int t=0; t<n; ++t, x+=in, y+=out) {
        double terms[F+4]={0};
        for (int i=0; i<2; ++i) {
            double *term=terms+i*(2+in/2);
            term[i]=1;
            memcpy(term+2,x+i*in/2,(in/2)*sizeof *x);
        }
        MeshValue *input=cp(terms,2,2,dims), *z=apply(map[down],input);
        for (int i=0; i<out; ++i) {
            uint64_t at[]={i/(out/2),i%(out/2)};
            MeshInterval b=entry(z,2,at);
            y[i]=fits_cell(b) ? certified(b):refine(in,out,i,w,x,b);
        }
        mesh_value_release(z);
        mesh_value_release(input);
    }
    if (down)
        rows+=n;
}

/* M08. The fixed selector chooses one source and one destination half.
 * For a given input coordinate accumulate output rows in increasing order.
 * For a given B entry accumulate examples in chronological order. */
static void backward(int down, const double *w, const double *x, const double *dy,
                     double *dx, double *dw, int n)
{
    int b=(down ? F:D)/2, e=(down ? D:F)/2;
    memset(dx,0,(size_t)n*2*b*sizeof *dx);
    for (int r=0; r<4; ++r) {
        int src=(r%2)*b, dst=(r/2)*e;
        for (int t=0; t<n; ++t)
            linear_back(w+r*PANEL,x+t*2*b+src,dy+t*2*e+dst,dx+t*2*b+src,dw+r*PANEL,b,e);
    }
    /* Up is last in reverse. Never reuse a handle across an optimizer step. */
    if (!down)
        retire();
}

int main(int argc, char **argv)
{
    Maps maps={project,backward};
    profile();
    start_meter();
    int status=experiment(argc,argv,&maps,1);
    retire();
    CHECK(rows && meter.applied==rows*2 && meter.evaluated==rows*(D+F));
    CHECK(meter.rounded+meter.refined==meter.evaluated);
    report_usage();
    printf("rows=%zu weight_imports=%zu refined=%zu\n",rows,imports,meter.refined);
    stop_meter();
    return status;
}
