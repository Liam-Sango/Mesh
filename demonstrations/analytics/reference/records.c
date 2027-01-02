/* Bounded CSV, exact reports, record edits and a logical snapshot.
 * ID is a stable insertion slot. A tombstone never renumbers later rows. */
#include "support.h"
#include <limits.h>

enum { CAP=512, NIL=-1000001, UNKNOWN=-1 };
typedef struct { int key,qty,cents,active,day; } Row;
typedef struct {
    Row dict[CAP];
    int mult[CAP], ref[CAP], groups, slots, age;
    uint64_t incarnation; /* Local to a live store, never serialized. */
} Store;
typedef struct { int rows, known; int64_t total, lo, hi; } Stats;

static int same(Row a, Row b)
{
    return a.key==b.key && a.qty==b.qty && a.cents==b.cents &&
           a.active==b.active && a.day==b.day;
}

static int intern(Store *s, Row a)
{
    for (int i=0; i<s->groups; ++i)
        if (same(s->dict[i],a))
            return i;
    for (int i=0; i<s->groups; ++i)
        if (!s->mult[i]) {
            s->dict[i]=a;
            return i;
        }
    CHECK(s->groups<CAP);
    s->dict[s->groups]=a;
    return s->groups++;
}

/* Check first. A replacement frees its old reference before interning,
 * allowing a singleton to be replaced even when the directory is full. */
static int edit(Store *s, int id, const Row *next)
{
    if (id<0 || id>s->slots || id>=CAP || s->age>=999999999 ||
        (id==s->slots ? !next : s->ref[id]<0))
        return 0;
    if (id==s->slots)
        ++s->slots;
    else
        --s->mult[s->ref[id]];
    int g=next ? intern(s,*next):-1;
    s->ref[id]=g;
    if (g>=0)
        ++s->mult[g];
    ++s->age;
    return 1;
}

static Row at(const Store *s, int id)
{
    CHECK(id>=0 && id<s->slots && s->ref[id]>=0);
    return s->dict[s->ref[id]];
}

static void invariant(const Store *s)
{
    int n[CAP]={0};
    for (int i=0; i<s->slots; ++i)
        if (s->ref[i]>=0)
            ++n[s->ref[i]];
    CHECK(!memcmp(n,s->mult,sizeof n));
    for (int i=0; i<s->groups; ++i)
        for (int j=0; j<i; ++j)
            CHECK(!n[i] || !n[j] || !same(s->dict[i],s->dict[j]));
}

/* Fixed numeric CSV dialect. Optional quotes around a complete field,
 * empty for NULL, two fractional digits for money. */
static int field(const char **cursor, int scale, char delimiter, int *value)
{
    const char *p=*cursor;
    int quote=*p=='"';
    p+=quote;
    int z=NIL;
    if (*p!=(quote ? '"':delimiter)) {
        int negative=*p=='-';
        p+=negative;
        if (*p<'0' || *p>'9')
            return 0;
        z=0;
        do {
            if (z>100000)
                return 0;
            z=z*10+(*p++-'0');
        } while ('0'<=*p && *p<='9');
        if (scale) {
            if (*p++!='.')
                return 0;
            for (int i=0; i<2; ++i) {
                if (*p<'0' || *p>'9')
                    return 0;
                z=z*10+(*p++-'0');
            }
        }
        if (z>1000000)
            return 0;
        if (negative)
            z=-z;
    }
    if ((quote && *p++!='"') || *p!=delimiter)
        return 0;
    *cursor=p+1;
    *value=z;
    return 1;
}

static int parse(const char *p, Row *a)
{
    return field(&p,0,',',&a->key) && field(&p,0,',',&a->qty) &&
           field(&p,1,',',&a->cents) && field(&p,0,',',&a->active) &&
           field(&p,0,'\n',&a->day) && !*p && a->qty!=NIL && a->day!=NIL &&
           (a->key==NIL || a->key>=0) && (a->active==0 || a->active==1 || a->active==NIL);
}

