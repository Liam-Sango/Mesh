/* P4/P8. A fixed-size multi-head witness. Both lanes share the ordinary
 * transformer and optimizer. Only the oracle has explicit feature space. */
#ifdef GPT_CONVENTIONAL
#include "session.h"
#include "roundtrip/expanded.h"
#else
#include "practice.h"
#endif
#include <float.h>
#ifdef GPT_EXTENDED_MASS
#include "roundtrip/mass.h"
#endif

typedef struct {
    double a[D], q[MIX_WIDTH], k[MIX_WIDTH], z[MAX_MIXED*K], v[D];
    double probabilities[4][T], attended[D], mid[D], b[D], pre[F], post[F];
    double intermediate[2][2*MID];
} Row;

typedef struct {
    double dx[D], da[D], dq[MIX_WIDTH], dk[MIX_WIDTH], dz[MAX_MIXED*K], dv[D];
} Adjoint;

enum { PAIR = F+D, SLOTS = SPECIAL+2, N = 65536 };
struct Engine {
    View model;
    int length, replay, oracle, count;
    size_t edges;
    Work work;
#ifdef GPT_EXTENDED_MASS
    Tails tails[L][4];
#endif
#ifdef GPT_CONVENTIONAL
    ExpandedQuery *features;
#else
    MeshPlan *plans[T+2];
    MeshValue *packed[SLOTS];
    Cell *input[SPECIAL];
    long double *features;
#endif
    double *products, *stores;
    Boundary *boundary;
    Row *layers;
    Adjoint *back;
};

int heads(Family f)
{
    return f==COMBINED ? SPECIAL : f==EXPANDED ? 1 : 0;
}

int special(Family f, int b)
{
    return f==COMBINED ? (b ? 2:3) : (f==EXPANDED && !b);
}

int ordinal(int b, int h)
{
    return (b ? 1+2*b : 0)+h;
}

View view(const Training *s)
{
    return (View){s->model.shape,s->model.w,s->revision,&s->revision};
}

static void *reserve(Engine *e, size_t n, size_t width)
{
    void *p=space(n,width);
    e->work.reserved+=n*width;
    return p;
}

void reset_prefix(Engine *e)
{
    e->count=0;
}

#ifndef GPT_CONVENTIONAL
static void retire(Engine *e)
{
    for (int i=0; i<SLOTS; ++i) {
        mesh_value_release(e->packed[i]);
        e->packed[i]=NULL;
    }
}

#endif

void engine_bind(Engine *e, View v)
{
    CHECK(v.layout.family==e->model.layout.family && v.layout.n==16 && v.layout.rank==2);
    CHECK(!v.owner || *v.owner==v.revision);
#ifndef GPT_CONVENTIONAL
    retire(e);
#endif
    reset_prefix(e);
    e->model=v;
#ifdef GPT_CONVENTIONAL
    CHECK(e->oracle && v.layout.family==COMBINED);
#else
    if (e->oracle)
        return;
    const Layout l=v.layout;
    for (int i=0; i<heads(l.family); ++i) {
        e->packed[i]=tile_weights(CAUSAL_ROW,1,v.w+l.factor+1024*i);
        ++e->work.imports;
    }
    if (l.family==COMBINED) {
        e->packed[SPECIAL]=tile_weights(UP_MAP,2,v.w+l.block[0].up);
        e->packed[SPECIAL+1]=tile_weights(DOWN_MAP,2,v.w+l.block[0].down);
        e->work.imports+=2;
    }
#endif
}

int current(const Engine *e, View v)
{
    return v.owner==e->model.owner && (!v.owner || *v.owner==v.revision) &&
           v.w==e->model.w && v.revision==e->model.revision &&
           v.layout.family==e->model.layout.family;
}

