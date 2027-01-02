/* CPU NanoGPT, pre-norm, tied unembedding. The fixture owns one serial
 * tape. Replaying a prefix therefore also tests activation recomputation. */
#include "core.h"

void begin(Run *r, Model *m, Backend backend, int capacity)
{
    CHECK(m->shape.family != COMBINED);
    CHECK(capacity > 0 && capacity <= T);
    *r = (Run){.model=m, .backend=backend, .limit=capacity,
               .tokens=space(capacity, sizeof(Token))};
    head_open(r);
}

void end(Run *r)
{
    head_close(r);
    free(r->tokens);
    *r = (Run){0};
}

int trace_equal(const Trace *a, const Trace *b)
{
    return a->used==b->used && !memcmp(a->values,b->values,a->used*sizeof(double));
}

static void observe(Run *r, const double *x, size_t n)
{
    Trace *t=r->model->trace;
    if (!t)
        return;
    CHECK(t->used+n<=sizeof t->values/sizeof t->values[0]);
    for (size_t i=0; i<n; ++i) {
        CHECK(isfinite(x[i]));
        t->values[t->used++]=x[i]==0 ? 0 : x[i];
    }
}

static Layer *at_layer(Run *r, int t, int b)
{
    return r->pool ? r->pool+t : &r->tokens[t].layer[b];
}

static void one_layer(Run *r, int t, int b, const double *input, double *out)
{
    Layout layout=r->model->shape;
    const double *w=r->model->w;
    Block u = layout.block[b];
    Layer *l = at_layer(r,t,b);
    int n = layout.n, wide = b==0 && layout.family==EXPANDED;
    int width = wide ? 4*n+3*H : D;
    norm(w+u.norm1, input, l->a);
    linear(w+u.query, l->a, l->q, D, width);
    linear(w+u.key, l->a, l->k, D, width);
    linear(w+u.value, l->a, l->v, D, D);
    MeshValue *q = NULL;
    if (wide) {
        transform(r, l, t);
        if (r->backend==COMPACT)
            q = cp(l->q, 4, 1, (uint64_t[]){n,n,n,n});
    }
    for (int h = 0; h < 4; ++h) {
        int j = h*H + (wide ? 4*n-H : 0);
        double scores[T]={0};
        if (wide && !h && r->schedule)
            schedule_scores(r,l,t,scores);
        else
            for (int s = 0; s <= t; ++s) {
                Layer *k = at_layer(r,s,b);
                scores[s] = wide && !h ? score(r,l,k,s,q)
                    : dot(l->q+j,k->k+j,H)/sqrt(H);
            }
        if (wide && !h)
            observe(r,scores,t+1);
        CHECK(isfinite(softmax(scores,t+1,l->prob[h],-1)));
        for (int s = 0; s <= t; ++s)
            for (int i = h*H; i < (h+1)*H; ++i)
                l->att[i] += l->prob[h][s]*at_layer(r,s,b)->v[i];
    }
    mesh_value_release(q);
    linear(w+u.output, l->att, l->mid, D, D);
    for (int i = 0; i < D; ++i)
        l->mid[i] += input[i];
    norm(w+u.norm2, l->mid, l->b);
    Family f = b==0 ? layout.family : STANDARD;
    if (f==STRUCTURED && r->schedule)
        schedule_ff(r,t,0,l->b,l->pre);
    else
        ff(f,r->backend,layout.rank,0,w+u.up,l->b,l->pre);
    for (int i = 0; i < F; ++i)
        l->post[i] = gelu(l->pre[i]);
    if (f==STRUCTURED && r->schedule)
        schedule_ff(r,t,1,l->post,out);
    else
        ff(f,r->backend,layout.rank,1,w+u.down,l->post,out);
    if (f==STRUCTURED) {
        observe(r,l->pre,F);
        observe(r,out,D);
    }
    for (int i = 0; i < D; ++i)
        out[i] += l->mid[i];
}

