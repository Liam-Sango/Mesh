/* Retail320 uses no array indexed by 320 million IDs. All charges for
 * payloads, memberships, edits and execution scratch are separate. */
#include "support.h"

enum { PAIRS=50000, GROUPS=2*PAIRS, ROUNDS=6400, ROWS=PAIRS*ROUNDS,
       BINS=500, CLASSES=160, QUERIES=256, EDITS=10000 };
typedef int64_t I;
typedef struct {
    I day,region,category,item,qty,cents,bps,band;
} Row;
typedef struct {
    I day,code,category,item,qty,cents,bps,count;
} Group;
typedef struct { uint32_t id,to; } Edit;
typedef struct {
    I n[BINS],gross[BINS],net[BINS],squares[BINS],bands[CLASSES];
} Answer;
_Static_assert(sizeof(Row)==64 && sizeof(Group)==64 && sizeof(Edit)==8,"layout");

static int owner(int id)
{
    CHECK(id>=0 && id<ROWS);
    return 2*(id%PAIRS)+(id/PAIRS>=1600);
}

static Row payload(int g)
{
    return (Row){g%400-20,g%20,g/20%25,g,g%7+1,100+g%400,100*(g%9),g/20%8};
}

static Row decode(Group a)
{
    return (Row){a.day,a.code/8,a.category,a.item,a.qty,a.cents,a.bps,a.code%8};
}

static void build(Group *table)
{
    I mass=0;
    Row *dict=alloc_n(GROUPS,sizeof *dict);
    for (int g=0; g<GROUPS; ++g) {
        Row x=payload(g);
        dict[g]=x;
        CHECK(x.region>=0 && x.region<20 && x.band>=0 && x.band<8);
        table[g]=(Group){x.day,8*x.region+x.band,x.category,x.item,x.qty,
                          x.cents,x.bps,g%2 ? 4800:1600};
        Row y=decode(table[g]);
        CHECK(!memcmp(&y,dict+g,sizeof y) && y.item==g);
        mass+=table[g].count;
    }
    CHECK(mass==ROWS);
    printf("transactions=%d groups=%d logical_bytes=%" PRId64
           " dictionary=%zu counted_packed=%zu payload_ratio=%d\n",
           ROWS,GROUPS,(I)ROWS*64,GROUPS*sizeof(Row),GROUPS*sizeof(Group),ROWS/GROUPS);
    free(dict);
}

/* Independent ungrouped stream: four consecutive 1,600-round epochs,
 * first the even items, then three epochs of odd items. Visit each ID. */
static void scan(Answer *z)
{
    int id=0;
    for (int pass=0; pass<4; ++pass)
        for (int r=0; r<1600; ++r)
            for (int g=pass!=0; g<GROUPS; g+=2,++id) {
                CHECK(owner(id)==g);
                int ordinal=id/PAIRS-(g%2 ? 1600:0);
                CHECK(ordinal>=0 && ordinal<(g%2 ? 4800:1600));
                CHECK((ordinal+(g%2 ? 1600:0))*PAIRS+g/2==id);
                int region=g%20, cat=(g%500)/20;
                z->bands[8*region+g%160/20]++;
                if (g%400<20 || g%400>=385)
                    continue;
                int k=region*25+cat;
                I price=100+g%400, amount=price*(1+g%7);
                z->n[k]++;
                z->gross[k]+=amount;
                z->net[k]+=amount*100*(100-g%9);
                z->squares[k]+=price*price*(1+g%7)*(1+g%7);
            }
    CHECK(id==ROWS);
}

static I gross(Group a) { return a.qty*a.cents; }
static I net(Group a) { return gross(a)*(10000-a.bps); }
static int bin(Group a)
{
    return a.day>=0 && a.day<365 ? (int)((a.code/8)*25+a.category) : -1;
}

/* Build the sparse relation in two stable passes. No dense incidence
 * matrix is needed and the stored columns of each row increase. */
