/* A complete row or column is small even when the full table is not.
 * Propagate the Cartesian selector through Mesh. Independently assemble
 * its image by prefix expansion and direct coefficient addressing. */
#include "core.h"

static unsigned digit(unsigned x, int axis)
{
    return x >> (12-4*axis) & 15u;
}

static double element(const double *a, unsigned row, unsigned col)
{
    double y=1;
    for (int b=0; b<4; ++b)
        y*=a[b*256+16*digit(row,b)+digit(col,b)];
    return y;
}

static void inspect_line(const double *a, const double *start, unsigned index, int row)
{
    const uint64_t dims[]={16,16,16,16};
    double op[1024], basis[64]={0};
    double *out=space(65536,sizeof *out);
    out[0]=1;
    int used=1;
    for (int b=0; b<4; ++b) {
        int d=(int)digit(index,b);
        basis[16*b+d]=1;
        for (int i=0; i<16; ++i)
            for (int j=0; j<16; ++j)
                op[256*b+16*i+j]=a[256*b+(row ? 16*j+i : 16*i+j)];
        /* Expand backwards to avoid overwriting the unconsumed prefix. */
        for (int i=used-1; i>=0; --i) {
            double p=out[i];
            for (int j=0; j<16; ++j)
                out[i*16+j]=p*op[b*256+16*j+d];
        }
        used*=16;
    }
    MeshValue *w=matrix(op,4,1,dims,dims), *x=cp(basis,4,1,dims);
    MeshValue *y=apply(w,x);
    double largest=0;
    for (int i=0; i<used; ++i) {
        unsigned r=row ? index : (unsigned)i, c=row ? (unsigned)i : index;
        CHECK(out[i]==element(a,r,c));
        largest=fmax(largest,fabs(out[i]-element(start,r,c)));
    }
    CHECK(largest>0);
    for (unsigned j=0; j<=16; ++j) {
        unsigned i=j*65535/16;
        uint64_t coords[4];
        for (int b=0; b<4; ++b)
            coords[b]=digit(i,b);
        MeshInterval cell=entry(y,4,coords);
        CHECK(cell.lower<=out[i] && out[i]<=cell.upper);
        CHECK(certified(cell)==(float)out[i]);
    }
    printf("trained_%s=%u cells=%d probes=17 max_change=%.9g\n",
           row ? "row" : "column",index,used,largest);
    mesh_value_release(y);
    mesh_value_release(x);
    mesh_value_release(w);
    free(out);
}

void inspect_trained(const Model *m, const double *initial)
{
    CHECK(m->step==1 && m->shape.family==EXPANDED && m->shape.n==16);
    const double *a=m->w+m->shape.factor;
    inspect_line(a,initial,0x1234,0);
    inspect_line(a,initial,0xfedc,1);

    /* The four entries in Tensor.outside come from column zero.
     * One unconstrained update changes its image on the origin basis. */
    double ones[1024];
    for (int i=0; i<1024; ++i)
        ones[i]=1;
    double x=element(ones,0,0), y=element(ones,0x1100,0);
    double z=element(ones,0x0100,0), t=element(ones,0x1000,0);
    CHECK(x*y==z*t && (x+1)*y!=z*t);
}