double forward(Run *r, int input, int target)
{
    int t = r->count;
    CHECK(t < r->limit && input >= 0 && input < V && target >= 0 && target < V);
    Token *p = r->tokens+t;
    Layout layout = r->model->shape;
    const double *w = r->model->w;
    for (int i = 0; i < D; ++i)
        p->x[0][i] = w[layout.token+input*D+i]+w[layout.position+t*D+i];
    for (int b = 0; b < L; ++b) {
        one_layer(r,t,b,p->x[b],p->x[b+1]);
    }
    norm(w+layout.final,p->x[L],p->y);
    linear(w+layout.token,p->y,p->logits,D,V);
    ++r->count;
    double nll=softmax(p->logits,V,p->p,target);
    CHECK(isfinite(nll));
    return nll;
}

/* A base pointer to count+1 successive bytes supplies both inputs and targets. */
typedef struct { double dx[D], da[D], dq[MAXQ], dk[MAXQ], dz[64], dv[D]; } Grad;

/* Only one block of internal activations remains live. At replay the
 * saved boundaries are immutable. An updated row must reproduce exactly. */
static void replay_layer(Run *r, int b, int verify)
{
    memset(r->pool,0,r->count*sizeof(Layer));
    for (int t=0; t<r->count; ++t) {
        Boundary *p=r->saved+t;
        double y[D];
        one_layer(r,t,b,p->x[b],y);
        if (verify)
            CHECK(!memcmp(y,p->x[b+1],sizeof y));
        else
            memcpy(p->x[b+1],y,sizeof y);
    }
    for (int t=0; t<r->count; ++t) {
        mesh_value_release(r->cache[t]);
        r->cache[t]=NULL;
    }
}

double checkpointed(Model *m, Backend mode, const unsigned char *bytes,
                    int len, double *g, double scale)
{
    CHECK(m->shape.family != COMBINED);
    CHECK(len>0 && len<=T);
    Run r={.model=m,.backend=mode,.limit=len,.count=len,
           .saved=space(len,sizeof(Boundary)),.pool=space(len,sizeof(Layer))};
    head_open(&r);
    Layout l=m->shape;
    const double *w=m->w;
    for (int t=0; t<len; ++t)
        for (int j=0; j<D; ++j)
            r.saved[t].x[0][j]=w[l.token+bytes[t]*D+j]+w[l.position+t*D+j];
    Trace *tape=m->trace;
    size_t start=tape ? tape->used : 0;
    for (int b=0; b<L; ++b)
        replay_layer(&r,b,0);
    size_t stop=tape ? tape->used : 0;
    double loss=0;
    for (int t=0; t<len; ++t) {
        Boundary *p=r.saved+t;
        double scores[V];
        norm(w+l.final,p->x[L],p->y);
        linear(w+l.token,p->y,scores,D,V);
        loss+=softmax(scores,V,p->p,bytes[t+1]);
        CHECK(isfinite(loss));
    }
    reverse(&r,bytes,g,scale);
    if (tape) {
        /* The only rewritten projections are in the first block.
         * Compare every replayed store before discarding the extra log. */
        CHECK(tape->used-stop==stop-start);
        CHECK(!memcmp(tape->values+start,tape->values+stop,(stop-start)*sizeof(double)));
        tape->used=stop;
    }
    head_close(&r);
    free(r.saved);
    free(r.pool);
    return loss/len;
}

