#include "expanded.h"
#include <float.h>
#include <math.h>
#include <string.h>

_Static_assert(FLT_RADIX==2 && FLT_MANT_DIG==24 && FLT_MIN_EXP==-125 &&
               DBL_MANT_DIG==53 && DBL_MIN_EXP==-1021 &&
               LDBL_MANT_DIG>=64 && LDBL_MAX_EXP>=1300 && LDBL_MIN_EXP<=-2200,
               "expanded oracle requires IEEE binary32/64 and wide arithmetic");

static _Thread_local ExpandedCounts counts;

ExpandedCounts expanded_counts(void)
{
    return counts;
}

static double canonical(float value)
{
    return value==0 ? 0.0 : value;
}

static double cell(long double lo, long double hi)
{
    if (!(lo>=-FLT_MAX && hi<=FLT_MAX))
        return NAN;
    float lower=(float)lo, upper=(float)hi;
    return lower==upper ? canonical(lower) : NAN;
}

static int binary32(double value)
{
    return fabs(value)<=FLT_MAX && value==(float)value;
}

static void pairs(const double *x, double *left, double *right)
{
    for (int i=0; i<16; ++i)
        for (int j=0; j<16; ++j) {
            left[16*i+j]=x[i]*x[16+j];
            right[16*i+j]=x[32+i]*x[48+j];
        }
}

void expanded_prepare(ExpandedQuery *query, const double *input)
{
    double left[256], right[256];
    memcpy(query->input,input,sizeof query->input);
    pairs(input,left,right);
    for (int i=0; i<256; ++i)
        for (int j=0; j<256; ++j)
            query->features[256*i+j]=left[i]*right[j];
    ++counts.query_lifts;
}

/* The following signed dyadic operations are used only when the explicit
 * evaluation's enclosure straddles a float cell. The finite binary32 and
 * binary64 inputs have integer embeddings in fixed power-of-two scales.
 * Each score-axis integer is smaller than 2^(2424+128+8); four therefore
 * fit in 320 limbs. An absolute map sum is smaller than
 * 2^(MAP_SCALE+2*128+1024+10). */
enum { WEIGHT_SCALE=172, INPUT_SCALE=1126, SCORE_SCALE=4*(WEIGHT_SCALE+2*INPUT_SCALE)+8,
       MAP_SCALE=2*WEIGHT_SCALE+INPUT_SCALE, WORDS=320 };
typedef struct {
    int length, sign;
    uint32_t limb[WORDS];
} Dyadic;

static void trim(Dyadic *x)
{
    while (x->length && !x->limb[x->length-1])
        --x->length;
    if (!x->length)
        x->sign=0;
}

static void encode(Dyadic *out, double value, int precision, int scale)
{
    int exponent;
    uint64_t mantissa=(uint64_t)ldexp(frexp(fabs(value),&exponent),precision);
    int shift=exponent-precision+scale;
    out->length=(shift+precision+31)/32;
    out->sign=(value>0)-(value<0);
    memset(out->limb,0,out->length*sizeof *out->limb);
    for (int i=shift; mantissa; ++i,mantissa>>=1)
        out->limb[i/32]|=(uint32_t)(mantissa&1)<<(i%32);
    trim(out);
}

static void multiply(Dyadic *out, const Dyadic *a, const Dyadic *b)
{
    if (!a->length || !b->length) {
        out->length=out->sign=0;
        return;
    }
    out->length=a->length+b->length;
    out->sign=a->sign*b->sign;
    memset(out->limb,0,out->length*sizeof *out->limb);
    for (int i=0; i<a->length; ++i) {
        if (!a->limb[i])
            continue;
        uint64_t carry=0;
        for (int j=0; j<b->length; ++j) {
            uint64_t u=(uint64_t)a->limb[i]*b->limb[j]+out->limb[i+j]+carry;
            out->limb[i+j]=(uint32_t)u;
            carry=u>>32;
        }
        out->limb[i+b->length]=(uint32_t)carry;
    }
    trim(out);
}

static int magnitude_order(const Dyadic *a, const Dyadic *b)
{
    if (a->length!=b->length)
        return a->length-b->length;
    for (int i=a->length-1; i>=0; --i)
        if (a->limb[i]!=b->limb[i])
            return a->limb[i]>b->limb[i] ? 1:-1;
    return 0;
}

