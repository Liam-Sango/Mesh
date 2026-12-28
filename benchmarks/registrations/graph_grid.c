#include "paired.h"
#include <mesh/formats/discrete.h>
#include <mesh/formats/dag.h>
#include <mesh/formats/process.h>
#include <mesh/formats/structured_discrete.h>

static void words(MeshValue *v, uint64_t *expected, size_t count, bool components)
{
    MeshBlob b = {0};
    check(mesh_value_export(context,v,"array/row-major-u64",NULL,0,&b),"path");
    const uint64_t *got = b.data;
    assert(b.size == count*sizeof *got);
    for (size_t i=0;i<count;i++) {
        if (components) {
            for (size_t j=0;j<count;j++)
                assert((got[i]==got[j]) == (expected[i]==expected[j]));
        } else assert(got[i]==expected[i]);
    }
    mesh_blob_release(context,&b);
}

/* On a single topological chain, a zero edge still connects the plain DAG
 * but drops out of numeric reachability. Both imports use the same edges. */
static void dag(size_t n)
{
    MeshDagEdge edges[24];
    MeshNumericDagEdge numeric[24];
    size_t start=0, end=n-1;
    for (size_t i=0;i<end;i++) {
        edges[i]=(MeshDagEdge){i,i+1,1+(int)i%2};
        numeric[i]=(MeshNumericDagEdge){i,i+1,number(1+i%2)};
    }
    MeshDagInput plain={n,end,start,end,edges};
    MeshNumericDagInput model={MESH_DOMAIN_NAT,n,end,1,1,numeric,&start,&end};
    const char *pins[]={"S35.dag.path_total.v1","S35.dag.reachability.v1","S35.dag.shortest_path.v1",
                        "S35.numeric_dag.path_total.v1","S35.numeric_dag.reachability.v1","S35.numeric_dag.shortest_path.v1"};
    const char *ops[]={"graph.path_total","graph.reachability","graph.shortest_path"};
    for (int k=0;k<6;k++) {
        int op=k%3;
        edges[0].weight=op==1?0:1;
        numeric[0].weight=number(edges[0].weight);
        if (k==5) model.domain=MESH_DOMAIN_MINPLUS;
        MeshValue *g=k<3?IMPORT("graph.dag@1",plain):IMPORT("graph.dag@1/numeric-input",model);
        MeshValue *v=CALL(pins[k],ops[op],g,NULL,NULL,0);
        struct {uint64_t value,path[24];} out={0};
        MEASURE(pins[k],"chain_edge_scan","vertices",n,(1+(op==2?n:0))*8,out,{
            out.value=op!=2;
            if(op==2) out.path[0]=start;
            size_t at=start;
            for (size_t i=0;i<end;i++) {
                if (op==0) out.value*=edges[i].weight;
                if (op==1) {
                    out.value&=at==edges[i].from && (k<3 || edges[i].weight!=0);
                    at=edges[i].to;
                }
                if (op==2) {out.value+=edges[i].weight; out.path[i+1]=edges[i].to;}
            }
        });
        fraction(op==2?part(v,0):v,out.value,1);
        if(op==2) words(part(v,1),out.path,n,false);
    }
}

static void csr(size_t n)
{
    size_t offsets[25],dest[24];
    for(size_t i=0;i<n;i++) { offsets[i]=i; dest[i]=(i+1)%n; }
    offsets[n]=n;
    MeshGraphCsrInput model={n,n,offsets,dest};
    MeshValue *g=IMPORT("graph.csr@1",model);
    MeshAttr a[]={U("source",0),U("target",n-1)};
    const char *pins[]={"S36.csr.reachability.v1","S36.csr.witness_path.v1","S36.csr.scc.v1"};
    const char *ops[]={"graph.reachability","graph.witness_path","graph.scc"};
    for(int k=0;k<3;k++) {
        MeshValue *v=CALL(pins[k],ops[k],g,NULL,a,k==2?0:k+1);
        uint64_t out[24]={0};
        MEASURE(pins[k],k==2?"mutual_reachability":"successor_walk","cycle_order",n,
                k==0?8:k==1?n*8:n*16,out,{
            if (k<2) {
                out[0]=0;
                for(size_t i=0,p=0;i<n;i++,p=dest[offsets[p]])
                    if(k) out[i]=p; else out[0]|=UINT64_C(1)<<p;
            } else {
                uint64_t reach[24]={0};
                for(size_t i=0;i<n;i++)
                    for(size_t j=0,p=i;j<n;j++,p=dest[offsets[p]]) reach[i]|=UINT64_C(1)<<p;
                for(size_t i=0;i<n;i++) {
                    out[i]=i;
                    for(size_t j=0;j<i;j++)
                        if((reach[i]>>j&1)&&(reach[j]>>i&1)) {out[i]=j;break;}
                }
            }
        });
        words(v,out,k?n:1,k==2);
    }
}