static MeshValue *incidence(const Group *a, int groups, int by_band)
{
    size_t off[BINS+1]={0}, next[BINS];
    size_t *col=alloc_n(groups,sizeof *col);
    I *data=alloc_n(groups,sizeof *data);
    int n=by_band ? CLASSES:BINS;
    for (int i=0; i<groups; ++i) {
        int k=by_band ? (int)a[i].code:bin(a[i]);
        if (k>=0 && a[i].count)
            off[k+1]++;
    }
    for (int k=0; k<n; ++k) {
        next[k]=off[k];
        off[k+1]+=off[k];
    }
    for (int i=0; i<groups; ++i) {
        int k=by_band ? (int)a[i].code:bin(a[i]);
        if (k>=0 && a[i].count) {
            size_t j=next[k]++;
            col[j]=i;
            data[j]=a[i].count;
        }
    }
    MeshValue *v=csr(n,groups,off,col,data);
    free(data);
    free(col);
    printf("incidence=%dx%d nnz=%zu\n",n,groups,off[n]);
    return v;
}

static void calculate(const Group *a, int groups, Answer *z)
{
    I *x=alloc_n(groups,sizeof *x);
    MeshValue *map=incidence(a,groups,0), *bands=incidence(a,groups,1);
    for (int i=0; i<groups; ++i)
        x[i]=1;
    project(map,BINS,groups,x,z->n);
    project(bands,CLASSES,groups,x,z->bands);
    for (int i=0; i<groups; ++i)
        x[i]=gross(a[i]);
    project(map,BINS,groups,x,z->gross);
    for (int i=0; i<groups; ++i)
        x[i]=gross(a[i])*gross(a[i]);
    project(map,BINS,groups,x,z->squares);
    for (int i=0; i<groups; ++i)
        x[i]=net(a[i]);
    project(map,BINS,groups,x,z->net);
    free(x);
    mesh_value_release(map);
    mesh_value_release(bands);
}

static MeshPlan *compile(MeshValue *m, MeshValue *x)
{
    MeshGraph *graph=NULL;
    MeshNodeId nodes[2], result;
    OK(mesh_graph_create(ctx,&graph));
    for (int i=0; i<2; ++i)
        OK(mesh_graph_input(graph,i,nodes+i));
    MeshRequest req={"linear.apply",NULL,0};
    OK(mesh_graph_add(graph,&req,nodes,2,&result));
    OK(mesh_graph_set_outputs(graph,&result,1));
    MeshPlan *plan=NULL;
    OK(mesh_plan_compile(ctx,graph,(const MeshValue *[]){m,x},2,NULL,&plan));
    mesh_graph_release(graph);
    MeshBlob blob={0};
    OK(mesh_plan_explain(ctx,plan,&blob));
    char *text=alloc_n(blob.size+1,1);
    memcpy(text,blob.data,blob.size);
    CHECK(strstr(text,"S21.csr.apply.v1"));
    free(text);
    mesh_blob_release(ctx,&blob);
    return plan;
}

/* The host carries the validity tag through dense readout. Gross, AVG,
 * second raw moment and net share one tag because M04 is non-null. */
typedef struct {
    int key, present;
    I n, gross, squares, net;
} Summary;

static int emit(const Answer *z, const I *out, int dense, Summary *rows)
{
    int n=0;
    for (int k=0; k<BINS; ++k)
        if (dense || z->n[k])
            rows[n++]=(Summary){k,z->n[k]>0,z->n[k],z->gross[k],z->squares[k],out[k]};
    return n;
}

/* Compare each ordered row to the independent occurrence stream. The
 * two ratios retain their exact numerators and common positive count. */
static void check_rows(const Answer *z, const I *out, const Answer *direct, int p, int dense)
{
    Summary rows[BINS];
    int n=emit(z,out,dense,rows), i=0;
    for (int k=0; k<BINS; ++k) {
        if (!dense && !direct->n[k])
            continue;
        CHECK(i<n);
        Summary r=rows[i++];
        CHECK(r.key==k && r.n==direct->n[k] && r.present==(direct->n[k]>0));
        if (r.present) {
            CHECK(r.gross==direct->gross[k] && r.squares==direct->squares[k]);
            CHECK(r.net==direct->net[k]-p*direct->gross[k]);
        } else
            CHECK(dense && !r.gross && !r.squares && !r.net);
    }
    CHECK(i==n);
}

