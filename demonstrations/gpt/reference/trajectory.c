/* P0/P1/P3/P5/P6. Fixed, finite exercises of the session transitions. */
#include "practice.h"

Training *training(Family f, unsigned seed, unsigned len, unsigned batch, unsigned split)
{
    Training *s=space(1,sizeof *s);
    s->seed=seed;
    s->length=len;
    s->batch=batch;
    s->split=split;
    initialize(&s->model,f,16,2,seed);
    CHECK(s->model.shape.count==(f==STANDARD ? 493248 : f==EXPANDED ? 501952:499520));
    if (heads(f))
        CHECK(s->model.shape.factor+1024*heads(f)==s->model.shape.count);
    return s;
}

/* The caller owns the scratch gradient. No final partial batch may
 * straddle the split. Roll over immediately after the last complete job. */
int advance_checked(Training *s, Engine *e, const Byte *data, size_t bytes, double *g,
                   double *loss, double *norm_out, Engine *oracle, double *other)
{
    Model *m=&s->model;
    unsigned l=s->length,b=s->batch,n=s->split;
    if (!current(e,view(s)) || !b || b>64 || !l || l>T || n>=bytes ||
        m->cursor>=n || b>(n-1-m->cursor)/l || m->step>=1000000)
        return 0;
    unsigned stride=l*b, per=(n-1)/stride;
    if (m->step%per*stride!=m->cursor || m->step/per!=s->epoch)
        return 0;
    double total=0;
    memset(g,0,m->shape.count*sizeof *g);
    if (oracle)
        memset(other,0,m->shape.count*sizeof *other);
    for (unsigned i=0; i<b; ++i) {
        Reading out;
        const Byte *x=data+m->cursor+l*i;
        double batch_loss=window(e,x,l,g,1.0/stride,&out);
        if (oracle) {
            Reading ref;
            CHECK(batch_loss==window(oracle,x,l,other,1.0/stride,&ref));
            same_stores(e,oracle,l);
            same_output(&out,&ref);
            CHECK(!memcmp(g,other,m->shape.count*sizeof *g));
        }
        total+=batch_loss;
    }
    int active=m->shape.count-(s->frozen ? 1024*heads(m->shape.family):0);
    *norm_out=step_prefix(m,g,active);
    *loss=total/b;
    m->cursor+=stride;
    if ((n-1-m->cursor)<stride) {
        ++s->epoch;
        m->cursor=0;
    }
    ++s->revision;
    CHECK(!current(e,view(s)));
    engine_bind(e,view(s));
    return 1;
}

int advance(Training *s, Engine *e, const Byte *data, size_t bytes, double *g,
            double *loss, double *norm_out)
{
    return advance_checked(s,e,data,bytes,g,loss,norm_out,NULL,NULL);
}

static void same_state(const Training *x, const Training *y)
{
    CHECK(x->epoch==y->epoch && x->seed==y->seed && x->length==y->length &&
          x->batch==y->batch && x->split==y->split && x->frozen==y->frozen);
    const Model *a=&x->model,*b=&y->model;
    CHECK(a->shape.family==b->shape.family && a->shape.count==b->shape.count &&
          a->step==b->step && a->stream==b->stream && a->cursor==b->cursor);
    size_t bytes=a->shape.count*sizeof(double);
    CHECK(!memcmp(a->w,b->w,bytes) && !memcmp(a->m,b->m,bytes) && !memcmp(a->v,b->v,bytes));
}

static Image reload(Training *s, const Byte *data, Prompt *p)
{
    Training *temp=space(1,sizeof *temp);
    Prompt q={0};
    Image x=save_training(s,p,data,SCENE);
    CHECK(!load_training((Image){x.data,x.length-1},temp,&q,data,SCENE));
    Byte changed[SCENE];
    memcpy(changed,data,SCENE);
    changed[0]^=1;
    CHECK(!load_training(x,temp,&q,changed,SCENE));
    x.data[100]^=1;
    CHECK(!load_training(x,temp,&q,data,SCENE));
    x.data[100]^=1;
    CHECK(!temp->model.shape.count && !q.count);
    CHECK(load_training(x,temp,&q,data,SCENE));
    same_state(temp,s);
    CHECK(q.stream==p->stream && q.count==p->count && !memcmp(q.bytes,p->bytes,q.count));
    CHECK(load_training(x,s,p,data,SCENE));
    free(temp);
    return x;
}

