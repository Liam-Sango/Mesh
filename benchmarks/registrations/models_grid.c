#include "paired.h"
#include <mesh/formats/simulation.h>
#include <mesh/formats/structured_numeric.h>
#include <mesh/formats/separated.h>

/* Enumerate all signs for the one-dimensional rank-one family.
 * Each result is stored as an unreduced numerator / denominator pair. */
typedef struct {int64_t num,den;} Ratio;

static void response(size_t n)
{
    MeshNumberInput unit=number(1),base=number(2),weights[6];
    uint64_t bits[6];
    for(size_t i=0;i<n;i++) {weights[i]=unit;bits[i]=i%2;}
    MeshRankOneFamilyInput model={MESH_DOMAIN_Q,1,n,&base,&unit,&unit,weights,number(n)};
    MeshNumericVectorInput line={MESH_DOMAIN_Q,1,NULL,&unit};
    MeshValue *x=IMPORT("system.rank1_family@1",model),*row=IMPORT("vector.number@1",line);
    MeshAttr config=LIST("configuration",bits,n);
    const char *pin="S27.solve.v1";
    MeshValue *r=CALL(pin,"system.solve_family",x,NULL,NULL,0);
    size_t count=1u<<n;
    Ratio table[64]={0},observations[64]={0},values[64]={0};
    MEASURE(pin,"enumerate_signed_systems","parameters",n,16*count,table,{
        for(size_t i=0;i<count;i++) {
            int d=2+n;
            for(size_t j=0;j<n;j++) d+=(i>>j&1)?1:-1;
            table[i]=(Ratio){1,d};
        }
    });
    pin="S27.observe.v1";
    MeshValue *o=CALL(pin,"system.observe",r,row,NULL,0);
    MEASURE(pin,"unit_projection","parameters",n,16*count,observations,
            for(size_t i=0;i<count;i++) observations[i]=table[i]);
    for(int k=0;k<2;k++) {
        pin=k?"S27.observation.evaluate.v1":"S27.response.evaluate.v1";
        MeshValue *v=CALL(pin,"function.evaluate",k?o:r,NULL,&config,1);
        Ratio scalar;
        MEASURE(pin,"packed_configuration_lookup","parameters",n,16,scalar,{
            size_t idx=0;
            for(size_t i=0;i<n;i++) idx|=bits[i]<<i;
            scalar=k?observations[idx]:table[idx];
        });
        fraction(k?v:entry(v,0),scalar.num,scalar.den);
    }
    pin="S27.extrema.v1";
    MeshAttr both={"mode",MESH_ATTR_STRING,{.string="both"}};
    MeshValue *bounds=CALL(pin,"function.extrema",o,NULL,&both,1);
    Ratio range[2];
    MEASURE(pin,"extrema_scan","parameters",n,sizeof range,range,{
        range[0]=range[1]=observations[0];
        for(size_t i=1;i<count;i++) {
            if(observations[i].den>range[0].den) range[0]=observations[i];
            if(observations[i].den<range[1].den) range[1]=observations[i];
        }
    });
    for(int i=0;i<2;i++) fraction(part(bounds,i),range[i].num,range[i].den);
    for(int k=0;k<2;k++) {
        pin=k?"S27.energy.v1":"S27.sensitivity.v1";
        MeshValue *f=k?CALL(pin,"system.energy",r,row,NULL,0):
                       CALL(pin,"calculus.sensitivity",r,NULL,&U("axis",0),1);
        MEASURE(pin,k?"square_response":"differentiate_equation","parameters",n,16*count,values,{
            for(size_t i=0;i<count;i++)
                values[i]=(Ratio){k||!(i&1)?1:-1,table[i].den*table[i].den};
        });
        for(size_t i=0;i<count;i++) {
            for(size_t j=0;j<n;j++) bits[j]=i>>j&1;
            MeshValue *value=CALL(NULL,"function.evaluate",f,NULL,&config,1);
            fraction(k?value:entry(value,0),values[i].num,values[i].den);
            if(!k) fraction(CALL(NULL,"function.evaluate",o,NULL,&config,1),1,table[i].den);
        }
    }
}