Engine *engine_new(View v, int length, int replay, int oracle)
{
    CHECK(length>=1 && length<=T && (!oracle || LDBL_MANT_DIG>=64));
#ifdef GPT_ROUNDTRIP
    CHECK(!replay && v.layout.family==COMBINED);
#endif
    Engine *e=space(1,sizeof *e);
    e->model=v;
    e->work.reserved=sizeof *e;
    e->length=length;
    e->replay=replay;
    e->oracle=oracle;
    e->edges=(size_t)length*(length+1)/2;
    e->boundary=reserve(e,length,sizeof(Boundary));
    e->layers=reserve(e,(size_t)length*(replay ? 1:L),sizeof(Row));
    e->back=reserve(e,length,sizeof(Adjoint));
    const int h=heads(v.layout.family);
#ifdef GPT_CONVENTIONAL
    e->features=reserve(e,1,sizeof *e->features);
#else
    if (oracle)
        e->features=reserve(e,2*N,sizeof(long double));
    else {
        for (int i=0; i<h; ++i)
            e->input[i]=reserve(e,K*(1+length),sizeof(Cell));
        if (h)
            e->products=reserve(e,h*AXES*e->edges,sizeof(double));
    }
#endif
    if (h)
        e->stores=reserve(e,h*e->edges+(h==SPECIAL ? PAIR*length:0),sizeof(double));
    engine_bind(e,v);
    return e;
}

void engine_free(Engine *e)
{
#ifndef GPT_CONVENTIONAL
    retire(e);
    for (int i=0; i<T+2; ++i)
        mesh_plan_release(e->plans[i]);
    for (int i=0; i<SPECIAL; ++i)
        free(e->input[i]);
#endif
#ifdef GPT_EXTENDED_MASS
    for (int b=0; b<L; ++b)
        for (int h=0; h<4; ++h)
            free(e->tails[b][h].data);
#endif
    free(e->boundary);
    free(e->layers);
    free(e->back);
    free(e->products);
    free(e->features);
    free(e->stores);
    free(e);
}

Work usage(const Engine *e)
{
    return e->work;
}

static Row *row(Engine *e, int b, int t)
{
    return e->layers+(e->replay ? 0 : b*e->length)+t;
}

static size_t edge(const Engine *e, int id, int t)
{
    return id*e->edges+t*(t+1)/2;
}

/* A keyed tape makes token-major execution comparable to layer-major
 * recomputation. A replay must match the original before consuming it. */
static void record(double *slot, double value, int repeat)
{
    CHECK(isfinite(value));
    if (repeat)
        CHECK(*slot==value);
    else
        *slot=value==0 ? 0:value;
}

void same_stores(const Engine *a, const Engine *b, int n)
{
    CHECK(a->model.layout.family==b->model.layout.family);
    CHECK(n<=a->count && n<=b->count);
    int h=heads(a->model.layout.family);
    for (int i=0; i<h; ++i)
        CHECK(!memcmp(a->stores+i*a->edges,b->stores+i*b->edges,
                      n*(n+1)/2*sizeof(double)));
    if (h==SPECIAL)
        CHECK(!memcmp(a->stores+h*a->edges,b->stores+h*b->edges,n*PAIR*sizeof(double)));
    CHECK(!memcmp(a->boundary,b->boundary,n*sizeof(Boundary)));
}

void same_output(const Reading *a, const Reading *b)
{
    CHECK(a->loss==b->loss && !memcmp(a->logits,b->logits,sizeof a->logits));
    CHECK(!memcmp(a->probabilities,b->probabilities,sizeof a->probabilities));
    CHECK(!memcmp(a->attention,b->attention,sizeof a->attention));
}

#ifdef GPT_CONVENTIONAL
/* The independent CPU reader expands the two feature vectors. Retain
 * nominal transformed keys separately for the shared training rule. */
static void explicit_row(Engine *e, int b, int h, int t, const double *a, double *scores)
{
    Row *r=row(e,b,t);
    for (int i=0; i<K; ++i)
        r->z[h*K+i]=dot(a+16*i,r->k+h*K+(i/16)*16,16);
    expanded_prepare(e->features,r->q+h*K);
    ++e->work.lifts;
    for (int s=0; s<=t; ++s) {
        scores[s]=expanded_prepared_score(e->features,row(e,b,s)->k+h*K,a);
        ++e->work.lifts;
        ++e->work.oracle_edges;
    }
}
#else
static MeshBlob planned(Engine *e, Operation op, int id, int n, const Cell *data)
{
    int index=op==CAUSAL_ROW ? n-1 : T+(op==DOWN_MAP);
    if (!e->plans[index])
        ++e->work.compiles;
    ++e->work.calls;
    return tile_planned(&e->plans[index],op,n,e->packed[id],data);
}

/* The independent lane lifts all features in wider arithmetic. Stream
 * one key at a time to bound the cost of nine independent operators. */
