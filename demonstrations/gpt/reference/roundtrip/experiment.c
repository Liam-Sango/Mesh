/* Each process consumes exactly one checkpoint. A separate comparison of
 * the observation streams keeps the conventional weights out of Mesh. */
#include "panels.h"

static void record(FILE *f, const double *data, int n)
{
    for (int i=0; i<n; ++i)
        CHECK(isfinite(data[i]));
    CHECK(fwrite(data,sizeof *data,n,f)==(size_t)n);
}

/* Trace both stores before their first consumers, all block boundaries,
 * all logits and probabilities. Include prompt rows and unsampled bytes. */
static void observe(FILE *f, const Tape *r, int first, int n)
{
    record(f,r->block[0].pre+first*F,n*F);
    record(f,r->block[0].down+first*D,n*D);
    for (int l=1; l<=L; ++l)
        record(f,r->x[l]+first*D,n*D);
    record(f,r->scores+first*V,n*V);
    record(f,r->probs+first*V,n*V);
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

static void generate(FILE *f, const Maps *maps, Model *m, Tape *r, int quick)
{
    static const char *const prompt[]={"First Citizen:","ROMEO:","KING RICHARD III:"};
    for (int i=quick ? 1:0; i<(quick ? 2:3); ++i)
        for (int policy=quick ? 1:0; policy<2; ++policy) {
            Byte bytes[T];
            uint32_t stream=SEED;
            double temp=policy ? .8:0;
            int len=(int)strlen(prompt[i]);
            memcpy(bytes,prompt[i],len);
            printf("prompt=[%s] temperature=%.1f seed=%d continuation=",prompt[i],temp,SEED);
            for (int j=0; j<(quick ? 48:160); ++j) {
                int start=j ? len-1:0;
                CHECK(len<T);
                decode(maps,m,r,bytes,start,len-start,0);
                observe(f,r,start,len-start);
                int id=choose(r->scores+(len-1)*V,V,8,temp,&stream);
                CHECK(id>=0 && id<V && fputc(id,f)==id);
                CHECK(fwrite(&stream,sizeof stream,1,f)==1);
                bytes[len++]=(Byte)id;
                escape(id);
            }
            putchar('\n');
        }
}

/* Stream canonical coordinates for comparison without reconstituting
 * another model in the packed process. Only g contributes to the norm. */
static double trace_vector(FILE *f, const Layout *p, const double *v, int packed, int normed)
{
    double row[F], sum=0;
    for (int i=0; i<WEIGHTS; i+=F) {
        int n=WEIGHTS-i<F ? WEIGHTS-i:F;
        for (int j=0; j<n; ++j) {
            double x=v[packed ? coordinate(p,i+j):i+j];
            if (normed)
                sum+=x*x;
            row[j]=x;
        }
        record(f,row,n);
    }
    return sqrt(sum);
}

static void validate(FILE *f, const Maps *maps, Model *m, Tape *r, const Byte *text)
{
    double loss=0;
    for (int i=0; i<VALID; ++i) {
        double v=decode(maps,m,r,text+SPLIT+i*T,0,T,1);
        observe(f,r,0,T);
        record(f,&v,1);
        loss+=v;
    }
    printf("heldout_targets=%d validation=%.12f\n",VALID*T,loss/VALID);
}

static void adapt(FILE *f, const Maps *maps, Model *m, Tape *r, const Byte *text,
                  size_t available, int packed, int quick)
{
    double *g=malloc(WEIGHTS*sizeof *g);
    CHECK(g && m->step==0);
    int n=quick ? 8:T;
    for (int i=0; i<(quick ? 1:ADAPT); ++i) {
        int offset=quick ? 0:(PASS+i)*T;
        CHECK((size_t)offset+n<available);
        double loss=decode(maps,m,r,text+offset,0,n,1);
        observe(f,r,0,n);
        record(f,&loss,1);
        gradient(maps,m,r,text+offset,n,g);
        const Layout *p=&m->shape;
        Block u=p->block[0];
        double length=trace_vector(f,p,g,packed,1);
        CHECK(dot(g+u.up,g+u.up,D*F)>0 && dot(g+u.down,g+u.down,D*F)>0);
        adam_update(m,g,WEIGHTS,length);
        CHECK(m->step==(unsigned)i+1);
        record(f,&length,1);
        trace_vector(f,p,m->w,packed,0);
        trace_vector(f,p,m->m,packed,0);
        trace_vector(f,p,m->v,packed,0);
        printf("adapt=%u offset=%d loss=%.12f norm=%.12f clipped=%d\n",
               m->step,offset,loss,length,length>1);
    }
    free(g);
}

int experiment(int argc, char **argv, const Maps *maps, int packed)
{
    CHECK(argc>=2);
    int preview=!strcmp(argv[1],"preview"), excerpt=!strcmp(argv[1],"excerpt");
    int gen=preview || !strcmp(argv[1],"infer"), train=!strcmp(argv[1],"adapt");
    CHECK((gen && argc==4) || (train && argc==6) || (excerpt && argc==5) ||
          (!strcmp(argv[1],"validate") && argc==5));
    separate_files(argv+2,argc-2);
    Model *m=read_model(argv[2],packed);
    FILE *f=fopen(argv[3],"wb");
    CHECK(f);
    separate_files(argv+2,argc-2);
    Tape *r=calloc(1,sizeof *r);
    CHECK(r);
    if (gen) {
        generate(f,maps,m,r,preview);
    } else if (excerpt) {
        static const Byte scene[]="First Cit";
        adapt(f,maps,m,r,scene,sizeof scene-1,packed,1);
        write_model(argv[4],m,packed);
    } else {
        Byte *text=corpus(argv[4]);
        if (train) {
            adapt(f,maps,m,r,text,SPLIT,packed,0);
            write_model(argv[5],m,packed);
        } else {
            validate(f,maps,m,r,text);
        }
        free(text);
    }
    long size=ftell(f);
    CHECK(size>0 && fclose(f)==0);
    free(r);
    free(m);
    printf("route=%s job=%s trace_bytes=%ld ",packed ? "mesh":"ordinary",argv[1],size);
    return 0;
}
