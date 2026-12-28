#include "paired.h"
#include <mesh/formats/grid.h>
#include <mesh/formats/tensor.h>
#include <mesh/formats/structured_fields.h>
#include <mesh/formats/bounds.h>
#include <mesh/formats/vector.h>

static MeshValue *vector(const int64_t *values, size_t n)
{
    MeshNumberInput cells[128];
    assert(n<=128);
    for(size_t i=0;i<n;i++) cells[i]=number(values[i]);
    MeshNumericVectorInput model={MESH_DOMAIN_Q,n,NULL,cells};
    return IMPORT("vector.number@1",model);
}

/* The box has nonnegative coordinates. Its maximiser in a positive
 * direction is the upper corner. The point cloud uses the same direction. */
static void support(size_t n)
{
    int64_t box[16]={0}, points[64], map[9], dir[8];
    for(size_t i=0;i<n;i++) {
        box[n+i]=i+1; dir[i]=map[i]=1+i%3;
        for(size_t j=0;j<n;j++) points[i*n+j]=(i+2*j)%7;
    }
    map[n]=-3;
    MeshValue *p=vector(points,n*n),*b=vector(box,2*n),*u=vector(dir,n);
    MeshValue *f=vector(map,n+1), *one=vector((int64_t[]){1},1);
    const char *pin="S99.support.vertices.v1";
    MeshValue *cloud=CALL(pin,"support.vertices",p,u,NULL,0);
    /* A support observation retains its direction for later combinations. */
    int64_t best[9],corner[9],combined[9];
    MEASURE(pin,"vertex_dot_scan","dimension",n,(n+1)*8,best,{
        memcpy(best+1,dir,n*sizeof *dir);
        best[0]=INT64_MIN;
        for(size_t i=0;i<n;i++) {
            int64_t dot=0;
            for(size_t j=0;j<n;j++) dot+=points[i*n+j]*dir[j];
            if(dot>best[0]) best[0]=dot;
        }
    });
    pin="S99.support.value.v1";
    MeshValue *value=CALL(pin,"support.value",cloud,NULL,NULL,0);
    int64_t scalar;
    MEASURE(pin,"cached_maximum","dimension",n,8,scalar,scalar=best[0]);
    fraction(value,scalar,1);
    pin="S99.support.bounded.v1";
    MeshValue *bounded=CALL(pin,"support.bounded",b,u,NULL,0);
    MEASURE(pin,"box_maximum","dimension",n,(n+1)*8,corner,{
        memcpy(corner+1,dir,n*sizeof *dir);
        corner[0]=0;
        for(size_t j=0;j<n;j++) corner[0]+=dir[j]*box[j+n*(dir[j]>0)];
    });
    fraction(CALL(NULL,"support.value",bounded,NULL,NULL,0),corner[0],1);
    for(int k=0;k<2;k++) {
        pin=k?"S99.support.sum.v1":"S99.support.hull.v1";
        MeshValue *answer=CALL(pin,k?"support.sum":"support.hull",cloud,bounded,NULL,0);
        MEASURE(pin,k?"sum_supports":"max_supports","dimension",n,(n+1)*8,combined,{
            assert(!memcmp(best+1,corner+1,n*sizeof *dir));
            memcpy(combined+1,best+1,n*sizeof *dir);
            combined[0]=k?best[0]+corner[0]:best[0]>corner[0]?best[0]:corner[0];
        });
        fraction(CALL(NULL,"support.value",answer,NULL,NULL,0),combined[0],1);
    }
    pin="S99.support.pullback.v1";
    MeshValue *pulled=CALL(pin,"support.pullback",f,one,NULL,0);
    int64_t result[8]={0};
    MEASURE(pin,"transpose_times_unit","dimension",n,n*8,result,
            for(size_t i=0;i<n;i++) result[i]=map[i]);
    for(size_t i=0;i<n;i++) fraction(entry(pulled,i),result[i],1);
    pin="S99.support.affine.v1";
    const MeshValue *inputs[]={cloud,f,one};
    MeshRequest req={.operation_id="support.affine"};
    MeshValue *image=NULL;
    check(mesh_call_specialist(context,pin,&req,inputs,3,NULL,&image),pin);
    MEASURE(pin,"check_direction_and_translate","dimension",n,16,combined,{
        for(size_t j=0;j<n;j++) assert(map[j]==best[j+1]);
        combined[0]=best[0]+map[n];
        combined[1]=1;
    });
    fraction(CALL(NULL,"support.value",keep(image),NULL,NULL,0),combined[0],1);
}