static void lift(long double *y, const long double *x)
{
    for (int i=0; i<N; ++i)
        y[i]=x[i>>12]*x[16+((i>>8)&15)]*x[32+((i>>4)&15)]*x[48+(i&15)];
}

static void explicit_row(Engine *e, int b, int h, int t, const double *a, double *scores)
{
    Row *r=row(e,b,t);
    long double q[K];
    for (int i=0; i<K; ++i) {
        q[i]=r->q[h*K+i];
        r->z[h*K+i]=dot(a+16*i,r->k+h*K+(i/16)*16,16);
    }
    lift(e->features,q);
    ++e->work.lifts;
    for (int s=0; s<=t; ++s) {
        const double *k=row(e,b,s)->k+h*K;
        long double z[K]={0}, sum=0;
        for (int i=0; i<K; ++i)
            for (int j=0; j<16; ++j)
                z[i]+=(long double)a[i*16+j]*k[(i/16)*16+j];
        lift(e->features+N,z);
        for (int i=0; i<N; ++i)
            sum+=e->features[i]*e->features[N+i];
        scores[s]=(float)(sum/256);
        ++e->work.lifts;
        ++e->work.oracle_edges;
    }
}

static void compact_row(Engine *e, int b, int h, int t, const double *a, double *scores)
{
    int id=ordinal(b,h);
    Row *r=row(e,b,t);
    Cell *input=e->input[id];
    tile_points(input,r->q+h*K,K);
    tile_points(input+K,r->k+h*K,K);
    MeshBlob blob=planned(e,CAUSAL_ROW,id,t+1,input);
    const Cell *out=blob.data;
    for (int i=0; i<K; ++i)
        r->z[h*K+i]=out[i].x;
    if (t+1<e->length)
        memcpy(input+(t+2)*K,out,K*sizeof(Cell));
    for (int s=0; s<=t; ++s) {
        Cell y=out[K+AXES*(t+1)+s];
        MeshInterval box=score_box(y.lo,y.hi);
        scores[s]=refine_score(r->q+h*K,row(e,b,s)->k+h*K,a,box);
        for (int i=0; i<AXES; ++i)
            e->products[AXES*(edge(e,id,t)+s)+i]=out[K+AXES*s+i].x;
    }
    mesh_blob_release(meter.ctx,&blob);
}

#endif

static void project(Engine *e, int b, int t, int down, const double *x, double *y, int repeat)
{
    const Layout l=e->model.layout;
    const double *w=e->model.w+(down ? l.block[b].down:l.block[b].up);
    int n=down ? D:F;
    if (b || l.family!=COMBINED) {
        linear(w,x,y,down ? F:D,n);
        return;
    }
#ifdef GPT_CONVENTIONAL
    expanded_map(down,w,x,y);
#else
    if (e->oracle) {
        ff(STRUCTURED,DENSE,2,down,w,x,y);
    } else {
        Cell input[F];
        tile_points(input,x,down ? F:D);
        MeshBlob blob=planned(e,down ? DOWN_MAP:UP_MAP,SPECIAL+down,2,input);
        const Cell *out=blob.data;
        for (int i=0; i<2*MID; ++i)
            row(e,b,t)->intermediate[down][i]=out[i].x;
        for (int i=0; i<n; ++i) {
            Cell v=out[2*MID+i];
            y[i]=refine_map(down,w,x,i,(MeshInterval){v.lo,v.hi});
        }
        mesh_blob_release(meter.ctx,&blob);
    }
#endif
    double *slot=e->stores+SPECIAL*e->edges+PAIR*t+(down ? F:0);
    for (int i=0; i<n; ++i)
        record(slot+i,y[i],repeat);
    e->work.projections+=n;
}

