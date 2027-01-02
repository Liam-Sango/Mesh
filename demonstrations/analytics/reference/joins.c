#include "support.h"

enum { KEYS=1000, WIDTH=1000, ROWS=KEYS*WIDTH, NONE=-1 };
typedef struct { int key, value; } Fact;

static void billion(void)
{
    Fact *l=alloc_n(ROWS,sizeof *l), *r=alloc_n(ROWS,sizeof *r);
    int64_t a[2*KEYS]={0}, b[2*KEYS]={0}, oracle[4]={0}, actual[4];
    for (int i=0; i<ROWS; ++i) {
        /* Different row orders. First moments on each side suffice
         * for the sum of products over all pairs of equal keys. */
        l[i]=(Fact){i%KEYS,i%23+1};
        r[i]=(Fact){i/WIDTH,(i*3)%31+1};
        a[l[i].key]++;
        a[KEYS+l[i].key]+=l[i].value;
        b[2*r[i].key]++;
        b[2*r[i].key+1]+=r[i].value;
    }
    join_counts(KEYS,a,b,actual);
    /* Independent indexed inner join. Scan every matching pair. */
    for (int i=0; i<ROWS; ++i) {
        int first=l[i].key*WIDTH;
        int64_t n=0, sx=0, sy=0, xy=0;
        for (int j=first; j<first+WIDTH; ++j) {
            CHECK(l[i].key==r[j].key);
            ++n;
            sx+=l[i].value;
            sy+=r[j].value;
            xy+=(int64_t)l[i].value*r[j].value;
        }
        oracle[0]+=n;
        oracle[1]+=sy;
        oracle[2]+=sx;
        oracle[3]+=xy;
    }
    CHECK(!memcmp(oracle,actual,sizeof oracle) && actual[0]==1000000000);
    printf("S14 keys=%d input_per_side=%d pairs=%" PRId64 " sum_product=%" PRId64
           " endpoint_cells=4 nominal_products=4000\n",KEYS,ROWS,actual[0],actual[3]);
    free(l);
    free(r);
}

/* A masked NULL key never matches. The missing-side sentinel survives
 * left extension. Check actual tuples and multiplicity, not just totals. */
enum { INNER, LEFT, SEMI, ANTI };
typedef struct { Fact x; int count; } Term;
static int same(int a, int b) { return a!=NONE && b!=NONE && a==b; }

static int collect(const Fact *rows, int len, Term *groups)
{
    int n=0;
    for (int i=0; i<len; ++i) {
        int j=0;
        while (j<n && (rows[i].key!=groups[j].x.key || rows[i].value!=groups[j].x.value))
            ++j;
        if (j==n)
            groups[n++]=(Term){rows[i],0};
        ++groups[j].count;
    }
    return n;
}

static void semantics(void)
{
    Fact l[]={{1,1},{2,2},{2,2},{3,3},{4,4},{NONE,5}};
    Fact r[]={{1,1},{2,2},{2,3},{2,2},{3,4},{3,5},{NONE,6}};
    Term a[6], b[7];
    int n=collect(l,6,a), m=collect(r,7,b);
    for (int mode=INNER; mode<=ANTI; ++mode) {
        int direct[6][7]={0}, bag[6][7]={0};
        for (int i=0; i<6; ++i) {
            int hits=0;
            for (int j=0; j<7; ++j)
                if (l[i].key>=0 && l[i].key==r[j].key) {
                    ++hits;
                    if (mode<=LEFT)
                        direct[l[i].value][r[j].value]++;
                }
            if ((!hits && (mode==LEFT || mode==ANTI)) || (hits && mode==SEMI))
                direct[l[i].value][0]++;
        }
        for (int i=0; i<n; ++i) {
            int seen=0;
            for (int j=0; j<m; ++j)
                if (same(a[i].x.key,b[j].x.key)) {
                    seen=1;
                    if (mode<=LEFT)
                        bag[a[i].x.value][b[j].x.value]+=a[i].count*b[j].count;
                }
            if (mode!=INNER && seen==(mode==SEMI))
                bag[a[i].x.value][0]+=a[i].count;
        }
        CHECK(!memcmp(bag,direct,sizeof bag));
        int count=0;
        for (int i=0; i<6; ++i)
            for (int j=0; j<7; ++j)
                count+=bag[i][j];
        CHECK(count==((int[]){9,11,4,2})[mode]);
    }
    puts("inner=9 left=11 semi=4 anti=2 null_keys=unmatched duplicates=preserved");
}

int main(void)
{
    start();
    semantics();
    billion();
    finish();
    return 0;
}
