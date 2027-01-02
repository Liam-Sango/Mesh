/* Compare the whole sequence, including prefill and every sampled
 * feedback row. A trace chunk ends immediately after a matched token. */
#include "core.h"

void continuation(Model *a, Model *b, Backend conventional, double temp)
{
    static const unsigned char prompt[]="Choose a ";
    enum { prefix=sizeof prompt-1, count=64 };
    uint32_t left=a->stream, right=b->stream;
    CHECK(left==17 && right==17 && a->step==8 && b->step==8);
    Run u,v;
    begin(&u,a,conventional,prefix+count);
    begin(&v,b,COMPACT,prefix+count);
    unsigned char generated[count];
    for (int t=0; t<prefix+count; ++t) {
        int next;
        if (t<prefix) {
            next=prompt[t];
        } else {
            next=choose(u.tokens[t-1].logits,V,8,temp,&left);
            CHECK(next>=0 && next==choose(v.tokens[t-1].logits,V,8,temp,&right));
            CHECK(left==right);
            generated[t-prefix]=(unsigned char)next;
        }
        a->trace->used=b->trace->used=0;
        CHECK(forward(&u,next,0)==forward(&v,next,0));
        CHECK(trace_equal(a->trace,b->trace));
        CHECK(!memcmp(u.tokens+t,v.tokens+t,sizeof(Token)));
    }
    end(&u);
    end(&v);
    CHECK(temp || left==17);
    printf("model=%d temp=%.1f rows=%d stream=%u tape=equal stores=equal hex=",
           a->shape.family,temp,prefix+count,left);
    for (int j=0; j<count; ++j)
        printf("%02x",(unsigned)generated[j]);
    putchar('\n');
}