static void layer(Engine *e, int b, int t, int repeat, int mute, Reading *out)
{
    Boundary *p=e->boundary+t;
    Row *r=row(e,b,t);
    *r=(Row){0};
    const Layout l=e->model.layout;
    const double *w=e->model.w;
    Block u=l.block[b];
    int ns=special(l.family,b), width=ns*K+(4-ns)*H;
    norm(w+u.norm1,p->x[b],r->a);
    linear(w+u.query,r->a,r->q,D,width);
    linear(w+u.key,r->a,r->k,D,width);
    linear(w+u.value,r->a,r->v,D,D);
    for (int i=0; i<ns*K; ++i) {
        r->q[i]=tanh(r->q[i]);
        r->k[i]=tanh(r->k[i]);
    }
    for (int h=0; h<4; ++h) {
        double scores[T];
        int id=ordinal(b,h);
        if (h<ns) {
            const double *a=w+l.factor+1024*id;
#ifndef GPT_CONVENTIONAL
            if (!e->oracle)
                compact_row(e,b,h,t,a,scores);
            else
#endif
                explicit_row(e,b,h,t,a,scores);
            for (int s=0; s<=t; ++s)
                record(e->stores+edge(e,id,t)+s,scores[s],repeat);
            e->work.scores+=t+1;
        } else {
            int j=ns*K+(h-ns)*H;
            for (int s=0; s<=t; ++s)
                scores[s]=dot(r->q+j,row(e,b,s)->k+j,H)/sqrt(H);
        }
#ifdef GPT_EXTENDED_MASS
        Tails *low=&e->tails[b][h];
        size_t capacity=low->capacity;
        attention_mass(scores,t+1,r->probabilities[h],low);
        e->work.reserved+=(low->capacity-capacity)*sizeof(Tail);
#else
        CHECK(isfinite(softmax(scores,t+1,r->probabilities[h],-1)));
#endif
        if (h<ns && out)
            memcpy(out->attention[id],r->probabilities[h],(t+1)*sizeof(double));
        if (h<ns && id==mute)
            continue;
        for (int s=0; s<=t; ++s)
            for (int i=h*H; i<(h+1)*H; ++i)
                r->attended[i]+=r->probabilities[h][s]*row(e,b,s)->v[i];
#ifdef GPT_EXTENDED_MASS
        for (size_t k=low->end[t]; k<low->end[t+1]; ++k) {
            const Tail *v=low->data+k;
            for (int i=h*H; i<(h+1)*H; ++i)
                r->attended[i]+=weighted(v,row(e,b,v->column)->v[i]);
        }
#endif
    }
    linear(w+u.output,r->attended,r->mid,D,D);
    for (int i=0; i<D; ++i)
        r->mid[i]+=p->x[b][i];
    norm(w+u.norm2,r->mid,r->b);
    project(e,b,t,0,r->b,r->pre,repeat);
    for (int i=0; i<F; ++i)
        r->post[i]=gelu(r->pre[i]);
    double y[D];
    project(e,b,t,1,r->post,y,repeat);
    for (int i=0; i<D; ++i)
        record(p->x[b+1]+i,y[i]+r->mid[i],repeat);
}

static void embed(Engine *e, int t, Byte x)
{
    const Layout l=e->model.layout;
    const double *w=e->model.w;
    for (int i=0; i<D; ++i)
        e->boundary[t].x[0][i]=w[l.token+x*D+i]+w[l.position+t*D+i];
}

#ifdef GPT_ROUNDTRIP
/* Observe ordered stores before they can be recycled. This hook never
 * changes the forward, reverse or optimizer inputs. */
#include "roundtrip/trace.h"
static void observe(const Engine *e, int t, const double *logits, double loss)
{
    const Boundary *p=e->boundary+t;
    for (int h=0; h<SPECIAL; ++h)
        trace_values(e->stores+edge(e,h,t),t+1);
    trace_values(e->stores+SPECIAL*e->edges+PAIR*t,PAIR);
    for (int b=0; b<=L; ++b)
        trace_values(p->x[b],D);
    trace_values(p->y,D);
    trace_values(logits,V);
    trace_values(p->p,V);
    trace_values(&loss,1);
    for (int b=0; b<L; ++b)
        for (int h=0; h<4; ++h) {
            const Tails *p=&e->tails[b][h];
            trace_values(e->layers[b*e->length+t].probabilities[h],t+1);
            for (size_t i=p->end[t]; i<p->end[t+1]; ++i) {
                const Tail *v=p->data+i;
                double fields[]={v->column,v->mantissa,v->exponent};
                trace_tail(fields);
            }
        }
}
#endif

static double readout(Engine *e, int t, Byte target, Reading *out)
{
    Boundary *p=e->boundary+t;
    double logits[V];
    norm(e->model.w+e->model.layout.final,p->x[L],p->y);
    linear(e->model.w+e->model.layout.token,p->y,logits,D,V);
    double loss=softmax(logits,V,p->p,target);
    CHECK(isfinite(loss));
#ifdef GPT_ROUNDTRIP
    observe(e,t,logits,loss);
#endif
    if (out) {
        out->loss=loss;
        memcpy(out->logits,logits,sizeof logits);
        memcpy(out->probabilities,p->p,sizeof p->p);
    }
    ++e->work.tokens;
    return loss;
}

