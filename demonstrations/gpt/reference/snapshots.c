/* P5. Two in-memory records with no native struct or pointer fields.
 * Validate the whole candidate before publishing any caller-visible slot. */
#include "practice.h"
#include <openssl/sha.h>

enum { DIGEST=32, SHORT_HEADER=24, TRAIN_HEADER=96 };
_Static_assert(sizeof(float)==4 && sizeof(double)==8, "IEEE binary32/64 required");

static void put(Byte *p, uint64_t word, int width)
{
    for (int j=0; j<width; ++j)
        p[j]=(Byte)(word>>(8*j));
}

static uint64_t get(const Byte *p, int width)
{
    uint64_t x=0;
    for (int j=width-1; j>=0; --j)
        x=x*256+p[j];
    return x;
}

static void digest(const Byte *data, size_t n, Byte out[DIGEST])
{
    CHECK(SHA256(data,n,out)==out);
}

static int matches(const Byte *data, size_t n, const Byte *expected)
{
    Byte id[DIGEST];
    digest(data,n,id);
    return !memcmp(id,expected,DIGEST);
}

static double number(const Byte *p, int width)
{
    if (width==4) {
        uint32_t bits=(uint32_t)get(p,4);
        float x;
        memcpy(&x,&bits,4);
        return x;
    }
    uint64_t bits=get(p,8);
    double x;
    memcpy(&x,&bits,8);
    return x;
}

static int position(const Training *s, size_t size)
{
    if (!s->length || s->length>T || !s->batch || s->batch>64 ||
        s->split>=size || s->frozen>1 || s->model.step>1000000)
        return 0;
    unsigned advance=s->length*s->batch;
    if (s->split<=advance)
        return 0;
    unsigned span=(s->split-1)/advance;
    return s->epoch==s->model.step/span && s->model.cursor==s->model.step%span*advance;
}

static Image save(View v, const Prompt *prompt, const Training *s, const Byte *data, size_t size)
{
    unsigned h=s ? TRAIN_HEADER:SHORT_HEADER;
    CHECK(prompt->count<=T && (!s || position(s,size)));
    CHECK(v.layout.family==STANDARD || v.layout.family==EXPANDED || v.layout.family==COMBINED);
    CHECK(v.layout.n==16 && v.layout.rank==2);
    unsigned count=v.layout.count;
    size_t length=h+prompt->count+(s ? 20u:4u)*count+DIGEST;
    Byte *p=space(length,1);
    memcpy(p,s ? "MGPTTR02":"MGPTIN02",8);
    put(p+8,v.layout.family,4);
    put(p+12,count,4);
    put(p+16,prompt->count,4);
    put(p+20,prompt->stream,4);
    if (s) {
        CHECK(prompt->stream==s->model.stream);
        unsigned fields[]={s->seed,s->model.step,s->epoch,s->model.cursor,s->split,
                           s->length,s->batch,s->frozen};
        for (int i=0; i<8; ++i)
            put(p+24+4*i,fields[i],4);
        put(p+56,size,8);
        digest(data,size,p+64);
    }
    memcpy(p+h,prompt->bytes,prompt->count);
    Byte *w=p+h+prompt->count;
    for (unsigned i=0; i<count; ++i) {
        float x=(float)v.w[i];
        uint32_t bits;
        CHECK(isfinite(x) && x==v.w[i]);
        memcpy(&bits,&x,4);
        put(w+4*i,bits,4);
        if (s) {
            uint64_t m,d;
            CHECK(isfinite(s->model.m[i]) && isfinite(s->model.v[i]) && s->model.v[i]>=0);
            memcpy(&m,s->model.m+i,8);
            memcpy(&d,s->model.v+i,8);
            put(w+4*count+8*i,m,8);
            put(w+12*count+8*i,d,8);
        }
    }
    digest(p,length-DIGEST,p+length-DIGEST);
    return (Image){p,length};
}

