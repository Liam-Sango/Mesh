/* A two-table join over shop, class and channel, each binary.
 * Select when the shop matches the requested cohort and keep the
 * independent channel factor. The diagrams skip different variables. */
#include "support.h"
#include <mesh/formats/diagrams.h>
#include <mesh/formats/separated.h>

static void cohort(int restrict_shop)
{
    const uint64_t labels[]={1,2,3}, radix[]={2,2,2};
    const size_t arity[]={2,2,2}, order[]={0,2,1};
    int64_t u=restrict_shop ? 0:2;
    int64_t x[]={u,3,1,2,1,4}, y[]={u,u*2,3,6,1,4,1,4};
    const int64_t shop_class[]={2,4,3,6}, class_channel[]={1,4,1,4};
    int64_t direct=0;
    for (int i=0; i<4; ++i)
        for (int j=0; j<4; ++j)
            if (i%2==j/2 && (!restrict_shop || i/2==1))
                direct+=shop_class[i]*class_channel[j];
    CHECK(direct==(restrict_shop ? 45:75));

    Numbers a=numbers(6,x), b=numbers(8,y);
    MeshCpInput cp={MESH_DOMAIN_NAT,labels,radix,3,1,a.cells,6};
    MeshValue *z=load("function.cp@1",&cp,sizeof cp);
    CHECK(integer(pinned("S15.cp.sum.v1","function.sum",
                         (const MeshValue *[]){z},1,NULL,0))==direct);
    mesh_value_release(z);

    const MeshFactorInput factors[]={{3,4,b.cells},{6,4,b.cells+4}};
    MeshFactorGraphInput fg={MESH_DOMAIN_NAT,3,2,3,labels,arity,order,factors};
    z=load("factor.graph@1",&fg,sizeof fg);
    CHECK(integer(pinned("S33.factor_graph.sum.v1","function.sum",
                         (const MeshValue *[]){z},1,NULL,0))==direct);
    mesh_value_release(z);

    const MeshBddNode tree[]={{1,0,1},{1,2,3},{0,4,5}}, tail[]={{2,0,1}};
    MeshAddInput left={MESH_DOMAIN_Z,3,4,3,6,labels,b.cells,tree};
    MeshAddInput right={MESH_DOMAIN_Z,3,2,1,2,labels,b.cells+4,tail};
    MeshValue *l=load("function.add@1",&left,sizeof left);
    MeshValue *r=load("function.add@1",&right,sizeof right);
    z=pinned("S60.add.multiply.v1","function.multiply",(const MeshValue *[]){l,r},2,NULL,0);
    CHECK(integer(pinned("S60.add.sum.v1","function.sum",
                         (const MeshValue *[]){z},1,NULL,0))==direct);
    mesh_value_release(l);
    mesh_value_release(r);
    mesh_value_release(z);
    discard(a);
    discard(b);
    printf("restricted=%d S15=S33=S60=enumerated=%" PRId64 "\n",restrict_shop,direct);
}

static void limit(void)
{
    MeshContext *limited=NULL;
    MeshConfig cfg=mesh_config_default();
    cfg.budget.output_bytes=1;
    OK(mesh_context_create(&cfg,&limited));
    Numbers a=numbers(1,(int64_t[]){42});
    MeshValue *v=NULL;
    OK(mesh_value_import(limited,"scalar.bigint@1",a.cells,sizeof *a.cells,&v));
    int64_t out=7;
    CHECK(mesh_value_get_i64(limited,v,&out)==MESH_BUDGET);
    CHECK(mesh_context_usage(limited).emitted_bytes==0 && out==7);
    mesh_value_release(v);
    discard(a);
    OK(mesh_context_destroy(limited));
    puts("output_cap=1 refused=yes no_publication=yes");
}

int main(void)
{
    start();
    cohort(0);
    cohort(1);
    limit();
    finish();
    return 0;
}
