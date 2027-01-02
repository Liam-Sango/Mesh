/* Dense pretraining is an ordinary standalone C program. The suffix of
 * the training split stays unseen until the post-training experiment. */
#include "roundtrip.h"

static double validation(const Model *m, Tape *r, const Byte *text)
{
    int windows=(SIZE-SPLIT-1)/T;
    double sum=0;
    for (int i=0; i<windows; ++i)
        sum+=decode(&dense,m,r,text+SPLIT+i*T,0,T,1);
    return sum/windows;
}

int main(int argc, char **argv)
{
    profile();
    CHECK(argc==3);
    separate_files(argv+1,argc-1);
    Byte *text=corpus(argv[1]);
    Tape *r=calloc(1,sizeof *r);
    Model *m=malloc(sizeof *m);
    double *g=malloc(WEIGHTS*sizeof *g);
    CHECK(r && m && g);
    initialize(m,STANDARD,16,2,SEED);
    CHECK(m->shape.count==WEIGHTS && (PASS+ADAPT)*T<SPLIT);
    double start=validation(m,r,text);
    printf("dense seed=%d weights=%d targets_per_step=%d validation_targets=%d initial=%.12f\n",
           SEED,WEIGHTS,T,(SIZE-SPLIT-1)/T*T,start);
    for (int epoch=1; epoch<=EPOCHS; ++epoch) {
        double sum=0;
        for (int i=0; i<PASS; ++i) {
            const Byte *window=text+i*T;
            sum+=decode(&dense,m,r,window,0,T,1);
            gradient(&dense,m,r,window,T,g);
            step(m,g);
            if (!(m->step%512))
                printf("step=%u current_pass_mean=%.8f\n",m->step,sum/(i+1));
        }
        double loss=validation(m,r,text);
        printf("pass=%d steps=%u targets=%u train_mean=%.12f validation=%.12f\n",
               epoch,m->step,m->step*T,sum/PASS,loss);
        CHECK(loss<start);
    }
    write_model(argv[2],m,0);
    free(text); free(r); free(m); free(g);
    report_usage();
    return 0;
}