static void accumulate(Dyadic *a, const Dyadic *b)
{
    int n=a->length>b->length ? a->length:b->length;
    int subtract=a->sign && a->sign!=b->sign;
    int flip=subtract && magnitude_order(a,b)<0;
    uint64_t carry=0;
    for (int i=0; i<n; ++i) {
        uint64_t u=i<a->length ? a->limb[i]:0, v=i<b->length ? b->limb[i]:0;
        if (subtract) {
            uint64_t high=flip ? v:u, low=(flip ? u:v)+carry;
            a->limb[i]=(uint32_t)(high-low);
            carry=high<low;
        } else {
            uint64_t sum=u+v+carry;
            a->limb[i]=(uint32_t)sum;
            carry=sum>>32;
        }
    }
    if (carry)
        a->limb[n++]=(uint32_t)carry;
    a->length=n;
    if (flip || !a->sign)
        a->sign=b->sign;
    trim(a);
}

static unsigned bit(const Dyadic *x, int i)
{
    return i>=0 && i/32<x->length ? (x->limb[i/32]>>(i%32))&1 : 0;
}

static double round_dyadic(const Dyadic *x, int scale)
{
    int top=32*x->length-1;
    while (top>=0 && !bit(x,top))
        --top;
    if (top-scale>127)
        return NAN;
    int cut=top-23>scale-149 ? top-23 : scale-149;
    uint32_t kept=0;
    for (int i=top; i>=cut; --i)
        kept=2*kept+bit(x,i);
    if (top-scale==127 && kept==0xffffff) {
        for (int i=cut-1; i>=0; --i)
            if (bit(x,i))
                return NAN;
    }
    if (bit(x,cut-1)) {
        int sticky=0;
        for (int i=0; !sticky && i<cut-1; ++i)
            sticky=bit(x,i);
        kept+=sticky || (kept&1);
    }
    double rounded=kept ? ldexp(x->sign*(double)kept,cut-scale) : 0;
    return fabs(rounded)<=FLT_MAX ? rounded:NAN;
}

static void exact_term(Dyadic *sum, double a, double b, double x, int score)
{
    Dyadic da, db, dx, ab, term;
    encode(&da,a,24,WEIGHT_SCALE);
    encode(&db,b,score ? 53:24,score ? INPUT_SCALE:WEIGHT_SCALE);
    encode(&dx,x,53,INPUT_SCALE);
    multiply(&ab,&da,&db);
    multiply(&term,&ab,&dx);
    accumulate(sum,&term);
}

/* Reassociation is confined to ambiguous scores. Summing each axis exactly
 * makes the fallback decide even true ties and cancellations. */
static double exact_score(const double *q, const double *k, const double *w)
{
    Dyadic value={.length=1,.sign=1,.limb={1}}, product;
    for (int axis=0; axis<4; ++axis) {
        Dyadic sum={.length=0,.sign=0};
        for (int i=0; i<16; ++i)
            for (int j=0; j<16; ++j) {
                double a=w[256*axis+16*i+j], b=q[16*axis+i], x=k[16*axis+j];
                if (!binary32(a) || !(fabs(b)<=1 && fabs(x)<=1))
                    return NAN;
                exact_term(&sum,a,b,x,1);
            }
        multiply(&product,&value,&sum);
        value=product;
    }
    ++counts.score_refinements;
    return round_dyadic(&value,SCORE_SCALE);
}

static double wider_score(const double *q, const double *k, const double *w)
{
    long double lo=0x1p-8L, hi=0x1p-8L;
    for (int axis=0; axis<4; ++axis) {
        long double value=0, magnitude=0;
        for (int i=0; i<16; ++i)
            for (int j=0; j<16; ++j) {
                long double term=(long double)w[256*axis+16*i+j]*q[16*axis+i]*k[16*axis+j];
                value+=term;
                magnitude+=fabsl(term);
            }
        /* Each triple product has two rounded operations and at most
         * 256 rounded additions before this interval is constructed. */
        long double error=magnitude*0x1p-53L+0x1p-2000L;
        long double lower=value-error, upper=value+error;
        long double ll=lo*lower, lh=lo*upper, hl=hi*lower, hh=hi*upper;
        lo=nextafterl(fminl(fminl(ll,lh),fminl(hl,hh)),-INFINITY);
        hi=nextafterl(fmaxl(fmaxl(ll,lh),fmaxl(hl,hh)),INFINITY);
    }
    ++counts.score_wider;
    return cell(lo,hi);
}

