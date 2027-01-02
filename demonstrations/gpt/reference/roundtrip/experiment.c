/* Fixed Combined replay. Each process receives one model in its own format.
 * Trace every contracted store, residual boundary, readout and training state
 * for an external byte comparison. Neither reader consults the other. */
#include "train.h"
#include "trace.h"
#include "../session.h"
#include <inttypes.h>

#ifdef GPT_CONVENTIONAL
#include "expanded.h"
enum { MESH_LANE=0 };

void *space(size_t count, size_t width)
{
    void *p=calloc(count,width);
    CHECK(p);
    return p;
}
#else
#include "../practice.h"
enum { MESH_LANE=1 };
#endif

static FILE *trace;
static size_t decisions;
static size_t scaled, middles[2];

void trace_middle(int retained)
{
    ++middles[retained];
}

void trace_tail(const double *fields)
{
    trace_values(fields,3);
    ++scaled;
}

void trace_values(const double *values, int n)
{
    for (int i=0; i<n; ++i)
        CHECK(isfinite(values[i]));
    CHECK(fwrite(values,sizeof *values,n,trace)==(size_t)n);
}

static void escape(int ch)
{
    if (ch=='\n')
        printf("\\n");
    else if (ch=='\\')
        printf("\\\\");
    else if (ch>=32 && ch<=126)
        putchar(ch);
    else
        printf("\\x%02x",ch);
}

static void generate(Engine *e, int quick)
{
    static const char *const prompt[]={"First Citizen:","ROMEO:","KING RICHARD III:"};
    Reading out;
    double probe[2*V]={0};
    for (int i=quick ? 1:0; i<(quick ? 2:3); ++i)
        for (int policy=quick ? 1:0; policy<2; ++policy) {
            Prompt q={.stream=SEED};
            double temp=policy ? .8:0;
            reset_prefix(e);
            for (const char *p=prompt[i]; *p; ++p)
                feedback(e,&q,(Byte)*p,&out);
            if (i==1 && policy) {
                memcpy(probe,out.logits,sizeof out.logits);
                memcpy(probe+V,out.probabilities,sizeof out.probabilities);
            }
            printf("prompt=[%s] temperature=%.1f seed=%d continuation=[",prompt[i],temp,SEED);
            int length=quick ? 48:160;
            for (int j=0; j<length; ++j) {
                int id=choose(out.logits,V,8,temp,&q.stream);
                CHECK(id>=0 && id<V && fputc(id,trace)==id);
                CHECK(fwrite(&q.stream,sizeof q.stream,1,trace)==1);
                ++decisions;
                escape(id);
                if (j+1<length)
                    feedback(e,&q,(Byte)id,&out);
                else {
                    CHECK(q.count<T);
                    q.bytes[q.count++]=(Byte)id;
                }
            }
            puts("]");
        }
    /* A fixed pre-sample distribution compares two model revisions
     * without feeding either continuation to the other model. */
    trace_values(probe,2*V);
}

static void validate(Engine *e, const Byte *text)
{
    double sum=0;
    Reading out;
    for (int i=0; i<VALID; ++i) {
        double v=window(e,text+HELDOUT+i*T,T,NULL,0,&out);
        trace_values(&v,1);
        sum+=v;
    }
    printf("heldout_targets=%d validation=%.12f\n",VALID*T,sum/VALID);
}

static View weights(const Model *m, const uint64_t *revision)
{
    return (View){m->shape,m->w,*revision,revision};
}

static void adapt(Engine *e, Model *m, uint64_t *revision, const Byte *text, int quick)
{
    CHECK(m->step==0);
    int n=quick ? 8:T, steps=quick ? 1:ADAPT;
    double *g=space(ROUNDTRIP_WEIGHTS,sizeof *g);
    for (int i=0; i<steps; ++i) {
        CHECK(m->cursor==(unsigned)(i*n));
        int offset=(quick ? 0:PASS*T)+(int)m->cursor;
        CHECK(offset+n<HELDOUT);
        memset(g,0,ROUNDTRIP_WEIGHTS*sizeof *g);
        Reading out;
        double loss=window(e,text+offset,n,g,1.0/n,&out);
        trace_values(&loss,1);
        trace_values(g,ROUNDTRIP_WEIGHTS);
        /* Require gradients on each learned attention factor and both
         * matrices of every term in the up and down projections. */
        for (int j=0; j<SPECIAL*AXES; ++j) {
            const double *factor=g+m->shape.factor+j*256;
            CHECK(dot(factor,factor,256)>0);
        }
        for (int j=0; j<4; ++j) {
            const double *term=g+m->shape.block[0].up+416*j;
            CHECK(dot(term,term,128)>0 && dot(term+128,term+128,288)>0);
        }
        double length=step(m,g);
        m->cursor+=n;
        ++*revision;
        CHECK(m->step==(unsigned)i+1 && !current(e,weights(m,revision)));
        trace_values(&length,1);
        trace_values(m->w,ROUNDTRIP_WEIGHTS);
        trace_values(m->m,ROUNDTRIP_WEIGHTS);
        trace_values(m->v,ROUNDTRIP_WEIGHTS);
        CHECK(fwrite(&m->step,sizeof m->step,1,trace)==1);
        CHECK(fwrite(&m->cursor,sizeof m->cursor,1,trace)==1);
        printf("adapt=%u offset=%d loss=%.12f norm=%.12f clipped=%d factors=36+8\n",
               m->step,offset,loss,length,length>1);
        if (i+1<steps)
            engine_bind(e,weights(m,revision));
    }
    free(g);
}

