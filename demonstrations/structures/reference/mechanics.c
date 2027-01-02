/* Dimensional examples use small normalized units. Integer products are
 * bounded here by the explicit fixture sizes, never by user input. */
#include "exact.h"

static void result(int *matrix, int *load, size_t n, const char *const *want, Q *out)
{
    MeshValue *a=csr(matrix,n), *p=NULL, *f=vector(load,n);
    MeshValue *l=ldlt(a,n,&p), *u=solve(l,f);
    checked_column(u,n,out,want);
    mesh_value_release(u);
    mesh_value_release(l);
    mesh_value_release(p);
    mesh_value_release(f);
    mesh_value_release(a);
}

static void field(int *matrix, int *load, size_t n, const char *const *want)
{
    Q out[6];
    CHECK(n <= COUNT(out));
    result(matrix,load,n,want,out);
}

/* Fixed ends at -d and one free joint at zero. Length L, area 1,
 * E=(e+1)L³. Orthogonal axes give independent analytical bar forces. */
static void truss(int dim, int length, int d[3][3])
{
    int a[9]={0}, f[3]={0}, reaction[3]={0};
    for (int e=0;e<dim;e++) {
        int projection=0;
        for (int i=0;i<dim;i++) {
            projection+=d[e][i]*(i+1);
            for (int j=0;j<dim;j++)
                a[i*dim+j]+=(e+1)*d[e][i]*d[e][j];
        }
        int modulus=(e+1)*length*length*length;
        int stress=modulus*projection/(length*length);
        for (int i=0;i<dim;i++)
            reaction[i]-=stress*d[e][i]/length;
    }
    const int planar[]={1,2}, spatial[]={1,2,3};
    for (int i=0;i<dim;i++) {
        for (int j=0;j<dim;j++)
            f[i]+=a[i*dim+j]*(dim==2 ? planar[j] : spatial[j]);
        CHECK(f[i]==-reaction[i]);
    }
    Q actual[3];
    result(a,f,(size_t)dim,(const char *[]){"1","2","3"},actual);
    for (int i = 0; i < dim; ++i) {
        int restored = 0;
        for (int e = 0; e < dim; ++e) {
            int extension = 0;
            for (int j = 0; j < dim; ++j)
                extension += d[e][j]*integral(actual[j]);
            restored -= (e+1)*extension*d[e][i];
        }
        CHECK(restored == reaction[i]);
    }
    printf("truss ok dimensions=%d load=%d,%d,%d reactions=balanced\n",dim,f[0],f[1],f[2]);
}

static void frame(void)
{
    int tip[]={12,-6,-6,4}, shear[]={6,0};
    field(tip,shear,2,(const char *[]){"2","3"});
    /* Two unit elements. Work in right-handed local axes. With the member
     * along global +Y its two in-plane translations map to (-v,u). */
    const int kb[][4]={{12,6,-12,6},{6,4,-6,2},{-12,-6,12,-6},{6,2,-6,4}};
    int a[36]={0}, load[]={0,0,0,3,6,0};
    for (int e=0;e<2;e++) {
        const int start=3*(e-1);
        int ix[]={start+1,start+2,start+4,start+5};
        for (int i=0;i<4;i++)
            for (int j=0;j<4;j++)
                if (ix[i]>=0 && ix[j]>=0)
                    a[ix[i]*6+ix[j]]+=kb[i][j];
        a[(start+3)*7]+=3;
        if (start>=0) {
            a[0]+=3;
            a[3]-=3;
            a[18]-=3;
        }
    }
    Q answer[6];
    result(a,load,6,(const char *[]){"1","5","9","2","16","12"},answer);
    /* Exact cantilever u=x, v=x²(6-x), v'=12x-3x². */
    for (int e=0;e<2;e++) {
        const int j=e+1;
        int d[]={e ? integral(answer[1]) : 0, e ? integral(answer[2]) : 0,
                 integral(answer[3*e+1]), integral(answer[3*e+2])};
        CHECK(d[2] == j*j*(6-j) && d[3] == 12*j-3*j*j);
        int end[]={-6,-6*(2-e),6,6*(2-j)};
        for (int i=0;i<4;i++) {
            int x=0;
            for (int k=0;k<4;k++)
                x+=kb[i][k]*d[k];
            CHECK(x==end[i]);
        }
    }
    /* Orthogonal bending EI=2, shear -12. Torsion GJ=5, torque 10.
     * Last two entries are transverse tip DOF and its paired slope. */
    int spatial[]={3,0,0,0,0,0, 0,5,0,0,0,0, 0,0,12,-6,0,0,
                   0,0,-6,4,0,0, 0,0,0,0,24,-12, 0,0,0,0,-12,8};
    field(spatial,(int[]){3,10,6,0,-12,0},6,(const char *[]){"1","2","2","3","-2","-3"});
    /* Uniform load 12 over a unit member gives free end forces (6,-1).
     * Support nodal forces minus equivalent fixed loads give (-12,-6). */
    const int q = 12;
    result(tip,(int[]){q/2,-q/12},2,(const char *[]){"3/2","2"},answer);
    int twice_v = integral(mul(integer(2),answer[0])), slope = integral(answer[1]);
    CHECK(-6*twice_v+6*slope-q/2==-12 && -3*twice_v+2*slope-q/12==-6);
    puts("beam ok tip=2,3 uniform=3/2,2 frame=2,16,12 torque-rotation=2");
}

