/* One public v1 extension local to the G5 reference. No private Mesh types.
 * Immutable tiles carry a nominal tape and outward-rounded enclosures. */
#include "tiles.h"
#include <mesh/mesh_extension.h>

static const char format[]="gpt.tile@1";
static const char operation[]="gpt.contract";
static const char implementation[]="gpt.schedule.contract.v1";

typedef enum { WEIGHTS, INPUT, RESULT } Role;
typedef struct { Operation op; Role role; int extent; } Shape;
typedef struct { Shape shape; const Cell *cells; size_t count; } Source;
_Static_assert(sizeof(Cell)==3*sizeof(double), "local payload must have no padding");

/* Extent means number of terms or length of the causal prefix. */
static size_t cells(Shape s)
{
    if ((unsigned)s.role>RESULT || (unsigned)s.op>CAUSAL_ROW || s.extent<1)
        return 0;
    if (s.op==CAUSAL_ROW) {
        if (s.extent>T)
            return 0;
        if (s.role==WEIGHTS)
            return s.extent==1 ? 1024 : 0;
        return s.role==INPUT ? K*(1+s.extent) : K+(AXES+1)*s.extent;
    }
    if (s.extent>MAXR)
        return 0;
    if (s.role==WEIGHTS)
        return 416*s.extent;
    if (s.role==INPUT)
        return s.op==UP_MAP ? D : F;
    return MID*s.extent+(s.op==UP_MAP ? F : D);
}

static size_t visits(Shape s)
{
    /* V1 work unit here is one scalar interval MAC, product or cell
     * transfer. Output initialization and validation are charged separately. */
    if (s.role!=RESULT)
        return cells(s);
    return cells(s)+(s.op==CAUSAL_ROW ? 1024+68*s.extent : 5376*s.extent);
}

static MeshProbe describe(Shape s, MeshMetaWriter *out, MeshEnvelope *env)
{
    size_t n=cells(s);
    MeshValueInfo i={.domain=MESH_DOMAIN_INTERVAL, .guarantee=MESH_PRECISION_ENCLOSED,
                     .bounds_known=true, .coefficient_bits_upper=64};
    if (!n || mesh_meta_set_info(out,&i)!=MESH_OK ||
        mesh_meta_set_u64(out,"tag0",s.op)!=MESH_OK ||
        mesh_meta_set_u64(out,"tag1",s.role)!=MESH_OK ||
        mesh_meta_set_u64(out,"tag2",s.extent)!=MESH_OK)
        return MESH_PROBE_ERROR;
    *env=(MeshEnvelope){.bounded=true, .payload_upper=n*sizeof(Cell),
                       .work_upper=visits(s)+n};
    return MESH_PROBE_MATCH;
}

static int shape(const MeshMeta *m, Shape *s)
{
    uint64_t op, role, extent;
    if (mesh_meta_get_u64(m,"tag0",&op)!=MESH_OK || op>CAUSAL_ROW ||
        mesh_meta_get_u64(m,"tag1",&role)!=MESH_OK || role>RESULT ||
        mesh_meta_get_u64(m,"tag2",&extent)!=MESH_OK || extent>T)
        return 0;
    *s=(Shape){(Operation)op,(Role)role,(int)extent};
    return cells(*s)>0;
}

static MeshProbe import_probe(const void *user, const void *data, size_t bytes,
                              MeshMetaWriter *out, MeshEnvelope *env)
{
    (void)user;
    const Source *in=data;
    if (!in || bytes!=sizeof *in || !in->cells || in->shape.role==RESULT ||
        in->count!=cells(in->shape) || !in->count)
        return MESH_PROBE_INCOMPATIBLE;
    return describe(in->shape,out,env);
}

static MeshApiStatus import_run(const void *user, MeshKernelScope *scope,
                               const void *data, size_t bytes, void *out,
                               size_t cap, size_t *used)
{
    (void)user;
    const Source *in=data;
    if (bytes!=sizeof *in || !in || !in->cells || in->count!=cells(in->shape) ||
        cap!=sizeof(Cell)*in->count)
        return MESH_INVALID;
    MeshApiStatus st=mesh_scope_charge(scope,in->count);
    if (st!=MESH_OK)
        return st;
    memcpy(out,in->cells,cap);
    *used=cap;
    return MESH_OK;
}

