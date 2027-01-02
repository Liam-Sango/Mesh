#define _POSIX_C_SOURCE 200809L
#include "core.h"
#include <limits.h>
#include <stdbool.h>
#include <time.h>

static unsigned char corpus[6134];

static double now(void)
{
    struct timespec t;
    CHECK(!clock_gettime(CLOCK_MONOTONIC,&t));
    return t.tv_sec + t.tv_nsec*1e-9;
}

/* Descending logit, lower byte first. Negative result means invalid.
 * ticket/2^32 is in [0,1). Intervals are half-open even at a CDF seam. */
int sample(const double *x, int size, int k, double temp, uint32_t ticket)
{
    int order[V];
    if (k < 1 || k > size || size > V || temp < 0 || !isfinite(temp))
        return -1;
    for (int j = 0; j < size; ++j) {
        if (!isfinite(x[j]))
            return -1;
        int i = j;
        while (i && x[order[i-1]] < x[j]) {
            order[i] = order[i-1];
            --i;
        }
        order[i] = j;
    }
    if (temp == 0)
        return order[0];
    double weight[V], total = 0, seen = 0;
    for (int j = 0; j < k; ++j) {
        double shifted=(x[order[j]]-x[order[0]])/temp;
        if (!isfinite(shifted) || !((weight[j]=exp(shifted))>0))
            return -1;
        total += weight[j];
    }
    for (int j = 0; j < k; ++j) {
        seen += weight[j];
        if (ticket*0x1p-32*total < seen)
            return order[j];
    }
    return -1;
}

int choose(const double *x, int size, int k, double temp, uint32_t *stream)
{
    uint32_t next=*stream;
    int result=sample(x,size,k,temp,temp ? draw(&next) : 0);
    if (result>=0)
        *stream=next;
    return result;
}

static double sequence(Run *r, const unsigned char *bytes, int len)
{
    double loss = 0;
    for (int t = 0; t < len; ++t)
        loss += forward(r,bytes[t],bytes[t+1]);
    return loss/len;
}

/* The first 4,900 bytes are the training split. Test the entire
 * target range by division before multiplying or opening a tape. */
static bool try_train(Model *m, Backend mode, int len, int batch, int replay,
                      double *norm, double *loss)
{
    if (len <= 0 || len > T || batch <= 0 || m->cursor >= 4900 ||
        (unsigned)batch > (4899u - m->cursor) / (unsigned)len)
        return false;
    unsigned pos=m->cursor, age=m->step;
    uint32_t rng=m->stream;
    double *g = space(m->shape.count,sizeof *g), total = 0;
    for (int i = 0; i < batch; ++i) {
        const unsigned char *data = corpus+pos+i*len;
        if (replay) {
            total+=checkpointed(m,mode,data,len,g,1.0/(len*batch));
        } else {
            Run r;
            begin(&r,m,mode,len);
            total+=sequence(&r,data,len);
            reverse(&r,data,g,1.0/(len*batch));
            end(&r);
        }
    }
    *norm = step(m,g);
    m->cursor = pos + len*batch;
    CHECK(m->step==age+1 && m->cursor==pos+len*batch && m->stream==rng);
    free(g);
    *loss = total/batch;
    return true;
}

static double train(Model *m, Backend mode, int len, int batch, int replay, double *norm)
{
    double loss;
    CHECK(try_train(m,mode,len,batch,replay,norm,&loss));
    return loss;
}

static double validate(Model *m, Backend mode)
{
    Run r;
    begin(&r,m,mode,8);
    double x = sequence(&r,corpus+4900,8);
    end(&r);
    return x;
}

static unsigned decode(Model *m, Backend mode, double temp)
{
    Run r;
    begin(&r,m,mode,9);
    sequence(&r,corpus+4900,8);
    unsigned result = 0;
    for (int i = 0; i < 2; ++i) {
        int b = choose(r.tokens[r.count-1].logits,V,8,temp,&m->stream);
        CHECK(b >= 0);
        result = result*256+b;
        if (i==0)
            forward(&r,b,0);
    }
    end(&r);
    return result;
}

