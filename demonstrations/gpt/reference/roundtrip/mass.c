#include "mass.h"

/* Scaling the exponent by a power of two is exact. Repeated squaring
 * with a separate binary exponent never evaluates an exp that rounds
 * to zero. Refuse ranges outside this profile before committing a row. */
static Tail scaled(double shift, int column)
{
    CHECK(isfinite(shift) && shift>=-0x1p29);
    int squares=0;
    do {
        shift*=.5;
        ++squares;
    } while (shift < -350);
    int e;
    double f=frexp(exp(shift),&e);
    CHECK(f>=.5 && f<1);
    while (squares--) {
        int carry;
        f=frexp(f*f,&carry);
        e=2*e+carry;
    }
    return (Tail){f,e,column};
}

void attention_mass(const double *scores, int n, double *high, Tails *p)
{
    CHECK(n>=1 && n<=T);
    double hi=scores[0], z=0;
    for (int j=1; j<n; ++j)
        hi=fmax(hi,scores[j]);
    size_t start=p->end[n-1], at=start;
    for (int j=0; j<n; ++j) {
        double shift=scores[j]-hi;
        CHECK(isfinite(shift));
        if (shift < -700) {
            if (at==p->capacity) {
                size_t cap=p->capacity ? 2*p->capacity:8;
                Tail *next=realloc(p->data,cap*sizeof *next);
                CHECK(next);
                p->data=next;
                p->capacity=cap;
            }
            p->data[at++]=scaled(shift,j);
            high[j]=0;
            /* Each tail is below exp(-700). Even their sum is less
             * than half an ulp of a partition with a unit term. */
        } else {
            high[j]=exp(shift);
            CHECK(high[j]>0);
            z+=high[j];
        }
    }
    CHECK(z>=1 && isfinite(z));
    for (int j=0; j<n; ++j)
        high[j]/=z;
    for (size_t k=start; k<at; ++k) {
        Tail *a=p->data+k;
        int e;
        a->mantissa=frexp(a->mantissa/z,&e);
        a->exponent+=e;
        CHECK(a->mantissa>=.5 && a->mantissa<1);
        if (a->exponent<p->minimum)
            p->minimum=a->exponent;
    }
    p->end[n]=at;
    p->total+=at-start;
}

double weighted(const Tail *a, double value)
{
    CHECK(isfinite(value));
    /* Keep the probability scaled until it multiplies a value or adjoint. */
    return scalbn(a->mantissa*value,a->exponent);
}
