#include "paired.h"
#include <mesh/formats/legacy.h>
#include <mesh/formats/moments.h>
#include <mesh/formats/lumping.h>
#include <mesh/formats/vector.h>

static void bernoulli(size_t n)
{
    MeshGroupedBernoulli g[16];
    MeshProbabilityGroup q[16];
    for(size_t i=0;i<n;i++) {
        g[i]=(MeshGroupedBernoulli){1,2,0.25};
        q[i]=(MeshProbabilityGroup){1,0.25};
    }
    MeshGroupedBernoulliInput moments={0,g,n};
    MeshProbabilityModel parity={q,n};
    const char *pin="S02.moments.v1";
    MeshValue *v=invoke(pin,"distribution.moments12",IMPORT("legacy.fp_groups@1",moments),NULL,NULL,0,true);
    double answer[2];
    MEASURE(pin,"weighted_bernoulli_scan","groups",n,sizeof answer,answer,{
        answer[0]=answer[1]=0;
        for(size_t i=0;i<n;i++) {
            double p=g[i].probability, w=g[i].weight;
            answer[0]+=w*p; answer[1]+=w*w*p*(1-p);
        }
    });
    for(int k=0;k<2;k++) interval(part(v,k),answer[k]);
    pin="S05.parity.v1";
    v=invoke(pin,"distribution.parity_odd",IMPORT("legacy.parity_groups@1",parity),NULL,NULL,0,true);
    double odd;
    MEASURE(pin,"two_state_probability","groups",n,sizeof odd,odd,{
        odd=0;
        for(size_t i=0;i<n;i++) odd+=q[i].probability*(1-2*odd);
    });
    interval(v,odd);

    MeshBernoulliGroup fair={n,1,2};
    MeshBernoulliPgfInput pgf={1,&fair};
    /* Expand the group once into independent trials over denominator two.
     * The timed sums must read the trials, even for this homogeneous input. */
    uint8_t numerators[16];
    assert(n <= sizeof numerators && fair.denominator == 2);
    memset(numerators, (int)fair.numerator, n);
    MeshValue *model=IMPORT("distribution.bernoulli_pgf@1",pgf);
    MeshAttr cut=U("k",n/2);
    const char *pins[]={"S38.pgf.prefix_pmf.v1","S38.pgf.cdf_prefix.v1","S38.pgf.moments12.v1"};
    const char *ops[]={"distribution.prefix_pmf","distribution.cdf_prefix","distribution.moments12"};
    for(int k=0;k<3;k++) {
        v=CALL(pins[k],ops[k],model,NULL,k==2?NULL:&cut,k!=2);
        int64_t out[17]={0};
        size_t cells=k==2?2:n/2+1;
        MEASURE(pins[k],k==2?"fair_moment_sums":"fair_binomial_counts","trials",n,8*cells,out,{
            memset(out,0,cells*sizeof *out);
            if(k==2) {
                BENCH_KEEP(numerators);
                for(size_t i=0;i<n;i++) {
                    const int64_t p=numerators[i];
                    out[0]+=2*p;
                    out[1]+=p*(2-p);
                }
            } else {
                out[0]=1;
                for(size_t i=0;i<n;i++)
                    for(size_t j=n/2;j;j--) out[j]+=out[j-1];
                if(k==1) for(size_t i=1;i<=n/2;i++) out[0]+=out[i];
            }
        });
        if(k==2) for(int j=0;j<2;j++) fraction(part(v,j),out[j],4);
        else if(k==1) fraction(v,out[0],1<<n);
        else for(size_t i=0;i<=n/2;i++) fraction(entry(v,i),out[i],1<<n);
    }
}

/* The chain moves deterministically between blocks. Every state in one
 * block has identical outgoing mass to each of the two blocks. */