static void equal_state(const Model *a, const Model *b)
{
    CHECK(a->shape.family == b->shape.family && a->shape.n == b->shape.n);
    CHECK(a->shape.count == b->shape.count && a->shape.rank == b->shape.rank);
    CHECK(a->stream == b->stream && a->cursor == b->cursor && a->step == b->step);
    for (int i = 0; i < a->shape.count; ++i) {
        CHECK(a->w[i] == b->w[i] && a->m[i] == b->m[i] && a->v[i] == b->v[i]);
        CHECK(isfinite(a->w[i]) && isfinite(a->m[i]) && isfinite(a->v[i]));
    }
}

/* A bounded same-machine snapshot. Neither pointers nor Mesh cache
 * objects are serializable. Recreate offsets, then load active rows. */
static int compatible(const uint32_t *h, Layout d)
{
    return h[0]==5 && h[1]==(unsigned)d.family && h[2]==(unsigned)d.n &&
           h[3]==(unsigned)d.rank && h[4]==(unsigned)d.count && h[6]<4900 && h[8]<=T;
}

void snapshot(Model *out, const Model *m, const unsigned char *prompt,
                     unsigned count, unsigned char *result)
{
    FILE *file = tmpfile();
    CHECK(file);
    uint32_t fields[] = {5,m->shape.family,m->shape.n,m->shape.rank,m->shape.count,
                         m->step,m->cursor,m->stream,count};
    size_t n = m->shape.count;
    CHECK(fwrite(fields,sizeof fields,1,file)==1);
    CHECK(fwrite(m->w,sizeof(double),n,file)==n);
    CHECK(fwrite(m->m,sizeof(double),n,file)==n);
    CHECK(fwrite(m->v,sizeof(double),n,file)==n);
    if (count)
        CHECK(fwrite(prompt,1,count,file)==count);
    CHECK(!fseek(file,0,SEEK_SET));
    uint32_t h[9];
    CHECK(fread(h,sizeof h,1,file)==1 && h[0]==5 && h[1]<=STRUCTURED);
    initialize(out,(Family)h[1],h[2],h[3],0);
    CHECK(compatible(h,out->shape));
    uint32_t other[9];
    memcpy(other,h,sizeof other);
    ++other[4];
    CHECK(!compatible(other,out->shape));
    other[4]=h[4];
    other[8]=T+1;
    CHECK(!compatible(other,out->shape));
    out->step=h[5];
    out->cursor=h[6];
    out->stream=h[7];
    CHECK(fread(out->w,sizeof(double),n,file)==n);
    CHECK(fread(out->m,sizeof(double),n,file)==n);
    CHECK(fread(out->v,sizeof(double),n,file)==n);
    if (count)
        CHECK(count==h[8] && fread(result,1,h[8],file)==count && !memcmp(result,prompt,count));
    CHECK(fgetc(file)==EOF && !ferror(file) && !fclose(file));
    equal_state(m,out);
}