static void affine(size_t groups)
{
    MeshAffine3Input model={.domain=MESH_DOMAIN_Q};
    MeshNumberInput lo[3]={0},hi[3];
    int64_t point[]={1,2,3},m[12]={0},out[12]={0};
    for(int j=0;j<3;j++) {
        m[4*j]=groups; m[9+j]=j+1;
        model.matrix[4*j]=number(groups);
        model.bias[j]=number(j+1);hi[j]=number(1);
    }
    MeshBoxInput bounds={MESH_DOMAIN_Q,3,lo,hi};
    MeshValue *map=IMPORT("geometry.affine3@1",model), *box=IMPORT("bounds.box@1",bounds);
    MeshValue *x=vector(point,3);
    const char *pin="S44.affine3.compose.v1";
    MeshValue *composition=CALL(pin,"map.compose",map,map,NULL,0);
    MEASURE(pin,"affine_matrix_product","coefficient_magnitude",groups,96,out,{
        for(int i=0;i<3;i++) {
            out[9+i]=m[9+i];
            for(int j=0;j<3;j++) {
                out[9+i]+=m[3*i+j]*m[9+j];
                out[3*i+j]=0;
                for(int k=0;k<3;k++) out[3*i+j]+=m[3*i+k]*m[3*k+j];
            }
        }
    });
    MeshValue *z=CALL(NULL,"map.evaluate",composition,x,NULL,0);
    for(int i=0;i<3;i++) fraction(entry(z,i),out[4*i]*point[i]+out[9+i],1);
    pin="S44.affine3.evaluate.v1";
    MeshValue *y=CALL(pin,"map.evaluate",map,x,NULL,0);
    MEASURE(pin,"matrix_vector_shift","coefficient_magnitude",groups,24,out,{
        for(int i=0;i<3;i++) {
            out[i]=m[9+i];
            for(int j=0;j<3;j++) out[i]+=m[3*i+j]*point[j];
        }
    });
    for(int i=0;i<3;i++) fraction(entry(y,i),out[i],1);
    MeshAffine3InstanceGroup instances[8];
    for(size_t i=0;i<groups;i++) instances[i]=(MeshAffine3InstanceGroup){i%2?composition:map,box,1};
    MeshAffine3InstancesInput spec={groups,instances};
    for(int k=0;k<2;k++) {
        pin=k?"S44.affine3.instance_bounds.v1":"S44.affine3.aabb.v1";
        MeshValue *v=k?CALL(pin,"geometry.instance_bounds",IMPORT("geometry.affine3_instances@1",spec),NULL,NULL,0)
                      :CALL(pin,"geometry.aabb_transform",map,box,NULL,0);
        MEASURE(pin,"diagonal_corner_scan",k?"groups":"coefficient_magnitude",groups,48,out,{
            for(size_t g=0;g<(k?groups:1);g++) for(int i=0;i<3;i++) for(int end=0;end<2;end++) {
                int64_t a=m[4*i]*end+m[9+i];
                if(g%2) a=m[4*i]*a+m[9+i];
                int j=2*i+end;
                if(!g || (end?a>out[j]:a<out[j])) out[j]=a;
            }
        });
        for(int i=0;i<6;i++) {
            MeshAttr a[]={U("axis",i/2),{"upper",MESH_ATTR_BOOL,{.boolean=i%2}}};
            fraction(CALL(NULL,"bounds.endpoint",v,NULL,a,2),out[i],1);
        }
    }
}