static void markov(size_t n)
{
    /* Keep numerators over three until the conditioning step. */
    uint64_t initial[16]={2,1}, initial_den[16], den[256], t[256]={0}, reward[16], indices[8];
    size_t block[16];
    for(size_t i=0;i<n*n;i++) den[i]=1;
    for(size_t i=0;i<n;i++) {
        initial_den[i]=3; block[i]=i%2; reward[i]=1+block[i];
        t[i*n+(i+1)%n]=1;
        if(i%2) indices[i/2]=i;
    }
    MeshMarkovRationalInput chain={n,initial,initial_den,t,den};
    MeshLumpingInput partition={chain,2,block};
    MeshValue *x=IMPORT("distribution.markov@1",chain),*y=IMPORT("markov.partition@1",partition);
    MeshAttr a[]={U("steps",3),LIST("numerators",reward,n),LIST("denominators",den,n)};
    MeshAttr c[]={U("steps",3),LIST("indices",indices,n/2)};
    const char *pins[]={"S37.markov.evolve.v1","S37.markov.expectation.v1","S37.markov.condition.v1",
                        "S62.lumping.quotient.v1","S62.lumping.rewards.v1"};
    const char *ops[]={"distribution.evolve","distribution.expectation","distribution.condition",
                       "distribution.quotient","distribution.lump_rewards"};
    size_t counts[]={1,3,2,0,2};
    for(int k=0;k<5;k++) {
        MeshValue *v=CALL(pins[k],ops[k],k<3?x:y,NULL,k==2?c:k==4?a+1:a,counts[k]);
        uint64_t out[16]={0};
        MEASURE(pins[k],k<3?"dense_forward":"block_row_aggregation","states",n,
                k<3?n*16:k==3?64:80,out,{
            if(k<3) {
                memcpy(out,initial,n*8);
                for(int step=0;step<3;step++) {
                    uint64_t next[16];
                    memset(next,0,n*sizeof *next);
                    for(size_t i=0;i<n;i++) for(size_t j=0;j<n;j++) next[j]+=out[i]*t[i*n+j];
                    memcpy(out,next,n*8);
                }
                if(k==1) {
                    uint64_t sum=0;
                    for(size_t j=0;j<n;j++) sum+=out[j]*reward[j];
                    out[0]=sum;
                } else if(k==2) {
                    uint64_t mass=0;
                    for(size_t j=0;j<n;j++) {out[j]*=j%2;mass+=out[j];}
                    for(size_t j=0;j<n;j++) out[j]/=mass;
                }
            } else {
                memset(out,0,(k==3?6:8)*sizeof *out);
                for(size_t i=0;i<n;i++) {
                    uint64_t row[2]={0};
                    for(size_t j=0;j<n;j++) row[block[j]]+=t[i*n+j];
                    size_t b=block[i];
                    if(i>1) assert(out[2*b]==row[0] && out[2*b+1]==row[1]);
                    out[2*b]=row[0]; out[2*b+1]=row[1];
                    out[4+b]+=initial[i];
                    if(k==4) {
                        if(i>1) assert(out[6+b]==reward[i]);
                        out[6+b]=reward[i];
                    }
                }
            }
        });
        if(k==1) fraction(v,out[0],3);
        else if(k==3) {
            for(int step=0;step<3;step++) {
                MeshValue *q=CALL(NULL,"distribution.evolve",v,NULL,&U("steps",step),1);
                for(int i=0;i<2;i++) fraction(entry(q,i),out[4+i],3);
                uint64_t l=out[4],r=out[5];
                out[4]=l*out[0]+r*out[2];out[5]=l*out[1]+r*out[3];
            }
        } else for(size_t i=0;i<(k==4?2:n);i++) fraction(entry(v,i),out[k==4?6+i:i],k==0?3:1);
    }
}

static void stats(size_t n)
{
    /* Two distinct rows give a nonzero covariance. A third, different row
     * makes the merge observable even after normalizing by total weight. */
    int64_t rows[24];
    uint64_t weights[]={1,1};
    for(size_t i=0;i<n;i++) {
        rows[i]=i+1;
        rows[n+i]=rows[i]+2*(1+i%3);
        rows[2*n+i]=-rows[i];
    }
    MeshStatsInput model={n,2,rows,weights,weights};
    MeshValue *x=IMPORT("stats.weighted_summary@1",model);
    MeshStatsInput other={n,1,rows+2*n,weights,weights};
    MeshValue *y=IMPORT("stats.weighted_summary@1",other);
    const char *pins[]={"S39.stats.summarize.v1","S39.stats.merge.v1","S39.stats.moments12.v1"};
    const char *ops[]={"stats.summarize","stats.merge","distribution.moments12"};
    int64_t base[73]={2},extra[73]={1};
    for(size_t i=0;i<n;i++) {
        base[1+i]=rows[i]+rows[n+i];
        extra[1+i]=rows[2*n+i];
        for(size_t j=0;j<n;j++) {
            base[n+1+i*n+j]=rows[i]*rows[j]+rows[n+i]*rows[n+j];
            extra[n+1+i*n+j]=rows[2*n+i]*rows[2*n+j];
        }
    }
    for(int k=0;k<3;k++) {
        MeshValue *v=CALL(pins[k],ops[k],x,k==1?y:NULL,NULL,0);
        int64_t out[73]={0};
        const int64_t *alias;
        if(!k) {
            MEASURE(pins[k],"summary_alias","features",n,sizeof alias,alias,alias=base);
            memcpy(out,alias,sizeof out);
        } else {
            MEASURE(pins[k],k==1?"add_sufficient_statistics":"normalize_and_center","features",n,
                    ((k==1)+n+n*n)*8,out,{
                if(k==1) for(size_t i=0;i<1+n+n*n;i++) out[i]=base[i]+extra[i];
                else {
                    for(size_t i=1;i<=n;i++) out[i]=base[i]/base[0];
                    for(size_t i=0;i<n*n;i++) out[1+n+i]=base[1+n+i]/base[0]-out[1+i/n]*out[1+i%n];
                }
            });
        }
        if(k!=2) v=CALL(NULL,ops[2],v,NULL,NULL,0);
        MeshValue *mean=part(v,0), *cov=part(v,1);
        for(size_t i=0;i<n;i++) fraction(entry(mean,i),out[1+i],k==2?1:out[0]);
        for(size_t i=0;i<n*n;i++) fraction(entry(cov,i),k==2?out[1+n+i]:
            out[1+n+i]*out[0]-out[1+i/n]*out[1+i%n],k==2?1:out[0]*out[0]);
    }
}

