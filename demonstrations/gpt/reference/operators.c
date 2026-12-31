/* Exact integer witnesses in binary64. All integer sums, including the
 * dot-product checks, stay below 2^53 in absolute value. */
#include "core.h"

static int coefficient(int n, int d, const double *a, int i, int j)
{
    int v = 1;
    for (int k=d-1; k>=0; --k) {
        v *= (int)a[(k*n+i%n)*n+j%n];
        i /= n;
        j /= n;
    }
    return v;
}

static double lift(int n, int d, const double *q, int i)
{
    double y = 1;
    for (int k=d-1; k>=0; --k, i/=n)
        y *= q[k*n+i%n];
    return y;
}

/* One local multiplication per input coefficient and output row.
 * Backward accumulates either input or factor adjoints over all fibers. */
static void mode(int total, int n, int stride, const double *w, const double *x,
                 double *y, const double *bar, double *dw)
{
    for (int start=0; start<total; start+=stride*n)
        for (int h=start; h<start+stride; ++h)
            for (int i=0; i<n; ++i)
                for (int j=0; j<n; ++j) {
                    int p = h+i*stride, q = h+j*stride;
                    if (bar) {
                        dw[i*n+j] += bar[p]*x[q];
                        y[q] += bar[p]*w[i*n+j];
                    } else
                        y[p] += w[i*n+j]*x[q];
                }
}

static double inner(const double *x, const double *y, int total)
{
    double v = 0;
    for (int i=0; i<total; ++i)
        v += x[i]*y[i];
    return v;
}

static void dense_input(int n, const double *a)
{
    int N=n*n*n*n;
    double *x[5], *dy[5], dw[1024]={0};
    for (int j=0; j<=4; ++j) {
        x[j]=space(N,sizeof(double));
        dy[j]=space(N,sizeof(double));
    }
    for (int j=0; j<N; ++j) {
        x[0][j]=((j%37)*(j%37)%37+3*j%17)%5-2;
        dy[4][j]=(j*7%23+j/3)%5-2;
    }
    int stride=1;
    for (int k=3; k>=0; --k) {
        mode(N,n,stride,a+k*n*n,x[3-k],x[4-k],NULL,NULL);
        stride*=n;
    }
    for (int k=0; k<4; ++k) {
        stride/=n;
        mode(N,n,stride,a+k*n*n,x[3-k],dy[3-k],dy[4-k],dw+k*n*n);
    }
    double obj = inner(x[4],dy[4],N);
    CHECK(obj==inner(x[0],dy[0],N));
    int rows=n<=4 ? N : 17;
    for (int test=0; test<rows; ++test) {
        int i=rows==N ? test : test*(N-1)/(rows-1);
        double y=0, dx=0;
        for (int j=0; j<N; ++j) {
            y += coefficient(n,4,a,i,j)*x[0][j];
            dx += coefficient(n,4,a,j,i)*dy[4][j];
        }
        CHECK(y==x[4][i] && dx==dy[0][i]);
    }
    for (int k=0; k<4; ++k) {
        /* Replace the complete kth factor by a direction. The multilinear
         * map on this line has no quadratic term. Use reverse axis order. */
        double dir[256], *p=space(N,sizeof(double)), *q=space(N,sizeof(double));
        for (int i=0; i<n*n; ++i)
            dir[i]=(3*i+i/7+k)%5-2;
        memcpy(p,x[0],N*sizeof(double));
        stride=N;
        for (int j=0; j<4; ++j) {
            stride/=n;
            memset(q,0,N*sizeof(double));
            mode(N,n,stride,j==k?dir:a+j*n*n,p,q,NULL,NULL);
            double *tmp=p;
            p=q;
            q=tmp;
        }
        CHECK(inner(dir,dw+k*n*n,n*n)==inner(p,dy[4],N));
        free(q);
        free(p);
    }
    printf("host modes n=%d entries=%d complete_rows_and_columns=%d loss=%.0f "
           "mult_dense=%llu mult_modes=%d reverse=%d probes=4\n",
           n,N,rows,obj,(unsigned long long)N*N,4*n*N,8*n*N);
    for (int k=0; k<=4; ++k) {
        free(dy[k]);
        free(x[k]);
    }
}

static void product(int d, int n)
{
    uint64_t dims[5], at[5];
    double a[1280], k[80], q[80], z[80]={0};
    int N=1;
    for (int h=0; h<d; ++h) {
        dims[h]=n;
        N*=n;
        for (int i=0; i<n; ++i) {
            k[h*n+i]=(i*3+h)%5-2;
            q[h*n+i]=(i*i+i/3+h*3)%7-3;
            for (int j=0; j<n; ++j)
                a[(h*n+i)*n+j]=((i*j+2*j+3*i+h)%5)-2;
        }
        for (int i=0; i<n; ++i)
            for (int j=0; j<n; ++j)
                z[h*n+i] += a[(h*n+i)*n+j]*k[h*n+j];
    }
    MeshValue *w=matrix(a,d,1,dims,dims);
    MeshValue *key=cp(k,d,1,dims), *query=cp(q,d,1,dims);
    MeshValue *y=apply(w,key);
    MeshValueInfo info;
    CHECK(mesh_value_describe(w,&info)==MESH_OK && info.logical_axis_count== (uint64_t)d);
    MeshInterval b=contract(query,y);
    double oracle=0;
    for (int i=0; i<N; ++i) {
        double v=lift(n,d,z,i);
        oracle += lift(n,d,q,i)*v;
        if (N<=256 || i==0 || i==N-1 || i%(N/8)==1) {
            int id=i;
            for (int j=d-1; j>=0; --j,id/=n)
                at[j]=id%n;
            MeshInterval obs=entry(y,d,at);
            CHECK(obs.lower<=v && obs.upper>=v && obs.upper-obs.lower<=1e-7*(1+fabs(v)));
            if (d==4) {
                double row=0;
                for (int j=0; j<N; ++j)
                    row += coefficient(n,d,a,i,j)*lift(n,d,k,j);
                CHECK(row==v);
            }
        }
    }
    CHECK(b.lower<=oracle && b.upper>=oracle && b.upper-b.lower<=1e-7*(1+fabs(oracle)));
    printf("S17→S15 d=%d n=%d width=%d slots=%llu/%d W_stored_bytes=%zu "
           "full_dot=%.0f\n",d,n,N,(unsigned long long)N*N,d*n*n,info.stored_bytes,oracle);
    mesh_value_release(y);
    mesh_value_release(query);
    mesh_value_release(key);
    mesh_value_release(w);
    if (d==4)
        dense_input(n,a);
}

int main(void)
{
    start_meter();
    for (int n=2; n<=16; n*=2)
        product(4,n);
    product(5,16);
    stop_meter();
    return 0;
}