static void layered(size_t n)
{
    MeshNumberInput forcing[]={number(0),number(1)};
    MeshNilpotentEdgeInput edges[6];
    uint64_t layers[]={0,1},bits[6],num[6],den[6];
    for(size_t i=0;i<n;i++) {
        edges[i]=(MeshNilpotentEdgeInput){0,1,i,number(1)};
        bits[i]=i%2;num[i]=1;den[i]=2;
    }
    MeshNilpotentFamilyInput spec={MESH_DOMAIN_Z,2,n,1,layers,forcing,edges,n};
    MeshValue *x=IMPORT("system.nilpotent_family@1",spec);
    const char *pin="S29.layered.solve.v1";
    MeshValue *y=CALL(pin,"system.solve_family",x,NULL,NULL,0);
    size_t count=1u<<n;
    int64_t table[64][2]={{0}}, result[2];
    MEASURE(pin,"triangular_boolean_sweep","variables",n,16*count,table,{
        for(size_t i=0;i<count;i++) {
            table[i][1]=1;table[i][0]=0;
            for(size_t j=0;j<n;j++) table[i][0]+=(i>>j&1)*table[i][1];
        }
    });
    pin="S29.layered.evaluate.v1";
    MeshAttr config=LIST("indices",bits,n);
    MeshValue *v=CALL(pin,"function.evaluate",y,NULL,&config,1);
    MEASURE(pin,"truth_table_lookup","variables",n,16,result,{
        size_t idx=0;
        for(size_t j=0;j<n;j++) idx|=bits[j]<<j;
        memcpy(result,table[idx],sizeof result);
    });
    for(int i=0;i<2;i++) fraction(entry(v,i),result[i],1);
    pin="S29.layered.expectation.v1";
    MeshAttr attrs[]={LIST("numerators",num,n),LIST("denominators",den,n)};
    v=CALL(pin,"distribution.expectation",y,NULL,attrs,2);
    MEASURE(pin,"uniform_table_mean","variables",n,16,result,{
        result[0]=result[1]=0;
        for(size_t j=0;j<count;j++) for(int i=0;i<2;i++) result[i]+=table[j][i];
    });
    for(int i=0;i<2;i++) fraction(entry(v,i),result[i],count);
    for(size_t i=0;i<count;i++) {
        for(size_t j=0;j<n;j++) bits[j]=i>>j&1;
        v=CALL(NULL,"function.evaluate",y,NULL,&config,1);
        for(int j=0;j<2;j++) fraction(entry(v,j),table[i][j],1);
    }
}

/* Exact diagonal update. The updated matrix has first diagonal entry
 * two, all others one. The right-hand side is even. */
static void update(size_t n)
{
    MeshNumberInput identity[64]={0},u[8]={0},ones[8],rhs[8],one=number(1);
    u[0]=one;
    for(size_t i=0;i<n;i++) {identity[i*n+i]=ones[i]=one;rhs[i]=number(2*i+2);}
    MeshWoodburyInput model={MESH_DOMAIN_Q,n,1,identity,u,u,&one,rhs,u,rhs};
    for(int k=0;k<3;k++) {
        MeshNumericVectorInput row={k==2?MESH_DOMAIN_INTERVAL:MESH_DOMAIN_Q,n,NULL,ones};
        MeshValue *x=IMPORT(k==2?"system.woodbury@1/enclosed-input":"system.woodbury@1",model);
        const char *pin=k==0?"S28.solve.v1":k==1?"S28.observe.v1":"S28.observe.interval.v1";
        MeshValue *v=invoke(pin,k?"system.observe":"system.solve_updated",x,
                            k?IMPORT("vector.number@1",row):NULL,NULL,0,k==2);
        int64_t out[8]={0};
        MEASURE(pin,k?"diagonal_solve_and_sum":"diagonal_solve","order",n,n*8,out,{
            for(size_t i=0;i<n;i++) out[i]=*rhs[i].numerator.limbs/(1+u[i].numerator.sign);
            if(k) for(size_t i=1;i<n;i++) out[0]+=out[i];
        });
        if(k==2) interval(v,out[0]);
        else if(k) fraction(v,out[0],1);
        else for(size_t i=0;i<n;i++) fraction(entry(v,i),out[i],1);
    }
}

