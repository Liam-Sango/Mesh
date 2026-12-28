#ifndef MESH_BENCH_PAIRED_H
#define MESH_BENCH_PAIRED_H

/* Single-threaded fixture scope. All imported and acquired handles are owned
 * until the end of the case, including intermediate observations. */
#include <mesh/formats/arithmetic.h>
#include "harness/timing.h"
#include <assert.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static MeshContext *context;
static MeshValue *held[1024];
static size_t handles;
static const char *scale;
static const char *const labels[] = {"small", "medium", "large"};
static uint32_t digits[2048];

static inline void check(MeshApiStatus status, const char *where)
{
    if (status != MESH_OK) {
        fprintf(stderr, "%s %s %s %s\n", scale, where, mesh_status_string(status),
                context ? mesh_context_diagnostic(context).message : "");
        exit(1);
    }
}

static inline void begin_case(int level)
{
    scale = labels[level];
    mesh_bench_variant(scale);
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = cfg.budget.max_coefficient_bits = SIZE_MAX;
    check(mesh_context_create(&cfg, &context), "create");
}

static inline void end_case(void)
{
    while (handles)
        mesh_value_release(held[--handles]);
    check(mesh_context_destroy(context), "destroy");
    context = NULL;
}

static inline MeshValue *keep(MeshValue *value)
{
    assert(value && handles < sizeof held / sizeof *held);
    return held[handles++] = value;
}

static inline MeshNumberInput number(int x)
{
    unsigned n = (unsigned)abs(x);
    assert(n < sizeof digits / sizeof *digits);
    digits[n] = n;
    return (MeshNumberInput){.numerator = {(x > 0) - (x < 0), n != 0, n ? digits+n : NULL},
                             .interval = {x, x}};
}

#define IMPORT(format, model) load_model(format, &(model), sizeof(model))
#define U(key, n) (MeshAttr){key, MESH_ATTR_U64, {.u64 = (n)}}
#define LIST(key, a, n) (MeshAttr){key, MESH_ATTR_U64_LIST, {.u64_list = {a,n}}}
static inline MeshValue *load_model(const char *format, const void *data, size_t size)
{
    MeshValue *v = NULL;
    check(mesh_value_import(context, format, data, size, &v), format);
    return keep(v);
}

/* A null pin means untimed observation or preparation. */
static inline MeshValue *invoke(const char *pin, const char *op, MeshValue *x, MeshValue *y,
                                const MeshAttr *attr, size_t count, bool enclosed)
{
    const MeshValue *args[] = {x,y};
    MeshRequest request = {op,attr,count};
    MeshPolicy policy = mesh_policy_default();
    if (enclosed)
        policy.precision = MESH_PRECISION_ENCLOSED;
    MeshValue *out = NULL;
    check(pin ? mesh_call_specialist(context,pin,&request,args,y?2:1,&policy,&out)
              : mesh_call(context,&request,args,y?2:1,&policy,&out), pin ? pin : op);
    return keep(out);
}

#define CALL(pin, op, x, y, a, n) invoke(pin,op,x,y,a,n,false)
static inline MeshValue *part(MeshValue *tuple, size_t i)
{
    MeshValue *value = NULL;
    check(mesh_tuple_get(context,tuple,i,&value), "tuple");
    return keep(value);
}

static inline MeshValue *entry(MeshValue *v, size_t i)
{
    return CALL(NULL,"vector.entry",v,NULL,&U("index",i),1);
}

static inline void fraction(MeshValue *v, int64_t x, int64_t d)
{
    int64_t a = x < 0 ? -x : x, b = d;
    assert(d > 0);
    while (b) {
        int64_t r = a % b;
        a = b;
        b = r;
    }
    char text[72];
    if (d == a)
        snprintf(text,sizeof text,"%" PRId64,x/a);
    else
        snprintf(text,sizeof text,"%" PRId64 "/%" PRId64,x/a,d/a);
    MeshBlob blob = {0};
    check(mesh_value_export(context,v,"text/canonical",NULL,0,&blob),"canonical");
    if (strcmp(blob.data,text)) {
        fprintf(stderr,"expected %s received %s\n",text,(char *)blob.data);
        exit(1);
    }
    mesh_blob_release(context,&blob);
}

static inline void interval(MeshValue *v, double expected)
{
    MeshInterval result;
    check(mesh_value_get_interval(context,v,&result),"interval");
    assert(result.lower <= expected && result.upper >= expected && result.upper-result.lower < 1e-8);
}

static inline void report_reference(const char *pin, const char *method, const char *axis,
                                    size_t size, size_t bytes, const uint64_t *times, size_t batch)
{
    printf("mesh_reference {\"pin\":\"%s\",\"scale\":\"%s\",\"axis\":\"%s\",\"size\":%zu,"
           "\"method\":\"%s\",\"scope\":\"prepared bounded data to reference result\","
           "\"reference_bytes\":%zu,\"elapsed_ns\":[",pin,scale,axis,size,method,bytes);
    for (int i=0;i<BENCH_TIMING_REPS;++i) printf("%s%" PRIu64,i?",":"",times[i]);
    printf("],\"iterations\":[");
    for (int i=0;i<BENCH_TIMING_REPS;++i) printf("%s%zu",i?",":"",batch);
    puts("]}");
}

/* Keep the full conventional output observable. Recalibrate on each input.
 * BYTES describes active result and auxiliary array storage in the kernel. */
#define MEASURE(PIN,METHOD,AXIS,SIZE,BYTES,RESULT,...) do { \
    uint64_t raw_[BENCH_TIMING_REPS]; size_t reps_=1; \
    BenchWindow windows_[BENCH_TIMING_REPS]; \
    for (int trial_=-1;trial_<BENCH_TIMING_REPS;) { \
        const uint64_t start_=bench_time_ns(); \
        for (size_t j_=0;j_<reps_;++j_) { \
            __VA_ARGS__; \
            BENCH_KEEP(RESULT); \
        } \
        const uint64_t end_=bench_time_ns(), ns_=end_-start_; \
        if (trial_<0) { \
            size_t next_=bench_timing_batch(reps_,ns_); \
            if (next_==reps_) ++trial_; \
            reps_=next_; \
        } else { \
            raw_[trial_]=ns_; \
            windows_[trial_++]=(BenchWindow){start_,end_}; \
        } \
    } \
    grid_timing_windows(PIN,windows_); \
    GRID_CAPACITY(PIN,scale,BYTES,__VA_ARGS__; BENCH_KEEP(RESULT)); \
    report_reference(PIN,METHOD,AXIS,SIZE,BYTES,raw_,reps_); \
} while(0)
#endif
