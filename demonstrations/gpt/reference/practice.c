/* Fixed experiments only. Timed application studies have separate gates. */
#include "practice.h"

void open_phase(void)
{
    start_meter();
    tiles_register();
    meter.registration=mesh_context_usage(meter.ctx).live_bytes-meter.baseline;
    memset(refine_counts,0,sizeof refine_counts);
}

void close_phase(void)
{
    size_t direct=0,wide=0,exact=0;
    for (int i=0; i<3; ++i) {
        direct+=refine_counts[i].direct;
        wide+=refine_counts[i].wider;
        exact+=refine_counts[i].exact;
        CHECK(!refine_counts[i].refused);
    }
    printf("gpt.schedule.contract.v1 calls=%zu direct=%zu wider=%zu exact=%zu\n",
           meter.tiles,direct,wide,exact);
    stop_meter();
}

void print_work(Engine *e)
{
    Work q=usage(e);
    CHECK(!q.lifts && !q.oracle_edges && q.compiles<=q.calls);
    printf("compact windows=%zu tokens=%zu scores=%zu projections=%zu calls=%zu "
           "plans=%zu reuse=%zu weight_imports=%zu engine_bytes=%zu lifts=%zu\n",
           q.windows,q.tokens,q.scores,q.projections,q.calls,q.compiles,
           q.calls-q.compiles,q.imports,q.reserved,q.lifts);
}

/* Deliberately land exactly at a binary32 midpoint through each public
 * tile. These enclosures cannot be certified by endpoint agreement. */
void check_refinement(void)
{
    open_phase();
    refine_checks();
    double w[1024]={0}, x[F]={0};
    Cell points[F];
    for (int a=0; a<4; ++a) {
        w[a*256]=4;
        x[16*a]=x[K+16*a]=1;
    }
    x[K+1]=1;
    w[1]=0x1p-22;
    MeshValue *a=tile_weights(CAUSAL_ROW,1,w);
    tile_points(points,x,2*K);
    MeshBlob b=tile_execute(CAUSAL_ROW,1,a,points);
    Cell y=((const Cell *)b.data)[K+AXES];
    MeshInterval box=score_box(y.lo,y.hi);
    CHECK(!fits_cell(box) && refine_score(x,x+K,w,box)==1);
    mesh_blob_release(meter.ctx,&b);
    mesh_value_release(a);
    memset(w,0,sizeof w);
    memset(x,0,sizeof x);
    w[0]=w[128]=w[416]=1;
    w[544]=0x1p-24;
    x[0]=1;
    tile_points(points,x,F);
    for (int down=0; down<2; ++down) {
        Operation op=down ? DOWN_MAP:UP_MAP;
        a=tile_weights(op,2,w);
        b=tile_execute(op,2,a,points);
        y=((const Cell *)b.data)[2*MID];
        box=(MeshInterval){y.lo,y.hi};
        CHECK(!fits_cell(box) && refine_map(down,w,x,0,box)==1);
        mesh_blob_release(meter.ctx,&b);
        mesh_value_release(a);
    }
    for (int i=0; i<3; ++i)
        CHECK(refine_counts[i].exact==1);
    puts("score,up,down midpoint=even wider,sticky,subnormal,cancellation,refusal=pass");
    close_phase();
}

/* Count addresses over the planned study without taking an optimizer
 * step. Check the incremental scheduler against direct division. */
static void addresses(unsigned n)
{
    unsigned per=(n-1)/1024, step=0, epoch=0, cursor=0;
    uint64_t targets=0, edges=0;
    CHECK(per==980 && (n-1)%1024==333);
    for (; step<8192; ++step) {
        CHECK(epoch==step/per && cursor==step%per*1024);
        for (unsigned b=0; b<4; ++b) {
            unsigned first=cursor+T*b;
            CHECK(first==targets%(per*1024) && first+T<n);
            targets+=T;
            edges+=T*(T+1)/2;
        }
        cursor+=1024;
        if (n-1-cursor<1024) {
            ++epoch;
            cursor=0;
        }
    }
    CHECK(epoch==8 && cursor==360448 && targets==8388608 && edges==1077936128);
    printf("address_only steps=%u epoch=%u cursor=%u targets=%llu scores=%llu,%llu\n",
           step,epoch,cursor,(unsigned long long)targets,(unsigned long long)edges,
           (unsigned long long)(9*edges));
}

int main(int argc, char **argv)
{
    CHECK(argc>=3 && argc<=5);
    if (!strcmp(argv[1],"restore")) {
        CHECK(argc==3);
        FILE *in=fopen(argv[2],"rb");
        CHECK(in);
        restart_case(EXPANDED,in);
        restart_case(COMBINED,in);
        CHECK(fgetc(in)==EOF && !ferror(in) && !fclose(in));
        return 0;
    }
    Byte scene[SCENE];
    read_input(argv[2],scene,SCENE);
    if (!strcmp(argv[1],"pairs")) {
        CHECK(argc==3);
        addresses(1003854);
        check_refinement();
        exercise(EXPANDED,scene);
        exercise(COMBINED,scene);
        controls(EXPANDED,scene);
        controls(COMBINED,scene);
        return 0;
    }
    CHECK(!strcmp(argv[1],"batch") && argc>=4);
    const unsigned n=argc==5 ? 1115394:SCENE, split=argc==5 ? 1003854:SPLIT;
    Byte *data=space(n,1);
    if (argc==5) {
        read_input(argv[4],data,n);
        CHECK(!memcmp(data,scene,SPLIT) && !memcmp(data+split,scene+SPLIT,SCENE-SPLIT));
    } else {
        memcpy(data,scene,SCENE);
    }
    printf("input=%u split=%u per_pass=%u tail=%u\n",n,split,(split-1)/1024,(split-1)%1024);
    FILE *out=fopen(argv[3],"wbx");
    CHECK(out);
    context_case(EXPANDED,data,n,split,out);
    context_case(COMBINED,data,n,split,out);
    CHECK(!fclose(out));
    free(data);
    return 0;
}
