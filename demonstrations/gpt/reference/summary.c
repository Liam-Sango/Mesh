/* Evaluate the analysis rules without needing an application-sized
 * experiment. Recount the recorded pilot from the rounded text as a
 * separate cross-check. Never feed its six pairs into the 20-pair gate. */
#include "core.h"

typedef struct { double mesh, conventional; } Times;
typedef enum { PASS, FAIL, INCONCLUSIVE } Verdict;

static int cmp(const void *a, const void *b)
{
    double x=*(const double *)a, y=*(const double *)b;
    return (x>y)-(x<y);
}

static double median3(double a, double b, double c)
{
    double x[]={a,b,c};
    CHECK(a>0 && b>0 && c>0 && isfinite(a) && isfinite(b) && isfinite(c));
    qsort(x,3,sizeof(double),cmp);
    return x[1];
}

/* Equal positive work per pair. Ratios reverse for throughput. Caller
 * must separately attest pairing, fidelity and sampling assumptions. */
static Verdict qualify(const Times *t, int n, int valid, int rate, double *lo, double *hi)
{
    double ratios[20];
    if (n!=20 || !valid)
        return INCONCLUSIVE;
    for (int i=0; i<n; ++i) {
        double m=t[i].mesh, c=t[i].conventional;
        if (!(m>0 && c>0 && isfinite(m) && isfinite(c)))
            return INCONCLUSIVE;
        ratios[i]=rate ? c/m : m/c;
        if (!(ratios[i]>0 && isfinite(ratios[i])))
            return INCONCLUSIVE;
    }
    qsort(ratios,20,sizeof(double),cmp);
    *lo=ratios[5];
    *hi=ratios[14];
    if (rate)
        return *lo>=1 ? PASS : *hi<1 ? FAIL : INCONCLUSIVE;
    return *hi<=1 ? PASS : *lo>1 ? FAIL : INCONCLUSIVE;
}

static Verdict quality(const double *variant, const double *base, int n, double *upper)
{
    if (n!=8)
        return INCONCLUSIVE;
    double m=-INFINITY;
    for (int i=0; i<8; ++i) {
        if (!(variant[i]>=0 && base[i]>=0 && isfinite(variant[i]) && isfinite(base[i])))
            return INCONCLUSIVE;
        m=fmax(m,variant[i]-base[i]);
    }
    *upper=m;
    return m<=.02 ? PASS : FAIL;
}

/* Fixed validation schedule. Keep checking after the first crossing. */
static int crossing(const double *loss)
{
    int step=-1;
    for (int i=0; i<=8; ++i) {
        CHECK(isfinite(loss[i]) && loss[i]>=0);
        if (step<0 && loss[i]<=4)
            step=16*i;
    }
    return step;
}

static void fixtures(void)
{
    double v[8]={.02}, b[8]={0,1,2,3,4,5,6,7}, upper;
    CHECK(quality(v,b,8,&upper)==PASS && upper==.02);
    v[0]=nextafter(.02,1);
    CHECK(quality(v,b,8,&upper)==FAIL && quality(v,b,7,&upper)==INCONCLUSIVE);
    v[0]=NAN;
    CHECK(quality(v,b,8,&upper)==INCONCLUSIVE);
    double losses[9]={6,5,4,5,3,5,5,6,5};
    CHECK(crossing(losses)==32);
    losses[2]=losses[4]=5;
    CHECK(crossing(losses)==-1);
    losses[0]=4;
    CHECK(crossing(losses)==0);

    double lo, hi;
    Times t[20];
    for (int i=0; i<20; ++i)
        t[i]=(Times){20-i,10};
    CHECK(qualify(t,20,1,0,&lo,&hi)==INCONCLUSIVE && lo==.6 && hi==1.5);
    CHECK(qualify(t,20,1,1,&lo,&hi)==INCONCLUSIVE && lo==10./15 && hi==10./6);
    for (int i=0; i<20; ++i)
        t[i].conventional=15;
    CHECK(qualify(t,20,1,0,&lo,&hi)==PASS && hi==1);
    CHECK(qualify(t,20,1,1,&lo,&hi)==PASS && lo==1);
    for (int i=0; i<20; ++i)
        t[i].conventional=5;
    CHECK(qualify(t,20,1,0,&lo,&hi)==FAIL && lo==1.2);
    CHECK(qualify(t,20,1,1,&lo,&hi)==FAIL && hi==5./6);
    CHECK(qualify(t,19,1,1,&lo,&hi)==INCONCLUSIVE);
    CHECK(qualify(t,20,0,1,&lo,&hi)==INCONCLUSIVE);
    t[0].mesh=0;
    CHECK(qualify(t,20,1,0,&lo,&hi)==INCONCLUSIVE);
    t[0]=(Times){1,NAN};
    CHECK(qualify(t,20,1,1,&lo,&hi)==INCONCLUSIVE);
    CHECK(median3(1,4,2)<median3(3,2,6) && median3(4,1,4)==4);
    unsigned choose=1, count=1;
    for (unsigned i=1; i<=5; ++i) {
        choose=choose*(21-i)/i;
        count+=choose;
    }
    CHECK(2*count==43400);
    puts("synthetic panel=8 early=0 first=32 censored=yes endpoints=6,15 "
         "ratios=both decisions=all missing=withheld tail=43400/1048576");
}

