/* This probe compares two DIFFERENT revisions in the conventional reader.
 * The paired jobs separately check each one against its own Mesh image. */
#include "panels.h"

static int changed(const Model *a, const Model *b, int base, int count)
{
    int n=0;
    for (int i=base; i<base+count; ++i)
        n+=a->w[i]!=b->w[i];
    return n;
}

int main(int argc, char **argv)
{
    profile();
    CHECK(argc==3);
    Model *a=read_model(argv[1],0), *b=read_model(argv[2],0);
    Block u=a->shape.block[0];
    int up=changed(a,b,u.up,D*F), down=changed(a,b,u.down,D*F);
    int total=changed(a,b,0,WEIGHTS);
    CHECK(up && down && total>up+down);
    Tape *r=calloc(1,sizeof *r);
    CHECK(r);
    static const Byte prompt[]="ROMEO:";
    int n=(int)sizeof prompt-1;
    double p[V], z[V], l1=0, max=0;
    decode(&dense,a,r,prompt,0,n,0);
    memcpy(p,r->probs+(n-1)*V,sizeof p);
    memcpy(z,r->scores+(n-1)*V,sizeof z);
    decode(&dense,b,r,prompt,0,n,0);
    for (int i=0; i<V; ++i) {
        l1+=fabs(p[i]-r->probs[(n-1)*V+i]);
        max=fmax(max,fabs(z[i]-r->scores[(n-1)*V+i]));
    }
    CHECK(l1>0 && max>0);
    printf("changed=%d up=%d down=%d prompt=[%s] before_after_logit_max=%.12g probability_l1=%.12g\n",
           total,up,down,prompt,max,l1);
    free(a); free(b); free(r);
    return 0;
}
