/* Independent banded LDL on every modified physical model. The scalar
 * certificate enters only the Mesh path. Do not use it to form the band. */
#include "check.h"
#include "certificate.h"

enum { PANELS=512, N=1986, WIDTH=7, CASES=4096 };
typedef double Band[N][WIDTH+1];
static Band assembled, l;
static double base[N], x[N];
static int map[2*(PANELS+1)][2];
static size_t strict, members, solve_ops;

/* Assemble the lower triangle using Cartesian slopes in 4 by 3 panels.
 * For a diagonal k=25, multiplying each cosine by 5 clears both divisors. */
static void member(int a, int b, int dx, int dy, int scale)
{
    const int dof[] = {map[a][0],map[a][1],map[b][0],map[b][1]};
    const int coeff[] = {-dx,-dy,dx,dy};
    for (int i=0;i<4;i++)
        for (int j=0;j<4;j++) {
            const int r=dof[i], c=dof[j];
            if (c >= 0 && r >= c) {
                CHECK(r-c <= WIDTH);
                assembled[r][r-c] += scale*coeff[i]*coeff[j];
            }
        }
    members++;
}

static int assemble(void)
{
    int free_count=0;
    for (int j=0;j<=PANELS;j++) {
        map[2*j][0]=j ? free_count++ : -1;
        map[2*j][1]=j%8 ? free_count++ : -1;
        map[2*j+1][0]=free_count++;
        map[2*j+1][1]=free_count++;
    }
    CHECK(free_count==N);
    for (int i=0;i<=2*PANELS;i+=2) {
        member(i,i+1,0,1,18);
        if (i==2*PANELS)
            break;
        member(i,i+2,1,0,16);
        member(i+1,i+3,1,0,16);
        member(i,i+3,4,3,1);
        member(i+1,i+2,4,-3,1);
    }
    for (int i=0;i<N;i++)
        for (int k=1;k<=WIDTH && k<=i;k++)
            strict += assembled[i][k]!=0;
    CHECK(members==2561 && strict>=3072 && map[PANELS][1]==-1);
    return map[PANELS+1][1];
}

static void direct(int at, double change)
{
    memcpy(l,assembled,sizeof l);
    l[at][0]+=change;
    for (int i=0;i<N;i++) {
        CHECK(l[i][0]>0);
        for (int j=i+1;j<=i+WIDTH && j<N;j++) {
            const double a=l[j][j-i]/l[i][0];
            for (int k=j;k<=i+WIDTH && k<N;k++)
                l[k][k-j]-=a*l[k][k-i];
            l[j][j-i]=a;
        }
    }
    solve_ops=0;
    memset(x,0,sizeof x);
    x[at]=-1;
    for (int i=0;i<N;i++)
        for (int j = 1; j <= WIDTH && j <= i; j++) {
            x[i] -= l[i][j] * x[i-j];
            solve_ops += 2;
        }
    for (int i = 0; i < N; i++) {
        x[i] /= l[i][0];
        solve_ops++;
    }
    for (int i = N-1; i >= 0; i--)
        for (int j = 1; j <= WIDTH && j <= i; j++) {
            x[i-j] -= l[i][j] * x[i];
            solve_ops += 2;
        }
    CHECK(solve_ops>=4*strict+N);
}

int main(int argc,char **argv)
{
    CHECK(argc==2);
    FILE *expected=fopen(argv[1],"r");
    CHECK(expected);
    begin();
    const int at=assemble();
    direct(at,0);
    memcpy(base,x,sizeof base);
    const MeshNumberInput stiffness={.numerator={1,COUNT(num),num},.denominator={1,COUNT(den),den}};
    const MeshNumberInput one=ratio(1,1);
    MeshNumberInput weights[12];
    for (int i=0;i<12;i++)
        weights[i]=ratio(1<<i,512);
    const MeshRankOneFamilyInput model={MESH_DOMAIN_Q,1,12,&stiffness,&one,&one,weights,ratio(0,1)};
    MeshValue *response=family(&model);
    MeshValue *unit=vector((int[]){1},1);
    MeshValue *probe=observe(response,unit);
    double previous=1;
    for (int k=0;k<CASES;k++) {
        uint64_t z[12];
        for (size_t i=0;i<12;i++)
            z[i]=(k>>i)&1;
        MeshValue *y=evaluate(probe,z,12,true);
        char line[1024], actual[1024];
        CHECK(fgets(line,sizeof line,expected) && strchr(line,'\n'));
        *strchr(line,'\n')=0;
        MeshBlob blob = {0};
        OK(mesh_value_export(ctx, y, "text/canonical", NULL, 0, &blob));
        CHECK(blob.size < sizeof actual && blob.size == strlen(line));
        memcpy(actual, blob.data, blob.size);
        actual[blob.size] = 0;
        mesh_blob_release(ctx, &blob);
        CHECK(!strcmp(actual,line));
        mesh_value_release(y);
        char *end=NULL;
        const double a=strtod(actual,&end);
        CHECK(*end=='/');
        const double b=strtod(end+1,&end);
        const double result=a/b;
        CHECK(!*end && result>0 && result<previous);
        previous=result;
        direct(at,(2*k-4095)/512.0);
        CHECK(fabs(result+x[at])<=1e-10);
        /* Recover all coordinates from the base shape, outside the probe
         * workload. This is also a check against the independent band solve. */
        const double scale = result/(-base[at]);
        for (int i=0;i<N;i++)
            CHECK(fabs(x[i]-base[i]*scale)<=1e-10);
    }
    CHECK(fgetc(expected)==EOF && !ferror(expected) && !fclose(expected));
    mesh_value_release(probe);
    mesh_value_release(unit);
    mesh_value_release(response);
    const uint64_t direct_floor=(4*strict+N)*CASES, compact=14*CASES;
    CHECK(direct_floor>=601*compact);
    printf("bridge ok panels=512 members=%zu free=%d strict=%zu cases=%d coordinates=%d\n",
           members,N,strict,CASES,N*CASES);
    printf("probe exact=4096 sparse-solve-floor=%llu S27=%llu gate=601x passed\n",
           (unsigned long long)direct_floor,(unsigned long long)compact);
    printf("band substitutions=%zu operations=%zu\n",solve_ops,solve_ops*CASES);
    finish();
    return 0;
}
