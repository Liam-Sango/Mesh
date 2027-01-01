/* Three independent forward schedules share only the ordinary transformer
 * and the M13 store policy. A fourth pass reconstructs the optimized tape. */
#include "tiles.h"

static void sparse(void)
{
    double weights[1024]={0}, x[F]={0};
    for (int i=0; i<K; ++i)
        weights[16*i+i%16]=1;
    Cell data[3*K];
    MeshValue *identity=tile_weights(CAUSAL_ROW,1,weights);
    for (int zeros=0; zeros<=2; ++zeros) {
        /* Two old/new basis products. Only the sign of the first
         * old-key coordinate differs from the current key. */
        memset(x,0,sizeof x);
        for (int j=0; j<AXES; ++j) {
            x[16*j]=j<zeros ? 0 : 1;
            x[K+16*j]=1;
            x[2*K+16*j]=j==0 ? -1:1;
        }
        tile_points(data,x,3*K);
        MeshBlob b=tile_execute(CAUSAL_ROW,2,identity,data);
        const Cell *v=b.data;
        for (int j=0; j<2; ++j) {
            Cell y=v[K+2*AXES+j];
            CHECK(certified((MeshInterval){y.lo,y.hi})==(zeros ? 0 : 2*j-1));
        }
        Model *m=space(1,sizeof *m);
        m->shape.n=16;
        Layer l={0};
        double dq[K]={0}, dz[K]={0}, dots[AXES];
        for (int i=0; i<K; ++i) {
            l.q[i]=x[i];
            l.z[i]=v[i].x;
        }
        for (int j=0; j<AXES; ++j)
            dots[j]=v[K+AXES+j].x;
        pull_scores(m,&l,&l,256,dq,dz,dots);
        CHECK(dq[0]==(zeros<2 ? 1:0));
        CHECK(dq[16]==(zeros ? 0:1));
        free(m);
        mesh_blob_release(meter.ctx,&b);
    }
    mesh_value_release(identity);
    /* Basis X[2,3] = 5. Only Y[1,4] = 2*3*5 is nonzero. */
    memset(weights,0,sizeof weights);
    memset(x,0,sizeof x);
    weights[8+2]=2;
    weights[128+4*12+3]=3;
    x[2*12+3]=5;
    MeshValue *w=tile_weights(UP_MAP,1,weights);
    tile_points(data,x,D);
    CHECK(!tile_compatible(UP_MAP,2,w,data));
    MeshBlob b=tile_execute(UP_MAP,1,w,data);
    const Cell *v=b.data;
    CHECK(v[2*24+4].x==15);
    for (int i=0; i<F; ++i) {
        Cell y=v[MID+i];
        CHECK(certified((MeshInterval){y.lo,y.hi})==(i==28 ? 30:0));
    }
    mesh_blob_release(meter.ctx,&b);
    mesh_value_release(w);
    /* Exact cancellation can still produce an ambiguous enclosure.
     * A zero centre never licenses the output on its own. */
    memcpy(weights+416,weights,416*sizeof(double));
    weights[416+8+2]=-2;
    w=tile_weights(UP_MAP,2,weights);
    b=tile_execute(UP_MAP,2,w,data);
    Cell zero=((const Cell *)b.data)[2*MID+28];
    CHECK(zero.x==0 && zero.lo<0 && zero.hi>0);
    CHECK(!fits_cell((MeshInterval){zero.lo,zero.hi}));
    mesh_blob_release(meter.ctx,&b);
    mesh_value_release(w);
    puts("row=-1,+1 zero_axes=0,1,2 cached_zero_pull=pass up[1,4]=30 "
         "incompatible_rank=refused ambiguous_zero=refused");
}

static void equal_model(const Model *a, const Model *b)
{
    size_t bytes=a->shape.count*sizeof(double);
    CHECK(a->step==b->step && a->cursor==b->cursor && a->stream==b->stream);
    CHECK(!memcmp(a->w,b->w,bytes) && !memcmp(a->m,b->m,bytes) && !memcmp(a->v,b->v,bytes));
}