static void generate(View v, const Byte *prefix, double temp)
{
    Prompt left={.stream=17}, right={0};
    Reading u,z;
    Engine *a=engine_new(v,9,0,0);
    for (int t=0; t<4; ++t)
        feedback(a,&left,prefix[t],&u);
    int first=choose(u.logits,V,8,temp,&left.stream);
    CHECK(first>=0);
    feedback(a,&left,(Byte)first,&u);
    Image x=export_model(v,&left);
    double *w=space(v.layout.count,sizeof(double));
    View decoded={0};
    CHECK(!load_model((Image){x.data,x.length-1},&decoded,w,&right));
    CHECK(load_model(x,&decoded,w,&right));
    CHECK(!memcmp(w,v.w,v.layout.count*sizeof *w));
    CHECK(x.length==56+left.count+4u*v.layout.count);
    Engine *b=engine_new(decoded,9,0,1);
    for (unsigned t=0; t<right.count; ++t)
        append_byte(b,right.bytes[t],0,-1,&z);
    int last=first, repeats=0;
    printf("inference=%zu temp=%.1f bytes=%02x",x.length,temp,(unsigned)first);
    for (int t=0; t<4; ++t) {
        same_output(&u,&z);
        same_stores(a,b,left.count);
        int next=choose(u.logits,V,8,temp,&left.stream);
        CHECK(next>=0 && next==choose(z.logits,V,8,temp,&right.stream));
        CHECK(left.stream==right.stream);
        feedback(a,&left,(Byte)next,&u);
        feedback(b,&right,(Byte)next,&z);
        repeats+=next==last;
        last=next;
        printf("%02x",(unsigned)next);
    }
    same_stores(a,b,9);
    same_output(&u,&z);
    CHECK(!memcmp(left.bytes,right.bytes,9));
    printf(" adjacent=%d/4 stream=%u restored=yes\n",repeats,left.stream);
    engine_free(a);
    engine_free(b);
    free(w);
    free(x.data);
}

void exercise(Family f, const Byte *data)
{
    open_phase();
    Training *a=training(f,17,4,4,35),*b=training(f,17,4,4,35);
    Engine *compact=engine_new(view(a),4,1,0);
    Engine *explicit=engine_new(view(b),4,0,1);
    int count=a->model.shape.count;
    double *x=space(count,sizeof *x), *y=space(count,sizeof *y);
    double l[2]={0},g[2]={0};
    CHECK(!advance(a,compact,data,35,x,l,g));
    a->model.cursor=19;
    CHECK(!advance(a,compact,data,SCENE,x,l,g));
    a->model.cursor=0;
    same_state(a,b);
    CHECK(!usage(compact).calls && !l[0] && !g[0]);
    size_t size=0;
    for (int j=0; j<4; ++j) {
        CHECK(advance_checked(a,compact,data,SCENE,x,l,g,explicit,y));
        CHECK(advance(b,explicit,data,SCENE,y,l+1,g+1));
        CHECK(l[0]==l[1] && g[0]==g[1] && !memcmp(x,y,count*sizeof *x));
        same_state(a,b);
        CHECK(a->epoch==(unsigned)(j+1)/2 && a->model.cursor==(unsigned)(j+1)%2*16);
        /* Save both inside a pass and at an epoch boundary. Keep the
         * explicit lane uninterrupted as a continuation oracle. */
        if (j==0 || j==1) {
            Prompt p={.count=3,.stream=a->model.stream,.bytes={0,255,32}};
            Image im=reload(a,data,&p);
            size=im.length;
            CHECK(size==128+p.count+20u*count);
            free(im.data);
            CHECK(!current(compact,view(a)));
            CHECK(!advance(a,compact,data,SCENE,x,l,g));
            same_state(a,b);
            engine_bind(compact,view(a));
        }
        Reading u,v;
        CHECK(window(compact,data+SPLIT,4,NULL,0,&u)==
              window(explicit,data+SPLIT,4,NULL,0,&v));
        same_output(&u,&v);
        same_stores(compact,explicit,4);
        same_state(a,b);
    }
    Work q=usage(compact),d=usage(explicit);
    CHECK(q.scores==heads(f)*360u && q.scores==d.scores);
    CHECK(!q.lifts && !q.oracle_edges && d.oracle_edges==d.scores);
    CHECK(q.compiles==(f==COMBINED ? 6u:4u));
    printf("family=%d P=%d epochs=%u cursor=%u steps=%u image=%zu loss=%.10f norm=%.10f "
           "oracle_edges=%zu gradients=equal resume=equal\n",
           f,count,a->epoch,a->model.cursor,a->model.step,size,l[0],g[0],d.oracle_edges);
    print_work(compact);
    engine_free(compact);
    engine_free(explicit);
    generate(view(a),data+SPLIT,0);
    generate(view(a),data+SPLIT,.8);
    free(x);
    free(y);
    free(a);
    free(b);
    close_phase();
}

