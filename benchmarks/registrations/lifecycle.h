#ifndef MESH_BENCH_LIFECYCLE_H
#define MESH_BENCH_LIFECYCLE_H
/* Aggregate preparation and observation at the fixture boundary. A model
 * can feed several pins, so these totals must never be added to each pin. */
#include "harness/timing.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { uint64_t calls, elapsed; } GridPhase;
static GridPhase grid_imports, grid_reads, grid_routes;

static void grid_finish(void)
{
    printf("mesh_phases {\"imports\":[%" PRIu64 ",%" PRIu64 "],"
           "\"reads\":[%" PRIu64 ",%" PRIu64 "],\"routed\":[%" PRIu64 ",%" PRIu64 "]}\n",
           grid_imports.calls, grid_imports.elapsed, grid_reads.calls, grid_reads.elapsed,
           grid_routes.calls, grid_routes.elapsed);
}

static inline MeshApiStatus grid_record(GridPhase *phase, uint64_t start, MeshApiStatus status)
{
    uint64_t end = bench_time_ns();
    static bool registered;
    if (!registered) {
        if (atexit(grid_finish)) abort();
        registered = true;
    }
    ++phase->calls;
    phase->elapsed += end - start;
    return status;
}

static inline MeshApiStatus grid_import_value(MeshContext *c, const char *fmt, const void *in,
                                              size_t bytes, MeshValue **out)
{
    uint64_t start = bench_time_ns();
    return grid_record(&grid_imports, start, mesh_value_import(c, fmt, in, bytes, out));
}

static inline MeshApiStatus grid_export_value(MeshContext *c, const MeshValue *v, const char *fmt,
                                              const MeshAttr *attrs, size_t n, MeshBlob *out)
{
    uint64_t start = bench_time_ns();
    return grid_record(&grid_reads, start, mesh_value_export(c, v, fmt, attrs, n, out));
}

static inline MeshApiStatus grid_read_integer(MeshContext *c, const MeshValue *v, int64_t *out)
{
    uint64_t start = bench_time_ns();
    return grid_record(&grid_reads, start, mesh_value_get_i64(c, v, out));
}

static inline MeshApiStatus grid_read_interval(MeshContext *c, const MeshValue *v, MeshInterval *out)
{
    uint64_t start = bench_time_ns();
    return grid_record(&grid_reads, start, mesh_value_get_interval(c, v, out));
}

static inline MeshApiStatus grid_read_tuple(MeshContext *c, const MeshValue *v, size_t i, MeshValue **out)
{
    uint64_t start = bench_time_ns();
    return grid_record(&grid_reads, start, mesh_tuple_get(c, v, i, out));
}

static inline MeshApiStatus grid_route_value(MeshContext *c, const MeshRequest *request,
                                             const MeshValue *const *args, size_t n,
                                             const MeshPolicy *policy, MeshValue **out)
{
    uint64_t start = bench_time_ns();
    return grid_record(&grid_routes, start, mesh_call(c, request, args, n, policy, out));
}

/* Run a separate admission experiment on prepared data. The reference
 * reserves its declared live array payload before dispatch. Fixture buffers
 * are reused and no process RSS inference is made from this charge. */
static inline uint64_t grid_limit(void)
{
    const char *raw = getenv("MESH_BENCH_BYTE_CAP");
    return raw ? strtoull(raw, NULL, 10) : 65536;
}

#define GRID_CAPACITY(PIN, LABEL, BYTES, ...) do { \
    const size_t needed_ = (BYTES); \
    const uint64_t limit_ = grid_limit(); \
    const bool admitted_ = needed_ <= limit_; \
    uint64_t duration_ = 0; \
    if (admitted_) { \
        const uint64_t began_ = bench_time_ns(); \
        __VA_ARGS__; \
        duration_ = bench_time_ns() - began_; \
    } \
    printf("mesh_capacity {\"pin\":\"%s\",\"scale\":\"%s\",\"bytes\":%zu," \
           "\"limit\":%" PRIu64 ",\"executed\":%s,\"duration_ns\":%" PRIu64 "}\n", \
           PIN, LABEL, needed_, limit_, admitted_ ? "true" : "false", duration_); \
} while (0)

/* A separate grid process can run the original application from context
 * creation to teardown. Never switch the model on a live application. */
static inline MeshApiStatus grid_create(const MeshConfig *config, MeshContext **out)
{
    const char *policy = getenv("MESH_BENCH_LIFECYCLE");
    if (!policy || !*policy)
        return mesh_context_create(config, out);
    const MeshConfig base = config ? *config : mesh_config_default();
    if (strcmp(policy, "guaranteed") && strcmp(policy, "incremental"))
        return MESH_INVALID;
    MeshContextConfigV2 v2 = {MESH_CONTEXT_CONFIG_V2_VERSION, base, MESH_WORK_MODEL_V2,
                              !strcmp(policy, "guaranteed") ? MESH_WORK_GUARANTEED : MESH_WORK_INCREMENTAL,
                              base.budget.work_units};
    MeshApiStatus status = mesh_context_create_v2(&v2, out);
    if (status == MESH_OK)
        printf("mesh_created %zu\n", mesh_context_usage(*out).charged_work);
    return status;
}

static inline MeshApiStatus grid_destroy(MeshContext *ctx)
{
    if (!ctx || !getenv("MESH_BENCH_LIFECYCLE") || !*getenv("MESH_BENCH_LIFECYCLE"))
        return mesh_context_destroy(ctx);
    MeshAccounting used = mesh_context_usage(ctx);
    MeshWorkDiagnosticV2 d = mesh_context_work_diagnostic_v2(ctx);
    if (d.reserved_work || d.broken_proof || used.charged_work != d.direct_work + d.scoped_work)
        return MESH_INTERNAL;
    MeshApiStatus status = mesh_context_destroy(ctx);
    if (status == MESH_OK)
        printf("mesh_destroyed %zu %zu %zu %zu %zu\n", used.charged_work, used.peak_bytes,
               used.emitted_bytes, d.direct_work, d.scoped_work);
    return status;
}

#define mesh_context_create grid_create
#define mesh_context_destroy grid_destroy
#define mesh_value_import grid_import_value
#define mesh_value_export grid_export_value
#define mesh_value_get_i64 grid_read_integer
#define mesh_value_get_interval grid_read_interval
#define mesh_tuple_get grid_read_tuple
#define mesh_call grid_route_value
#endif