/* Verify the one-ulp regression independently of both Mesh routes
 * and of the full feature summation. Enclose each q_i A_ij k_j
 * directly, then multiply four signed intervals. */
static void edge_check(const Run *r, const Trace *log)
{
    const Layer *q=r->tokens[98].layer, *k=r->tokens[36].layer;
    const Model *m=r->model;
    double old=feature_probe(q,k);
    long double lo=1.0L/256, hi=lo;
    for (int h=0; h<4; ++h) {
        long double left=0, right=0;
        for (int i=0; i<16; ++i)
            for (int j=0; j<16; ++j) {
                long double a=(long double)q->q[16*h+i]*m->w[m->shape.factor+256*h+16*i+j];
                long double b=k->k[16*h+j];
                long double x=nextafterl(a,-INFINITY)*b, y=nextafterl(a,INFINITY)*b;
                left=nextafterl(left+nextafterl(fminl(x,y),-INFINITY),-INFINITY);
                right=nextafterl(right+nextafterl(fmaxl(x,y),INFINITY),INFINITY);
            }
        long double a=lo*left, b=lo*right, c=hi*left, d=hi*right;
        lo=nextafterl(fminl(fminl(a,b),fminl(c,d)),-INFINITY);
        hi=nextafterl(fmaxl(fmaxl(a,b),fmaxl(c,d)),INFINITY);
    }
    /* Adjacent midpoints, both excluded for this odd significand. */
    CHECK(lo>ldexpl(28078629.L,-51) && hi<ldexpl(28078631.L,-51) && lo<=hi);
    double stored=log->values[98*99/2+36];
    CHECK(old==0x1.ac7224p-27 && stored==0x1.ac7226p-27);
    CHECK((float)lo==stored && (float)hi==stored);
    printf("edge[98,36] binary64=%a enclosed=[%La,%La] stored=%a\n",old,lo,hi,stored);
}

