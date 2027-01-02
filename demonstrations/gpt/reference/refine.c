/* M16. Recover only an ambiguous scalar. Never use the nominal tape
 * as a substitute for an exact operand, even for a discarded score. */
#include "refine.h"
#include "core.h"
#include <fenv.h>
#include <float.h>

_Static_assert(FLT_RADIX==2 && FLT_MANT_DIG==24 && FLT_MIN_EXP==-125 &&
               FLT_MAX_EXP==128 && DBL_MANT_DIG==53 && DBL_MIN_EXP==-1021 &&
               DBL_MAX_EXP==1024 && LDBL_MANT_DIG>=64 && LDBL_MIN_EXP<=-9200 &&
               LDBL_MAX_EXP>=1300, "requires binary32/64 and wide binary arithmetic");

RefineCounts refine_counts[3];

MeshInterval score_box(double lo, double hi)
{
    if (!isfinite(lo) || !isfinite(hi) || lo>hi)
        return (MeshInterval){NAN,NAN};
    double l=lo/256, h=hi/256;
    return (MeshInterval){l*256==lo ? l:nextafter(l,-INFINITY),
                          h*256==hi ? h:nextafter(h,INFINITY)};
}

typedef struct {
    const double *w, *q, *x;
    int kind, index;
} Scalar;
typedef struct { double a,b,x; } Term;
typedef struct { long double lo,hi; } Bounds;

static int length(int kind)
{
    return kind==0 ? 256 : kind==1 ? 192 : 768;
}

/* Row-major (axis,i,j) or (rank,i,j). Only the requested output. */
static Term term(Scalar s, int axis, int t)
{
    if (!s.kind)
        return (Term){s.w[256*axis+t],s.q[16*axis+t/16],s.x[16*axis+t%16]};
    int a=s.kind==1 ? 8:16, b=s.kind==1 ? 12:24, e=s.kind==1 ? 24:12;
    const double *w=s.w+416*(t/(a*b));
    return (Term){w[s.index/e*a+(t/b)%a],w[128+s.index%e*b+t%b],s.x[t%(a*b)]};
}

static int weight(double x)
{
    return fabs(x)<=FLT_MAX && (float)x==x;
}

/* Every product of two weights is exact. A score starts with a
 * weight times a binary64 query, so widen that product too. */
static Bounds replay(Scalar s)
{
    Bounds out={1.L/256,1.L/256};
    for (int axis=0; axis<(s.kind ? 1:4); ++axis) {
        Bounds sum={0,0};
        for (int t=0; t<length(s.kind); ++t) {
            Term p=term(s,axis,t);
            if (!weight(p.a) || (s.kind ? !weight(p.b) || !isfinite(p.x)
                                         : !(fabs(p.b)<=1 && fabs(p.x)<=1)))
                return (Bounds){NAN,NAN};
            long double m=(long double)p.a*p.b;
            long double l=s.kind ? m:nextafterl(m,-INFINITY);
            long double h=s.kind ? m:nextafterl(m,INFINITY);
            long double lo=nextafterl((p.x<0 ? h:l)*p.x,-INFINITY);
            long double hi=nextafterl((p.x<0 ? l:h)*p.x,INFINITY);
            sum.lo=nextafterl(sum.lo+lo,-INFINITY);
            sum.hi=nextafterl(sum.hi+hi,INFINITY);
        }
        if (s.kind)
            return sum;
        long double ll=out.lo*sum.lo, lh=out.lo*sum.hi;
        long double hl=out.hi*sum.lo, hh=out.hi*sum.hi;
        out.lo=nextafterl(fminl(fminl(ll,lh),fminl(hl,hh)),-INFINITY);
        out.hi=nextafterl(fmaxl(fmaxl(ll,lh),fmaxl(hl,hh)),INFINITY);
    }
    return out;
}

/* Signed magnitude in base 2^32, least significant word first.
 * frexp exponents e are at least -148 and -1073. The scales make
 * e-precision+scale nonnegative even on the least subnormal. */
enum { W=172, X=1126, SCORE=4*(W+X+X)+8, MAP=W+W+X, WORDS=320 };
typedef struct { int n,sign; uint32_t d[WORDS]; } Integer;

static void trim(Integer *a)
{
    while (a->n && !a->d[a->n-1])
        --a->n;
    if (!a->n)
        a->sign=0;
}

static int encode(Integer *a, double x, int precision, int scale)
{
    int e;
    uint64_t m=(uint64_t)ldexp(frexp(fabs(x),&e),precision);
    int shift=e-precision+scale;
    if (shift<0 || shift+precision>32*WORDS)
        return 0;
    a->n=(shift+precision+31)/32;
    a->sign=(x>0)-(x<0);
    memset(a->d,0,a->n*sizeof *a->d);
    for (int i=shift; m; ++i,m>>=1)
        a->d[i/32]|=(uint32_t)(m&1)<<(i%32);
    trim(a);
    return 1;
}

/* out is disjoint from its operands. The largest inner sum is
 * (2^32-1)^2+2*(2^32-1), exactly UINT64_MAX. */