/* Store each nonzero independently. Even a live bin can have zero
 * discount. Empty bins have equal consecutive row offsets. */
static void queries(const Group *a, int groups, const Answer *z, const Answer *direct)
{
    size_t off[BINS+1]={0}, col[2*BINS], nnz=0;
    I entries[2*BINS], out[BINS], expected[BINS];
    int empty=0, zero=0;
    for (int k=0; k<BINS; ++k) {
        I intercept=z->net[k]-10000*z->gross[k];
        if (intercept) {
            col[nnz]=0;
            entries[nnz++]=intercept;
        }
        if (z->gross[k]) {
            col[nnz]=1;
            entries[nnz++]=z->gross[k];
        }
        off[k+1]=nnz;
        if (!z->n[k]) {
            CHECK(off[k]==off[k+1]);
            ++empty;
        } else if (!intercept)
            ++zero;
    }
    if (groups==GROUPS)
        CHECK(nnz==2*BINS && !empty && !zero);
    if (groups==100)
        CHECK(nnz==151 && empty==420 && zero==9);
    MeshValue *m=csr(BINS,2,off,col,entries);
    MeshValue *sample=vector(2,(I[]){1,10000});
    MeshPlan *plan=compile(m,sample);
    mesh_value_release(sample);
    I total=0;
    for (int p=0; p<QUERIES; ++p) {
        I input[]={1,10000-p};
        MeshValue *x=vector(2,input), *v=NULL;
        OK(mesh_plan_run(ctx,plan,(const MeshValue *[]){m,x},2,&v,1));
        unpack(v,BINS,out);
        mesh_value_release(x);
        memset(expected,0,sizeof expected);
        I band=0, rolled=0;
        for (int g=0; g<groups; ++g) {
            I b=a[g].code;
            band+=a[g].count*(b/8+1)*(p+b%8);
            int k=bin(a[g]);
            if (k>=0)
                expected[k]+=a[g].count*gross(a[g])*(10000-a[g].bps-p);
        }
        for (int b=0; b<CLASSES; ++b)
            rolled+=z->bands[b]*(b/8+1)*(p+b%8);
        CHECK(band==rolled);
        for (int k=0; k<BINS; ++k) {
            CHECK(out[k]==expected[k]);
            CHECK(out[k]==direct->net[k]-p*direct->gross[k]);
        }
        check_rows(z,out,direct,p,0);
        check_rows(z,out,direct,p,1);
        if (p==QUERIES-1) {
            project(m,BINS,2,input,expected);
            CHECK(!memcmp(expected,out,sizeof out));
            for (int k=0; k<BINS; ++k)
                total+=out[k];
        }
    }
    /* Incompatible input and output shape. A failed binding publishes
     * nothing. Recompile for the new predicate, then check its answer. */
    MeshValue *new_x=vector(1,(I[]){7}), *v=NULL;
    MeshValue *new_m=csr(1,1,(size_t[]){0,1},(size_t[]){0},(I[]){6});
    CHECK(mesh_plan_run(ctx,plan,(const MeshValue *[]){new_m,new_x},2,&v,1)==MESH_STALE_PLAN);
    CHECK(!v);
    mesh_plan_release(plan);
    plan=compile(new_m,new_x);
    OK(mesh_plan_run(ctx,plan,(const MeshValue *[]){new_m,new_x},2,&v,1));
    unpack(v,1,out);
    CHECK(out[0]==42);
    mesh_plan_release(plan);
    mesh_value_release(new_x);
    mesh_value_release(new_m);
    mesh_value_release(m);
    printf("S21_plan_runs=256 stale=recompiled nnz=%zu empty=%d zero_intercepts=%d"
           " dense=%d sql=%d last_net=%" PRId64 " band_classes=%d adaptive_verified=256\n",
           nnz,empty,zero,BINS*QUERIES,(BINS-empty)*QUERIES,total,CLASSES);
}