static void population(size_t n)
{
    uint64_t sizes[]={n,n}, orders[]={2,0};
    MeshPopulationInput model={2,2,sizes};
    MeshValue *x=IMPORT("population@1",model);
    MeshAttr a=LIST("orders",orders,2), degree=U("order",2);
    const char *pins[]={"S65.population.factorial.v1","S65.population.ordinary.v1","S65.population.moments.v1"};
    const char *ops[]={"population.factorial","population.ordinary","population.moments"};
    for(int k=0;k<3;k++) {
        MeshValue *v=CALL(pins[k],ops[k],x,NULL,k==2?&degree:&a,1);
        int64_t sum[6];
        MEASURE(pins[k],"labelled_pair_enumeration","population",2*n,sizeof sum,sum,{
            memset(sum,0,sizeof sum);
            for(size_t i=0;i<2*n;i++) for(size_t j=0;j<i;j++) {
                const int64_t r=(i<n)+(j<n), b=2-r;
                sum[0]++; sum[3]+=r*(r-(k==0));
                if(k==2) {sum[1]+=r;sum[2]+=b;sum[4]+=r*b;sum[5]+=b*b;}
            }
        });
        if(k<2) fraction(v,sum[3],sum[0]);
        else {
            int index=0;
            for(int d=0;d<=2;d++) for(int j=0;j<=d;j++) {
                orders[0]=d-j;orders[1]=j;
                fraction(CALL(NULL,"moments.get",v,NULL,&a,1),sum[index++],sum[0]);
            }
        }
    }
}

static void transfer(size_t n)
{
    MeshNumberInput values[9],m=number(2),shift=number(1);
    for(size_t i=0;i<=n;i++) values[i]=number(1);
    MeshMomentsInput raw={1,n,n+1,values,false};
    MeshMomentTransferInput map={1,n,&m,&shift};
    MeshValue *x=IMPORT("moments.raw@1",raw),*t=IMPORT("moments.transfer@1",map);
    const char *pin="S91.moments.apply.v1";
    MeshValue *y=CALL(pin,"moments.apply",x,t,NULL,0);
    int64_t out[9]={0};
    MEASURE(pin,"binomial_expansion","degree",n,8*(n+1),out,{
        for(size_t i=0;i<=n;i++) {
            int64_t choose=1;
            out[i]=0;
            for(size_t j=0;j<=i;j++) {
                out[i]+=choose*(1<<j)*values[j].numerator.sign;
                choose=choose*(i-j)/(j+1);
            }
        }
    });
    uint64_t degree=n;
    MeshAttr a=LIST("orders",&degree,1);
    pin="S91.moments.get.v1";
    MeshValue *v=CALL(pin,"moments.get",y,NULL,&a,1);
    int64_t value;
    MEASURE(pin,"moment_lookup","degree",n,8,value,value=out[degree]);
    fraction(v,value,1);
    for(degree=0;degree<n;degree++) fraction(CALL(NULL,"moments.get",y,NULL,&a,1),out[degree],1);
}

static void monte(size_t n)
{
    MeshNumberInput model[]={number(1),number(1),number(-1),number(1)}, tape[96];
    model[0].denominator=model[1].denominator=number(2).numerator;
    for(size_t i=0;i<n;i++) tape[i]=number(i%3==0);
    MeshNumericVectorInput a={MESH_DOMAIN_Q,4,NULL,model},b={MESH_DOMAIN_Q,n,NULL,tape};
    const char *pin="S100.monte.estimate.v1";
    MeshValue *v=CALL(pin,"monte.estimate",IMPORT("vector.number@1",a),IMPORT("vector.number@1",b),&U("iid",1),1);
    int64_t result[4];
    MEASURE(pin,"signed_tape_scan","samples",n,sizeof result,result,{
        result[0]=0;
        for(size_t i=0;i<n;i++) result[0]+=tape[i].numerator.sign?1:-1;
        result[1]=1;result[2]=1;result[3]=n;
    });
    for(int j=0;j<4;j++) fraction(entry(v,j),result[j],j==0?n:j==3?1:2);
}

int main(void)
{
    for(int i=0;i<3;i++) {
        begin_case(i);
        bernoulli(4u<<i); markov(4u<<i); stats(2u<<i);
        population(2u<<i); transfer(2u<<i); monte(24u<<i);
        end_case();
    }
    return 0;
}