void append_byte(Engine *e, Byte x, Byte target, int mute, Reading *out)
{
    CHECK(current(e,e->model));
    CHECK(!e->replay && e->count<e->length);
    int t=e->count++;
    *out=(Reading){0};
    embed(e,t,x);
    for (int b=0; b<L; ++b)
        layer(e,b,t,0,mute,out);
    readout(e,t,target,out);
}

/* The explicit lane rebuilds local products from nominal projected values.
 * The compact lane reuses the four products saved by the Mesh row call. */
static void pull_edge(Engine *e, int b, int h, int t, int s, double bar)
{
    Row *q=row(e,b,t), *k=row(e,b,s);
    double prefix[AXES+1]={1}, dots[AXES], suffix=1;
    int id=ordinal(b,h);
    for (int a=0; a<AXES; ++a) {
        int j=h*K+16*a;
        if (e->oracle) {
            dots[a]=dot(q->q+j,k->z+j,16);
#ifdef GPT_ROUNDTRIP
            ++e->work.fresh_dots;
#endif
        } else {
            dots[a]=e->products[AXES*(edge(e,id,t)+s)+a];
#ifdef GPT_ROUNDTRIP
            ++e->work.saved_dots;
#endif
        }
        prefix[a+1]=prefix[a]*dots[a];
    }
    for (int a=AXES-1; a>=0; --a) {
        double g=(bar/256)*prefix[a]*suffix;
        suffix*=dots[a];
        for (int i=0; i<16; ++i) {
            int j=h*K+16*a+i;
            e->back[t].dq[j]+=g*k->z[j];
            e->back[s].dz[j]+=g*q->q[j];
        }
    }
}

static void backward_layer(Engine *e, int b, double *grad)
{
    const Layout l=e->model.layout;
    const double *w=e->model.w;
    Block u=l.block[b];
    int ns=special(l.family,b), width=ns*K+(4-ns)*H;
    Family f=(b==0 && l.family==COMBINED) ? STRUCTURED:STANDARD;
    Adjoint *d=e->back;
    if (e->replay)
        for (int t=0; t<e->count; ++t)
            layer(e,b,t,1,-1,NULL);
    for (int t=0; t<e->count; ++t) {
        Row *r=row(e,b,t);
        double post[F]={0}, db[D]={0};
        int use=f==STRUCTURED && !e->oracle;
        ff_back(f,2,1,w+u.down,r->post,d[t].dx,post,grad+u.down,
                use ? r->intermediate[1]:NULL);
        for (int i=0; i<F; ++i)
            post[i]*=dgelu(r->pre[i]);
        ff_back(f,2,0,w+u.up,r->b,post,db,grad+u.up,
                use ? r->intermediate[0]:NULL);
        norm_back(w+u.norm2,r->mid,db,d[t].dx,grad+u.norm2);
        linear_back(w+u.output,r->attended,d[t].dx,d[t].da,grad+u.output,D,D);
    }
    for (int t=0; t<e->count; ++t) {
        Row *r=row(e,b,t);
        for (int h=0; h<4; ++h) {
            double dp[T], *p=r->probabilities[h];
            for (int s=0; s<=t; ++s)
                dp[s]=dot(d[t].da+h*H,row(e,b,s)->v+h*H,H);
            double mean=dot(p,dp,t+1);
#ifdef GPT_EXTENDED_MASS
            const Tails *low=&e->tails[b][h];
            size_t at=low->end[t];
            for (size_t k=at; k<low->end[t+1]; ++k) {
                const Tail *v=low->data+k;
                mean+=weighted(v,dp[v->column]);
            }
#endif
            for (int s=0; s<=t; ++s) {
                double bar=p[s]*(dp[s]-mean);
#ifdef GPT_EXTENDED_MASS
                if (!p[s]) {
                    CHECK(at<low->end[t+1] && low->data[at].column==s);
                    const Tail *v=low->data+at++;
                    bar=weighted(v,dp[s]-mean);
                    for (int i=h*H; i<(h+1)*H; ++i)
                        d[s].dv[i]+=weighted(v,d[t].da[i]);
                } else
#endif
                for (int i=h*H; i<(h+1)*H; ++i)
                    d[s].dv[i]+=p[s]*d[t].da[i];
                if (h<ns) {
                    pull_edge(e,b,h,t,s,bar);
                } else {
                    int j=ns*K+(h-ns)*H;
                    for (int i=j; i<j+H; ++i) {
                        d[t].dq[i]+=bar*row(e,b,s)->k[i]/sqrt(H);
                        d[s].dk[i]+=bar*r->q[i]/sqrt(H);
                    }
                }
            }
        }
    }
    /* A key is shared by every later query. Pull it back only after
     * their contributions are complete. Each head owns disjoint slots. */
    for (int t=0; t<e->count; ++t) {
        Row *r=row(e,b,t);
        Adjoint *a=d+t;
        double da[D]={0};
        for (int h=0; h<ns; ++h)
            for (int axis=0; axis<AXES; ++axis) {
                int off=l.factor+1024*ordinal(b,h)+axis*256;
                int j=h*K+axis*16;
                linear_back(w+off,r->k+j,a->dz+j,a->dk+j,grad+off,16,16);
            }
        for (int i=0; i<ns*K; ++i) {
            a->dq[i]*=1-r->q[i]*r->q[i];
            a->dk[i]*=1-r->k[i]*r->k[i];
        }
        linear_back(w+u.query,r->a,a->dq,da,grad+u.query,D,width);
        linear_back(w+u.key,r->a,a->dk,da,grad+u.key,D,width);
        linear_back(w+u.value,r->a,a->dv,da,grad+u.value,D,D);
        norm_back(w+u.norm1,e->boundary[t].x[b],da,a->dx,grad+u.norm1);
        Adjoint next={0};
        memcpy(next.dx,a->dx,sizeof next.dx);
        *a=next;
    }
}

