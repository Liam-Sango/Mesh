#include "support.h"

MeshContext *ctx;
static size_t baseline, applies, entries;

void start(void)
{
    MeshConfig c=mesh_config_default();
    c.budget.live_bytes=256u<<20;
    c.budget.output_bytes=128u<<20;
    c.budget.work_units=UINT64_C(1000000000000000);
    OK(mesh_context_create(&c,&ctx));
    baseline=mesh_context_usage(ctx).live_bytes;
}

void finish(void)
{
    MeshAccounting a=mesh_context_usage(ctx);
    CHECK(a.live_bytes==baseline);
    OK(mesh_context_destroy(ctx));
    printf("S21_pins=%zu readouts=%zu mesh_peak=%zu emitted=%zu work=%zu restored=yes\n",
           applies,entries,a.peak_bytes,a.emitted_bytes,a.charged_work);
}

void *alloc_n(size_t n, size_t width)
{
    CHECK(width && n && n<=SIZE_MAX/width);
    void *p=calloc(n,width);
    CHECK(p);
    return p;
}

/* Input limbs stay alive until the synchronous import finishes. */
Numbers numbers(size_t n, const int64_t *x)
{
    Numbers a={alloc_n(n,sizeof *a.cells),alloc_n(n,sizeof *a.mag)};
    for (size_t i=0; i<n; ++i) {
        if (!x[i])
            continue;
        uint64_t u=x[i]<0 ? 0-(uint64_t)x[i] : (uint64_t)x[i];
        a.mag[i][0]=(uint32_t)u;
        a.mag[i][1]=(uint32_t)(u>>32);
        a.cells[i].numerator=(MeshIntegerInput){x[i]<0 ? -1:1, 1+(u>UINT32_MAX),a.mag[i]};
    }
    return a;
}

void discard(Numbers a)
{
    free(a.cells);
    free(a.mag);
}

MeshValue *load(const char *format, const void *in, size_t size)
{
    MeshValue *v=NULL;
    OK(mesh_value_import(ctx,format,in,size,&v));
    return v;
}

MeshValue *pinned(const char *id, const char *op, const MeshValue **args,
                  size_t argc, const MeshAttr *attr, size_t count)
{
    MeshRequest req={op,attr,count};
    MeshValue *v=NULL;
    OK(mesh_call_specialist(ctx,id,&req,args,argc,NULL,&v));
    MeshValueInfo info;
    OK(mesh_value_describe(v,&info));
    CHECK(info.guarantee==MESH_PRECISION_EXACT);
    return v;
}

int64_t integer(MeshValue *s)
{
    int64_t x;
    OK(mesh_value_get_i64(ctx,s,&x));
    mesh_value_release(s);
    return x;
}

MeshValue *csr(size_t rows, size_t columns, const size_t *offset,
               const size_t *col, const int64_t *data)
{
    size_t n=offset[rows];
    Numbers a=numbers(n,data);
    MeshCsrInput m={MESH_DOMAIN_Z,rows,columns,n,offset,col,rows+1,n,a.cells,n};
    MeshValue *v=load("linear.csr@1",&m,sizeof m);
    discard(a);
    return v;
}

MeshValue *vector(size_t n, const int64_t *x)
{
    Numbers a=numbers(n,x);
    MeshNumericVectorInput input={MESH_DOMAIN_Z,n,NULL,a.cells};
    MeshValue *v=load("vector.number@1",&input,sizeof input);
    discard(a);
    return v;
}

void unpack(MeshValue *v, size_t rows, int64_t *out)
{
    MeshValueInfo info;
    OK(mesh_value_describe(v,&info));
    CHECK(info.domain==MESH_DOMAIN_Z && info.guarantee==MESH_PRECISION_EXACT);
    CHECK(!strcmp(info.format_id,"vector.number@1"));
    for (size_t i=0; i<rows; ++i) {
        MeshAttr at={"index",MESH_ATTR_U64,{.u64=i}};
        out[i]=integer(pinned("mesh.vector.entry.v1","vector.entry",
                               (const MeshValue *[]){v},1,&at,1));
        ++entries;
    }
    mesh_value_release(v);
}

void project(MeshValue *matrix, size_t rows, size_t n, const int64_t *x, int64_t *y)
{
    MeshValue *in=vector(n,x);
    MeshValue *v=pinned("S21.csr.apply.v1","linear.apply",
                        (const MeshValue *[]){matrix,in},2,NULL,0);
    ++applies;
    mesh_value_release(in);
    unpack(v,rows,y);
}

#include <mesh/formats/discrete.h>

/* 2 by keys (counts, totals) times keys by 2. Equal interface labels
 * identify the join keys. One cell per output, no materialized pairs. */
void join_counts(size_t keys, const int64_t *left, const int64_t *right, int64_t out[4])
{
    uint64_t *labels=alloc_n(keys,sizeof *labels);
    for (size_t i=0; i<keys; ++i)
        labels[i]=i+2;
    uint64_t ports[]={0,1};
    Numbers l=numbers(2*keys,left), r=numbers(2*keys,right);
    MeshRelationInput x={MESH_DOMAIN_NAT,2,keys,ports,labels,l.cells};
    MeshRelationInput y={MESH_DOMAIN_NAT,keys,2,labels,ports,r.cells};
    MeshValue *a=load("relation.chain@1",&x,sizeof x);
    MeshValue *b=load("relation.chain@1",&y,sizeof y);
    discard(l);
    discard(r);
    free(labels);
    MeshValue *z=pinned("S14.relation.compose.v1","relation.compose",
                        (const MeshValue *[]){a,b},2,NULL,0);
    for (int i=0; i<4; ++i) {
        MeshAttr at[]={{"row",MESH_ATTR_U64,{.u64=i/2}},
                       {"col",MESH_ATTR_U64,{.u64=i%2}}};
        out[i]=integer(pinned("S14.relation.endpoint.v1","relation.endpoint",
                              (const MeshValue *[]){z},1,at,2));
    }
    mesh_value_release(z);
    mesh_value_release(a);
    mesh_value_release(b);
}