static int format(char *line, size_t n, Row r)
{
    char key[20]="", money[30]="", truth[4]="";
    if (r.key!=NIL)
        snprintf(key,sizeof key,"%d",r.key);
    if (r.cents!=NIL)
        snprintf(money,sizeof money,"%s%d.%02d",r.cents<0?"-":"",
                 abs(r.cents)/100,abs(r.cents)%100);
    if (r.active!=NIL)
        truth[0]=(char)('0'+r.active);
    int k=snprintf(line,n,"%s,%d,%s,%s,%d\n",key,r.qty,money,truth,r.day);
    return k>0 && (size_t)k<n;
}

static void save(FILE *f, const Store *s)
{
    CHECK(fprintf(f,"AN1,%d,%d\n",s->slots,s->age)>0);
    for (int i=0; i<s->slots; ++i) {
        char line[128]="#\n";
        if (s->ref[i]>=0)
            CHECK(format(line,sizeof line,at(s,i)));
        CHECK(fputs(line,f)>=0);
    }
    CHECK(!fflush(f));
}

static int restore(FILE *f, Store *s)
{
    if (s->incarnation==UINT64_MAX)
        return 0;
    Store temp={0};
    char line[128], tail=0;
    int count=0, age=0;
    if (!fgets(line,sizeof line,f) ||
        sscanf(line,"AN1,%9d,%9d%c",&count,&age,&tail)!=3 || tail!='\n' ||
        count<0 || count>CAP || age<count)
        return 0;
    for (int i=0; i<count; ++i) {
        Row a;
        if (!fgets(line,sizeof line,f))
            return 0;
        if (!strcmp(line,"#\n"))
            temp.ref[temp.slots++]=-1;
        else if (!parse(line,&a) || !edit(&temp,i,&a))
            return 0;
    }
    if (fgetc(f)!=EOF || ferror(f))
        return 0;
    temp.age=age;
    temp.incarnation=s->incarnation+1;
    invariant(&temp);
    *s=temp;
    return 1;
}

static int sql_not(int x) { return x==UNKNOWN ? x:!x; }
static int sql_and(int x, int y) { return !x || !y ? 0:x==1 && y==1 ? 1:UNKNOWN; }
static int sql_or(int x, int y) { return sql_not(sql_and(sql_not(x),sql_not(y))); }

static int selected(Row r)
{
    int outside=sql_or(r.day<0,r.day>=365);
    return sql_and(r.active==NIL ? UNKNOWN:r.active,sql_not(outside))==1;
}

static void add(Stats *s, Row r, int times)
{
    s->rows+=times;
    if (r.cents==NIL)
        return;
    int64_t x=(int64_t)r.cents*r.qty;
    if (!s->known || s->lo>x)
        s->lo=x;
    if (!s->known || s->hi<x)
        s->hi=x;
    s->known+=times;
    s->total+=times*x;
}

/* A nullable left join to dimension keys [1,NULL,1]. Repeated matches
 * are separate occurrences. The host retains NULL/empty indicators. */