static MeshApiStatus validate(const void *user, MeshKernelScope *scope, MeshNativeView v)
{
    (void)user;
    Shape s;
    if (!shape(v.meta,&s) || !v.data || v.bytes!=cells(s)*sizeof(Cell))
        return MESH_INVALID;
    const Cell *x=v.data;
    MeshApiStatus st=mesh_scope_charge(scope,cells(s));
    if (st!=MESH_OK)
        return st;
    for (size_t j=0; j<cells(s); ++j)
        if (!isfinite(x[j].lo) || !isfinite(x[j].hi) ||
            !(x[j].lo<=x[j].x && x[j].x<=x[j].hi))
            return MESH_RANGE;
    return MESH_OK;
}

static int match(const MeshMeta *lhs, const MeshMeta *rhs, Shape *s)
{
    Shape a,b;
    if (!shape(lhs,&a) || !shape(rhs,&b) || a.role!=WEIGHTS || b.role!=INPUT ||
        a.op!=b.op || (a.op!=CAUSAL_ROW && a.extent!=b.extent))
        return 0;
    *s=(Shape){a.op,RESULT,b.extent};
    return 1;
}

static MeshProbe probe(const void *user, const MeshMeta *const *in, size_t n,
                       const MeshAttr *attrs, size_t count, const MeshPolicy *p,
                       MeshMetaWriter *out, MeshEnvelope *env)
{
    (void)user; (void)attrs; (void)p;
    Shape s;
    if (n!=2 || count || !match(in[0],in[1],&s))
        return MESH_PROBE_INCOMPATIBLE;
    return describe(s,out,env);
}

/* Round each endpoint out by one adjacent binary64 value. Reject any
 * nonfinite intermediate, even if a later multiplication is by zero. */
static Cell times(Cell a, Cell b)
{
    if (!isfinite(a.lo) || !isfinite(a.hi) || !isfinite(b.lo) || !isfinite(b.hi))
        return (Cell){NAN,NAN,NAN};
    if ((a.lo==0 && a.hi==0) || (b.lo==0 && b.hi==0))
        return (Cell){a.x*b.x,0,0};
    double ll=a.lo*b.lo, lh=a.lo*b.hi, hl=a.hi*b.lo, hh=a.hi*b.hi;
    double lo=fmin(fmin(ll,lh),fmin(hl,hh)), hi=fmax(fmax(ll,lh),fmax(hl,hh));
    return (Cell){a.x*b.x,nextafter(lo,-INFINITY),nextafter(hi,INFINITY)};
}

static Cell mac(Cell acc, Cell a, Cell b)
{
    Cell z=times(a,b);
    if (z.lo==0 && z.hi==0)
        return (Cell){acc.x+z.x,acc.lo,acc.hi};
    return (Cell){acc.x+z.x,nextafter(acc.lo+z.lo,-INFINITY),
                  nextafter(acc.hi+z.hi,INFINITY)};
}

/* Output contains every retained middle followed by all output cells.
 * Sum all terms before activation and never construct the dense weights. */
static void rectangular(Shape s, const Cell *w, const Cell *x, Cell *out)
{
    int up=s.op==UP_MAP;
    int a=up ? 8:16, b=up ? 12:24, c=up ? 16:8, e=up ? 24:12;
    Cell *y=out+MID*s.extent;
    for (int r=0; r<s.extent; ++r) {
        const Cell *A=w+r*416, *B=A+a*c;
        Cell *z=out+r*MID;
        if (up) {
            for (int i=0; i<a; ++i)
                for (int v=0; v<e; ++v)
                    for (int j=0; j<b; ++j)
                        z[i*e+v]=mac(z[i*e+v],B[v*b+j],x[i*b+j]);
        } else {
            for (int u=0; u<c; ++u)
                for (int i=0; i<a; ++i)
                    for (int j=0; j<b; ++j)
                        z[u*b+j]=mac(z[u*b+j],A[u*a+i],x[i*b+j]);
        }
        for (int u=0; u<c; ++u)
            for (int v=0; v<e; ++v)
                for (int i=0; i<(up ? a:b); ++i) {
                    Cell l=up ? A[u*a+i]:z[u*b+i], h=up ? z[i*e+v]:B[v*b+i];
                    y[u*e+v]=mac(y[u*e+v],l,h);
                }
    }
}