/* A separate tariff family on the same year and snapshot. Each unit
 * earns p(p+1) cents against the line's original gross cost. The two
 * output rows calculate the value and its formal derivative. */
static void scenarios(const Group *a, const Answer *z)
{
    I q=0,c=0;
    for (int k=0; k<BINS; ++k)
        c+=z->gross[k];
    for (int g=0; g<GROUPS; ++g)
        if (bin(a[g])>=0)
            q+=a[g].count*a[g].qty;
    MeshValue *m=csr(2,3,(size_t[]){0,2,3},(size_t[]){0,1,2},(I[]){q,-c,q});
    I out[2], sum=0, derivative=0;
    for (I p=0; p<1000; ++p) {
        I expected=0, tangent=0;
        for (int g=0; g<GROUPS; ++g) {
            if (g%400<20 || g%400>=385)
                continue;
            I units=(1+g%7)*(I)(g%2 ? 4800:1600);
            expected+=units*(p*p+p-(100+g%400));
            tangent+=units*(2*p+1);
        }
        project(m,2,3,(I[]){p*(p+1),1,2*p+1},out);
        CHECK(out[0]==expected && out[1]==tangent);
        sum+=out[0];
        derivative+=out[1];
    }
    mesh_value_release(m);
    printf("retail_settings=1000 units=%" PRId64 " cost=%" PRId64
           " value_sum=%" PRId64 " derivative_sum=%" PRId64 "\n",q,c,sum,derivative);
}

static int lookup(int id, const Edit *changes, int n)
{
    int lo=0,hi=n;
    while (lo<hi) {
        int mid=(lo+hi)/2;
        if (changes[mid].id<(uint32_t)id)
            lo=mid+1;
        else
            hi=mid;
    }
    return lo<n && changes[lo].id==(uint32_t)id ? (int)changes[lo].to : owner(id);
}

static void move(Answer *z, Group a, int sign)
{
    z->bands[a.code]+=sign;
    int k=bin(a);
    if (k<0)
        return;
    z->n[k]+=sign;
    z->gross[k]+=sign*gross(a);
    z->net[k]+=sign*net(a);
    z->squares[k]+=sign*gross(a)*gross(a);
}

static void correct(Group *a, Answer *z)
{
    Edit *log=alloc_n(EDITS,sizeof *log);
    /* Maintain all statistics. An independent recount of every net
     * revenue bin uses all 100,000 payloads after each individual edit. */
    I *charge=alloc_n(GROUPS,sizeof *charge);
    int *key=alloc_n(GROUPS,sizeof *key);
    for (int i=0; i<GROUPS; ++i) {
        int j=payload(i).day;
        key[i]=j>=0 && j<365 ? i%20*25+(i%500)/20:BINS;
        charge[i]=(I)(1+i%7)*(100+i%400)*(10000-100*(i%9));
    }
    for (int i=0; i<EDITS; ++i) {
        int id=i*31997, from=lookup(id,log,i), to=(from+1)%GROUPS;
        CHECK(from==owner(id) && a[from].count>0);
        log[i]=(Edit){(uint32_t)id,(uint32_t)to};
        --a[from].count;
        ++a[to].count;
        move(z,a[from],-1);
        move(z,a[to],1);
        CHECK(lookup(id,log,i+1)==to);
        I sums[BINS+1]={0};
        for (int j=0; j<GROUPS; ++j)
            sums[key[j]]+=charge[j]*a[j].count;
        CHECK(!memcmp(sums,z->net,sizeof z->net));
    }
    /* An independent replay of membership over the entire logical
     * stream checks that the final dictionary counts match the edits. */
    I *counts=alloc_n(GROUPS,sizeof *counts);
    int next=0;
    for (int id=0; id<ROWS; ++id) {
        int g=owner(id);
        if (next<EDITS && id==next*31997) {
            g=(g+1)%GROUPS;
            ++next;
        }
        ++counts[g];
    }
    CHECK(next==EDITS);
    for (int g=0; g<GROUPS; ++g)
        CHECK(a[g].count==counts[g]);
    for (int i=0; i<EDITS; ++i)
        CHECK(lookup(i*31997,log,EDITS)==(owner(i*31997)+1)%GROUPS);
    CHECK(lookup(1,log,EDITS)==owner(1));
    Answer rebuilt={0};
    calculate(a,GROUPS,&rebuilt);
    CHECK(!memcmp(z,&rebuilt,sizeof *z));
    printf("updates=%d revenue_rechecks=%d membership_scan=%d all_final_bins=equal edit_bytes=%zu\n",
           EDITS,EDITS*BINS,ROWS,EDITS*sizeof *log);
    free(counts);
    free(key);
    free(charge);
    free(log);
}

