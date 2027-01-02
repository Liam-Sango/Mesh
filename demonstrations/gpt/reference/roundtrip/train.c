/* Conventional long-run training. Keep the original Combined parameter
 * axis and MGPTTR02 restart format. Only weights cross into inference. */
#define _POSIX_C_SOURCE 200809L
#include "train.h"
#include "../session.h"
#include <errno.h>
#include <time.h>

enum { TRAIN_SIZE=PASS*T+1 };
static const Prompt empty={.stream=SEED};

/* The original snapshot routines need only these two host services. */
void *space(size_t count,size_t width)
{
    void *p=calloc(count,width);
    CHECK(p);
    return p;
}

View view(const Training *s)
{
    return (View){s->model.shape,s->model.w,s->revision,&s->revision};
}

static double validation(const Model *m,Tape *r,const Byte *text)
{
    int windows=(ROUNDTRIP_CORPUS_SIZE-HELDOUT-1)/T;
    double sum=0;
    for (int i=0; i<windows; ++i)
        sum+=combined_forward(m,r,text+HELDOUT+i*T,T);
    return sum/windows;
}

static void checkpoint(const char *file,const Training *s,const Byte *text)
{
    Image image=save_training(s,&empty,text,ROUNDTRIP_CORPUS_SIZE);
    size_t len=strlen(file)+6;
    char *tmp=space(len,1);
    snprintf(tmp,len,"%s.part",file);
    FILE *f=fopen(tmp,"wbx");
    CHECK(f && fwrite(image.data,1,image.length,f)==image.length && fclose(f)==0);
    CHECK(rename(tmp,file)==0);
    free(tmp);
    free(image.data);
}

static void resume(const char *file,Training *s,const Byte *text)
{
    FILE *f=fopen(file,"rb");
    if (!f) {
        CHECK(errno==ENOENT);
        return;
    }
    size_t length=128+20*ROUNDTRIP_WEIGHTS;
    Image image={space(length,1),length};
    CHECK(fread(image.data,1,length,f)==length && fgetc(f)==EOF && !ferror(f) && !fclose(f));
    Prompt prompt;
    CHECK(load_training(image,s,&prompt,text,ROUNDTRIP_CORPUS_SIZE));
    CHECK(s->seed==SEED && s->length==T && s->batch==1 && s->split==TRAIN_SIZE);
    CHECK(!s->frozen && s->model.shape.family==COMBINED && s->epoch<=EPOCHS);
    CHECK(!prompt.count && prompt.stream==SEED && s->model.step<=PASS*EPOCHS);
    printf("resumed=%u cursor=%u\n",s->model.step,s->model.cursor);
    free(image.data);
}

int main(int argc,char **argv)
{
    profile();
    CHECK(argc==4);
    separate_files(argv+1,3);
    Byte *text=corpus(argv[1]);
    Tape *r=space(1,sizeof *r);
    Training *s=space(1,sizeof *s);
    Model *m=&s->model;
    double *g=space(ROUNDTRIP_WEIGHTS,sizeof *g);
    s->seed=SEED;
    s->length=T;
    s->batch=1;
    s->split=TRAIN_SIZE;
    initialize(m,COMBINED,16,2,SEED);
    CHECK(m->shape.count==ROUNDTRIP_WEIGHTS && m->shape.factor==490304);
    CHECK((PASS+ADAPT)*T<HELDOUT);
    resume(argv[3],s,text);
    printf("Combined seed=%d weights=%d targets_per_step=%d validation_targets=%d tape=%zu\n",
           SEED,m->shape.count,T,(ROUNDTRIP_CORPUS_SIZE-HELDOUT-1)/T*T,sizeof *r);
    if (!m->step)
        printf("initial=%.12f\n",validation(m,r,text));
    while (s->epoch<EPOCHS) {
        double sum=0;
        unsigned first=m->step;
        do {
            const Byte *window=text+m->cursor;
            sum+=combined_forward(m,r,window,T);
            combined_reverse(m,r,window,T,g);
            double norm_value=step(m,g);
            m->cursor+=T;
            ++s->revision;
            if (m->cursor==PASS*T) {
                ++s->epoch;
                m->cursor=0;
            }
            if (!(m->step%128) || !m->cursor)
                checkpoint(argv[3],s,text);
            if (m->step==1 || !(m->step%64))
                printf("step=%u mean=%.10f norm=%.10f cpu_s=%.3f\n",m->step,
                       sum/(m->step-first),norm_value,(double)clock()/CLOCKS_PER_SEC);
        } while (m->cursor);
        printf("pass=%u steps=%u targets=%u mean_from_step=%u train_mean=%.12f validation=%.12f\n",
               s->epoch,m->step,m->step*T,first+1,sum/(m->step-first),validation(m,r,text));
    }
    CHECK(m->step==PASS*EPOCHS);
    write_model(argv[2],m,0);
    free(text);
    size_t tails=0;
    int minimum=0;
    for (int b=0; b<L; ++b)
        for (int h=0; h<4; ++h) {
            Tails *p=r->block[b].tails+h;
            tails+=p->total;
            if (p->minimum<minimum)
                minimum=p->minimum;
        }
    printf("scaled_probabilities=%zu minimum_binary_exponent=%d\n",tails,minimum);
    release_tape(r);
    free(s);
    free(g);
    report_usage();
    return 0;
}