/* x = query, new key, previous transformed keys in chronological order.
 * out = new z, four local dots per edge, unscaled scores. */
static void attention(int n, const Cell *w, const Cell *x, Cell *out)
{
    for (int i=0; i<K; ++i)
        for (int j=0; j<16; ++j)
            out[i]=mac(out[i],w[i*16+j],x[K+(i/16)*16+j]);
    for (int s=0; s<n; ++s) {
        const Cell *z=s==n-1 ? out : x+2*K+s*K;
        Cell *d=out+K+AXES*s, product={1,1,1};
        for (int a=0; a<AXES; ++a) {
            for (int j=a*16; j<(a+1)*16; ++j)
                d[a]=mac(d[a],x[j],z[j]);
            product=times(product,d[a]);
        }
        out[K+AXES*n+s]=product;
    }
}

static MeshApiStatus execute(const void *user, MeshKernelScope *scope,
                             const MeshNativeView *in, size_t n, const MeshAttr *attrs,
                             size_t count, void *out, size_t cap, size_t *used)
{
    (void)user; (void)attrs;
    Shape s;
    if (n!=2 || count || !match(in[0].meta,in[1].meta,&s) || cap!=cells(s)*sizeof(Cell))
        return MESH_INVALID;
    MeshApiStatus st=mesh_scope_charge(scope,visits(s));
    if (st!=MESH_OK)
        return st;
    Cell *result=out;
    for (size_t i=0; i<cells(s); ++i)
        result[i]=(Cell){0};
    if (s.op==CAUSAL_ROW)
        attention(s.extent,in[0].data,in[1].data,result);
    else
        rectangular(s,in[0].data,in[1].data,result);
    *used=cap;
    return MESH_OK;
}

void tiles_register(void)
{
    MeshFormatRegistration f={.api_version=MESH_API_VERSION,.format_id=format,
        .semantic_kind="gpt.tile",.native_input_size=sizeof(Source),.probe_work_upper=128,
        .import_probe=import_probe,.import_run=import_run,.validate=validate};
    static const char *const inputs[]={format,format};
    MeshOperationRegistration op={.api_version=MESH_API_VERSION,
        .registration_kind=MESH_REG_PRIMITIVE,.specialist_id="gpt.schedule",
        .implementation_id=implementation,.operation_id=operation,
        .input_format_ids=inputs,.input_count=2,.output_format_id=format,
        .probe_work_upper=128,.guarantee=MESH_PRECISION_ENCLOSED,.probe=probe,.run=execute};
    CHECK(mesh_register_format(meter.ctx,&f)==MESH_OK);
    CHECK(mesh_register_operation(meter.ctx,&op)==MESH_OK);
}

void tile_points(Cell *out, const double *in, int count)
{
    for (int i=0; i<count; ++i)
        out[i]=(Cell){in[i],in[i],in[i]};
}

static MeshValue *upload(Shape s, const Cell *data)
{
    Source in={s,data,cells(s)};
    MeshValue *v=NULL;
    CHECK(in.count && mesh_value_import(meter.ctx,format,&in,sizeof in,&v)==MESH_OK);
    return v;
}

MeshValue *tile_weights(Operation op, int rank, const double *w)
{
    Shape s={op,WEIGHTS,rank};
    Cell *p=space(cells(s),sizeof *p);
    tile_points(p,w,(int)cells(s));
    MeshValue *v=upload(s,p);
    free(p);
    return v;
}