static void compare(Family f, int n)
{
    Model *a = space(1,sizeof *a), *b = space(1,sizeof *b), *c = space(1,sizeof *c);
    initialize(a,f,n,2,17);
    *b = *a;
    Trace *trace=space(3,sizeof *trace);
    a->trace=trace;
    b->trace=trace+1;
    Run u,v;
    int length = 4;
    begin(&u,a,DENSE,length);
    begin(&v,b,COMPACT,length);
    double loss = sequence(&u,corpus,length);
    CHECK(loss==sequence(&v,corpus,length));
    /* Every pre/post activation, causal weight and logit is observable. */
    CHECK(!memcmp(u.tokens,v.tokens,length*sizeof(Token)));
    CHECK(trace_equal(trace,trace+1));
    if (f==EXPANDED) {
        CHECK(trace->used==10 && u.tokens[0].layer[0].prob[0][0]==1);
        /* Softmax cannot expose this mismatch in a single-key head. */
        double first=trace->values[0];
        trace->values[0]=nextafter(first,INFINITY);
        CHECK(!trace_equal(trace,trace+1));
        trace->values[0]=first;
    }
    if (f==STRUCTURED)
        CHECK(trace->used==4*(D+F));
    double *x = space(a->shape.count,sizeof *x), *y = space(a->shape.count,sizeof *y);
    reverse(&u,corpus,x,.25);
    reverse(&v,corpus,y,.25);
    CHECK(!memcmp(x,y,a->shape.count*sizeof *x));
    end(&u);
    end(&v);
    if (f==EXPANDED) {
        for (int j=0; j<4; ++j) {
            int off=a->shape.factor+j*n*n;
            CHECK(dot(x+off,x+off,n*n)>0);
        }
        CHECK(a->w[a->shape.factor]!=0);
    }
    if (f==STRUCTURED) {
        *c=*a;
        c->trace=NULL;
    }
    double initial[1024];
    if (f==EXPANDED && n==16) {
        memcpy(initial,a->w+a->shape.factor,sizeof initial);
        for (int j=0; j<4; ++j) {
            *c=*a;
            c->trace=NULL;
            memset(c->w+c->shape.factor+256*j,0,256*sizeof(double));
            begin(&u,c,HOST,length);
            CHECK(sequence(&u,corpus,length)!=loss);
            end(&u);
        }
        puts("expanded nonzero_gradient_blocks=4 loss_changing_ablations=4");
    }
    CHECK(step(a,x)==step(b,y));
    a->cursor=b->cursor=length;
    equal_state(a,b);
    free(x);
    free(y);
    if (f==EXPANDED) {
        CHECK(a->shape.count==493248+2*D*(4*n-H)+4*n*n);
        if (n==16) {
            inspect_trained(a,initial);
            uint64_t full=UINT64_C(65536)*65536;
            printf("operator equal_width_FP32=%llu/%u model evaluation=%llu/%d key_cache=%u/%u "
                   "host_token=%zu active_snapshot_bytes=%zu\n",
                   (unsigned long long)(4*full),4096u,
                   (unsigned long long)(full+a->shape.count-1024),a->shape.count,
                   256u*65536u,256u*64u,sizeof(Token),9*sizeof(uint32_t)+24*(size_t)a->shape.count);
        }
    }
    if (f==STRUCTURED)
        inspect_ffn(b,c);
    unsigned bits = decode(a,DENSE,.8);
    CHECK(bits==decode(b,COMPACT,.8));
    CHECK(trace_equal(trace,trace+1));
    snapshot(c,b,NULL,0,NULL);
    c->trace=trace+2;
    trace[0].used=trace[1].used=0;
    for (int i = 0; i < 2; ++i) {
        double na, nb, nc;
        double l = train(a,DENSE,3,2,0,&na);
        CHECK(l==train(b,COMPACT,3,2,0,&nb));
        CHECK(l==train(c,COMPACT,3,2,1,&nc));
        CHECK(na==nb && na==nc);
        equal_state(a,b);
        equal_state(b,c);
    }
    unsigned z = decode(a,DENSE,.8);
    CHECK(z==decode(b,COMPACT,.8) && z==decode(c,COMPACT,.8));
    equal_state(a,c);
    CHECK(trace_equal(trace,trace+1) && trace_equal(trace,trace+2));
    trace[0].used=trace[1].used=trace[2].used=0;
    /* Save after a sampled token, reconstruct the cache independently,
     * then cross the next CDF boundary from the restored stream. */
    unsigned char prompt[6]={0,255,0,42,0,0}, loaded[6];
    begin(&u,b,COMPACT,5);
    sequence(&u,prompt,4);
    int code=choose(u.tokens[3].logits,V,8,.8,&b->stream);
    CHECK(code>=0);
    prompt[4]=(unsigned char)code;
    snapshot(c,b,prompt,5,loaded);
    c->trace=trace+2;
    begin(&v,c,DENSE,5);
    for (int j=0; j<5; ++j)
        forward(&v,loaded[j],0);
    forward(&u,prompt[4],0);
    CHECK(!memcmp(u.tokens,v.tokens,5*sizeof(Token)));
    CHECK(choose(u.tokens[4].logits,V,8,.8,&b->stream)==
          choose(v.tokens[4].logits,V,8,.8,&c->stream));
    end(&v);
    end(&u);
    equal_state(b,c);
    CHECK(trace_equal(trace+1,trace+2));
    trace[1].used=0;
    CHECK(validate(a,DENSE)==validate(b,COMPACT));
    CHECK(trace_equal(trace,trace+1));
    free(trace);
    printf("family=%d n=%d params=%d first=%.12f steps=%u samples=%04x,%04x "
           "tape=equal gradients=equal moments=equal resume=equal stores=equal\n",
           f,n,a->shape.count,loss,b->step,bits,z);
    free(c);
    free(b);
    free(a);
}

