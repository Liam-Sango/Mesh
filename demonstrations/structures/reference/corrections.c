/* Two independent axial paths share a loaded end. Each midpoint is a
 * private coordinate. The free order is end, upper, lower. Units kN, mm. */
#include "exact.h"

static const int k[] = {4,-2,-2, -2,4,0, -2,0,4};
static const int force[] = {4,0,0};

static void sparse(Q responses[4][3])
{
    MeshValue *a = csr(k,3), *pattern = NULL;
    MeshValue *factor = ldlt(a,3,&pattern);
    const int loads[][3] = {{4,0,0},{0,1,0},{0,0,1},{4,1,0}};
    const char *targets[][3] = {{"2","1","1"},{"1/4","3/8","1/8"},
                                {"1/4","1/8","3/8"},{"9/4","11/8","9/8"}};
    for (size_t i=0;i<COUNT(loads);i++) {
        MeshValue *f = vector(loads[i],3);
        MeshValue *x = solve(factor,f);
        checked_column(x,3,responses[i],targets[i]);
        MeshValue *r = run("S21.csr.apply.v1","linear.apply",a,x,NULL,"vector.number@1");
        const char *want[3];
        for (size_t j=0;j<3;j++)
            want[j]=loads[i][j]==4 ? "4" : (loads[i][j] ? "1" : "0");
        entries(r,3,want);
        mesh_value_release(r);
        mesh_value_release(x);
        mesh_value_release(f);
    }
    mesh_value_release(factor);
    mesh_value_release(pattern);
    mesh_value_release(a);
    puts("sparse ok S21+S66+S67 loads=4 factors=1 residuals=0");
}

/* Each interior contributes -4/(2+k_left) to the interface. */
static MeshValue *arrow(int upper, int lower)
{
    const size_t sizes[]={1,1};
    const int raw[]={4,2+upper,-2,-2,2+lower,-2,-2};
    MeshNumberInput cells[COUNT(raw)];
    for (size_t i=0;i<COUNT(raw);i++)
        cells[i]=ratio(raw[i],1);
    const MeshSchurInput model={1,2,sizes,cells,COUNT(cells)};
    return import_value("linear.schur@1",&model,sizeof model);
}

static void condensed(void)
{
    MeshValue *f=vector(force,3);
    const int changes[]={2,6,0,2};
    const char *want[][4]={{"2","2","1","1"},{"5/2","8/5","2/5","4/5"},
                           {"1","4","4","2"},{"2","2","1","1"}};
    for (size_t i=0;i<COUNT(changes);i++) {
        MeshValue *a=arrow(changes[i],2);
        MeshValue *v=run("S72.schur.condense.v1","linear.condense",a,f,NULL,"vector.number@1");
        entries(v,2,(const char *[]){want[i][0],"4"});
        mesh_value_release(v);
        for (size_t j=0;j<3;j++) {
            MeshAttr block={.key="block",.kind=MESH_ATTR_U64,.as.u64=j ? j-1 : 0};
            v=run("S72.schur.solve.v1","linear.schur_solve",a,f,j ? &block : NULL,"vector.number@1");
            entries(v,1,&want[i][j+1]);
            mesh_value_release(v);
        }
        mesh_value_release(a);
    }
    MeshValue *a=arrow(0,0), *v=NULL;
    const MeshRequest req={.operation_id="linear.schur_solve"};
    CHECK(mesh_call_specialist(ctx,"S72.schur.solve.v1",&req,(const MeshValue *[]){a,f},2,
                               NULL,&v)==MESH_GUARANTEE && !v);
    mesh_value_release(a);
    mesh_value_release(f);
    puts("condense ok S72 boundary+interiors=4 both-removed=singular");
}

static void switched(void)
{
    MeshNumberInput base[6], b[3], f[3];
    for (size_t i=0,z=0;i<3;i++) {
        b[i]=ratio(i==1,1);
        f[i]=ratio(force[i],1);
        for (size_t j=0;j<=i;j++)
            base[z++]=ratio(k[i*3+j],1);
    }
    MeshNumberInput weight=ratio(3,1);
    const MeshRankOneFamilyInput model={MESH_DOMAIN_Q,3,1,base,b,f,&weight,ratio(1,1)};
    MeshValue *r=family(&model);
    MeshValue *row=vector((int[]){1,0,0},3);
    MeshValue *p=observe(r,row);
    const char *want[][3]={{"4","4","2"},{"8/5","2/5","4/5"}};
    const MeshAttr axis={.key="axis",.kind=MESH_ATTR_U64,.as.u64=0};
    MeshValue *dr=run("S27.sensitivity.v1","calculus.sensitivity",r,NULL,&axis,
                      "system.rank1_response@1");
    Q field[2][3], derivative[2][3];
    for (uint64_t i=0;i<2;i++) {
        MeshValue *v=evaluate(r,&i,1,false);
        checked_column(v,3,field[i],want[i]);
        mesh_value_release(v);
        v=evaluate(p,&i,1,true);
        scalar(v,want[i][0]);
        mesh_value_release(v);
        v=evaluate(dr,&i,1,false);
        checked_column(v,3,derivative[i],i ? (const char *[]){"-1/25","-3/50","-1/50"}
                      : (const char *[]){"4","6","2"});
        mesh_value_release(v);
    }
    /* For the upper left stiffness derivative, solve A v = end
     * independently. Then -v[1]*x[1] gives -1/25 at k=6 and -4
     * after removal. The latter switch has negative sign. */
    for (int i = 0; i < 2; i++) {
        int modified[9];
        memcpy(modified, k, sizeof k);
        modified[4] += i ? 4 : -2;
        MeshValue *mat = csr(modified, 3), *pattern = NULL;
        MeshValue *l = ldlt(mat, 3, &pattern);
        MeshValue *adjoint = solve(l, row);
        Q dual[3];
        checked_column(adjoint, 3, dual, i ? (const char *[]){"2/5", "1/10", "1/5"}
                              : (const char *[]){"1", "1", "1/2"});
        Q d = mul(dual[1],field[i][1]);
        CHECK(!sub(derivative[i][0],mul(integer(i ? -1 : 1),d)).n);
        mesh_value_release(adjoint);
        mesh_value_release(l);
        mesh_value_release(pattern);
        mesh_value_release(mat);
    }
    mesh_value_release(dr);
    mesh_value_release(p);
    mesh_value_release(row);
    mesh_value_release(r);
    puts("responses ok S27 removal=4 reinforcement=8/5 derivatives=4,-1/25");
}

