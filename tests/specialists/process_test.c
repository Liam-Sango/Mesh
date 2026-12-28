#include <mesh/mesh.h>
#include <mesh/formats/process.h>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <fenv.h>
#include <inttypes.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int64_t call(MeshContext *ctx,MeshValue *v,const char *op,uint64_t n){
    MeshAttr a={.key="n",.kind=MESH_ATTR_U64,.as.u64=n}; MeshRequest r={op,&a,1};
    const MeshValue *in[]={v};MeshValue *out=NULL;int64_t x=0;
    assert(mesh_call(ctx,&r,in,1,NULL,&out)==MESH_OK);assert(mesh_value_get_i64(ctx,out,&x)==MESH_OK);mesh_value_release(out);return x;
}
static void canonical(MeshContext *ctx, MeshValue *v, const char *expected)
{
    MeshBlob b={0};
    assert(mesh_value_export(ctx,v,"text/canonical",NULL,0,&b)==MESH_OK);
    assert(!strcmp(b.data,expected));
    mesh_blob_release(ctx,&b);
}

static void dyadic_text(char text[64], int64_t numerator, uint64_t denominator)
{
    while (denominator > 1 && numerator % 2 == 0) {
        numerator /= 2;
        denominator /= 2;
    }
    if (denominator == 1) snprintf(text, 64, "%" PRId64, numerator);
    else snprintf(text, 64, "%" PRId64 "/%" PRIu64, numerator, denominator);
}

static void process_fraction(MeshContext *ctx, MeshValue *value, bool enclosed,
                             int64_t numerator, uint64_t denominator)
{
    if (enclosed) {
        MeshInterval bounds;
        const double expected = (double)numerator / (double)denominator;
        assert(mesh_value_get_interval(ctx, value, &bounds) == MESH_OK);
        assert(isfinite(bounds.lower) && isfinite(bounds.upper));
        assert(bounds.lower <= expected && expected <= bounds.upper);
        assert(bounds.upper - bounds.lower < 1e-10);
    } else {
        uint64_t a = (uint64_t)(numerator < 0 ? -numerator : numerator), b = denominator;
        while (b) {
            const uint64_t r = a % b;
            a = b;
            b = r;
        }
        numerator /= (int64_t)a;
        denominator /= a;
        char text[64];
        if (denominator == 1)
            snprintf(text, sizeof text, "%" PRId64, numerator);
        else
            snprintf(text, sizeof text, "%" PRId64 "/%" PRIu64, numerator, denominator);
        canonical(ctx, value, text);
    }
    mesh_value_release(value);
}

#include "process/distribution.inc"
#include "process/deterministic_trials.inc"
#include "process/generating_functions.inc"
#include "process/statistics.inc"
#include "process/markov.inc"