static void session(const unsigned char *data, Family family, int rank, int len)
{
    const Backend lanes[]={family==EXPANDED ? (len==T ? WIDE:FEATURES):DENSE,COMPACT,SCHEDULED};
    Model *m=space(3,sizeof *m);
    Trace *log=space(3,sizeof *log);
    initialize(m,family,16,rank,17);
    m[1]=m[2]=m[0];
    int p=m->shape.count;
    double *g=space(4*p,sizeof *g);
    for (int k=0; k<3; ++k)
        m[k].trace=log+k;
    int stores=family==EXPANDED ? len*(len+1)/2 : len*(D+F);
    int steps=rank==2 && len<T ? 2 : 1;
    for (int j=0; j<steps; ++j) {
        Run r[3];
        const unsigned char *text=data+m->cursor;
        memset(g,0,4*p*sizeof *g);
        for (int k=0; k<3; ++k) {
            log[k].used=0;
            begin(r+k,m+k,lanes[k],len);
        }
        size_t tiles=meter.tiles;
        size_t calls=meter.applied+meter.contracted+meter.evaluated;
        double total=0;
        for (int t=0; t<len; ++t) {
            double loss=forward(r,text[t],text[t+1]);
            total+=loss;
            for (int k=1; k<3; ++k) {
                CHECK(forward(r+k,text[t],text[t+1])==loss);
                CHECK(!memcmp(r->tokens+t,r[k].tokens+t,sizeof(Token)));
            }
        }
        CHECK(trace_equal(log,log+1) && trace_equal(log,log+2));
        if (len==T && family==EXPANDED)
            edge_check(r,log);
        calls=meter.applied+meter.contracted+meter.evaluated-calls;
        CHECK(calls==(size_t)(stores+(family==EXPANDED ? len:2*len)));
        tiles=meter.tiles-tiles;
        CHECK(tiles==(size_t)(family==EXPANDED ? len:2*len));
        CHECK(log->used==(size_t)stores);
        for (int k=0; k<3; ++k) {
            reverse(r+k,text,g+k*p,1.0/len);
            CHECK(!memcmp(g,g+k*p,p*sizeof(double)));
        }
        /* Reject a stale age before dispatch, then restore for release. */
        ++m[2].step;
        CHECK(!schedule_current(r+2));
        --m[2].step;
        CHECK(schedule_current(r+2));
        for (int k=0; k<3; ++k)
            end(r+k);
        log[2].used=0;
        CHECK(checkpointed(m+2,SCHEDULED,text,len,g+3*p,1.0/len)==total/len);
        CHECK(!memcmp(g,g+3*p,p*sizeof(double)));
        CHECK(trace_equal(log,log+2));
        CHECK(mesh_context_usage(meter.ctx).live_bytes==meter.baseline+meter.registration);
        for (int k=0; k<3; ++k) {
            step(m+k,g+k*p);
            m[k].cursor+=len;
            equal_model(m,m+k);
        }
        /* Reload the committed dense state without a tile or tape.
         * Continue with a rebuilt compact schedule on the restored model. */
        snapshot(m+2,m,NULL,0,NULL);
        m[2].trace=log+2;
        printf("family=%d R=%d step=%d tokens=%d stores=%d builtin_calls=%zu "
               "tile_calls=%zu gradient_slots=%d replay=equal state=equal\n",
               family,family==EXPANDED ? 0:rank,j+1,len,stores,calls,
               tiles,p);
    }
    /* The new model revision must build a fresh cache, including feedback. */
    Run r[3];
    for (int k=0; k<3; ++k) {
        log[k].used=0;
        begin(r+k,m+k,lanes[k],9);
    }
    int next=0;
    for (int t=0; t<9; ++t) {
        int input=t<5 ? data[4900+t]:next;
        for (int k=0; k<3; ++k) {
            forward(r+k,input,0);
            CHECK(trace_equal(log,log+k));
            CHECK(!memcmp(r->tokens+t,r[k].tokens+t,sizeof(Token)));
            if (t>=4 && t<8) {
                int b=choose(r[k].tokens[t].logits,V,8,t%2 ? .8:0,&m[k].stream);
                CHECK(b>=0 && (!k || b==next));
                next=b;
            }
        }
    }
    for (int k=0; k<3; ++k) {
        equal_model(m,m+k);
        end(r+k);
    }
    free(g);
    free(log);
    free(m);
}

void check_schedules(const unsigned char *data)
{
    CHECK(mesh_context_usage(meter.ctx).live_bytes==meter.baseline);
    tiles_register();
    /* Context registration owns descriptors through context destruction.
     * Measure them before creating any value and check each release. */
    meter.registration=mesh_context_usage(meter.ctx).live_bytes-meter.baseline;
    printf("context_registry_bytes=%zu cell_bytes=%zu\n",meter.registration,sizeof(Cell));
    sparse();
    CHECK(mesh_context_usage(meter.ctx).live_bytes==meter.baseline+meter.registration);
    session(data,EXPANDED,2,16);
    const int ranks[]={1,2,4,6,8};
    for (int i=0; i<5; ++i)
        session(data,STRUCTURED,ranks[i],ranks[i]==2 ? 8:3);
    session(data,EXPANDED,2,T);
    session(data,STRUCTURED,2,T);
    printf("tile_calls=%zu resolved_stores=%zu max_width=%.17g max_rounding_bound=%.17g\n",
           meter.tiles,meter.tile_stores,meter.tile_width,meter.tile_error);
    printf("extended_replays=%zu,%zu terms=%zu,%zu (builtin,tile)\n",
           meter.wider[0],meter.wider[1],meter.terms[0],meter.terms[1]);
    CHECK(meter.wider[0]>0 && meter.wider[1]>0);
    puts("all_tapes=equal greedy_and_sampled=equal reload=equal stale=detected");
}