Image export_model(View v, const Prompt *prompt)
{
    return save(v,prompt,NULL,NULL,0);
}

Image save_training(const Training *s, const Prompt *q, const Byte *data, size_t n)
{
    return save(view(s),q,s,data,n);
}

static int load(Image x, View *out, double *weights, Prompt *prompt, Training *s,
                const Byte *data, size_t size)
{
    const Byte *p=x.data;
    unsigned h=s ? TRAIN_HEADER:SHORT_HEADER;
    if (!p || x.length<h+DIGEST || memcmp(p,s ? "MGPTTR02":"MGPTIN02",8))
        return 0;
    unsigned f=(unsigned)get(p+8,4), n=(unsigned)get(p+16,4);
    if (n>T || !(f==STANDARD || f==EXPANDED || f==COMBINED))
        return 0;
    Layout l=layout_for(NULL,(Family)f,16,2,0);
    unsigned count=l.count;
    if (count!=get(p+12,4) || x.length!=h+n+(s ? 20u:4u)*count+DIGEST ||
        !matches(p,x.length-DIGEST,p+x.length-DIGEST))
        return 0;
    Prompt q={.count=n,.stream=(uint32_t)get(p+20,4)};
    memcpy(q.bytes,p+h,n);
    if (s) {
        if (get(p+56,8)!=size || !matches(data,size,p+64))
            return 0;
        s->seed=(unsigned)get(p+24,4);
        s->model.step=(unsigned)get(p+28,4);
        s->epoch=(unsigned)get(p+32,4);
        s->model.cursor=(unsigned)get(p+36,4);
        s->split=(unsigned)get(p+40,4);
        s->length=(unsigned)get(p+44,4);
        s->batch=(unsigned)get(p+48,4);
        s->frozen=(unsigned)get(p+52,4);
        if (!position(s,size))
            return 0;
        s->model.shape=l;
        s->model.stream=q.stream;
    }
    const Byte *w=p+h+n;
    for (unsigned i=0; i<count; ++i) {
        if (!isfinite(number(w+4*i,4)))
            return 0;
        if (s) {
            s->model.m[i]=number(w+4*count+8*i,8);
            s->model.v[i]=number(w+12*count+8*i,8);
            if (!isfinite(s->model.m[i]) || !isfinite(s->model.v[i]) || s->model.v[i]<0)
                return 0;
        }
    }
    for (unsigned i=0; i<count; ++i)
        weights[i]=number(w+4*i,4);
    if (out)
        *out=(View){l,weights,0,NULL};
    *prompt=q;
    return 1;
}

int load_training(Image x, Training *dst, Prompt *q, const Byte *data, size_t n)
{
    Training *trial=space(1,sizeof *trial);
    int ok=load(x,NULL,trial->model.w,q,trial,data,n);
    if (ok) {
        CHECK(dst->revision<UINT64_MAX);
        trial->revision=dst->revision+1;
        *dst=*trial;
    }
    free(trial);
    return ok;
}

int load_model(Image x, View *v, double *weights, Prompt *q)
{
    return load(x,v,weights,q,NULL,NULL,0);
}

void read_input(const char *path, Byte *data, size_t n)
{
    FILE *f=fopen(path,"rb");
    CHECK(f && fread(data,1,n,f)==n && fgetc(f)==EOF && !ferror(f));
    CHECK(!fclose(f));
    Byte id[DIGEST];
    digest(data,n,id);
    const char *expect=n==SCENE ?
        "3b677230d8c52bfd8928fb4a52eaa76e44a6a07c0d08fb447f45bb7206c70fab" :
        "86c4e6aa9db7c042ec79f339dcb96d42b0075e16b8fc2e86bf0ca57e2dc565ed";
    char hex[2*DIGEST+1];
    for (int i=0; i<DIGEST; ++i)
        snprintf(hex+2*i,3,"%02x",(unsigned)id[i]);
    CHECK(!strcmp(hex,expect));
}