static void report(const Store *s, const Row *raw)
{
    const int keys[]={1,NIL,1};
    Stats plain[3]={0}, compact[3]={0}, all={0};
    int64_t distinct[CAP];
    int nd=0;
    for (int i=0; i<s->slots; ++i) {
        Row x=raw[i];
        if (x.active!=1 || x.day<0 || x.day>364)
            continue;
        CHECK(x.key==NIL || x.key==1 || x.key==2);
        int matched=0;
        for (int j=0; j<3; ++j)
            if (x.key!=NIL && x.key==keys[j]) {
                add(plain+x.key,x,1);
                ++matched;
            }
        if (!matched)
            add(plain+(x.key==NIL ? 0:x.key),x,1);
    }
    size_t off[4]={0}, col[CAP];
    int64_t m[CAP], value[CAP], out[3];
    for (int g=0; g<s->groups; ++g) {
        Row x=s->dict[g];
        value[g]=x.cents==NIL ? 0:(int64_t)x.qty*x.cents;
    }
    for (int k=0; k<3; ++k) {
        size_t end=off[k];
        for (int g=0; g<s->groups; ++g) {
            Row x=s->dict[g];
            if (!s->mult[g] || !selected(x) || x.key!=(k ? k:NIL))
                continue;
            int matches=0;
            for (int j=0; j<3; ++j)
                matches+=x.key!=NIL && x.key==keys[j];
            int weight=s->mult[g]*(matches ? matches:1);
            col[end]=g;
            m[end++]=weight;
            add(compact+k,x,weight);
            add(&all,x,weight);
            if (x.cents!=NIL) {
                int j=0;
                while (j<nd && distinct[j]!=value[g])
                    ++j;
                if (j==nd)
                    distinct[nd++]=value[g];
            }
        }
        off[k+1]=end;
    }
    MeshValue *w=csr(3,s->groups,off,col,m);
    project(w,3,s->groups,value,out);
    mesh_value_release(w);
    CHECK(!memcmp(plain,compact,sizeof plain));
    CHECK(all.rows==9 && all.known==7 && all.total==4 && all.lo==-3 && all.hi==6 && nd==3);
    int64_t totals[3];
    int n=0;
    for (int i=0; i<3; ++i) {
        CHECK(out[i]==plain[i].total);
        if (compact[i].known>=2)
            totals[n++]=out[i];
    }
    CHECK(n==2);
    if (totals[0]>totals[1]) {
        int64_t t=totals[0]; totals[0]=totals[1]; totals[1]=t;
    }
    CHECK(totals[0]==-12 && totals[1]==10);
    /* Write both ordered rows. Serialize signed numbers as decimal strings
     * in the machine format to avoid any binary64 conversion. */
    FILE *csv=tmpfile(), *json=tmpfile();
    CHECK(csv && json && fputs("cents\n",csv)>=0 && fputc('[',json)!=EOF);
    for (int i=0; i<n; ++i) {
        CHECK(fprintf(csv,"%" PRId64 "\n",totals[i])>0);
        CHECK(fprintf(json,"%s\"%" PRId64 "\"",i ? ",":"",totals[i])>0);
    }
    CHECK(fputs("]\n",json)>=0);
    rewind(csv);
    rewind(json);
    char buf[80]={0};
    CHECK(fread(buf,1,sizeof buf-1,csv)==13 && !strcmp(buf,"cents\n-12\n10\n"));
    memset(buf,0,sizeof buf);
    CHECK(fread(buf,1,sizeof buf-1,json)==13 && !strcmp(buf,"[\"-12\",\"10\"]\n"));
    CHECK(!ferror(csv) && !ferror(json) && !fclose(csv) && !fclose(json));
    puts("csv_and_json=ordered_exact");
    puts("left_rows=9 present=7 sum=4 avg=4/7 min=-3 max=6 distinct=3 having_order=-12,10");
}

/* The day cutoff changes the selection. Discard old coefficients and
 * compute the new taxable basis. A rate is in integer basis points. */
typedef struct { int present; int64_t numerator; } Money;

static Money taxed(int64_t basis, int present, int rate)
{
    return (Money){present!=0,present ? basis*(10000+rate):0};
}

static void taxes(const Store *s, const Row *raw)
{
    for (int cutoff=1; cutoff<=365; cutoff+=182) {
        size_t indices[CAP], off[]={0,0};
        int64_t weights[CAP], amounts[CAP], basis=0;
        int present=0;
        for (int g=0; g<s->groups; ++g) {
            Row r=s->dict[g];
            amounts[g]=0;
            if (s->mult[g] && selected(r) && r.day<cutoff && r.cents!=NIL) {
                present+=s->mult[g];
                indices[off[1]]=g;
                weights[off[1]++]=s->mult[g];
                amounts[g]=(int64_t)r.cents*r.qty;
            }
        }
        if (present) {
            MeshValue *m=csr(1,s->groups,off,indices,weights);
            project(m,1,s->groups,amounts,&basis);
            mesh_value_release(m);
        }
        for (int t=0; t<=2000; t+=125) {
            int64_t expected=0;
            int count=0;
            for (int id=0; id<s->slots; ++id) {
                Row r=raw[id];
                if (r.active==1 && r.day>=0 && r.day<cutoff && r.cents!=NIL) {
                    expected+=(int64_t)r.cents*r.qty*(10000+t);
                    ++count;
                }
            }
            Money result=taxed(basis,present,t);
            CHECK(present==count && result.present==(count>0));
            CHECK(!result.present || result.numerator==expected);
        }
    }
}

