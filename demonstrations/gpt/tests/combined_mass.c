/* Underflow example. Both the value and the reverse seed can lift a
 * positive probability back into binary64 range before it is rounded. */
#include "../reference/roundtrip/mass.h"
#include <float.h>

int main(void)
{
    Tails tails={0};
    const double scores[]={0,-700,-701,-800,-4096};
    double ordinary[5], high[5];
    CHECK(isnan(softmax(scores,5,ordinary,-1)));
    for (int n=1; n<=5; ++n)
        attention_mass(scores,n,high,&tails);
    CHECK(high[0]==1 && high[1]==exp(-700));
    CHECK(tails.end[5]-tails.end[4]==3);
    for (size_t k=tails.end[4]; k<tails.end[5]; ++k) {
        const Tail *t=&tails.data[k];
        CHECK(t->column==2+(int)(k-tails.end[4]));
        CHECK(high[t->column]==0 && t->mantissa>0);
        long double actual=ldexpl(t->mantissa,t->exponent);
        long double expected=expl(scores[t->column]);
        CHECK(actual>0 && fabsl(actual/expected-1)<32*DBL_EPSILON);
        if (t->column==3) {
            CHECK(weighted(t,1)==0);
            CHECK(weighted(t,0x1p200)>0);
            CHECK(fabsl(weighted(t,-0x1p200)/(-0x1p200L*expected)-1)<8*DBL_EPSILON);
        }
    }
    double mixed[]={-800,0,-701,0};
    for (int n=1; n<=4; ++n)
        attention_mass(mixed,n,high,&tails);
    CHECK(high[1]==.5 && high[3]==.5 && tails.end[4]-tails.end[3]==2);
    for (int j=0; j<2; ++j) {
        const Tail *v=tails.data+tails.end[3]+j;
        CHECK(v->column==2*j && !high[v->column]);
        long double exact=expl(mixed[v->column])/2;
        CHECK(fabsl(ldexpl(v->mantissa,v->exponent)/exact-1)<8*DBL_EPSILON);
        CHECK(fabsl(weighted(v,-0x1p200)/(-0x1p200L*exact)-1)<8*DBL_EPSILON);
    }
    /* Prefix reset must not carry the prior tail list into a new row. */
    double plain[]={1,2,3,4};
    for (int n=1; n<=4; ++n) {
        attention_mass(plain,n,high,&tails);
        CHECK(!tails.end[n] && isfinite(softmax(plain,n,ordinary,-1)));
        CHECK(!memcmp(high,ordinary,n*sizeof *high));
    }
    free(tails.data);
    puts("attention high=original scaled=positive weighted-value-and-adjoint=pass reset=pass");
    return 0;
}