static int multiply(Integer *out, const Integer *a, const Integer *b)
{
    if (a->n+b->n>WORDS)
        return 0;
    out->n=a->n+b->n;
    out->sign=a->sign*b->sign;
    memset(out->d,0,out->n*sizeof *out->d);
    for (int i=0; i<a->n; ++i) {
        if (!a->d[i])
            continue;
        uint64_t carry=0;
        for (int j=0; j<b->n; ++j) {
            uint64_t u=(uint64_t)a->d[i]*b->d[j]+out->d[i+j]+carry;
            out->d[i+j]=(uint32_t)u;
            carry=u>>32;
        }
        out->d[i+b->n]=(uint32_t)carry;
    }
    trim(out);
    return 1;
}

static int magnitude(const Integer *a, const Integer *b)
{
    if (a->n!=b->n)
        return a->n-b->n;
    for (int i=a->n-1; i>=0; --i)
        if (a->d[i]!=b->d[i])
            return a->d[i]>b->d[i] ? 1:-1;
    return 0;
}

static int compare(const Integer *a, const Integer *b)
{
    return a->sign!=b->sign ? a->sign-b->sign:a->sign*magnitude(a,b);
}

/* Add signed terms. When subtracting, read the larger magnitude first.
 * The low 32 bits of an unsigned difference include the borrowed radix. */
static int accumulate(Integer *a, const Integer *b)
{
    int n=a->n>b->n ? a->n:b->n;
    int sub=a->sign && a->sign!=b->sign;
    int flip=sub && magnitude(a,b)<0;
    uint64_t carry=0;
    for (int i=0; i<n; ++i) {
        uint64_t u=i<a->n ? a->d[i]:0, v=i<b->n ? b->d[i]:0;
        if (sub) {
            uint64_t hi=flip ? v:u, lo=(flip ? u:v)+carry;
            a->d[i]=(uint32_t)(hi-lo);
            carry=hi<lo;
        } else {
            uint64_t sum=u+v+carry;
            a->d[i]=(uint32_t)sum;
            carry=sum>>32;
        }
    }
    if (carry) {
        if (sub || n==WORDS)
            return 0;
        a->d[n++]=(uint32_t)carry;
    }
    a->n=n;
    if (flip || !a->sign)
        a->sign=b->sign;
    trim(a);
    return 1;
}

static int bit(const Integer *a, int i)
{
    return i/32<a->n && ((a->d[i/32]>>(i%32))&1);
}

/* Round the integer magnitude directly on the binary32 lattice. This
 * includes promotion to the next binade and the subnormal/normal seam. */
static double store(const Integer *a, int scale)
{
    int high=32*a->n-1;
    while (high>=0 && !bit(a,high))
        --high;
    int cut=high-23>scale-149 ? high-23:scale-149;
    uint32_t kept=0;
    for (int i=high; i>=cut; --i)
        kept=2*kept+bit(a,i);
    if (bit(a,cut-1)) {
        int sticky=0;
        for (int i=0; !sticky && i<cut-1; ++i)
            sticky=bit(a,i);
        kept+=sticky || (kept&1);
    }
    return kept ? a->sign*ldexp(kept,cut-scale):0;
}

static double exact(Scalar s, MeshInterval box)
{
    Integer value={0}, sum, a,b,x,ab,abx;
    int scale=s.kind ? MAP:SCORE;
    for (int axis=0; axis<(s.kind ? 1:4); ++axis) {
        sum.n=sum.sign=0;
        for (int t=0; t<length(s.kind); ++t) {
            Term p=term(s,axis,t);
            if (!encode(&a,p.a,24,W) || !encode(&b,p.b,s.kind ? 24:53,s.kind ? W:X) ||
                !encode(&x,p.x,53,X) || !multiply(&ab,&a,&b) ||
                !multiply(&abx,&ab,&x) || !accumulate(&sum,&abx))
                return NAN;
        }
        if (!axis)
            value=sum;
        else {
            if (!multiply(&ab,&value,&sum))
                return NAN;
            value=ab;
        }
    }
    if (!encode(&a,fmax(box.lower,-FLT_MAX),53,scale) ||
        !encode(&b,fmin(box.upper,FLT_MAX),53,scale) ||
        compare(&value,&a)<0 || compare(&value,&b)>0)
        return NAN;
    return store(&value,scale);
}

static double cell(Bounds b)
{
    if (b.lo>=-FLT_MAX && b.hi<=FLT_MAX && (float)b.lo==(float)b.hi)
        return (float)b.lo==0 ? 0:(float)b.lo;
    return NAN;
}