static void nullable_tax(void)
{
    Store s={0};
    Row r[]={{1,1,NIL,1,0},{1,1,0,1,0}};
    taxes(&s,r);
    CHECK(edit(&s,0,r));
    taxes(&s,r);
    CHECK(edit(&s,1,r+1));
    taxes(&s,r);
    puts("tax_settings=17 filter_rebuilds=3 empty=NULL missing=NULL known_zero=0");
}

/* DISTINCT uses structural equality. Unlike COUNT(DISTINCT key), it
 * retains one NULL. Both placements and every prefix are observable. */
static void distinct_keys(const Store *s)
{
    int keys[CAP], n=0, seen_null=0;
    for (int g=0; g<s->groups; ++g) {
        if (!s->mult[g] || !selected(s->dict[g]))
            continue;
        int k=s->dict[g].key;
        if (k==NIL) {
            seen_null=1;
            continue;
        }
        int j=0;
        while (j<n && keys[j]<k)
            ++j;
        if (j<n && keys[j]==k)
            continue;
        memmove(keys+j+1,keys+j,(size_t)(n-j)*sizeof *keys);
        keys[j]=k;
        ++n;
    }
    CHECK(n==2 && seen_null);
    for (int first=0; first<=1; ++first)
        for (int limit=0; limit<=4; ++limit) {
            const int expected[2][3]={{1,2,NIL},{NIL,1,2}};
            int i=0;
            for (; i<n+seen_null && i<limit; ++i) {
                int k=i==(first ? 0:n) ? NIL:keys[i-first];
                CHECK(k==expected[first][i]);
            }
            CHECK(i==(limit<3 ? limit:3));
        }
}

/* Consume an ordered prefix directly from multiplicities. */
static void tied_limit(void)
{
    int x[]={3,-3}, weights[]={2,2}, got[3], n=0;
    if (abs(x[0])>abs(x[1]) || (abs(x[0])==abs(x[1]) && x[0]>x[1])) {
        int t=x[0]; x[0]=x[1]; x[1]=t;
        t=weights[0]; weights[0]=weights[1]; weights[1]=t;
    }
    for (int j=0; j<2 && n<3; ++j)
        for (int k=0; k<weights[j] && n<3; ++k)
            got[n++]=x[j];
    CHECK(n==3 && got[0]==-3 && got[1]==-3 && got[2]==3);
}

/* M14. Keep the original numerator and count. The comparison yields
 * both the ordering (including NULL placement) and SQL truth. */
typedef struct { int present; int64_t num,den; } Fraction;

static int fits(int64_t a, int64_t den)
{
    uint64_t limit=(uint64_t)INT64_MAX+(a<0);
    uint64_t mag=a<0 ? 0-(uint64_t)a:(uint64_t)a;
    return den>0 && mag<=limit/(uint64_t)den;
}

static int compare(Fraction x, Fraction y, int first, int *order, int *equal)
{
    if ((x.present && x.den<=0) || (y.present && y.den<=0))
        return 0;
    if (!x.present || !y.present) {
        *order=first ? x.present-y.present:y.present-x.present;
        *equal=UNKNOWN;
    } else {
        if (!fits(x.num,y.den) || !fits(y.num,x.den))
            return 0;
        int64_t l=x.num*y.den, r=y.num*x.den;
        *order=(l>r)-(l<r);
        *equal=l==r;
    }
    return 1;
}