static void automata(size_t n)
{
    const size_t trans[]={0,1,1,0};
    const uint8_t accept[]={1,0};
    MeshDeterministicAutomatonInput model={2,2,0,trans,accept};
    MeshValue *f=IMPORT("automata.weighted@1",model);
    uint64_t word[24];
    /* Odd parity on the first pass, even after two repetitions. */
    for(size_t i=0;i<n;i++) word[i]=(i%2)^(i==0);
    MeshAttr a[]={LIST("word",word,n),U("repeat",2)}, length=U("length",n);
    const char *pins[]={"S31.dfa.evaluate_word.v1","S31.dfa.repeat_word.v1","S31.dfa.total_length.v1"};
    const char *ops[]={"automata.evaluate_word","automata.repeat_word","automata.total_length"};
    for(int k=0;k<3;k++) {
        MeshValue *v=CALL(pins[k],ops[k],f,NULL,k==2?&length:a,k==1?2:1);
        uint64_t count;
        MEASURE(pins[k],k==2?"forward_counts":"transition_scan","word_length",n,k==2?40:8,count,{
            if(k==2) {
                uint64_t curr[2]={1,0};
                for(size_t i=0;i<n;i++) {
                    uint64_t next[2]={0};
                    for(size_t j=0;j<4;j++) next[trans[j]]+=curr[j%2];
                    memcpy(curr,next,sizeof next);
                }
                count=curr[0];
            } else {
                size_t state=0;
                for(size_t i=0;i<n*(1+k);i++) state=trans[2*word[i%n]+state];
                count=accept[state];
            }
        });
        fraction(v,count,1);
    }
}

static void relations(size_t n)
{
    uint64_t ids[10], matrix[100];
    MeshNumberInput values[100];
    for(size_t i=0;i<n;i++) {
        ids[i]=i;
        for(size_t j=0;j<n;j++) {
            matrix[i*n+j]=(i==j || j==(i+1)%n);
            values[i*n+j]=number(matrix[i*n+j]);
        }
    }
    MeshRelationInput model={MESH_DOMAIN_NAT,n,n,ids,ids,values};
    MeshValue *r=IMPORT("relation.chain@1",model);
    MeshAttr p=U("power",2), a[]={U("row",n-1),U("col",0)};
    const char *pin="S14.relation.endpoint.v1";
    MeshValue *v=CALL(pin,"relation.endpoint",r,NULL,a,2);
    uint64_t cell;
    MEASURE(pin,"dense_index","matrix_order",n,8,cell,cell=matrix[(n-1)*n]);
    fraction(v,cell,1);
    for(int k=0;k<2;k++) {
        pin=k?"S14.relation.compose.v1":"S14.relation.power.v1";
        v=CALL(pin,k?"relation.compose":"relation.power",r,k?r:NULL,k?NULL:&p,k?0:1);
        uint64_t out[100]={0};
        MEASURE(pin,"dense_square","matrix_order",n,n*n*8,out,{
            for(size_t i=0;i<n;i++) for(size_t j=0;j<n;j++) {
                out[i*n+j]=0;
                for(size_t t=0;t<n;t++) out[i*n+j]+=matrix[i*n+t]*matrix[t*n+j];
            }
        });
        for(size_t i=0;i<n*n;i++) {
            a[0].as.u64=i/n; a[1].as.u64=i%n;
            fraction(CALL(NULL,"relation.endpoint",v,NULL,a,2),out[i],1);
        }
    }
}

int main(void)
{
    for(int i=0;i<3;i++) {
        begin_case(i);
        relations(2u<<i);
        dag(4u<<i);
        csr(4u<<i);
        automata(4u<<i);
        end_case();
    }
    return 0;
}