int main(void){
    check_numeric_summary_alias_cap();
    check_weighted_population_oracle(false);
    check_weighted_population_oracle(true);
    check_q_summary_repeated_merge();
    check_three_feature_summary(false);
    check_three_feature_summary(true);
    check_wide_stats_allocations();
    check_markov_row_oracle(false);
    check_markov_row_oracle(true);
    check_markov_rounding_guard();
    check_pgf_corner_oracle(false);
    check_pgf_corner_oracle(true);
    check_pgf_support_checkpoints();
    check_invalid_pgf_imports();
    check_pgf_wide_exact_prefix();
    check_pgf_subnormal_interval();
    check_pgf_symbolic_moments();
    check_pgf_checkpoint_faults();
    check_binary_recurrence();
    check_signed_rational_recurrence();
    check_modular_recurrence_boundary();
    check_recurrence_coefficient_cap();
    check_interval_recurrence();
    check_grouped_deterministic_trials();
    check_zero_weight_stats();
    check_markov_condition();
    check_markov_u64_steps();
    check_markov_wide_reward();
    check_markov_denominator_cap();
    MeshContext *ctx=NULL; MeshValue *v=NULL;int64_t c[]={1,1},initial[]={0,1};
    MeshRecurrenceI64Input in={2,c,initial};assert(mesh_context_create(NULL,&ctx)==MESH_OK);
    assert(mesh_value_import(ctx,"sequence.linear_recurrence@1",&in,sizeof in,&v)==MESH_OK);
    assert(call(ctx,v,"sequence.term",10)==55);assert(call(ctx,v,"sequence.prefix_sum",10)==88);
    assert(call(ctx,v,"sequence.term",0)==0);assert(call(ctx,v,"sequence.prefix_sum",0)==0);
    mesh_value_release(v);v=NULL;
    MeshDagEdge edges[]={{0,1,1},{0,2,1},{1,3,1},{2,3,1}};
    MeshDagInput dag={4,4,0,3,edges};
    assert(mesh_value_import(ctx,"graph.dag@1",&dag,sizeof dag,&v)==MESH_OK);
    const MeshValue *inputs[]={v};MeshValue *result=NULL;int64_t got=0;
    MeshRequest count={"graph.path_total",NULL,0};
    assert(mesh_call(ctx,&count,inputs,1,NULL,&result)==MESH_OK);
    assert(mesh_value_get_i64(ctx,result,&got)==MESH_OK && got==2);mesh_value_release(result);
    MeshRequest shortest={"graph.shortest_path",NULL,0};result=NULL;
    assert(mesh_call(ctx,&shortest,inputs,1,NULL,&result)==MESH_OK);
    MeshValue *distance=NULL;assert(mesh_tuple_get(ctx,result,0,&distance)==MESH_OK);
    assert(mesh_value_get_i64(ctx,distance,&got)==MESH_OK && got==2);mesh_value_release(distance);mesh_value_release(result);
    mesh_value_release(v);v=NULL;
    MeshDagEdge weighted_edges[]={{0,1,2},{0,2,1},{1,3,3},{2,3,1}};MeshDagInput weighted={4,4,0,3,weighted_edges};
    assert(mesh_value_import(ctx,"graph.dag@1",&weighted,sizeof weighted,&v)==MESH_OK);const MeshValue *weighted_in[]={v};result=NULL;
    assert(mesh_call(ctx,&count,weighted_in,1,NULL,&result)==MESH_OK);assert(mesh_value_get_i64(ctx,result,&got)==MESH_OK && got==7);mesh_value_release(result);mesh_value_release(v);v=NULL;
    size_t transitions[]={0,1,1,0};uint8_t accepting[]={1,0};
    MeshDeterministicAutomatonInput automaton={2,2,0,transitions,accepting};
    assert(mesh_value_import(ctx,"automata.weighted@1",&automaton,sizeof automaton,&v)==MESH_OK);
    const MeshValue *ain[]={v}; MeshValue *total=NULL;
    MeshAttr length={.key="length",.kind=MESH_ATTR_U64,.as.u64=5};MeshRequest total_req={"automata.total_length",&length,1};
    assert(mesh_call(ctx,&total_req,ain,1,NULL,&total)==MESH_OK);
    assert(mesh_value_get_i64(ctx,total,&got)==MESH_OK && got==16);mesh_value_release(total);
    mesh_value_release(v);v=NULL;
    int64_t rows[]={1,3};uint64_t weights[]={1,1},repeats[]={1,1};MeshStatsInput stats={1,2,rows,weights,repeats};
    assert(mesh_value_import(ctx,"stats.weighted_summary@1",&stats,sizeof stats,&v)==MESH_OK);
    const MeshValue *sin[]={v};MeshRequest moments={"distribution.moments12",NULL,0};result=NULL;
    assert(mesh_call(ctx,&moments,sin,1,NULL,&result)==MESH_OK);
    MeshValue *mean=NULL,*cov=NULL;MeshBlob blob={0};
    assert(mesh_tuple_get(ctx,result,0,&mean)==MESH_OK);assert(mesh_tuple_get(ctx,result,1,&cov)==MESH_OK);
    assert(mesh_value_export(ctx,mean,"array/row-major-i64",NULL,0,&blob)==MESH_OK && ((const int64_t *)blob.data)[0]==2);mesh_blob_release(ctx,&blob);
    assert(mesh_value_export(ctx,cov,"array/row-major-i64",NULL,0,&blob)==MESH_OK && ((const int64_t *)blob.data)[0]==1);mesh_blob_release(ctx,&blob);
    mesh_value_release(mean);mesh_value_release(cov);mesh_value_release(result);mesh_value_release(v);
    uint64_t pn[]={1,0},pd[]={1,1},tn[]={1,1,0,1},td[]={2,2,1,1};MeshMarkovRationalInput mc={2,pn,pd,tn,td};v=NULL;
    assert(mesh_value_import(ctx,"distribution.markov@1",&mc,sizeof mc,&v)==MESH_OK);
    const MeshValue *min[]={v};MeshAttr steps={.key="steps",.kind=MESH_ATTR_U64,.as.u64=3};MeshRequest evolve={"distribution.evolve",&steps,1};result=NULL;
    assert(mesh_call(ctx,&evolve,min,1,NULL,&result)==MESH_OK);
    MeshAttr index={.key="index",.kind=MESH_ATTR_U64,.as.u64=0};MeshRequest entry={"vector.entry",&index,1};const MeshValue *vin[]={result};MeshValue *first=NULL;
    assert(mesh_call(ctx,&entry,vin,1,NULL,&first)==MESH_OK);blob=(MeshBlob){0};assert(mesh_value_export(ctx,first,"text/canonical",NULL,0,&blob)==MESH_OK);assert(!strcmp(blob.data,"1/8"));
    mesh_blob_release(ctx,&blob);mesh_value_release(first);first=NULL;
    index.as.u64=1;assert(mesh_call(ctx,&entry,vin,1,NULL,&first)==MESH_OK);assert(mesh_value_export(ctx,first,"text/canonical",NULL,0,&blob)==MESH_OK);assert(!strcmp(blob.data,"7/8"));mesh_blob_release(ctx,&blob);mesh_value_release(first);mesh_value_release(result);
    uint64_t selected[]={1};MeshAttr selection={.key="indices",.kind=MESH_ATTR_U64_LIST,.as.u64_list={selected,1}};MeshRequest condition={"distribution.condition",&selection,1};
    result=NULL;assert(mesh_call(ctx,&condition,min,1,NULL,&result)==MESH_INVALID);
    mesh_value_release(v);
    assert(mesh_context_destroy(ctx)==MESH_OK);ctx=NULL;assert(mesh_context_create(NULL,&ctx)==MESH_OK);
    MeshBernoulliGroup group={3,1,2};MeshBernoulliPgfInput pgf={1,&group};v=NULL;
    assert(mesh_value_import(ctx,"distribution.bernoulli_pgf@1",&pgf,sizeof pgf,&v)==MESH_OK);
    const MeshValue *pin[]={v};MeshAttr k={.key="k",.kind=MESH_ATTR_U64,.as.u64=2};MeshRequest cdf={"distribution.cdf_prefix",&k,1};result=NULL;
    assert(mesh_call(ctx,&cdf,pin,1,NULL,&result)==MESH_OK);blob=(MeshBlob){0};assert(mesh_value_export(ctx,result,"text/canonical",NULL,0,&blob)==MESH_OK);assert(!strcmp(blob.data,"7/8"));mesh_blob_release(ctx,&blob);mesh_value_release(result);result=NULL;
    MeshRequest prefix={"distribution.prefix_pmf",&k,1};assert(mesh_call(ctx,&prefix,pin,1,NULL,&result)==MESH_OK);
    const MeshValue *pvin[]={result};index.as.u64=1;first=NULL;assert(mesh_call(ctx,&entry,pvin,1,NULL,&first)==MESH_OK);
    assert(mesh_value_export(ctx,first,"text/canonical",NULL,0,&blob)==MESH_OK && !strcmp(blob.data,"3/8"));mesh_blob_release(ctx,&blob);mesh_value_release(first);mesh_value_release(result);mesh_value_release(v);
    assert(mesh_context_destroy(ctx)==MESH_OK);ctx=NULL;assert(mesh_context_create(NULL,&ctx)==MESH_OK);
    uint32_t one=1;MeshNumberInput nc[2]={{{1,1,&one},{0}, {0,0},false},{{1,1,&one},{0},{0,0},false}};
    MeshNumberInput ni[2]={{{0},{0},{0,0},false},{{1,1,&one},{0},{0,0},false}};
    MeshRecurrenceInput nr={MESH_DOMAIN_GF2,2,nc,ni};v=NULL;
    assert(mesh_value_import(ctx,"sequence.linear_recurrence@1",&nr,sizeof nr,&v)==MESH_OK);
    assert(call(ctx,v,"sequence.term",10)==1);assert(call(ctx,v,"sequence.prefix_sum",10)==0);
    mesh_value_release(v);v=NULL;
    uint32_t two=2;MeshNumberInput half={.numerator={1,1,&one},.denominator={1,1,&two}},unit={.numerator={1,1,&one}};
    nr=(MeshRecurrenceInput){MESH_DOMAIN_Q,1,&half,&unit};assert(mesh_value_import(ctx,"sequence.linear_recurrence@1",&nr,sizeof nr,&v)==MESH_OK);
    MeshAttr ni3={.key="n",.kind=MESH_ATTR_U64,.as.u64=3};MeshRequest term={"sequence.term",&ni3,1};const MeshValue *qin[]={v};result=NULL;
    assert(mesh_call(ctx,&term,qin,1,NULL,&result)==MESH_OK);blob=(MeshBlob){0};assert(mesh_value_export(ctx,result,"text/canonical",NULL,0,&blob)==MESH_OK && !strcmp(blob.data,"1/8"));mesh_blob_release(ctx,&blob);mesh_value_release(result);mesh_value_release(v);
    uint64_t mc_coeff[]={1,1},mc_init[]={0,1};MeshModularRecurrenceInput mod={2,7,mc_coeff,mc_init};v=NULL;
    assert(mesh_value_import(ctx,"sequence.linear_recurrence@1/modular-input",&mod,sizeof mod,&v)==MESH_OK);
    assert(call(ctx,v,"sequence.term",10)==6);assert(call(ctx,v,"sequence.prefix_sum",10)==4);mesh_value_release(v);
    assert(mesh_context_destroy(ctx)==MESH_OK);ctx=NULL;assert(mesh_context_create(NULL,&ctx)==MESH_OK);
    MeshNumberInput ih={.interval={0.5,0.5}},iu={.interval={1,1}};nr=(MeshRecurrenceInput){MESH_DOMAIN_INTERVAL,1,&ih,&iu};v=NULL;
    assert(mesh_value_import(ctx,"sequence.linear_recurrence@1",&nr,sizeof nr,&v)==MESH_OK);const MeshValue *iin[]={v};
    MeshPolicy enclosed=mesh_policy_default();enclosed.precision=MESH_PRECISION_ENCLOSED;result=NULL;
    assert(mesh_call(ctx,&term,iin,1,&enclosed,&result)==MESH_OK);MeshInterval iv;assert(mesh_value_get_interval(ctx,result,&iv)==MESH_OK && iv.lower<=0.125 && iv.upper>=0.125);
    mesh_value_release(result);mesh_value_release(v);assert(mesh_context_destroy(ctx)==MESH_OK);ctx=NULL;assert(mesh_context_create(NULL,&ctx)==MESH_OK);
    v=NULL;assert(mesh_value_import(ctx,"distribution.bernoulli_pgf@1",&pgf,sizeof pgf,&v)==MESH_OK);const MeshValue *pin2[]={v};result=NULL;
    assert(mesh_call(ctx,&moments,pin2,1,NULL,&result)==MESH_OK);mean=NULL;cov=NULL;assert(mesh_tuple_get(ctx,result,0,&mean)==MESH_OK);assert(mesh_tuple_get(ctx,result,1,&cov)==MESH_OK);
    assert(mesh_value_export(ctx,mean,"text/canonical",NULL,0,&blob)==MESH_OK && !strcmp(blob.data,"3/2"));mesh_blob_release(ctx,&blob);
    assert(mesh_value_export(ctx,cov,"text/canonical",NULL,0,&blob)==MESH_OK && !strcmp(blob.data,"3/4"));mesh_blob_release(ctx,&blob);
    mesh_value_release(mean);mesh_value_release(cov);mesh_value_release(result);mesh_value_release(v);assert(mesh_context_destroy(ctx)==MESH_OK);ctx=NULL;assert(mesh_context_create(NULL,&ctx)==MESH_OK);
    MeshNumberInput trans={.numerator={1,1,&two}};MeshWeightedAutomatonInput wa={MESH_DOMAIN_NAT,1,1,&unit,&unit,&trans};v=NULL;
    assert(mesh_value_import(ctx,"automata.weighted@1/numeric-input",&wa,sizeof wa,&v)==MESH_OK);const MeshValue *wain[]={v};length.as.u64=3;result=NULL;
    assert(mesh_call(ctx,&total_req,wain,1,NULL,&result)==MESH_OK);assert(mesh_value_get_i64(ctx,result,&got)==MESH_OK && got==8);
    mesh_value_release(result);mesh_value_release(v);assert(mesh_context_destroy(ctx)==MESH_OK);ctx=NULL;assert(mesh_context_create(NULL,&ctx)==MESH_OK);
    uint32_t three=3;MeshNumberInput qr[]={{.numerator={1,1,&one}},{.numerator={1,1,&three}}};MeshNumberInput qw[]={unit,unit};
    MeshNumericStatsInput qs={MESH_DOMAIN_Q,1,2,qr,qw,repeats};v=NULL;assert(mesh_value_import(ctx,"stats.weighted_summary@1/numeric-input",&qs,sizeof qs,&v)==MESH_OK);
    const MeshValue *qsin[]={v};result=NULL;assert(mesh_call(ctx,&moments,qsin,1,NULL,&result)==MESH_OK);mean=NULL;assert(mesh_tuple_get(ctx,result,0,&mean)==MESH_OK);
    assert(mesh_value_export(ctx,mean,"array/row-major-i64",NULL,0,&blob)==MESH_OK && ((const int64_t*)blob.data)[0]==2);mesh_blob_release(ctx,&blob);mesh_value_release(mean);mesh_value_release(result);mesh_value_release(v);
    assert(mesh_context_destroy(ctx)==MESH_OK);ctx=NULL;assert(mesh_context_create(NULL,&ctx)==MESH_OK);
    MeshNumberInput ir[]={ {.interval={1,1}}, {.interval={3,3}} },iw[]={ {.interval={1,1}}, {.interval={1,1}} };qs=(MeshNumericStatsInput){MESH_DOMAIN_INTERVAL,1,2,ir,iw,repeats};v=NULL;
    assert(mesh_value_import(ctx,"stats.weighted_summary@1/numeric-input",&qs,sizeof qs,&v)==MESH_OK);const MeshValue *isin[]={v};result=NULL;
    assert(mesh_call(ctx,&moments,isin,1,&enclosed,&result)==MESH_OK);mean=NULL;assert(mesh_tuple_get(ctx,result,0,&mean)==MESH_OK);const MeshValue *ms[]={mean};index.as.u64=0;first=NULL;
    assert(mesh_call(ctx,&entry,ms,1,&enclosed,&first)==MESH_OK);assert(mesh_value_get_interval(ctx,first,&iv)==MESH_OK && iv.lower<=2 && iv.upper>=2);
    mesh_value_release(first);mesh_value_release(mean);mesh_value_release(result);mesh_value_release(v);assert(mesh_context_destroy(ctx)==MESH_OK);ctx=NULL;assert(mesh_context_create(NULL,&ctx)==MESH_OK);
    MeshBernoulliIntervalGroup ig={3,{0.5,0.5}};MeshBernoulliIntervalPgfInput ip={1,&ig};v=NULL;
    assert(mesh_value_import(ctx,"distribution.bernoulli_pgf@1/interval-input",&ip,sizeof ip,&v)==MESH_OK);const MeshValue *ipin[]={v};result=NULL;
    assert(mesh_call(ctx,&cdf,ipin,1,&enclosed,&result)==MESH_OK);assert(mesh_value_get_interval(ctx,result,&iv)==MESH_OK && iv.lower<=0.875 && iv.upper>=0.875);
    mesh_value_release(result);mesh_value_release(v);assert(mesh_context_destroy(ctx)==MESH_OK);ctx=NULL;assert(mesh_context_create(NULL,&ctx)==MESH_OK);
    v=NULL;assert(mesh_value_import(ctx,"distribution.markov@1/enclosed-input",&mc,sizeof mc,&v)==MESH_OK);const MeshValue *ic[]={v};result=NULL;
    assert(mesh_call(ctx,&evolve,ic,1,&enclosed,&result)==MESH_OK);const MeshValue *ev[]={result};index.as.u64=0;first=NULL;assert(mesh_call(ctx,&entry,ev,1,&enclosed,&first)==MESH_OK);
    assert(mesh_value_get_interval(ctx,first,&iv)==MESH_OK && iv.lower<=0.125 && iv.upper>=0.125);mesh_value_release(first);mesh_value_release(result);mesh_value_release(v);
    assert(mesh_context_destroy(ctx)==MESH_OK);ctx=NULL;assert(mesh_context_create(NULL,&ctx)==MESH_OK);v=NULL;
    assert(mesh_value_import(ctx,"distribution.markov@1",&mc,sizeof mc,&v)==MESH_OK);const MeshValue *cc[]={v};
    MeshAttr selected_after[]={selection,{.key="steps",.kind=MESH_ATTR_U64,.as.u64=1}};MeshRequest after={"distribution.condition",selected_after,2};result=NULL;
    assert(mesh_call(ctx,&after,cc,1,NULL,&result)==MESH_OK);const MeshValue *cv[]={result};index.as.u64=1;first=NULL;assert(mesh_call(ctx,&entry,cv,1,NULL,&first)==MESH_OK);
    assert(mesh_value_get_i64(ctx,first,&got)==MESH_OK && got==1);mesh_value_release(first);mesh_value_release(result);mesh_value_release(v);assert(mesh_context_destroy(ctx)==MESH_OK);acceptance_routes();return 0;
}
