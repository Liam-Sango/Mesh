#include "paired.h"
#include <mesh/formats/structured_numeric.h>
#include <mesh/formats/vector.h>

enum { PRIME=998244353 };
static uint64_t modular_power(uint64_t base, size_t exp)
{
    uint64_t y=1;
    for(;exp;exp>>=1) {
        if(exp&1) y=y*base%PRIME;
        base=base*base%PRIME;
    }
    return y;
}

static void signal_case(size_t n)
{
    uint32_t samples[32],out[64]={0};
    for(size_t j=0;j<n;j++) samples[j]=j*j+3;
    MeshModularSignalInput signal={n,samples};
    MeshValue *x=IMPORT("signal.modular@1",signal);
    for(int k=0;k<2;k++) {
        const char *pin=k?"S41.convolve.v1":"S41.ntt.v1";
        MeshValue *v=CALL(pin,k?"signal.convolve":"spectral.ntt",x,k?x:NULL,NULL,0);
        size_t length=k?2*n-1:n;
        MEASURE(pin,k?"schoolbook_product":"direct_finite_fourier_sum","samples",n,length*4,out,{
            memset(out,0,length*sizeof *out);
            if(k) {
                for(size_t i=0;i<n;i++) for(size_t j=0;j<n;j++)
                    out[i+j]=(out[i+j]+(uint64_t)samples[i]*samples[j])%PRIME;
            } else {
                uint64_t root=modular_power(3,(PRIME-1)/n);
                for(size_t i=0;i<n;i++) {
                    uint64_t z=modular_power(root,i);
                    for(size_t j=n;j--;) out[i]=(out[i]*z+samples[j])%PRIME;
                }
            }
        });
        MeshBlob blob={0};
        check(mesh_value_export(context,v,"array/u32",NULL,0,&blob),"signal");
        assert(blob.size==length*4 && !memcmp(blob.data,out,blob.size));
        mesh_blob_release(context,&blob);
    }
}

/* The heap index of a detail is the first index of its level plus
 * the block offset. Use unnormalised signed block sums throughout. */
static int64_t sample(const int64_t *coef,size_t n,size_t j)
{
    int64_t total=coef[0];
    for(size_t step=n;step>1;step/=2) {
        int64_t d=coef[n/step+j/step];
        total=(total+(j%step<step/2?d:-d))/2;
    }
    return total;
}

static void haar(size_t n)
{
    MeshNumberInput input[32];
    int64_t x[32],coef[32]={0},out[32]={0};
    for(size_t i=0;i<n;i++) {
        x[i]=2*i+1;
        input[i]=number(x[i]);
    }
    MeshNumericVectorInput vector={MESH_DOMAIN_Q,n,NULL,input};
    MeshValue *v=IMPORT("vector.number@1",vector);
    const char *pin="S80.haar.analyze.v1";
    MeshValue *h=CALL(pin,"haar.analyze",v,NULL,NULL,0);
    MEASURE(pin,"direct_signed_block_sums","samples",n,n*8,coef,{
        memset(coef,0,n*8);
        for(size_t i=0;i<n;i++) coef[0]+=x[i];
        for(size_t width=n;width>1;width/=2)
            for(size_t i=0;i<n;i++) coef[n/width+i/width]+=i%width<width/2?x[i]:-x[i];
    });
    uint64_t ids[32];
    for(size_t i=0;i<n;i++) {ids[i]=i;input[i]=number(coef[i]);}
    vector.axis_ids=ids;
    pin="S80.haar.sparse.v1";
    MeshValue *s=CALL(pin,"haar.sparse",IMPORT("vector.number@1",vector),NULL,&U("size",n),1);
    MEASURE(pin,"scatter_coefficients","coefficients",n,n*8,out,{
        memset(out,0,n*8);
        for(size_t i=0;i<n;i++) out[ids[i]]=coef[i];
    });
    for(size_t i=0;i<n;i++) fraction(CALL(NULL,"haar.point",s,NULL,&U("index",i),1),sample(out,n,i),1);
    pin="S80.haar.reconstruct.v1";
    MeshValue *back=CALL(pin,"haar.reconstruct",h,NULL,NULL,0);
    MEASURE(pin,"path_reconstruction","samples",n,n*8,out,
            for(size_t i=0;i<n;i++) out[i]=sample(coef,n,i));
    for(size_t i=0;i<n;i++) {
        assert(out[i]==x[i]);
        fraction(entry(back,i),out[i],1);
    }
    pin="S80.haar.point.v1";
    MeshValue *point=CALL(pin,"haar.point",h,NULL,&U("index",n/2),1);
    int64_t result;
    MEASURE(pin,"tree_path","samples",n,8,result,result=sample(coef,n,n/2));
    fraction(point,result,1);
    pin="S80.haar.threshold.v1";
    MeshValue *filtered=CALL(pin,"haar.threshold",h,NULL,&U("limit",2),1);
    struct {int64_t coef[32],error;} projection={0};
    MEASURE(pin,"discard_small_details","samples",n,n*8+8,projection,{
        projection.error=0;
        projection.coef[0]=coef[0];
        for(size_t level=1;level<n;level*=2) for(size_t i=level;i<2*level;i++) {
            projection.coef[i]=llabs(coef[i])<=2?0:coef[i];
            if(!projection.coef[i]) projection.error+=coef[i]*coef[i]/(n/level);
        }
    });
    int64_t error=0;
    for(size_t i=0;i<n;i++) {
        int64_t expected=sample(projection.coef,n,i);
        fraction(CALL(NULL,"haar.point",filtered,NULL,&U("index",i),1),expected,1);
        error+=(x[i]-expected)*(x[i]-expected);
    }
    pin="S80.haar.error.v1";
    MeshValue *loss=CALL(pin,"haar.error",filtered,NULL,NULL,0);
    MEASURE(pin,"read_squared_error","samples",n,8,result,result=projection.error);
    assert(result==error);
    fraction(loss,result,1);
}

int main(void)
{
    for(int i=0;i<3;i++) {
        begin_case(i);
        signal_case(8u<<i);
        haar(8u<<i);
        end_case();
    }
    return 0;
}