static void fractions(void)
{
    /* Group 0 and group 1 have the same average with different counts.
     * Two all-missing groups tie for ordering but never join. */
    const Row raw[]={
        {0,1,1,1,0},{0,1,1,1,0},{1,1,1,1,0},{2,1,NIL,1,0},{3,1,NIL,1,0},
        {4,1,-1,1,0},{4,1,0,1,0},{5,1,1,1,0},{5,1,0,1,0},{5,1,0,1,0},
        {6,1,2,1,0},{6,1,0,1,0},{6,1,0,1,0},{6,1,0,1,0},{7,1,0,1,0}
    };
    enum { K=8, N=sizeof raw/sizeof *raw };
    Store s={0};
    int count[K]={0}, sum[K]={0}, twelfths[K]={0};
    for (int i=0; i<N; ++i) {
        Row x=raw[i];
        CHECK(edit(&s,i,&x));
        if (x.cents!=NIL) {
            sum[x.key]+=x.qty*x.cents;
            ++count[x.key];
        }
    }
    /* Independent direct oracle. Each nonzero count divides twelve. */
    for (int k=0; k<K; ++k)
        if (count[k]) {
            CHECK(12%count[k]==0);
            twelfths[k]=sum[k]*(12/count[k]);
        }
    size_t off[K+1]={0}, col[N];
    int64_t weights[N], amounts[N]={0}, totals[K];
    int known[K]={0};
    for (int k=0; k<K; ++k) {
        size_t end=off[k];
        for (int g=0; g<s.groups; ++g) {
            Row x=s.dict[g];
            if (x.key==k && x.cents!=NIL) {
                col[end]=g;
                weights[end++]=s.mult[g];
                known[k]+=s.mult[g];
                amounts[g]=(int64_t)x.qty*x.cents;
            }
        }
        off[k+1]=end;
    }
    MeshValue *m=csr(K,s.groups,off,col,weights);
    project(m,K,s.groups,amounts,totals);
    mesh_value_release(m);
    Fraction means[K];
    for (int k=0; k<K; ++k) {
        CHECK(known[k]==count[k] && totals[k]==sum[k]);
        means[k]=(Fraction){known[k]>0,totals[k],known[k]};
    }
    CHECK(means[0].num==2 && means[0].den==2 && means[1].num==1 && means[1].den==1);

    for (int first=0; first<=1; ++first) {
        int ordered[K]={0}, joined=0;
        /* Self-join on the produced averages. Enumerate every match,
         * and sort in reverse input order by average then group key. */
        for (int i=K-1; i>=0; --i) {
            for (int j=0; j<K; ++j) {
                int order, equal;
                CHECK(compare(means[i],means[j],first,&order,&equal));
                int match=count[i] && count[j] ? twelfths[i]==twelfths[j]:UNKNOWN;
                CHECK(equal==match);
                joined+=equal==1;
            }
            int pos=K-1-i;
            while (pos>0) {
                int j=ordered[pos-1], order, equal;
                CHECK(compare(means[i],means[j],first,&order,&equal));
                if (order>0 || (order==0 && i>j))
                    break;
                ordered[pos--]=j;
            }
            ordered[pos]=i;
        }
        CHECK(joined==8);
        const int expected[2][K]={{4,7,5,6,0,1,2,3},{2,3,4,7,5,6,0,1}};
        int distinct=0, present=0;
        for (int r=0; r<K; ++r) {
            int i=ordered[r];
            CHECK(i==expected[first][r]);
            if (r) {
                int order, equal;
                CHECK(compare(means[ordered[r-1]],means[i],first,&order,&equal));
                if (!order)
                    continue;
            }
            ++distinct;
            present+=means[i].present;
        }
        CHECK(distinct==6 && present==5);
    }
    /* Never subtract the products. In particular MIN minus MAX cannot
     * be represented. Failed comparisons leave both outputs untouched. */
    Fraction hi={1,INT64_MAX,1}, lo={1,INT64_MIN,1}, half={1,1,2};
    int order=8, equal=9;
    CHECK(!compare(hi,half,0,&order,&equal) && !compare(half,lo,0,&order,&equal));
    CHECK(!compare(hi,(Fraction){1,0,0},0,&order,&equal));
    CHECK(!compare((Fraction){1,1,-1},means[2],1,&order,&equal));
    CHECK(order==8 && equal==9);
    CHECK(compare(lo,hi,0,&order,&equal) && order<0 && equal==0);
    puts("avg_keys=2/2,1/1 equal=yes distinct=6 nonnull=5 joined=8 null_orders=both overflow=refused");
}