void reverse(Run *r, const unsigned char *labels, double *g, double scale)
{
    int count = r->count;
    Grad *d = space(count, sizeof *d);
    Layout layout = r->model->shape;
    const double *w = r->model->w;
    for (int t = 0; t < count; ++t) {
        const double *probs=r->saved ? r->saved[t].p : r->tokens[t].p;
        const double *y=r->saved ? r->saved[t].y : r->tokens[t].y;
        const double *last=r->saved ? r->saved[t].x[L] : r->tokens[t].x[L];
        double dy[D] = {0}, bar[V];
        for (int j = 0; j < V; ++j)
            bar[j] = scale*(probs[j]-(j==labels[t+1]));
        linear_back(w+layout.token,y,bar,dy,g+layout.token,D,V);
        norm_back(w+layout.final,last,dy,d[t].dx,g+layout.final);
    }
    for (int b = L-1; b >= 0; --b) {
        if (r->saved)
            replay_layer(r,b,1);
        Block u = layout.block[b];
        Family f = b==0 ? layout.family : STANDARD;
        int wide = f==EXPANDED, n = layout.n, width = wide ? 4*n+3*H : D;
        for (int t = 0; t < count; ++t) {
            Layer *l = at_layer(r,t,b);
            Grad *a = d+t;
            double post[F] = {0}, db[D] = {0};
            ff_back(f,layout.rank,1,w+u.down,l->post,a->dx,post,g+u.down,
                    f==STRUCTURED && r->schedule ? saved_row(r,t,1) : NULL);
            for (int i = 0; i < F; ++i)
                post[i] *= dgelu(l->pre[i]);
            ff_back(f,layout.rank,0,w+u.up,l->b,post,db,g+u.up,
                    f==STRUCTURED && r->schedule ? saved_row(r,t,0) : NULL);
            norm_back(w+u.norm2,l->mid,db,a->dx,g+u.norm2);
            linear_back(w+u.output,l->att,a->dx,a->da,g+u.output,D,D);
        }
        /* First visit every causal edge. The V and K pullbacks collect
         * contributions from all later queries before a projection is reversed. */
        for (int t = 0; t < count; ++t) {
            Layer *l = at_layer(r,t,b);
            for (int h = 0; h < 4; ++h) {
                int j = h*H+(wide ? 4*n-H : 0);
                double dp[T];
                for (int s = 0; s <= t; ++s)
                    dp[s] = dot(d[t].da+h*H,at_layer(r,s,b)->v+h*H,H);
                double mean = dot(l->prob[h],dp,t+1);
                for (int s = 0; s <= t; ++s) {
                    Layer *k = at_layer(r,s,b);
                    double p = l->prob[h][s], bar = p*(dp[s]-mean);
                    for (int i = h*H; i < (h+1)*H; ++i)
                        d[s].dv[i] += p*d[t].da[i];
                    if (wide && !h)
                        pull_scores(r->model,l,k,bar,d[t].dq,d[s].dz,
                                    r->schedule ? saved_row(r,t,s) : NULL);
                    else
                        for (int i = j; i < j+H; ++i) {
                            d[t].dq[i] += bar*k->k[i]/sqrt(H);
                            d[s].dk[i] += bar*l->q[i]/sqrt(H);
                        }
                }
            }
        }
        for (int t = 0; t < count; ++t) {
            Layer *l = at_layer(r,t,b);
            Grad *a = d+t;
            double da[D] = {0};
            if (wide) {
                pull_key(r->model,l,a->dz,a->dk,g);
                for (int i = 0; i < 4*n; ++i) {
                    a->dq[i] *= 1-l->q[i]*l->q[i];
                    a->dk[i] *= 1-l->k[i]*l->k[i];
                }
            }
            linear_back(w+u.query,l->a,a->dq,da,g+u.query,D,width);
            linear_back(w+u.key,l->a,a->dk,da,g+u.key,D,width);
            linear_back(w+u.value,l->a,a->dv,da,g+u.value,D,D);
            const double *x=r->saved ? r->saved[t].x[b] : r->tokens[t].x[b];
            norm_back(w+u.norm1,x,da,a->dx,g+u.norm1);
            /* Only the residual adjoint passes this block boundary. */
            Grad next = {0};
            memcpy(next.dx,a->dx,sizeof a->dx);
            *a = next;
        }
    }
    for (int t = 0; t < count; ++t)
        for (int i = 0; i < D; ++i) {
            g[layout.token+labels[t]*D+i] += d[t].dx[i];
            g[layout.position+t*D+i] += d[t].dx[i];
        }
    free(d);
}