static void grid(size_t n)
{
    uint64_t ids[]={10,11}, lengths[]={n,n}, ranks[]={1,1,1};
    int64_t offsets[]={-1,0,1}, image[64],out[64]={0};
    MeshNumberInput factors[16],weights[]={number(-1),number(2),number(-1)},taps[]={number(1),number(1)};
    MeshGridKernelAxis axes[2];
    for(size_t i=0;i<2;i++) axes[i]=(MeshGridKernelAxis){ids[i],n,3,offsets,weights,number(1)};
    for(size_t i=0;i<2*n;i++) factors[i]=number(1+i%n);
    for(size_t i=0;i<n*n;i++) image[i]=(1+i/n)*(1+i%n);
    MeshGridKernelInput kernel={MESH_DOMAIN_Q,MESH_BOUNDARY_ZERO,2,axes};
    MeshCpInput basis={MESH_DOMAIN_Q,ids,lengths,2,1,factors,2*n};
    MeshTtInput train={MESH_DOMAIN_Q,ids,lengths,ranks,2,factors,2*n};
    MeshValue *op=IMPORT("linear.grid_stencil@1",kernel), *cp=IMPORT("function.cp@1",basis);
    MeshValue *tt=IMPORT("function.tt@1",train);
    const char *pins[]={"S47.grid.cp.v1","S47.grid.tt.v1","S47.grid.rayleigh.v1","B11.grid.kronecker.v1",
                        "S48.filter.cp.v1","S48.filter.field.v1","S48.field.sum.v1","S48.field.eval.v1",
                        "B10.separable.cp.v1"};
    for(int i=0;i<2;i++) {
        axes[i].offsets=offsets+1; axes[i].tap_count=2; axes[i].weights=taps;
    }
    MeshValue *filter=IMPORT("signal.separable_kernel@1",kernel);
    MeshSeparableFieldInput wrapped={cp};
    MeshValue *field=IMPORT("field.separable_discrete@1",wrapped);
    uint64_t coords[]={n-1,n-1};
    MeshAttr point=LIST("indices",coords,2);
    for(int k=0;k<9;k++) {
        const char *pin=pins[k];
        MeshValue *v;
        if(k<2) v=CALL(pin,"linear.apply",op,k?tt:cp,NULL,0);
        else if(k==2) v=CALL(pin,"linear.rayleigh",op,cp,NULL,0);
        else if(k==3) {
            MeshValue *kron=CALL(pin,"linear.to_kronecker",op,NULL,NULL,0);
            /* Two Kronecker terms, each with two explicit factors. */
            int64_t axis[2][2][64]={0};
            MEASURE(pin,"kronecker_sum_factors","side",n,4*n*n*8,axis,{
                for(int t=0;t<2;t++) for(size_t i=0;i<n*n;i++) {
                    axis[t][t][i]=i/n==i%n?2:abs((int)(i/n)-(int)(i%n))==1?-1:0;
                    axis[t][1-t][i]=i/n==i%n;
                }
            });
            v=CALL(NULL,"linear.apply",kron,cp,NULL,0);
            for(size_t i=0;i<n*n;i++) {
                out[i]=0;
                for(int t=0;t<2;t++) for(size_t j=0;j<n*n;j++)
                    out[i]+=axis[t][0][i/n*n+j/n]*axis[t][1][i%n*n+j%n]*image[j];
            }
        } else if(k<=5) v=CALL(pin,"signal.filter",filter,k==4?cp:field,NULL,0);
        else if(k==6 || k==7) {
            v=CALL(pin,k==6?"function.sum":"function.evaluate",field,NULL,k==7?&point:NULL,k==7);
            int64_t scalar;
            MEASURE(pin,k==6?"dense_sum":"dense_lookup","side",n,8,scalar,{
                scalar=image[n*n-1];
                if(k==6) for(size_t i=0;i<n*n-1;i++) scalar+=image[i];
            });
            fraction(v,scalar,1);
            continue;
        } else {
            v=CALL(pin,"convert.cp",field,NULL,NULL,0);
            const int64_t *alias;
            MEASURE(pin,"unwrap_dense_field","side",n,sizeof alias,alias,alias=image);
            memcpy(out,alias,n*n*8);
        }
        if(k<=2) {
            struct {int64_t num,den;} ratio;
            MEASURE(pin,k==2?"dense_rayleigh":"five_point_stencil","side",n,n*n*8+(k==2?16:0),out,{
                ratio.num=ratio.den=0;
                for(size_t i=0;i<n*n;i++) {
                    out[i]=4*image[i]-(i%n?image[i-1]:0)-(i%n<n-1?image[i+1]:0)-
                           (i>=n?image[i-n]:0)-(i+n<n*n?image[i+n]:0);
                    if(k==2) {ratio.num+=out[i]*image[i];ratio.den+=image[i]*image[i];}
                }
                if(k==2) BENCH_KEEP(ratio);
            });
            if(k==2) {fraction(v,ratio.num,ratio.den);continue;}
        } else if(k==4 || k==5) {
            MEASURE(pin,"dense_causal_box_filter","side",n,n*n*8,out,{
                for(size_t i=0;i<n*n;i++) out[i]=image[i]+(i%n?image[i-1]:0)+
                    (i>=n?image[i-n]:0)+(i>=n&&i%n?image[i-n-1]:0);
            });
        }
        for(size_t i=0;i<n*n;i++) {
            coords[0]=i/n;coords[1]=i%n;
            fraction(CALL(NULL,"function.evaluate",v,NULL,&point,1),out[i],1);
        }
        coords[0]=coords[1]=n-1;
    }
}

int main(void)
{
    for(int i=0;i<3;i++) {
        begin_case(i);
        support(2u<<i);
        affine(2u<<i);
        grid(2u<<i);
        end_case();
    }
    return 0;
}
