/* Exhaust every combination of member, action and load position on
 * the four-bar model. Cramer's rule is used only for this 3x3 oracle.
 * No rank update or prepared information enters its physical assembly. */
#include "exact.h"

static int det(const int *a)
{
    return a[0]*(a[4]*a[8]-a[5]*a[7])-a[1]*(a[3]*a[8]-a[5]*a[6])+
           a[2]*(a[3]*a[7]-a[4]*a[6]);
}

static void expected_text(char *text, int x, int y)
{
    CHECK(x>=0 && y>0);
    int a=x, b=y;
    while (b) {
        int t=a%b;
        a=b;
        b=t;
    }
    if (y==a)
        snprintf(text,32,"%d",x/a);
    else
        snprintf(text,32,"%d/%d",x/a,y/a);
}

static int physical(int bar, int delta, int station, int *numerator)
{
    int k[]={2,2,2,2};
    k[bar]+=delta;
    const int a[]={k[1]+k[3],-k[1],-k[3],-k[1],k[0]+k[1],0,-k[3],0,k[2]+k[3]};
    int denominator=det(a);
    CHECK(denominator>0);
    for (int j=0;j<3;j++) {
        int m[9];
        memcpy(m,a,sizeof m);
        for (int i=0;i<3;i++)
            m[3*i+j]=4*(i==station);
        numerator[j]=det(m);
    }
    CHECK(k[0]*numerator[1]+k[2]*numerator[2]==4*denominator);
    return denominator;
}

void campaign(void)
{
    const int dir[][3]={{0,1,0},{1,-1,0},{0,0,1},{1,0,-1}};
    MeshNumberInput base[]={ratio(4,1),ratio(-2,1),ratio(4,1),ratio(-2,1),ratio(0,1),ratio(4,1)};
    MeshNumberInput weights[]={ratio(3,2),ratio(3,2)};
    Q best = integer(0), worst = integer(0);
    unsigned hi=0, lo=0;
    for (int member=0;member<4;member++) {
        for (int load=0;load<3;load++) {
            MeshNumberInput b[3], f[3];
            for (int i=0;i<3;i++) {
                b[i]=ratio(dir[member][i],1);
                f[i]=ratio(4*(i==load),1);
            }
            const MeshRankOneFamilyInput m={MESH_DOMAIN_Q,3,2,base,b,f,weights,ratio(1,1)};
            MeshValue *r=family(&m);
            for (int change=0;change<3;change++) {
                const uint64_t signs[]={(uint64_t)(change>=1),(uint64_t)(change==2)};
                int x[3], d=physical(member,3*change-2,load,x);
                char values[3][32];
                for (int j=0;j<3;j++)
                    expected_text(values[j],x[j],d);
                MeshValue *answer=evaluate(r,signs,2,false);
                Q result[3];
                checked_column(answer,3,result,(const char *[]){values[0],values[1],values[2]});
                mesh_value_release(answer);
                if (change == 0) {
                    const unsigned bit = 1u << (3 * member + load);
                    if (!hi || sub(result[0],best).n > 0) {
                        best = result[0];
                        hi = 0;
                    }
                    if (!lo || sub(result[0],worst).n < 0) {
                        worst = result[0];
                        lo = 0;
                    }
                    if (!sub(result[0],best).n)
                        hi |= bit;
                    if (!sub(result[0],worst).n)
                        lo |= bit;
                }
            }
            mesh_value_release(r);
        }
    }
    CHECK(!sub(best,integer(4)).n && !worst.n);
    CHECK(hi == 0x34bu && lo == 0x810u); /* 0,1,3,6,8,9 and 4,11 */
    /* Gravity is proportional to added area. Double the mass and
     * stiffness of the upper left bar. The midpoint load goes from
     * one to two with an equal fixed-end contribution. */
    int a[]={4,-2,-2,-2,6,0,-2,0,4};
    MeshValue *op=csr(a,3), *pattern=NULL, *f=vector((int[]){4,2,0},3);
    MeshValue *l=ldlt(op,3,&pattern), *u=solve(l,f);
    Q field[3];
    checked_column(u,3,field,(const char *[]){"2","1","1"});
    CHECK(4*integral(field[1])+2*integral(field[2])+2==4+2+2);
    mesh_value_release(u);
    mesh_value_release(l);
    mesh_value_release(f);
    mesh_value_release(pattern);
    mesh_value_release(op);
    puts("campaign ok members=4 changes=3 positions=3 vectors=36 envelope=0..4 ties=2,6 gravity=updated");
}