static int plus(int64_t a, int64_t b, int64_t *out)
{
    if ((b>0 && a>INT64_MAX-b) || (b<0 && a<INT64_MIN-b))
        return 0;
    *out=a+b;
    return 1;
}

/* This fixture has one cacheable query. The token is borrowed only
 * during its store's lifetime. An imported age may repeat after reload. */
typedef struct { int present; int64_t amount; } Basis;
typedef struct {
    const Store *owner;
    uint64_t incarnation;
    int version;
    Basis basis;
} Cached;

static Cached prepare(const Store *s)
{
    Cached c={s,s->incarnation,s->age,{0,0}};
    for (int g=0; g<s->groups; ++g) {
        Row x=s->dict[g];
        if (selected(x) && x.cents!=NIL) {
            c.basis.present+=s->mult[g];
            c.basis.amount+=(int64_t)x.cents*x.qty*s->mult[g];
        }
    }
    return c;
}

static int fetch(const Store *s, Cached c, Basis *out)
{
    if (c.owner!=s || c.incarnation!=s->incarnation || c.version!=s->age)
        return 0;
    *out=c.basis;
    return 1;
}

static void same_age_restore(void)
{
    Store a={0}, b={0};
    CHECK(edit(&a,0,&(Row){1,1,3,1,0}) && edit(&b,0,&(Row){1,1,5,1,0}));
    Cached old=prepare(&a);
    Basis v={9,99};
    CHECK(!fetch(&b,old,&v) && v.present==9 && v.amount==99);
    FILE *f=tmpfile();
    CHECK(f);
    save(f,&b);
    rewind(f);
    CHECK(restore(f,&a) && a.age==old.version && !fetch(&a,old,&v) && v.present==9 && v.amount==99);
    CHECK(fetch(&a,prepare(&a),&v) && v.present==1 && v.amount==5 && at(&a,0).cents==5);
    CHECK(!fclose(f));
    puts("same_age_reload=invalidated rebuilt=5");
}

/* A valid cache hit on NULL differs from both a stale token and a
 * known zero. Exercise all three through edits and equal-age restore. */
static void cached_tax(void)
{
    Store s={0};
    Row missing={1,1,NIL,1,0}, zero={1,1,0,1,0};
    Basis b;
    CHECK(fetch(&s,prepare(&s),&b) && !b.present && !taxed(b.amount,b.present,875).present);
    CHECK(edit(&s,0,&missing));
    Cached old=prepare(&s);
    CHECK(fetch(&s,old,&b) && !b.present && !taxed(b.amount,b.present,875).present);
    CHECK(edit(&s,0,&zero) && !fetch(&s,old,&b));
    CHECK(edit(&s,1,&zero) && fetch(&s,prepare(&s),&b) && b.present==2);
    Money m=taxed(b.amount,b.present,875);
    CHECK(m.present && !m.numerator);
    CHECK(edit(&s,0,NULL) && fetch(&s,prepare(&s),&b) && b.present==1 && !b.amount);
    old=prepare(&s);
    Store other={0};
    CHECK(edit(&other,0,&missing) && edit(&other,1,&missing) &&
          edit(&other,0,NULL) && edit(&other,1,&missing) && other.age==s.age);
    FILE *f=tmpfile();
    CHECK(f);
    save(f,&other);
    rewind(f);
    CHECK(restore(f,&s) && !fclose(f) && !fetch(&s,old,&b) && b.present==1);
    CHECK(fetch(&s,prepare(&s),&b) && !b.present && !taxed(b.amount,b.present,875).present);
    puts("cached_tax=empty_NULL missing_NULL known_zero=0 counts=2,1 reload=NULL");
}