static void quality(void)
{
    const unsigned seeds[] = {17,29,43};
    double gap[3] = {0};
    Model *m = space(1,sizeof *m);
    for (int i=0; i<3; ++i) {
        double base = 0;
        for (int f=0; f<=STRUCTURED; ++f) {
            initialize(m,(Family)f,16,2,seeds[i]);
            Backend route = f==STANDARD ? DENSE : COMPACT;
            double before = validate(m,route), last = 0, norm = 0;
            double start = now();
            for (int j = 0; j < 8; ++j)
                last = train(m,route,8,1,0,&norm);
            double train_s = now()-start;
            double after = validate(m,route);
            if (f==STANDARD)
                base = after;
            gap[f] += (after-base)/3;
            double start_decode = now();
            unsigned pair = decode(m,route,.8);
            double decode_s = now()-start_decode;
            printf("seed=%u family=%d params=%d train_nats=%.9f norm=%.8g "
                   "before=%.9f after=%.9f bpb=%.9f ppl=%.8f sample=%04x "
                   "train_s=%.9f decode_s=%.9f\n",seeds[i],f,m->shape.count,
                   last,norm,before,after,after/log(2),exp(after),pair,train_s,decode_s);
            fflush(stdout);
        }
    }
    for (int i=1; i<=STRUCTURED; ++i)
        printf("pilot excess_nats[%d]=%.9f screen=%s\n",i,gap[i],gap[i]<=.02?"pass":"fail");
    free(m);
}

static void pairs(void)
{
    Model *m[2] = {space(1,sizeof(Model)),space(1,sizeof(Model))};
    Trace *trace=space(2,sizeof *trace);
    for (int trial = 0; trial <= 6; ++trial) {
        double train_s[2], decode_s[2], loss[2], norm[2];
        unsigned out[2];
        for (int i=0; i<2; ++i) {
            int j = (trial+1+i)%2;
            initialize(m[j],EXPANDED,8,2,17);
            trace[j].used=0;
            m[j]->trace=trace+j;
            double start = now();
            loss[j] = train(m[j],(Backend)j,8,1,0,&norm[j]);
            double split = now();
            out[j] = decode(m[j],(Backend)j,0);
            double finish = now();
            train_s[j] = split-start;
            decode_s[j] = finish-split;
            CHECK(finish-start < 180);
        }
        CHECK(loss[0]==loss[1] && norm[0]==norm[1] && out[0]==out[1]);
        equal_state(m[0],m[1]);
        CHECK(trace[0].used==36+45 && trace_equal(trace,trace+1));
        printf("pair=%d first=%d train_s=%.9f,%.9f decode_s=%.9f,%.9f "
               "sum_s=%.9f,%.9f loss=%.9f greedy=%04x state=equal stores=81\n",
               trial,(trial+1)%2,train_s[0],train_s[1],decode_s[0],decode_s[1],
               train_s[0]+decode_s[0],train_s[1]+decode_s[1],loss[0],out[0]);
    }
    free(trace);
    free(m[0]);
    free(m[1]);
}