/* A unit frame with local axes equal to the rows of m/3. The free joint
 * has a full spatial wrench. Form 9 T^t K T so the CSR entries are integral.
 * Rotation about local y has the opposite sign to the local z slope. */
static void rotated(void)
{
    Q basis[3][3], answer[6];
    CHECK(axes((int[]){1,2,2},(int[]){3,3,0},basis));
    int m[3][3];
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
            m[i][j] = integral(mul(integer(3),basis[i][j]));
    const int k[6][6] = {
        {3, 0, 0, 0, 0, 0}, {0, 12, 0, 0, 0, -6}, {0, 0, 24, 0, 12, 0},
        {0, 0, 0, 5, 0, 0}, {0, 0, 12, 0, 8, 0}, {0, -6, 0, 0, 0, 4}
    };
    const int load[] = {3, 6, -12, 10, 0, 2};
    const int anchor[] = {-3, -6, 12, -10, -12, -8};
    int global[6]; /* three times the exported field */
    int a[36] = {0}, f[6] = {0}, reaction[6] = {0}, u[6] = {0};
    for (int i = 0; i < 6; i++) {
        for (int r = 0; r < 3; r++) {
            const int h = 3 * (i / 3) + r;
            f[i] += 3 * m[r][i % 3] * load[h];
            reaction[i] += 3 * m[r][i % 3] * anchor[h];
            for (int j = 0; j < 6; j++)
                for (int s = 0; s < 3; s++)
                    a[i * 6 + j] += m[r][i % 3] * k[h][3 * (j / 3) + s] * m[s][j % 3];
        }
    }
    result(a, f, 6, (const char *[]){"11/3", "1/3", "-2/3", "-2/3", "17/3", "-7/3"}, answer);
    for (int i = 0; i < 6; ++i)
        global[i] = integral(mul(integer(3),answer[i]));
    for (int i = 0; i < 6; ++i) {
        for (int r = 0; r < 3; ++r)
            u[i] += m[i % 3][r] * global[3*(i/3)+r];
        CHECK(u[i] % 9 == 0);
        u[i] /= 9;
    }
    int work = 0;
    for (int i = 0; i < 6; i++) {
        int row = 0;
        for (int j = 0; j < 6; j++)
            row += k[i][j] * u[j];
        CHECK(row == load[i]);
        work += global[i] * f[i];
    }
    for (int i = 0; i < 3; i++) {
        const int j = (i + 1) % 3, h = (i + 2) % 3;
        CHECK(f[i] + reaction[i] == 0);
        CHECK(3 * (f[i + 3] + reaction[i + 3]) + m[0][j] * f[h] - m[0][h] * f[j] == 0);
    }
    /* Cubic Hermite at the middle. E=2, A=3/2, Iy=1, Iz=1/2, GJ=5. */
    int twice_energy = 3 * u[0] * u[0] + 5 * u[3] * u[3], curvature[2];
    for (int i = 0; i < 2; i++) {
        const int tip = u[1 + i], slope = i ? -u[4] : u[5];
        const int b = 3 * tip - slope, c = slope - 2 * tip, ei = i + 1;
        CHECK(2 * b + c == (i ? -5 : 7)); /* eight times midspan deflection */
        curvature[i] = 2 * b + 3 * c;
        CHECK(ei * 6 * c == anchor[1 + i]);
        CHECK((i ? 1 : -1) * ei * 2 * b == anchor[5 - i]);
        twice_energy += ei * (4 * b * b + 12 * b * c + 12 * c * c);
    }
    CHECK(twice_energy == 75 && work == 27 * twice_energy);
    CHECK(2 * (u[0] - curvature[0] - curvature[1]) == -2);
    CHECK(2 * (u[0] + curvature[0] + curvature[1]) == 6);
    puts("spatial ok midpoint=7/8,-5/8 fibre=-2,6 force=0 moment=0 twice-energy=75");
}

static void correction_apply(const Q base[3])
{
    const MeshNumberInput zero={0}, a=ratio(1,1), c=ratio(4,1);
    MeshNumberInput left[]={zero,zero,c,zero,zero,c}, right[]={zero,zero,a,zero,zero,a};
    const MeshLowRankInput raw={MESH_DOMAIN_Q,3,3,2,left,right,6,6};
    MeshValue *op=import_value("linear.low_rank@1",&raw,sizeof raw);
    MeshValue *v=vector((int[]){integral(base[0]),integral(base[1]),integral(base[2])},3);
    MeshValue *y=run("S20.low_rank.apply.v1","linear.apply",op,v,NULL,"vector.number@1");
    entries(y,3,(const char *[]){"0","4","4"});
    mesh_value_release(y);
    mesh_value_release(v);
    mesh_value_release(op);
}