static void mutations(Store *s)
{
    Store before=*s;
    Cached cached=prepare(s);
    Basis out;
    CHECK(fetch(s,cached,&out) && out.present==5 && out.amount==10);
    int singleton=s->ref[0];
    CHECK(singleton==s->ref[4] && s->mult[singleton]==2);
    Row x=at(s,0);
    /* ID=0 distinguishes two payload-equal rows. */
    int selected_ids=0;
    for (int id=0; id<s->slots; ++id)
        if (s->ref[id]==singleton && id==0)
            ++selected_ids;
    CHECK(selected_ids==1 && selected_ids!=s->mult[singleton]);
    x.cents=17;
    CHECK(edit(s,0,&x) && !fetch(s,cached,&out) && out.present==5 && out.amount==10 && s->ref[4]!=s->ref[0]);
    invariant(s);
    CHECK(fetch(s,prepare(s),&out) && out.present==5 && out.amount==-4);
    CHECK(at(s,4).cents==3 && at(s,0).cents==17 && s->mult[singleton]==1);
    CHECK(edit(s,4,&x) && s->ref[0]==s->ref[4]);
    CHECK(edit(s,8,&x) && edit(s,4,NULL));
    distinct_keys(s);
    invariant(s);
    FILE *f=tmpfile();
    CHECK(f);
    save(f,s);
    rewind(f);
    Store t={0};
    CHECK(restore(f,&t) && t.slots==s->slots && t.age==s->age);
    CHECK(!fclose(f));
    for (int i=0; i<t.slots; ++i) {
        CHECK((s->ref[i]<0)==(t.ref[i]<0));
        if (s->ref[i]>=0)
            CHECK(same(at(s,i),at(&t,i)));
    }
    CHECK(fetch(&t,prepare(&t),&out) && out.present==5 && out.amount==-18);
    Store stable=t;
    f=tmpfile();
    CHECK(f && fputs("AN1,2,9\n#\n",f)>=0);
    rewind(f);
    CHECK(!restore(f,&t) && !fclose(f));
    CHECK(!edit(&t,4,NULL) && !edit(&t,100,&x) && !memcmp(&stable,&t,sizeof t));
    CHECK(edit(&t,0,NULL) && at(&t,8).cents==17);
    CHECK(edit(&t,8,NULL));
    invariant(&t);
    /* Rebuild the extreme after removing the last occurrence. */
    Stats left={0};
    for (int i=0; i<t.slots; ++i)
        if (t.ref[i]>=0 && selected(at(&t,i)))
            add(&left,at(&t,i),1);
    CHECK(left.lo==5 && left.hi==6);
    Stats rebuilt={0};
    for (int g=0; g<t.groups; ++g)
        if (t.mult[g] && selected(t.dict[g]))
            add(&rebuilt,t.dict[g],t.mult[g]);
    CHECK(rebuilt.lo==left.lo && rebuilt.hi==left.hi && rebuilt.known==left.known);
    *s=before;
    puts("identity_split=pass merged=pass edits=pass reload=pass deleted_min_rebuilt=5");
}