/* Counterfactual control. Match initial values by logical name rather
 * than by their offset in differently sized flat checkpoints. */
static void align_rows(Model *m, const Model *standard)
{
    Block x=m->shape.block[0], y=standard->shape.block[0];
    if (m->shape.family==EXPANDED) {
        memcpy(m->w+x.query+64*D,standard->w+y.query+H*D,3*H*D*sizeof(double));
        memcpy(m->w+x.key+64*D,standard->w+y.key+H*D,3*H*D*sizeof(double));
        memcpy(m->w+x.value,standard->w+y.value,
               (standard->shape.count-y.value)*sizeof(double));
    } else if (m->shape.family==STRUCTURED) {
        int i=standard->shape.block[1].norm1;
        memcpy(m->w+m->shape.block[1].norm1,standard->w+i,
               (standard->shape.count-i)*sizeof(double));
    }
}

static void continuations(void)
{
    Model *base=space(1,sizeof *base), *a=space(1,sizeof *a), *b=space(1,sizeof *b);
    Trace *log=space(2,sizeof *log);
    initialize(base,STANDARD,16,2,17);
    for (int f=0; f<=STRUCTURED; ++f) {
        initialize(a,(Family)f,16,2,17);
        align_rows(a,base);
        *b=*a;
        a->trace=log;
        b->trace=log+1;
        Backend mode=f==EXPANDED ? FEATURES : DENSE;
        for (int i=0; i<8; ++i) {
            log[0].used=log[1].used=0;
            double x,y;
            double loss=train(a,mode,8,1,0,&x);
            CHECK(loss==train(b,COMPACT,8,1,0,&y) && x==y);
            CHECK(trace_equal(log,log+1));
            equal_state(a,b);
        }
        continuation(a,b,mode,0);
        continuation(a,b,mode,.8);
        equal_state(a,b);
    }
    free(log);
    free(b);
    free(a);
    free(base);
}

static void control(void)
{
    Model *m=space(1,sizeof *m), *standard=space(1,sizeof *standard);
    const unsigned seeds[]={17,29,43};
    double gap[3]={0};
    for (int i=0; i<3; ++i) {
        initialize(standard,STANDARD,16,2,seeds[i]);
        double base=0;
        for (int f=0; f<=STRUCTURED; ++f) {
            initialize(m,(Family)f,16,2,seeds[i]);
            align_rows(m,standard);
            Backend mode=f==STANDARD ? DENSE : COMPACT;
            double norm, avg=0, first=0;
            for (int j=0; j<8; ++j)
                train(m,mode,8,1,0,&norm);
            for (int j=0; j<16; ++j) {
                Run r;
                begin(&r,m,mode,8);
                double nll=sequence(&r,corpus+4900+8*j,8);
                if (!j)
                    first=nll;
                avg+=nll/16;
                end(&r);
            }
            if (!f)
                base=avg;
            gap[f]+=(avg-base)/3;
            printf("aligned seed=%u family=%d nll8=%.9f nll128=%.9f\n",seeds[i],f,first,avg);
            fflush(stdout);
        }
    }
    printf("aligned excess128=%.9f,%.9f\n",gap[1],gap[2]);
    initialize(m,EXPANDED,16,2,17);
    Run r;
    begin(&r,m,COMPACT,T);
    double loss=sequence(&r,corpus+4900,T);
    CHECK(r.count==T);
    /* The smooth oracle here deliberately omits binary32 score rounding.
     * It independently recomputes each prefix using scalar products. */
    const int lengths[]={1,64,128,256};
    double err=0;
    for (int j=0; j<4; ++j) {
        int n=lengths[j];
        Run v;
        begin(&v,m,SMOOTH,n);
        sequence(&v,corpus+4900,n);
        for (int k=0; k<V; ++k)
            err=fmax(err,fabs(v.tokens[n-1].logits[k]-r.tokens[n-1].logits[k]));
        end(&v);
    }
    CHECK(err<1e-6);
    printf("context=%d pairs=%d nll=%.9f replay_abs_max=%.9g\n",T,T*(T+1)/2,loss,err);
    end(&r);
    free(standard);
    free(m);
}