static void coupled(Q responses[4][3])
{
    /* W and x0 are the three independently checked S67 results above. */
    MeshNumberInput a[9], b[6], w[6], change[4], f[3], u[3];
    for (size_t i=0;i<9;i++)
        a[i]=ratio(k[i],1);
    for (size_t i=0;i<6;i++) {
        b[i]=ratio(i==2 || i==5,1);
        w[i]=input(responses[1+i%2][i/2]);
    }
    for (size_t i=0;i<3;i++) {
        u[i]=input(responses[0][i]);
        f[i]=ratio(force[i],1);
    }
    for (int t=4;t>=-2;t-=6) {
        for (size_t i=0;i<4;i++)
            change[i]=ratio(i%3 ? 0 : t,1);
        const MeshWoodburyInput raw={MESH_DOMAIN_Q,3,2,a,b,b,change,f,w,u};
        MeshValue *m=import_value("system.woodbury@1",&raw,sizeof raw);
        if (t==4) {
            MeshValue *v=run("S28.solve.v1","system.solve_updated",m,NULL,NULL,"vector.number@1");
            Q answer[3];
            checked_column(v,3,answer,(const char *[]){"4/3","1/3","1/3"});
            mesh_value_release(v);
            /* Reassemble all elements and solve with a different method. */
            int both[9];
            memcpy(both,k,sizeof k);
            both[4]+=t;
            both[8]+=t;
            MeshValue *mat=csr(both,3), *pattern=NULL, *load=vector(force,3);
            MeshValue *factor=ldlt(mat,3,&pattern);
            v=solve(factor,load);
            entries(v,3,(const char *[]){"4/3","1/3","1/3"});
            mesh_value_release(v);
            mesh_value_release(factor);
            mesh_value_release(pattern);
            mesh_value_release(load);
            mesh_value_release(mat);
            /* I + 4 UᵀW has diagonal 5/2 and off-diagonal 1/2. */
            MeshNumberInput small[4];
            int right[2];
            for (int i = 0; i < 2; ++i) {
                right[i] = integral(mul(integer(t),responses[0][i+1]));
                for (int j = 0; j < 2; ++j)
                    small[2*i+j] = input(add(integer(i==j),mul(integer(t),responses[j+1][i+1])));
            }
            const MeshBareissInput info={2,small,4};
            MeshValue *op=import_value("linear.bareiss@1",&info,sizeof info);
            MeshValue *rhs=vector(right,2);
            v=run("S71.bareiss.solve.v1","linear.solve",op,rhs,NULL,"vector.number@1");
            Q z[2];
            checked_column(v,2,z,(const char *[]){"4/3","4/3"});
            for (int i = 0; i < 3; ++i) {
                Q lifted = responses[0][i];
                for (int j = 0; j < 2; ++j)
                    lifted = sub(lifted,mul(z[j],responses[j+1][i]));
                CHECK(!sub(lifted,answer[i]).n);
            }
            mesh_value_release(v);
            mesh_value_release(rhs);
            mesh_value_release(op);
        } else {
            const MeshRequest req={.operation_id="system.solve_updated"};
            MeshValue *v=NULL;
            CHECK(mesh_call_specialist(ctx,"S28.solve.v1",&req,(const MeshValue *[]){m},1,
                                       NULL,&v)==MESH_GUARANTEE && !v);
        }
        mesh_value_release(m);
    }
    puts("coupled ok S28+S71 rank=2 restored=4/3,1/3,1/3 singular=refused");
}

int main(void)
{
    begin();
    Q responses[4][3];
    sparse(responses);
    condensed();
    switched();
    coupled(responses);
    mechanical(responses[0]);
    studies();
    campaign();
    sensitivity();
    finish();
    return 0;
}
