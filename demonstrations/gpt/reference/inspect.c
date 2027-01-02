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

/* F20 is a binary64 image of the coefficients. Materialize each
 * product before addition even on targets with wider registers. */
static double image(const double *w, int rank, int down, int row, int col)
{
    const int a = down ? 16 : 8, b = down ? 24 : 12, e = down ? 12 : 24;
    double value = 0;
    for (int r = 0; r < rank; ++r) {
        const double *term = w+416*r;
        volatile double product = term[row/e*a+col/b] * term[128+row%e*b+col%b];
        volatile double next = value + product;
        value = next;
    }
    return value;
}

/* Independent dense construction in factor coordinates. Expanding
 * the terms in order retains the required per-entry rounding. */
static void render_map(const double *w, int rank, int down, double *out)
{
    const int a = down ? 16 : 8, b = down ? 24 : 12;
    const int c = down ? 8 : 16, e = down ? 12 : 24;
    memset(out,0,D*F*sizeof *out);
    for (int r = 0; r < rank; ++r, w += 416)
        for (int u = 0; u < c; ++u)
            for (int i = 0; i < a; ++i)
                for (int v = 0; v < e; ++v)
                    for (int j = 0; j < b; ++j)
                        out[((u*e+v)*a+i)*b+j] += w[u*a+i]*w[c*a+v*b+j];
}

/* Transpose both rectangular factors for a row request. Apply a
 * single CP selector and retain the result for all requested cells. */
static MeshValue *line(const double *w, int rank, int down, int row, int index)
{
    const int a = down ? 16 : 8, b = down ? 24 : 12;
    const int c = down ? 8 : 16, e = down ? 12 : 24;
    const uint64_t in[] = {a,b}, out[] = {c,e};
    double transposed[MAXR*416], unit[40] = {0};
    if (row) {
        for (int r = 0; r < rank; ++r) {
            for (int i = 0; i < c*a; ++i)
                transposed[r*416+i%a*c+i/a] = w[r*416+i];
            for (int i = 0; i < e*b; ++i)
                transposed[r*416+128+i%b*e+i/b] = w[r*416+128+i];
        }
    }
    const uint64_t *shape = row ? out : in;
    unit[index/shape[1]] = 1;
    unit[shape[0]+index%shape[1]] = 1;
    MeshValue *op = matrix(row ? transposed : w,2,rank,row ? in : out,shape);
    MeshValue *x = cp(unit,2,1,shape);
    MeshValue *result = apply(op,x);
    mesh_value_release(x);
    mesh_value_release(op);
    return result;
}

void inspect_ffn(const Model *trained, const Model *initial)
{
    CHECK(trained->step==1 && trained->shape.family==STRUCTURED && !initial->step);
    const int rank = trained->shape.rank;
    CHECK(rank==2 && initial->shape.rank==rank);
    double *now=space(D*F,sizeof *now), *old=space(D*F,sizeof *old);
    for (int down = 0; down < 2; ++down) {
        Block block = trained->shape.block[0];
        const int offset = down ? block.down : block.up;
        const double *a = trained->w+offset, *b = initial->w+offset;
        render_map(a,rank,down,now);
        render_map(b,rank,down,old);
        const int cols = down ? F : D;
        for (int row = 0; row < 2; ++row) {
            int n = row ? cols : D*F/cols;
            int fixed = D*F/n-1;
            int radix = (row == down) ? 24 : 12;
            MeshValue *values = line(a,rank,down,row,fixed);
            double response[F+2], delta[F+2];
            int changed = 0;
            /* Reverse the entire line, then repeat the first and last. */
            for (int k = 0; k < n+2; ++k) {
                int j = k < n ? n-1-k : (k == n ? n-1 : 0);
                int u = row ? fixed : j, v = row ? j : fixed;
                response[k] = image(a,rank,down,u,v);
                delta[k] = response[k] - image(b,rank,down,u,v);
                changed += delta[k] != 0;
                MeshInterval range = entry(values,2,(uint64_t[]){j/radix,j%radix});
                CHECK(range.lower <= response[k] && response[k] <= range.upper);
            }
            mesh_value_release(values);
            for (int k = 0; k < n; ++k) {
                int pos = row ? fixed*cols+n-1-k : (n-1-k)*cols+fixed;
                CHECK(response[k]==now[pos] && delta[k]==now[pos]-old[pos]);
            }
            CHECK(changed && response[n]==response[0] && response[n+1]==response[n-1]);
            CHECK(delta[n]==delta[0] && delta[n+1]==delta[n-1]);
        }
    }
    free(old);
    free(now);
    /* A wider sum would preserve 2^-53. Nearest-even drops the
     * half-ulp at one before cancellation with the next term. */
    double w[4*416]={0};
    w[0]=1;
    w[416]=0x1p-53;
    w[832]=-1;
    for (int r=0; r<4; ++r)
        w[416*r+128]=1;
    CHECK(image(w,4,0,0,0)==0 && image(w,4,1,0,0)==0);
    puts("FFN inspection up+down R=2 rows+columns=4 requests=968 deltas=968 binary64_tie=0");
}