double window(Engine *e, const Byte *data, int n, double *g, double scale, Reading *out)
{
    CHECK(current(e,e->model));
    CHECK(n>0 && n<=e->length);
    reset_prefix(e);
    ++e->work.windows;
    double loss=0;
    if (e->replay) {
        *out=(Reading){0};
        e->count=n;
        for (int t=0; t<n; ++t)
            embed(e,t,data[t]);
        for (int b=0; b<L; ++b)
            for (int t=0; t<n; ++t)
                layer(e,b,t,0,-1,t==n-1 ? out:NULL);
        for (int t=0; t<n; ++t)
            loss+=readout(e,t,data[t+1],t==n-1 ? out:NULL);
    } else {
        for (int t=0; t<n; ++t) {
            append_byte(e,data[t],data[t+1],-1,out);
            loss+=out->loss;
        }
    }
    if (!g)
        return loss/n;
    const Layout l=e->model.layout;
    const double *w=e->model.w;
    memset(e->back,0,n*sizeof(Adjoint));
    for (int t=0; t<n; ++t) {
        Boundary *p=e->boundary+t;
        double dy[D]={0}, bar[V];
        for (int i=0; i<V; ++i)
            bar[i]=scale*(p->p[i]-(i==data[t+1]));
        linear_back(w+l.token,p->y,bar,dy,g+l.token,D,V);
        norm_back(w+l.final,p->x[L],dy,e->back[t].dx,g+l.final);
    }
    for (int b=L-1; b>=0; --b)
        backward_layer(e,b,g);
    for (int t=0; t<n; ++t)
        for (int i=0; i<D; ++i) {
            g[l.token+data[t]*D+i]+=e->back[t].dx[i];
            g[l.position+t*D+i]+=e->back[t].dx[i];
        }
    return loss/n;
}

/* Learned absolute positions change after eviction, so every retained
 * token must pass through the network at its new index. */
void feedback(Engine *e, Prompt *q, Byte x, Reading *out)
{
    CHECK(q->count==(unsigned)e->count && q->count<=T);
    if (q->count==T) {
        memmove(q->bytes,q->bytes+1,T-1);
        --q->count;
        ++e->work.rebuilds;
        reset_prefix(e);
        for (unsigned i=0; i<q->count; ++i)
            append_byte(e,q->bytes[i],0,-1,out);
    }
    q->bytes[q->count++]=x;
    append_byte(e,x,0,-1,out);
}