typedef struct {
    double train, decode, loss, norm;
    double logits[33][V];
    int bytes[2];
    double grad[MAXP];
    Trace trace;
} Trial;

static void execute(Model *m, Backend mode, Trial *t)
{
    initialize(m,EXPANDED,16,2,17);
    m->trace=&t->trace;
    Run r;
    double start=now();
    begin(&r,m,mode,32);
    t->loss=sequence(&r,corpus,32);
    reverse(&r,corpus,t->grad,1.0/32);
    end(&r);
    t->norm=step(m,t->grad);
    m->cursor=32;
    double split=now();
    begin(&r,m,mode,33);
    sequence(&r,corpus+4900,32);
    for (int i=0; i<2; ++i) {
        t->bytes[i]=sample(r.tokens[31+i].logits,V,8,0,0);
        CHECK(t->bytes[i]>=0);
        if (!i)
            forward(&r,t->bytes[i],0);
    }
    for (int j=0; j<33; ++j)
        memcpy(t->logits[j],r.tokens[j].logits,V*sizeof(double));
    end(&r);
    t->train=split-start;
    t->decode=now()-split;
    CHECK(t->train+t->decode<180);
}

static void practical(void)
{
    const Backend routes[]={FEATURES,COMPACT,HOST};
    for (int pair=0; pair<=6; ++pair) {
        Model *m[3];
        Trial *t[3];
        for (int i=0; i<3; ++i) {
            int j=i==2 ? 2 : (i+pair+1)%2;
            m[j]=space(1,sizeof(Model));
            t[j]=space(1,sizeof(Trial));
            execute(m[j],routes[j],t[j]);
        }
        for (int i=1; i<3; ++i) {
            equal_state(m[0],m[i]);
            CHECK(t[0]->trace.used==528+561 && trace_equal(&t[0]->trace,&t[i]->trace));
            CHECK(t[0]->loss==t[i]->loss && t[0]->norm==t[i]->norm);
            CHECK(!memcmp(t[0]->grad,t[i]->grad,sizeof t[i]->grad));
            CHECK(!memcmp(t[0]->logits,t[i]->logits,sizeof t[i]->logits));
            CHECK(!memcmp(t[0]->bytes,t[i]->bytes,sizeof t[i]->bytes));
        }
        printf("pair=%d first=%d loss=%.9f greedy=%02x%02x "
               "train_s=%.9f,%.9f decode_s=%.9f,%.9f sum_s=%.9f,%.9f "
               "diagnostic_s=%.9f,%.9f full_equal=yes stores=1089\n",
               pair,(pair+1)%2,t[0]->loss,t[0]->bytes[0],t[0]->bytes[1],
               t[0]->train,t[1]->train,t[0]->decode,t[1]->decode,
               t[0]->train+t[0]->decode,t[1]->train+t[1]->decode,t[2]->train,t[2]->decode);
        for (int j=0; j<3; ++j) {
            free(t[j]);
            free(m[j]);
        }
    }
}

/* A common translation can dwarf log(V) while all probabilities
 * remain well inside the representable range. Exercise both paths
 * from a valid tied, binary32-valued Expanded checkpoint. */