static double select_store(Scalar s, MeshInterval box)
{
    RefineCounts *count=refine_counts+s.kind;
    if (!s.w || !s.x || (!s.kind && !s.q) || s.index<0 ||
        s.index>=(s.kind==1 ? 384:96) || fegetround()!=FE_TONEAREST ||
        !isfinite(box.lower) || !isfinite(box.upper) || box.lower>box.upper ||
        box.lower>FLT_MAX || box.upper<-FLT_MAX)
        goto refuse;
    double y=cell((Bounds){box.lower,box.upper});
    if (isfinite(y)) {
        ++count->direct;
        return y;
    }
    Bounds b=replay(s);
    if (!isfinite(b.lo) || !isfinite(b.hi) || b.lo>b.hi ||
        b.lo>box.upper || b.hi<box.lower)
        goto refuse;
    b.lo=fmaxl(b.lo,box.lower);
    b.hi=fminl(b.hi,box.upper);
    y=cell(b);
    if (isfinite(y)) {
        ++count->wider;
        return y;
    }
    y=exact(s,box);
    if (isfinite(y)) {
        ++count->exact;
        return y;
    }
refuse:
    ++count->refused;
    return NAN;
}

double refine_score(const double *q, const double *k, const double *A, MeshInterval box)
{
    return select_store((Scalar){A,q,k,0,0},box);
}

double refine_map(int down, const double *w, const double *x, int index, MeshInterval box)
{
    if (down!=0 && down!=1)
        return NAN;
    return select_store((Scalar){w,NULL,x,1+down,index},box);
}

void refine_checks(void)
{
    RefineCounts saved[3];
    memcpy(saved,refine_counts,sizeof saved);
    memset(refine_counts,0,sizeof saved);
    MeshInterval tiny=score_box(-DBL_TRUE_MIN,DBL_TRUE_MIN);
    CHECK(tiny.lower==-DBL_TRUE_MIN && tiny.upper==DBL_TRUE_MIN);
    CHECK(isnan(score_box(DBL_TRUE_MIN,0).lower));
    MeshInterval scaled=score_box(-256,512);
    CHECK(scaled.lower==-1 && scaled.upper==2);
    double q[64]={0},k[64]={0},A[1024]={0};
    for (int a=0; a<4; ++a) {
        q[16*a]=k[16*a]=1;
        A[256*a]=4;
    }
    MeshInterval broad={-2,2};
    CHECK(refine_score(q,k,A,(MeshInterval){1,1})==1);
    CHECK(refine_score(q,k,A,broad)==1);
    CHECK(refine_counts[0].direct==1 && refine_counts[0].wider==1);
    /* Other axes give 4^3/256. Exact ties around 1, then one binary64
     * quantum of the *input* beyond the tie, invisible in long double. */
    k[1]=1;
    A[1]=0x1p-22;
    CHECK(refine_score(q,k,A,broad)==1);
    A[1]=3*0x1p-22;
    CHECK(refine_score(q,k,A,broad)==1+0x1p-22);
    A[1]=0x1p-22;
    k[2]=DBL_TRUE_MIN;
    A[2]=4;
    CHECK(refine_score(q,k,A,broad)==1+0x1p-23);
    A[256]=-4;
    CHECK(refine_score(q,k,A,broad)==-1-0x1p-23);
    CHECK(refine_counts[0].exact==4);
    CHECK(isnan(refine_score(q,k,A,(MeshInterval){0,2})));
    CHECK(isnan(refine_score(q,k,A,(MeshInterval){1,-1})));
    A[2]=1+0x1p-30;
    CHECK(isnan(refine_score(q,k,A,broad)) && refine_counts[0].refused==3);
    /* All four 80-word sums are nonzero. The product fits in the
     * 320 words, but lies beyond the admitted binary32 range. */
    for (int i=0; i<64; ++i)
        k[i]=q[i]=1;
    for (int i=0; i<1024; ++i)
        A[i]=FLT_MAX;
    CHECK(isnan(refine_score(q,k,A,(MeshInterval){-DBL_MAX,DBL_MAX})));

    double w[832]={0},x[384]={0};
    w[0]=w[128]=w[416]=w[544]=1;
    x[0]=0x1p-151;
    double y=refine_map(0,w,x,0,broad);
    CHECK(y==0 && !signbit(y));
    x[0]=-3*0x1p-151;
    CHECK(refine_map(1,w,x,0,broad)==-0x1p-148);
    x[0]=0x1p-127-0x1p-151;
    CHECK(refine_map(0,w,x,0,broad)==FLT_MIN);
    CHECK(refine_counts[1].exact==2 && refine_counts[2].exact==1);
    /* Cancellation hides the answer. The true value is zero, so
     * an interval wholly above zero must fail even if replay overlaps. */
    w[416]=-1;
    x[0]=DBL_MAX;
    CHECK(refine_map(1,w,x,0,broad)==0);
    CHECK(isnan(refine_map(1,w,x,0,(MeshInterval){0.5,1})));
    CHECK(isnan(refine_map(1,w,x,96,broad)));
    CHECK(refine_counts[2].exact==2 && refine_counts[2].refused==2);
    /* Last output and last input in the second term of both layouts. */
    w[416+127]=w[831]=1;
    x[95]=0.5;
    x[383]=1+0x1p-24;
    CHECK(refine_map(0,w,x,383,broad)==0.5);
    CHECK(refine_map(1,w,x,95,broad)==1);
    CHECK(refine_counts[1].wider==1 && refine_counts[2].exact==3);
    memcpy(refine_counts,saved,sizeof saved);
}