static void ridge(size_t n)
{
    MeshNumberInput a[8],y[8],one=number(1);
    for(size_t i=0;i<n;i++) {a[i]=number(i+1); y[i]=number(i+2);}
    for(int k=0;k<3;k++) {
        MeshDomain domain=k==2?MESH_DOMAIN_INTERVAL:MESH_DOMAIN_Q;
        MeshRidgeDesignInput model={domain,n,1,1,a,&one,y,one};
        MeshNumericVectorInput w={domain,1,NULL,&one};
        const char *pin=k==0?"S50.ridge.v1":k==1?"S50.loss.v1":"S50.loss.interval.v1";
        MeshValue *v=invoke(pin,k?"optimization.loss":"optimization.ridge_solve",
                            IMPORT("linear.design_low_rank@1",model),k?IMPORT("vector.number@1",w):NULL,NULL,0,k==2);
        Ratio result;
        MEASURE(pin,k?"penalized_residual":"univariate_normal_equation","rows",n,16,result,{
            result=(Ratio){k!=0,1};
            for(size_t j=0;j<n;j++) {
                const int64_t x=*a[j].numerator.limbs,b=*y[j].numerator.limbs;
                if(k) result.num+=(x-b)*(x-b);
                else {result.num+=x*b;result.den+=x*x;}
            }
        });
        if(k==2) interval(v,result.num);
        else fraction(k?v:entry(v,0),result.num,result.den);
    }
}

static void tropical(size_t n)
{
    uint64_t ids[]={10,20}, lengths[]={n,n}, ix[]={n-1,1};
    MeshNumberInput cells[16];
    int64_t cost[16],rest[8]={0};
    for(size_t i=0;i<2*n;i++) {cost[i]=i%n+1;cells[i]=number(cost[i]);}
    MeshCpInput model={MESH_DOMAIN_MINPLUS,ids,lengths,2,1,cells,2*n};
    MeshValue *x=IMPORT("function.cp_tropical@1",model);
    MeshAttr indices=LIST("indices",ix,2);
    const char *pin="S34.tropical.evaluate.v1";
    MeshValue *v=CALL(pin,"function.evaluate",x,NULL,&indices,1);
    int64_t scalar;
    MEASURE(pin,"sum_factor_entries","arity",n,8,scalar,scalar=cost[ix[0]]+cost[n+ix[1]]);
    fraction(v,scalar,1);
    MeshAttr mode={"mode",MESH_ATTR_STRING,{.string="min_with_witness"}};
    pin="S34.tropical.extrema.v1";
    v=CALL(pin,"function.extrema",x,NULL,&mode,1);
    /* Include the winning term as well as its two coordinates. */
    int64_t least[4];
    MEASURE(pin,"enumerate_assignments","arity",n,sizeof least,least,{
        least[0]=INT64_MAX;
        for(size_t i=0;i<n;i++) for(size_t j=0;j<n;j++)
            if(cost[i]+cost[n+j]<least[0]) {
                least[0]=cost[i]+cost[n+j];least[1]=0;least[2]=i;least[3]=j;
            }
    });
    fraction(part(v,0),least[0],1);
    fraction(part(v,1),least[1],1);
    MeshBlob b={0};
    check(mesh_value_export(context,part(v,2),"array/row-major-u64",NULL,0,&b),"witness");
    assert(b.size==16 && !memcmp(b.data,least+2,16));
    mesh_blob_release(context,&b);
    MeshAttr cond[]={LIST("axes",ids,1),LIST("indices",ix,1)};
    pin="S34.tropical.condition.v1";
    v=CALL(pin,"function.condition",x,NULL,cond,2);
    MEASURE(pin,"materialize_slice","arity",n,8*n,rest,
            for(size_t i=0;i<n;i++) rest[i]=cost[ix[0]]+cost[n+i]);
    for(uint64_t j=0;j<n;j++)
        fraction(CALL(NULL,"function.evaluate",v,NULL,&LIST("indices",&j,1),1),rest[j],1);
}

int main(void)
{
    for(int i=0;i<3;i++) {
        begin_case(i);
        response(2+i*2);layered(2+i*2);
        update(2u<<i);ridge(2u<<i);tropical(2u<<i);
        end_case();
    }
    return 0;
}
