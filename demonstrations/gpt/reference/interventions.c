/* Paired changes to a learned checkpoint. A measurable effect need
 * not improve held-out loss. Retain the sign of each difference. */
#include "practice.h"

enum { LENGTH=4 };
typedef struct {
    Reading rows[LENGTH];
    double mean;
} Panel;

static void copy_rows(Model *m, const Model *s, int dst, int src, int n)
{
    memcpy(m->w+dst,s->w+src,n*sizeof(double));
}

static void align(Model *m, const Model *s)
{
    CHECK(!m->step && !s->step && s->shape.family==STANDARD);
    copy_rows(m,s,0,0,(V+T)*D);
    for (int b=0; b<L; ++b) {
        int ns=special(m->shape.family,b);
        Block u=m->shape.block[b],v=s->shape.block[b];
        copy_rows(m,s,u.norm1,v.norm1,2*D);
        copy_rows(m,s,u.query+ns*K*D,v.query+ns*H*D,(4-ns)*H*D);
        copy_rows(m,s,u.key+ns*K*D,v.key+ns*H*D,(4-ns)*H*D);
        copy_rows(m,s,u.value,v.value,D*D);
        copy_rows(m,s,u.output,v.output,D*D);
        copy_rows(m,s,u.norm2,v.norm2,2*D);
        if (b || m->shape.family!=COMBINED) {
            copy_rows(m,s,u.up,v.up,D*F);
            copy_rows(m,s,u.down,v.down,D*F);
        }
    }
    copy_rows(m,s,m->shape.final,s->shape.final,2*D);
}

static void measure(Training *s, const Byte *held, int mute, Panel *p)
{
    Engine *a=engine_new(view(s),LENGTH,0,0);
    Engine *b=engine_new(view(s),LENGTH,0,1);
    p->mean=0;
    for (int i=0; i<LENGTH; ++i) {
        Reading ref;
        append_byte(a,held[i],held[i+1],mute,p->rows+i);
        append_byte(b,held[i],held[i+1],mute,&ref);
        same_output(p->rows+i,&ref);
        p->mean+=ref.loss/LENGTH;
    }
    same_stores(a,b,LENGTH);
    engine_free(a);
    engine_free(b);
}

/* The independent reference uses the complete gradient first, then
 * an explicit zero mask and a restoration of the frozen AdamW suffix. */
static void fit(Training *s, const Byte *data)
{
    Training *other=space(1,sizeof *other);
    *other=*s;
    Model *m=&s->model, *o=&other->model;
    int count=m->shape.count;
    double *x=space(count,sizeof *x), *y=space(count,sizeof *y);
    Engine *a=engine_new(view(s),LENGTH,0,0);
    Engine *b=engine_new(view(other),LENGTH,0,1);
    for (int j=0; j<2; ++j) {
        double loss,norm;
        Reading ref;
        memset(y,0,count*sizeof *y);
        double value=window(b,data+o->cursor,LENGTH,y,1.0/LENGTH,&ref);
        CHECK(advance(s,a,data,SCENE,x,&loss,&norm));
        CHECK(loss==value && !memcmp(x,y,count*sizeof *x));
        if (s->frozen) {
            int start=m->shape.factor;
            size_t bytes=(count-start)*sizeof(double);
            memset(y+start,0,bytes);
            double frozen[1024*SPECIAL];
            memcpy(frozen,o->w+start,bytes);
            CHECK(step(o,y)==norm);
            memcpy(o->w+start,frozen,bytes);
            /* Frozen from initialization, so the masked moments stay zero. */
        } else {
            CHECK(step(o,y)==norm);
        }
        o->cursor+=LENGTH;
        ++other->revision;
        engine_bind(b,view(other));
        CHECK(o->cursor==m->cursor && o->step==m->step && o->stream==m->stream);
        CHECK(!memcmp(o->w,m->w,count*sizeof *x) && !memcmp(o->m,m->m,count*sizeof *x));
        CHECK(!memcmp(o->v,m->v,count*sizeof *x));
    }
    engine_free(a);
    engine_free(b);
    free(x);
    free(y);
    free(other);
}

static void contrast(const Panel *base, const Panel *p, double *scores, double *logits)
{
    *scores=0;
    *logits=0;
    for (int t=0; t<LENGTH; ++t) {
        for (int h=0; h<SPECIAL; ++h)
            for (int j=0; j<=t; ++j)
                *scores+=fabs(base->rows[t].attention[h][j]-p->rows[t].attention[h][j]);
        for (int j=0; j<V; ++j)
            *logits+=fabs(base->rows[t].logits[j]-p->rows[t].logits[j]);
    }
}

void controls(Family f, const Byte *data)
{
    open_phase();
    Training *standard=training(STANDARD,17,LENGTH,1,SPLIT);
    Training *test=training(f,17,LENGTH,1,SPLIT);
    align(&test->model,&standard->model);
    Training *alternate=space(1,sizeof *alternate);
    *alternate=*test;
    alternate->frozen=1;
    fit(standard,data);
    fit(test,data);
    fit(alternate,data);
    int base=test->model.shape.factor, h=heads(f);
    const Byte *held=data+SPLIT;
    Panel *p=space(3,sizeof *p);
    measure(standard,held,-1,p);
    measure(test,held,-1,p+1);
    measure(alternate,held,-1,p+2);
    double excess=p[1].mean-p[0].mean;
    printf("aligned family=%d Standard=%.10f learned=%.10f excess=%+.10f "
           "within_0.02=%d frozen_delta=%+.10f\n",f,p[0].mean,p[1].mean,
           excess,excess<=.02,p[2].mean-p[1].mean);
    /* Restore just the original factor suffix while keeping all other
     * coordinates at the learned point. This differs from frozen training. */
    memcpy(alternate->model.w,test->model.w,base*sizeof(double));
    ++alternate->revision;
    measure(alternate,held,-1,p+2);
    double att,logits;
    contrast(p+1,p+2,&att,&logits);
    CHECK(att>0 && logits>0);
    printf("reset_all delta=%+.10f attention_l1=%.9g logits_l1=%.9g\n",
           p[2].mean-p[1].mean,att,logits);
    *alternate=*test;
    for (int id=0; id<h; ++id) {
        measure(test,held,id,p+2);
        contrast(p+1,p+2,&att,&logits);
        CHECK(logits>0);
        printf("head=%d mute_delta=%+.10f attention_l1=%.9g logits_l1=%.9g\n",
               id,p[2].mean-p[1].mean,att,logits);
        for (int axis=0; axis<4; ++axis) {
            int i=base+id*1024+axis*256;
            memset(alternate->model.w+i,0,256*sizeof(double));
            ++alternate->revision;
            measure(alternate,held,-1,p+2);
            contrast(p+1,p+2,&att,&logits);
            CHECK(att>0 && logits>0);
            printf("zero=%d,%d delta=%+.10f attention_l1=%.9g logits_l1=%.9g\n",
                   id,axis,p[2].mean-p[1].mean,att,logits);
            copy_rows(&alternate->model,&test->model,i,i,256);
        }
    }
    free(p);
    free(alternate);
    free(standard);
    free(test);
    close_phase();
}