static void activity(const char *path)
{
    FILE *f=fopen(path,"rb");
    char line[128];
    CHECK(f && fgets(line,sizeof line,f) && !strcmp(line,"project,lines\n"));
    Store s={0};
    int64_t plain[7]={0};
    while (fgets(line,sizeof line,f)) {
        const char *p=line;
        Row x={0,1,0,1,0};
        CHECK(field(&p,0,',',&x.key) && field(&p,0,'\n',&x.cents) && !*p);
        CHECK(x.key>=0 && x.key<7 && x.cents>=0 && edit(&s,s.slots,&x));
        plain[x.key]+=x.cents;
    }
    CHECK(!ferror(f) && !fclose(f) && s.slots==352 && s.groups==260);
    invariant(&s);
    size_t off[8]={0}, col[CAP];
    int64_t weight[CAP], data[CAP], sums[7], total=0;
    for (int k=0; k<7; ++k) {
        size_t i=off[k];
        for (int g=0; g<s.groups; ++g)
            if (s.dict[g].key==k) {
                col[i]=g;
                weight[i++]=s.mult[g];
                data[g]=s.dict[g].cents;
            }
        off[k+1]=i;
    }
    MeshValue *w=csr(7,s.groups,off,col,weight);
    project(w,7,s.groups,data,sums);
    mesh_value_release(w);
    for (int k=0; k<7; ++k) {
        CHECK(sums[k]==plain[k]);
        total+=sums[k];
    }
    CHECK(total==38992);
    printf("activity rows=%d groups=%d exact_line_total=%" PRId64 "\n",s.slots,s.groups,total);
}

int main(int argc, char **argv)
{
    CHECK(argc==3);
    start();
    Store s={0};
    Row raw[CAP];
    FILE *f=fopen(argv[1],"rb");
    char line[128];
    CHECK(f && fgets(line,sizeof line,f) && !strcmp(line,"key,units,price,active,day\n"));
    while (fgets(line,sizeof line,f)) {
        Row x;
        CHECK(parse(line,&x) && s.slots<CAP);
        raw[s.slots]=x;
        CHECK(edit(&s,s.slots,&x));
    }
    CHECK(!ferror(f) && !fclose(f) && s.slots==8 && s.groups==6);
    invariant(&s);
    Row x;
    CHECK(parse("\"1\",-2,-0.05,1,-1\n",&x) && x.cents==-5);
    CHECK(!parse("1,1,0.333,1,0\n",&x) && !parse("1,1,9223372036854775808.00,1,0\n",&x));
    CHECK(!parse("-1,1,1.00,1,0\n",&x) && !parse("1,,1.00,1,0\n",&x));
    CHECK(!parse("1,1,1.00,1,\n",&x) && !parse("1,1,1.00,2,0\n",&x));
    Stats empty={0};
    CHECK(empty.rows==0 && !empty.known);
    add(&empty,(Row){1,1,NIL,1,0},1);
    CHECK(empty.rows==1 && !empty.known);
    add(&empty,(Row){1,1,0,1,0},1);
    CHECK(empty.known==1 && empty.total==0);
    CHECK(sql_and(UNKNOWN,0)==0 && sql_or(UNKNOWN,1)==1 && sql_not(UNKNOWN)==UNKNOWN);
    for (int a=UNKNOWN; a<=1; ++a)
        for (int b=UNKNOWN; b<=1; ++b) {
            CHECK(sql_and(a,b)==((int[3][3]){{-1,0,-1},{0,0,0},{-1,0,1}})[a+1][b+1]);
            CHECK(sql_or(a,b)==((int[3][3]){{-1,-1,1},{-1,0,1},{1,1,1}})[a+1][b+1]);
        }
    int64_t v=99;
    CHECK(!plus(INT64_MAX,1,&v) && !plus(INT64_MIN,-1,&v) && v==99);
    CHECK(plus(-3,7,&v) && v==4);
    for (int i=0; i<s.slots; ++i)
        CHECK(same(raw[i],at(&s,i)));
    report(&s,raw);
    taxes(&s,raw);
    nullable_tax();
    distinct_keys(&s);
    tied_limit();
    fractions();
    mutations(&s);
    same_age_restore();
    cached_tax();
    activity(argv[2]);
    Store unique={0};
    for (int i=0; i<CAP; ++i) {
        Row row={i,1,0,1,0};
        CHECK(edit(&unique,i,&row));
    }
    invariant(&unique);
    CHECK(unique.groups==CAP && !edit(&unique,CAP,&x));
    puts("unique=512 ratio=1 capacity=refused invalid_csv=refused overflow=refused tied_limit=pass");
    finish();
    return 0;
}