static void finish(Engine *e, unsigned steps, int longest)
{
    Work w=usage(e);
    engine_free(e);
    CHECK(w.tokens && w.projections==w.tokens*(D+F) && !w.rebuilds);
    CHECK(middles[MESH_LANE]==(steps ? 4*w.tokens:0) && !middles[!MESH_LANE]);
    CHECK(w.saved_dots==(steps && MESH_LANE ? AXES*w.scores:0));
    CHECK(w.fresh_dots==(steps && !MESH_LANE ? AXES*w.scores:0));
    printf("saved_dots=%zu fresh_dots=%zu saved_middles=%zu fresh_middles=%zu\n",
           w.saved_dots,w.fresh_dots,middles[1],middles[0]);
    printf("rows=%zu scores=%zu maps=%zu decisions=%zu scaled=%zu engine_bytes=%zu lifts=%zu "
           "calls=%zu plans=%zu imports=%zu\n",w.tokens,w.scores,w.projections,
           decisions,scaled,w.reserved,w.lifts,w.calls,w.compiles,w.imports);
#ifdef GPT_CONVENTIONAL
    (void)steps;
    (void)longest;
    ExpandedCounts c=expanded_counts();
    CHECK(!w.calls && !w.imports && !w.compiles && w.oracle_edges==w.scores);
    CHECK(c.scores==w.scores && c.map_stores==w.projections && c.key_lifts==w.scores);
    CHECK(c.query_lifts==SPECIAL*w.tokens && c.query_lifts+c.key_lifts==w.lifts);
    printf("explicit score_wider=%" PRIu64 " score_exact=%" PRIu64 " map_exact=%" PRIu64 "\n",
           c.score_wider,c.score_refinements,c.map_refinements);
#else
    CHECK(!w.oracle_edges && !w.lifts && w.calls==(SPECIAL+2)*w.tokens);
    CHECK(w.calls==meter.tiles && w.compiles==(size_t)longest+2);
    CHECK(w.imports==(SPECIAL+2)*(steps ? steps:1));
    for (int i=0; i<3; ++i) {
        RefineCounts c=refine_counts[i];
        size_t expected=i ? w.tokens*(i==1 ? F:D):w.scores;
        CHECK(c.direct+c.wider+c.exact==expected && !c.refused);
        printf("store=%s direct=%zu wider=%zu exact=%zu refused=%zu\n",
               i ? (i==1 ? "up":"down"):"score",c.direct,c.wider,c.exact,c.refused);
    }
    stop_meter();
#endif
}

int main(int argc, char **argv)
{
    profile();
    CHECK(argc>=2);
    int preview=!strcmp(argv[1],"preview"), excerpt=!strcmp(argv[1],"excerpt");
    int gen=preview || !strcmp(argv[1],"infer"), train=!strcmp(argv[1],"adapt");
    CHECK((gen && argc==4) || (train && argc==6) || (excerpt && argc==5) ||
          (!strcmp(argv[1],"validate") && argc==5));
    separate_files(argv+2,argc-2);
    Model *m=NULL;
    uint64_t revision=0;
    double *inference=NULL;
    View initial;
    if (train || excerpt) {
        m=read_model(argv[2],MESH_LANE);
        initial=weights(m,&revision);
    } else {
        inference=space(ROUNDTRIP_WEIGHTS,sizeof *inference);
        Layout l=read_weights(argv[2],MESH_LANE,inference);
        initial=(View){l,inference,0,NULL};
    }
    trace=fopen(argv[3],"wb");
    CHECK(trace);
    separate_files(argv+2,argc-2);
#ifndef GPT_CONVENTIONAL
    /* One context spans all eight batches. The output budget is cumulative. */
    start_meter_budget(512u<<20);
    tiles_register();
    meter.registration=mesh_context_usage(meter.ctx).live_bytes-meter.baseline;
#endif
    int longest=preview ? 53 : gen ? 176 : excerpt ? 8:T;
    Engine *e=engine_new(initial,longest,0,!MESH_LANE);
    if (gen) {
        generate(e,preview);
    } else if (excerpt) {
        static const Byte scene[]="First Cit";
        adapt(e,m,&revision,scene,1);
    } else {
        Byte *text=corpus(argv[4]);
        if (train)
            adapt(e,m,&revision,text,0);
        else
            validate(e,text);
        free(text);
    }
    finish(e,m ? m->step:0,longest);
    long size=ftell(trace);
    CHECK(size>0 && fclose(trace)==0);
    if (train || excerpt)
        write_model(argv[argc-1],m,MESH_LANE);
    free(m);
    free(inference);
    printf("route=%s job=%s trace_bytes=%ld ",MESH_LANE ? "mesh":"ordinary",argv[1],size);
    report_usage();
    return 0;
}