/* The two serial pairs have fixed right-hand stiffness 2. Store twice
 * each local Schur contribution while the two interiors are separate. */
typedef struct {
    bool active;
    int key[2], twice[2];
} Partition;

static void spring(int a[9], int i, int j, int stiffness)
{
    a[3*i+i] += stiffness;
    a[3*j+j] += stiffness;
    a[3*i+j] -= stiffness;
    a[3*j+i] -= stiffness;
}

static bool response(Partition *cache, const int left[2], int link, int *hits, Q u[3])
{
    int a[9] = {0};
    for (int j = 0; j < 2; ++j) {
        a[4*(j+1)] += left[j];
        spring(a,0,j+1,2);
    }
    spring(a,1,2,link);
    /* Check the new private off-diagonals before testing either key.
     * Retire the split and solve with every free DOF on the boundary. */
    if (a[5] || a[7]) {
        *cache = (Partition){0};
        result(a,(int[]){4,0,0},3,NULL,u);
        return true;
    }
    for (int j = 0; j < 2; ++j) {
        int t = left[j];
        if (cache->active && t == cache->key[j]) {
            ++*hits;
        } else {
            CHECK((4*t)%(t+2) == 0);
            cache->twice[j] = 4*t/(t+2);
            cache->key[j] = t;
        }
    }
    cache->active = true;
    int den = cache->twice[0]+cache->twice[1];
    if (!den)
        return false;
    u[0] = fraction(8,den);
    for (int j = 0; j < 2; ++j)
        u[j+1] = mul(fraction(2,left[j]+2),u[0]);
    return true;
}

/* Independent cuts. Sum the two fixed-end forces, then subtract the
 * midpoint balances to eliminate the loaded end and obtain x/z. */
static void cut_field(const int left[2], int link, const Q u[3])
{
    int p = left[0], q = left[1], a = p+2+2*link, b = q+2+2*link;
    int den = p*b + q*a;
    Q x = fraction(4*b,den), z = fraction(4*a,den);
    Q y = add(integer(1),mul(fraction(1,2),add(x,z)));
    CHECK(!sub(u[0],y).n && !sub(u[1],x).n && !sub(u[2],z).n);
}

static void insert_link(Partition cache, const int left[2], const Q old[3])
{
    CHECK(cache.active && cache.key[0] == left[0] && cache.key[1] == left[1]);
    int hits = 0;
    Q joined[3], restored[3];
    CHECK(response(&cache,left,2,&hits,joined));
    CHECK(!cache.active && !hits);
    /* The old field fails equilibrium under the added spring. */
    Q top = mul(integer(2),sub(old[0],old[1]));
    Q bottom = mul(integer(2),sub(old[0],old[2]));
    Q cross = mul(integer(2),sub(old[1],old[2]));
    Q r0 = sub(add(top,bottom),integer(4));
    Q r1 = sub(add(mul(integer(left[0]),old[1]),cross),top);
    Q r2 = sub(sub(mul(integer(left[1]),old[2]),cross),bottom);
    CHECK(!r0.n && !sub(r1,fraction(-4,5)).n && !sub(r2,fraction(4,5)).n);
    cut_field(left,2,joined);
    CHECK(!sub(joined[0],fraction(14,9)).n && !sub(joined[1],fraction(4,9)).n &&
          !sub(joined[2],fraction(2,3)).n);
    CHECK(response(&cache,left,0,&hits,restored));
    CHECK(cache.active && !hits);
    cut_field(left,0,restored);
    puts("link ok keys=6,2 old-residual=0,-4/5,4/5 retired=2 hits=0 field=14/9,4/9,2/3 rebuilt=2");
}

static void edits(void)
{
    const int left[][2]={{2,2},{6,2},{6,6},{2,6},{2,2},{0,2},{0,0},{2,2}};
    Partition cache = {0};
    int hits = 0;
    for (size_t k=0;k<COUNT(left);k++) {
        Q u[3];
        if (!response(&cache,left[k],0,&hits,u)) {
            CHECK(left[k][0]==0 && left[k][1]==0);
            continue;
        }
        cut_field(left[k],0,u);
        if (k == 1)
            insert_link(cache,left[k],u); /* fork the eight-state trace */
    }
    CHECK(hits==6);
    /* A prescribed extension of one unit at the upper fixed end. */
    int base[]={4,-2,-2,-2,4,0,-2,0,4};
    field(base,(int[]){4,2,0},3,(const char *[]){"5/2","7/4","5/4"});
    puts("edits ok states=8 hits=6 coupled=repartitioned prescribed=5/2");
}

void mechanical(const Q base[3])
{
    truss(2,5,(int[][3]){{3,4,0},{-4,3,0},{0}});
    truss(3,3,(int[][3]){{1,2,2},{2,1,-2},{-2,2,-1}});
    frame();
    rotated();
    correction_apply(base);
    edits();
}