static void retained(const char *path, int width)
{
    FILE *f=fopen(path,"r");
    CHECK(f);
    char line[512];
    const char *fields[]={"train_s=","decode_s=","sum_s="};
    double ratios[3][6], gap[3]={0}, ordinary=0;
    const int seeds[]={17,29,43};
    int pairs=0, rows=0;
    while (fgets(line,sizeof line,f)) {
        int trial, first, seed, family;
        if (sscanf(line,"pair=%d first=%d",&trial,&first)==2) {
            CHECK(width && pairs<=6 && trial==pairs++ && first==(trial+1)%2);
            CHECK(strstr(line,width==8 ? "stores=81" : "stores=1089"));
            if (!trial)
                continue;
            for (int k=0; k<3; ++k) {
                const char *p=strstr(line,fields[k]);
                double c,m;
                CHECK(p && sscanf(p+strlen(fields[k]),"%lf,%lf",&c,&m)==2);
                CHECK(c>0 && m>0 && isfinite(c) && isfinite(m));
                ratios[k][trial-1]=c/m;
            }
        } else if (sscanf(line,width ? "seed=%d family=%d" : "aligned seed=%d family=%d",
                          &seed,&family)==2) {
            CHECK(rows<9 && seeds[rows/3]==seed && rows%3==family);
            const char *p=strstr(line,width ? "after=" : "nll128=");
            double value;
            CHECK(p && sscanf(strchr(p,'=')+1,"%lf",&value)==1 && isfinite(value));
            if (!family)
                ordinary=value;
            gap[family]+=(value-ordinary)/3;
            ++rows;
        }
    }
    CHECK(!ferror(f) && !fclose(f));
    CHECK(pairs==(width ? 7 : 0) && rows==(width==16 ? 0 : 9));
    if (pairs) {
        for (int k=0; k<3; ++k) {
            double *r=ratios[k];
            qsort(r,6,sizeof *r,cmp);
            printf("n=%d conventional/Mesh %s%.6f,%.6f,%.6f\n",
                   width,fields[k],r[0],.5*(r[2]+r[3]),r[5]);
        }
    }
    if (rows) {
        const double expected[]={0,width ? .002056381 : .000301478,
                                  width ? .061564583 : .011661135};
        for (int i=1; i<=2; ++i) {
            CHECK(fabs(gap[i]-expected[i])<2e-9 && (gap[i]<=.02)==(expected[i]<=.02));
            printf("%s variant=%d mean_excess=%.9f inside_margin=%s\n",
                   width ? "original" : "diagnostic",i,gap[i],gap[i]<=.02 ? "yes":"no");
        }
    }
}

int main(int argc, char **argv)
{
    CHECK(argc==4);
    fixtures();
    retained(argv[1],8);
    retained(argv[2],16);
    retained(argv[3],0);
    return 0;
}