static MeshApiStatus invoke(Operation op, int extent, const MeshValue *weights,
                            const Cell *data, MeshValue **result)
{
    MeshValue *input=upload((Shape){op,INPUT,extent},data);
    const MeshValue *in[]={weights,input};
    MeshPolicy policy=mesh_policy_default();
    policy.precision=MESH_PRECISION_ENCLOSED;
    const MeshRequest req={operation,NULL,0};
    MeshApiStatus st=mesh_call_specialist(meter.ctx,implementation,&req,in,2,&policy,result);
    mesh_value_release(input);
    return st;
}

static MeshBlob publish(Operation op, int extent, MeshValue *result)
{
    MeshValueInfo info;
    CHECK(mesh_value_describe(result,&info)==MESH_OK && !strcmp(info.format_id,format));
    CHECK(info.domain==MESH_DOMAIN_INTERVAL && info.guarantee==MESH_PRECISION_ENCLOSED);
    MeshBlob blob={0};
    CHECK(mesh_value_export(meter.ctx,result,"application/octet-stream",NULL,0,&blob)==MESH_OK);
    CHECK(blob.size==sizeof(Cell)*cells((Shape){op,RESULT,extent}));
    mesh_value_release(result);
    ++meter.tiles;
    return blob;
}

MeshBlob tile_execute(Operation op, int extent, const MeshValue *weights, const Cell *input)
{
    MeshValue *result=NULL;
    MeshApiStatus st=invoke(op,extent,weights,input,&result);
    if (st!=MESH_OK)
        fprintf(stderr,"tile operation %d: %s\n",op,mesh_status_string(st));
    CHECK(st==MESH_OK);
    return publish(op,extent,result);
}

/* A shape plan may be rebound to fresh coefficient handles. The
 * generation and shape checks belong to Mesh, while the model owns
 * the lifetime of the imported coefficients. */
MeshBlob tile_planned(MeshPlan **slot, Operation op, int extent,
                      const MeshValue *weights, const Cell *data)
{
    MeshValue *input=upload((Shape){op,INPUT,extent},data);
    const MeshValue *in[]={weights,input};
    if (!*slot) {
        MeshGraph *graph=NULL;
        MeshNodeId x[2], out;
        MeshPolicy policy=mesh_policy_default();
        policy.precision=MESH_PRECISION_ENCLOSED;
        const MeshRequest req={operation,NULL,0};
        CHECK(mesh_graph_create(meter.ctx,&graph)==MESH_OK);
        for (int i=0; i<2; ++i)
            CHECK(mesh_graph_input(graph,i,x+i)==MESH_OK);
        CHECK(mesh_graph_add(graph,&req,x,2,&out)==MESH_OK);
        CHECK(mesh_graph_set_outputs(graph,&out,1)==MESH_OK);
        CHECK(mesh_plan_compile(meter.ctx,graph,in,2,&policy,slot)==MESH_OK);
        mesh_graph_release(graph);
        MeshBlob text={0};
        CHECK(mesh_plan_explain(meter.ctx,*slot,&text)==MESH_OK);
        static const char pin[]="implementation=gpt.schedule.contract.v1";
        int found=0;
        for (size_t i=0; i+sizeof pin-1<=text.size; ++i)
            found |= !memcmp((const char *)text.data+i,pin,sizeof pin-1);
        CHECK(found && mesh_plan_output_count(*slot)==1);
        mesh_blob_release(meter.ctx,&text);
    }
    MeshValue *result=NULL;
    CHECK(mesh_plan_run(meter.ctx,*slot,in,2,&result,1)==MESH_OK);
    mesh_value_release(input);
    return publish(op,extent,result);
}

int tile_compatible(Operation op, int extent, const MeshValue *weights, const Cell *input)
{
    MeshValue *result=NULL;
    MeshApiStatus st=invoke(op,extent,weights,input,&result);
    CHECK(st==MESH_OK || st==MESH_NO_ROUTE);
    mesh_value_release(result);
    return st==MESH_OK;
}