static double lifted_dot(const double *query, const double *left, const double *right)
{
    double lanes[16]={0};
#if defined(__GNUC__) || defined(__clang__)
#if defined(__AVX512F__)
    enum { BYTES=64 };
#elif defined(__AVX__)
    enum { BYTES=32 };
#else
    enum { BYTES=16 };
#endif
    /* memcpy provides unaligned loads without pointer aliasing. Each vector
     * lane forms one coordinate before its product with the query. */
    typedef double FeatureVector __attribute__((vector_size(BYTES)));
    enum { WIDTH=BYTES/sizeof(double), GROUPS=16/WIDTH };
    FeatureVector sums[GROUPS]={0};
    for (int i=0; i<256; ++i) {
        FeatureVector scale;
        for (int j=0; j<WIDTH; ++j)
            scale[j]=left[i];
        const double *q=query+256*i;
        for (int j=0; j<256; j+=16)
            for (int g=0; g<GROUPS; ++g) {
                FeatureVector qv, kv;
                memcpy(&qv,q+j+g*WIDTH,BYTES);
                memcpy(&kv,right+j+g*WIDTH,BYTES);
                sums[g]+=qv*(scale*kv);
            }
    }
    memcpy(lanes,sums,sizeof lanes);
#else
    for (int i=0; i<256; ++i) {
        const double *q=query+256*i;
        for (int j=0; j<256; j+=16)
            for (int lane=0; lane<16; ++lane) {
                double feature=left[i]*right[j+lane];
                lanes[lane]+=q[j+lane]*feature;
            }
    }
#endif
    double value=0;
    for (int i=0; i<16; ++i)
        value+=lanes[i];
    return value;
}

double expanded_prepared_score(const ExpandedQuery *query, const double *key,
                               const double *factors)
{
    double z[64], norm=1, transform_norm=1;
    for (int axis=0; axis<4; ++axis) {
        double abs_dot=0, abs_transform=0;
        for (int i=0; i<16; ++i) {
            double value=0, absolute=0;
            for (int j=0; j<16; ++j) {
                double term=factors[256*axis+16*i+j]*key[16*axis+j];
                value+=term;
                absolute+=fabs(term);
            }
            double q=fabs(query->input[16*axis+i]);
            abs_dot+=q*fabs(value);
            abs_transform+=q*absolute;
            z[16*axis+i]=value;
        }
        norm*=abs_dot;
        transform_norm*=abs_transform;
    }

    /* One key's coordinates are generated in blocks of 256, then paired
     * with the materialized query. The separate accumulators expose SIMD
     * and limit the longest summation chain to 4096 additions. */
    double left[256], right[256];
    pairs(z,left,right);
    double value=lifted_dot(query->features,left,right)*0x1p-8;
    ++counts.key_lifts;
    ++counts.scores;

    /* With u=2^-53, the lifted dot has fewer than 4120 roundings
     * on each term's path. Transform error adds fewer than 80
     * roundings weighted by the absolute matrix-vector terms.
     * The powers of two leave slack for computing both norms and
     * the endpoints. The absolute floor covers gradual underflow:
     * four transformed factors have magnitude below 2^532 and the
     * remaining intermediates amplify a lost binary64 subnormal by
     * less than 2^560. */
    double error=(norm*0x1p-39+transform_norm*0x1p-44)*0x1p-8+0x1p-200;
    double result=cell(value-error,value+error);
    if (isfinite(result))
        return result;
    result=wider_score(query->input,key,factors);
    if (isfinite(result))
        return result;
    return exact_score(query->input,key,factors);
}

double expanded_score(const double *query, const double *key, const double *factors)
{
    ExpandedQuery prepared;
    expanded_prepare(&prepared,query);
    return expanded_prepared_score(&prepared,key,factors);
}

static double exact_map(int a, int b, int u, int v, const double *w, const double *x)
{
    Dyadic sum={.length=0,.sign=0};
    for (int r=0; r<2; ++r)
        for (int i=0; i<a; ++i)
            for (int j=0; j<b; ++j) {
                double wa=w[r*416+u*a+i], wb=w[r*416+128+v*b+j], entry=x[i*b+j];
                if (!binary32(wa) || !binary32(wb) || !isfinite(entry))
                    return NAN;
                exact_term(&sum,wa,wb,entry,0);
            }
    ++counts.map_refinements;
    return round_dyadic(&sum,MAP_SCALE);
}

void expanded_map(int down, const double *w, const double *x, double *y)
{
    int a=down ? 16:8, b=down ? 24:12, c=down ? 8:16, e=down ? 12:24;
    for (int u=0; u<c; ++u)
        for (int v=0; v<e; ++v) {
            long double value=0, magnitude=0;
            for (int i=0; i<a; ++i)
                for (int j=0; j<b; ++j) {
                    long double first=(long double)w[u*a+i]*w[128+v*b+j];
                    long double second=(long double)w[416+u*a+i]*w[544+v*b+j];
                    value+=(first+second)*x[i*b+j];
                    magnitude+=(fabsl(first)+fabsl(second))*fabsl(x[i*b+j]);
                }
            /* At most 389 wide-arithmetic roundings along each path.
             * First and second are exact products of binary32 weights. */
            long double error=magnitude*0x1p-50L+0x1p-200L;
            double result=cell(value-error,value+error);
            y[u*e+v]=isfinite(result) ? result : exact_map(a,b,u,v,w,x);
            ++counts.map_stores;
        }
}