void context_case(Family f, const Byte *data, size_t size, unsigned split, FILE *file)
{
    open_phase();
    Training *a=training(f,17,T,4,split);
    Model *m=&a->model;
    Engine *e=engine_new(view(a),T,0,0);
    double *g=space(m->shape.count,sizeof *g),loss,gn;
    CHECK(advance(a,e,data,size,g,&loss,&gn));
    CHECK(a->epoch==(size==SCENE) && m->cursor==(size==SCENE ? 0:1024));
    int active=0;
    for (int axis=0; axis<heads(f)*4; ++axis) {
        const double *p=g+m->shape.factor+256*axis;
        double squared=dot(p,p,256);
        CHECK(isfinite(squared));
        active+=squared>0;
        if (!(axis%4))
            printf("operator=%d gradient_squared=",axis/4);
        printf("%.9g%c",squared,axis%4==3 ? '\n':',');
    }
    CHECK(active==heads(f)*4);
    Work w=usage(e);
    CHECK(w.scores==(size_t)heads(f)*32896*4 && !w.lifts && !w.oracle_edges);
    CHECK(w.projections==(f==COMBINED ? 4u*T*(D+F):0));
    CHECK(w.compiles==(f==COMBINED ? T+2:T) && w.tokens==4*T);
    CHECK(w.calls==meter.tiles && w.calls==4*T*(heads(f)+(f==COMBINED ? 2u:0u)));
    size_t observed=0;
    for (int i=0; i<3; ++i) {
        RefineCounts c=refine_counts[i];
        observed+=c.direct+c.wider+c.exact;
    }
    CHECK(observed==w.scores+w.projections);
    CHECK(!usage(e).lifts && w.reserved<=512u*1024*1024);
    printf("context family=%d active_axes=%d length=256 batch=4 loss=%.10f norm=%.10f "
           "epoch=%u cursor=%u\n",f,active,loss,gn,a->epoch,m->cursor);
    print_work(e);
    free(g);
    engine_free(e);
    close_phase();

    /* The independent inference process receives a prefix and stream
     * but no dataset, learned moments, pointers or training cursor. */
    Prompt p={.stream=m->stream,.count=T};
    memcpy(p.bytes,data+split,T);
    Image image=export_model(view(a),&p);
    CHECK(fwrite(image.data,1,image.length,file)==image.length);
    free(image.data);
    free(a);
}

void restart_case(Family f, FILE *file)
{
    int count=layout_for(NULL,f,16,2,0).count;
    Image image={.length=56+T+4u*count};
    image.data=space(image.length,1);
    CHECK(fread(image.data,1,image.length,file)==image.length);
    double *weights=space(count,sizeof(double));
    View v;
    Prompt p;
    CHECK(load_model(image,&v,weights,&p) && v.layout.family==f && p.count==T);
    free(image.data);
    Byte saved[T];
    memcpy(saved,p.bytes,T);
    p.count=0;
    open_phase();
    Engine *cached=engine_new(v,T,0,0), *fresh=engine_new(v,T,1,0);
    Reading x,y;
    for (int i=0; i<T; ++i)
        feedback(cached,&p,saved[i],&x);
    int token=choose(x.logits,V,8,.8,&p.stream);
    CHECK(token>=0);
    feedback(cached,&p,(Byte)token,&x);
    Byte ref[T+1];
    memcpy(ref,saved+1,T-1);
    ref[T-1]=(Byte)token;
    ref[T]=0;
    CHECK(p.count==T && !memcmp(ref,p.bytes,T));
    window(fresh,ref,T,NULL,0,&y);
    same_stores(cached,fresh,T);
    same_output(&x,&y);
    CHECK(usage(cached).rebuilds==1);
    printf("reload family=%d token=%d eviction=equal weights=%d moments=0\n",f,token,count);
    print_work(cached);
    engine_free(fresh);
    engine_free(cached);
    free(weights);
    close_phase();
}