/* T8 at fixed N and G=100. Materialize the ordinary ID directory.
 * The direct oracle visits each raw occurrence in cyclic order and
 * derives eligibility, keys and amounts independently of the CSR. */
static void sparse_year(void)
{
    enum { G=100, N=3200000 };
    Group a[G]={0};
    Answer direct={0}, z={0};
    uint32_t *slot=alloc_n(N,sizeof *slot);
    for (int g=0; g<G; ++g) {
        Row x=payload(g);
        a[g]=(Group){x.day,8*x.region+x.band,x.category,x.item,x.qty,x.cents,x.bps,0};
    }
    for (int i=0; i<N; ++i) {
        int g=i%G;
        slot[i]=g;
        int region=g%20, category=g/20;
        ++direct.bands[8*region+category];
        if (g<20)
            continue;
        int k=region*25+category;
        I amount=(100+g)*(1+g%7);
        ++direct.n[k];
        direct.gross[k]+=amount;
        direct.squares[k]+=amount*amount;
        direct.net[k]+=amount*100*(100-g%9);
    }
    for (int i=0; i<N; ++i) {
        CHECK(slot[i]<G);
        Row found=decode(a[slot[i]]), expected=payload(i%G);
        CHECK(!memcmp(&found,&expected,sizeof found));
        ++a[slot[i]].count;
    }
    for (int g=0; g<G; ++g)
        CHECK(a[g].count==N/G);
    printf("T8 rows=%d groups=%d directory_bytes=%zu\n",N,G,N*sizeof *slot);
    calculate(a,G,&z);
    CHECK(!memcmp(&direct,&z,sizeof z));
    queries(a,G,&z,&direct);
    free(slot);
}

int main(void)
{
    start();
    Group *a=alloc_n(GROUPS,sizeof *a);
    build(a);
    Answer direct={0}, z={0};
    scan(&direct);
    calculate(a,GROUPS,&z);
    CHECK(!memcmp(&direct,&z,sizeof z));
    I mass=0;
    for (int k=0; k<CLASSES; ++k) {
        CHECK(z.bands[k]>0);
        mass+=z.bands[k];
    }
    CHECK(mass==ROWS);
    printf("year=2025 first_group_net=%" PRId64 " avg_gross=%" PRId64 "/%" PRId64
           " second_raw=%" PRId64 "/%" PRId64 "\n",
           z.net[0],z.gross[0],z.n[0],z.squares[0],z.n[0]);
    /* Join S21 group totals against one tariff per region-category. */
    I left[2*BINS], right[2*BINS], fees[4], check=0;
    for (int k=0; k<BINS; ++k) {
        left[k]=z.n[k];
        left[BINS+k]=z.net[k];
        right[2*k]=1;
        right[2*k+1]=2+k%3;
        check+=(2+k%3)*direct.net[k];
    }
    join_counts(BINS,left,right,fees);
    I n=0, rate=0, net_sum=0;
    for (int k=0; k<BINS; ++k) {
        n+=direct.n[k];
        rate+=direct.n[k]*(2+k%3);
        net_sum+=direct.net[k];
    }
    CHECK(fees[0]==n && fees[1]==rate && fees[2]==net_sum && fees[3]==check);
    printf("S21_to_S14 records=%" PRId64 " tariff_numerator=%" PRId64 "\n",fees[0],fees[3]);
    queries(a,GROUPS,&z,&direct);
    scenarios(a,&z);
    correct(a,&z);
    free(a);
    sparse_year();
    finish();
    return 0;
}