static void offset_check(void)
{
    Model *m = space(1,sizeof *m);
    initialize(m,EXPANDED,4,2,17);
    memset(m->w,0,sizeof m->w);
    for (int j = 0; j < V; ++j)
        m->w[m->shape.token+j*D] = 1;
    for (int i = 0; i < 16; ++i)
        m->w[m->shape.factor+4*i+i%4] = 1;
    const unsigned char data[] = {0,255};
    double *g = space(m->shape.count,sizeof *g);
    for (int sign = -1; sign <= 1; ++sign) {
        const double bias = sign*0x1p60;
        m->w[m->shape.final+D] = bias;
        for (int k = 0; k < 2; ++k) {
            Backend mode = k ? COMPACT : DENSE;
            Run r;
            begin(&r,m,mode,1);
            double loss = forward(&r,data[0],data[1]);
            for (int j = 0; j < V; ++j) {
                CHECK(r.tokens[0].logits[j] == bias);
                CHECK(r.tokens[0].p[j] == 1.0/V);
            }
            CHECK(loss == -log(r.tokens[0].p[data[1]]) && loss > 4);
            CHECK(fabs(loss/log(2)-8) < 1e-12 && fabs(exp(loss)-V) < 1e-10);
            end(&r);
            memset(g,0,m->shape.count*sizeof *g);
            CHECK(checkpointed(m,mode,data,1,g,1)==loss);
        }
    }
    free(g);
    free(m);
    puts("uniform offsets=-2^60,0,2^60 bpb=8 ppl=256 below_four=no replay=equal");
}

static void boundary_checks(void)
{
    offset_check();
    Model *m = space(1,sizeof *m), *before = space(1,sizeof *before);
    Model *full = space(1,sizeof *full);
    Trace *traces = space(2,sizeof *traces);
    double full_norm = 0, full_loss = 0;
    for (int replay = 0; replay < 2; ++replay) {
        Trace *log = traces+replay;
        initialize(m,EXPANDED,4,2,17);
        m->cursor = 4894;
        m->trace = log;
        log->used = 0;
        memcpy(before,m,sizeof *before);
        double norm = -1, loss = -1;
        CHECK(!try_train(m,COMPACT,3,2,replay,&norm,&loss));
        CHECK(!try_train(m,COMPACT,0,1,replay,&norm,&loss));
        CHECK(!try_train(m,COMPACT,1,0,replay,&norm,&loss));
        CHECK(!try_train(m,COMPACT,T+1,1,replay,&norm,&loss));
        CHECK(!try_train(m,COMPACT,T,INT_MAX,replay,&norm,&loss));
        CHECK(!memcmp(before,m,sizeof *m) && !log->used && norm == -1 && loss == -1);
        m->cursor = 4893;
        CHECK(try_train(m,COMPACT,3,2,replay,&norm,&loss));
        CHECK(m->cursor == 4899 && m->step == 1 && m->stream == before->stream);
        CHECK(log->used == 12 && isfinite(loss) && norm > 0);
        if (!replay) {
            *full = *m;
            full_loss = loss;
            full_norm = norm;
        } else {
            CHECK(loss == full_loss && norm == full_norm);
            CHECK(trace_equal(full->trace,log));
            equal_state(full,m);
        }
    }
    free(traces);
    free(full);
    free(before);
    free(m);
    puts("batch short=unchanged exact_end=4899 updates=1 replay=equal");
}

int main(int argc, char **argv)
{
    CHECK(argc==3);
    FILE *f = fopen(argv[2],"rb");
    CHECK(f && fread(corpus,1,sizeof corpus,f)==sizeof corpus);
    CHECK(fgetc(f)==EOF && !ferror(f) && !fclose(f));
    start_meter();
    if (!strcmp(argv[1],"schedules")) {
        check_schedules(corpus);
    } else if (!strcmp(argv[1],"check")) {
        studies();
        boundary_checks();
        printf("checkpoint_bytes/token=%zu full_bytes/token=%zu\n",
               sizeof(Boundary)+sizeof(Layer),sizeof(Token));
        compare(STANDARD,16);
        compare(EXPANDED,4);
        compare(EXPANDED,16);
        compare(STRUCTURED,16);
    } else if (!strcmp(argv[1],"generate")) {
        continuations();
    } else if (!strcmp(argv[1],"practical")) {
        practical();
    } else {
        if (!strcmp(argv[1],"control")) {
            control();
            stop_meter();
            return 0;
        }
        CHECK(!strcmp(argv[1],"pilot"));
        pairs();
        quality();
    }
    stop_meter();
    return 0;
}
