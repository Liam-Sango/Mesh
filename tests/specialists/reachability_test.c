#include <mesh/mesh.h>
#include <mesh/formats/structured_discrete.h>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static MeshValue *call(MeshContext *c, MeshValue *v, const char *op, MeshAttr *a, size_t n)
{
    MeshRequest r = {op, a, n};
    const MeshValue *in[] = {v};
    MeshValue *out = NULL;
    assert(mesh_call(c, &r, in, 1, NULL, &out) == MESH_OK);
    return out;
}

static MeshValue *csr_input(MeshContext *ctx, const MeshGraphCsrInput *input)
{
    MeshValue *value = NULL;
    assert(mesh_value_import(ctx, "graph.csr@1", input, sizeof *input, &value) == MESH_OK);
    return value;
}

static MeshValue *csr_call(MeshContext *ctx, const char *implementation, const MeshRequest *request, MeshValue *graph)
{
    const MeshValue *inputs[] = {graph};
    MeshValue *out = NULL;
    const MeshApiStatus status = implementation
        ? mesh_call_specialist(ctx, implementation, request, inputs, 1, NULL, &out)
        : mesh_call(ctx, request, inputs, 1, NULL, &out);
    if (status != MESH_OK)
        fprintf(stderr, "%s: %s (%s)\n", implementation ? implementation : request->operation_id,
                mesh_status_string(status), mesh_context_diagnostic(ctx).message);
    assert(status == MESH_OK);
    return out;
}

static void csr_rejected(MeshContext *ctx, const char *implementation, const MeshRequest *request,
                         MeshValue *input, MeshValue *sentinel, MeshApiStatus expected)
{
    const MeshValue *inputs[] = {input};
    MeshValue *result = sentinel;
    const MeshAccounting before = mesh_context_usage(ctx);
    const MeshApiStatus status = implementation
        ? mesh_call_specialist(ctx, implementation, request, inputs, 1, NULL, &result)
        : mesh_call(ctx, request, inputs, 1, NULL, &result);
    if (status != expected)
        fprintf(stderr, "%s expected %s, got %s\n", implementation ? implementation : request->operation_id,
                mesh_status_string(expected), mesh_status_string(status));
    assert(status == expected && result == sentinel);
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
}

static void check_csr_bad_import(MeshContext *ctx, const MeshGraphCsrInput *input,
                                 MeshValue *sentinel, MeshApiStatus expected)
{
    MeshValue *out = sentinel;
    const size_t before = mesh_context_usage(ctx).live_bytes;
    assert(mesh_value_import(ctx, "graph.csr@1", input, sizeof *input, &out) == expected);
    assert(out == sentinel && mesh_context_usage(ctx).live_bytes == before);
}

static void multiword_traversal_oracle(void)
{
    enum { vertices = 130, max_edges = 4 * vertices, words = (vertices + 63) / 64, unreachable = 10000 };
    size_t offsets[vertices + 1] = {0}, destinations[max_edges], stored = 0;
    int distance[vertices][vertices];
    for (size_t v = 0; v < vertices; ++v) {
        for (size_t w = 0; w < vertices; ++w)
            distance[v][w] = v == w ? 0 : unreachable;
        if (v < 128) {
            const size_t base = v >= 64 ? 64 : 0;
            destinations[stored++] = base + (v - base + 1) % 64;
            destinations[stored++] = base + (v - base + 63) % 64;
            if (v % 17 == 0)
                destinations[stored++] = base + (v - base + 1) % 64;
        }
        if (v == 9 || v == 63)
            destinations[stored++] = 64;
        if (v == 127)
            destinations[stored++] = 128;
        if (v == 128)
            destinations[stored++] = 128;
        offsets[v + 1] = stored;
        for (size_t i = offsets[v]; i < offsets[v + 1]; ++i)
            if (destinations[i] != v)
                distance[v][destinations[i]] = 1;
    }
    for (size_t k = 0; k < vertices; ++k)
        for (size_t i = 0; i < vertices; ++i)
            for (size_t j = 0; j < vertices; ++j) {
                const int candidate = distance[i][k] + distance[k][j];
                if (candidate < distance[i][j])
                    distance[i][j] = candidate;
            }

    const MeshGraphCsrInput input = {vertices, stored, offsets, destinations};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *graph = csr_input(ctx, &input);
    /* Neither graph indices nor destination arrays are borrowed after import. */
    offsets[1] = stored;
    destinations[0] = vertices;
    MeshAttr attributes[] = {{.key = "source", .kind = MESH_ATTR_U64},
                             {.key = "target", .kind = MESH_ATTR_U64}};
    const MeshRequest reach = {"graph.reachability", attributes, 1};
    const MeshRequest witness = {"graph.witness_path", attributes, 2};
    const MeshRequest components = {.operation_id = "graph.scc"};
    for (size_t source = 0; source < vertices; ++source) {
        uint64_t expected[words] = {0};
        for (size_t target = 0; target < vertices; ++target)
            if (distance[source][target] < unreachable)
                expected[target / 64] |= UINT64_C(1) << (target % 64);
        attributes[0].as.u64 = source;
        MeshValue *value = csr_call(ctx, "S36.csr.reachability.v1", &reach, graph);
        MeshBlob blob = {0};
        assert(mesh_value_export(ctx, value, "array/row-major-u64", NULL, 0, &blob) == MESH_OK);
        assert(blob.size == sizeof expected && !memcmp(expected, blob.data, blob.size));
        mesh_blob_release(ctx, &blob);
        mesh_value_release(value);
    }
    const size_t pairs[][2] = {{0, 128}, {0, 63}, {40, 75}, {64, 127}, {127, 128},
                               {128, 128}, {129, 129}, {64, 63}, {129, 0}};
    size_t paths = 0;
    for (size_t i = 0; i < sizeof pairs / sizeof pairs[0]; ++i) {
        const size_t source = pairs[i][0], target = pairs[i][1];
        attributes[0].as.u64 = source;
        attributes[1].as.u64 = target;
        if (distance[source][target] == unreachable) {
            csr_rejected(ctx, "S36.csr.witness_path.v1", &witness, graph, graph, MESH_INVALID);
        } else {
            MeshValue *path = csr_call(ctx, "S36.csr.witness_path.v1", &witness, graph);
            MeshBlob blob = {0};
            assert(mesh_value_export(ctx, path, "array/row-major-u64", NULL, 0, &blob) == MESH_OK);
            const uint64_t *vertices_on_path = blob.data;
            const size_t length = (size_t)distance[source][target] + 1;
            assert(blob.size == length * sizeof *vertices_on_path && vertices_on_path[0] == source &&
                   vertices_on_path[length - 1] == target);
            for (size_t j = 1; j < length; ++j) {
                const uint64_t from = vertices_on_path[j - 1], to = vertices_on_path[j];
                assert(from < vertices && to < vertices && distance[from][to] == 1);
            }
            mesh_blob_release(ctx, &blob);
            mesh_value_release(path);
            ++paths;
        }
    }
    MeshValue *components_a = csr_call(ctx, "S36.csr.scc.v1", &components, graph);
    MeshValue *components_b = csr_call(ctx, "S36.csr.scc.v1", &components, graph);
    mesh_value_release(graph);
    MeshBlob a = {0}, b = {0};
    assert(mesh_value_export(ctx, components_a, "array/row-major-u64", NULL, 0, &a) == MESH_OK);
    assert(mesh_value_export(ctx, components_b, "array/row-major-u64", NULL, 0, &b) == MESH_OK);
    assert(a.size == vertices * sizeof(uint64_t) && a.size == b.size && !memcmp(a.data, b.data, a.size));
    const uint64_t *labels = a.data;
    for (size_t i = 0; i < vertices; ++i)
        for (size_t j = 0; j < vertices; ++j)
            assert((labels[i] == labels[j]) == (distance[i][j] != unreachable && distance[j][i] != unreachable));
    printf("registration_oracle S36.csr.reachability.v1 inputs=0 domain=1 case=all-pairs-reachability checks=%d\n",
           vertices * vertices);
    printf("registration_oracle S36.csr.scc.v1 inputs=0 domain=1 case=mutual-reachability-partition checks=%d\n",
           vertices * vertices);
    printf("registration_oracle S36.csr.witness_path.v1 inputs=0 domain=1 case=shortest-witness-paths checks=%zu\n",
           paths);
    mesh_blob_release(ctx, &b);
    mesh_blob_release(ctx, &a);
    mesh_value_release(components_b);
    mesh_value_release(components_a);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void csr_shape_and_ownership(void)
{
    const size_t offsets[] = {0, 1, 2, 2}, destinations[] = {1, 2};
    const size_t nonzero_start[] = {1, 1, 2, 2}, wrong_end[] = {0, 1, 2, 1}, decreasing[] = {0, 2, 1, 2};
    const size_t outside[] = {1, 3};
    const MeshGraphCsrInput input = {3, 2, offsets, destinations};
    MeshContext *ctx = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    MeshValue *graph = csr_input(ctx, &input);
    const MeshGraphCsrInput bad[] = {
        {3, 2, nonzero_start, destinations}, {3, 2, wrong_end, destinations},
        {3, 2, decreasing, destinations}, {3, 2, offsets, outside},
        {3, 2, NULL, destinations}, {3, 2, offsets, NULL},
    };
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; ++i)
        check_csr_bad_import(ctx, bad + i, graph, MESH_INVALID);
    const MeshGraphCsrInput huge = {SIZE_MAX, 2, offsets, destinations};
    check_csr_bad_import(ctx, &huge, graph, MESH_BUDGET);
    const size_t zero_offsets[] = {0};
    const MeshGraphCsrInput empty = {0, 0, zero_offsets, NULL};
    MeshValue *nil = csr_input(ctx, &empty);
    const MeshRequest scc = {.operation_id = "graph.scc"};
    MeshValue *labels = csr_call(ctx, "S36.csr.scc.v1", &scc, nil);
    const MeshAttr attributes[] = {{.key = "source", .kind = MESH_ATTR_U64},
                                  {.key = "target", .kind = MESH_ATTR_U64, .as.u64 = UINT64_MAX}};
    const MeshRequest reach = {"graph.reachability", attributes, 1};
    const MeshRequest witness = {"graph.witness_path", attributes, 2};
    const MeshRequest extra = {"graph.scc", attributes, 1};
    MeshBlob bytes = {0};
    assert(mesh_value_export(ctx, labels, "array/row-major-u64", NULL, 0, &bytes) == MESH_OK && !bytes.size);
    mesh_blob_release(ctx, &bytes);
    mesh_value_release(labels);
    csr_rejected(ctx, "S36.csr.reachability.v1", &reach, nil, graph, MESH_INVALID);
    csr_rejected(ctx, "S36.csr.witness_path.v1", &witness, graph, graph, MESH_INVALID);
    csr_rejected(ctx, "S36.csr.scc.v1", &extra, graph, graph, MESH_INVALID);
    MeshContext *other = NULL;
    assert(mesh_context_create(NULL, &other) == MESH_OK);
    MeshValue *foreign = csr_input(other, &input);
    csr_rejected(ctx, "S36.csr.reachability.v1", &reach, foreign, graph, MESH_INVALID);
    mesh_value_release(foreign);
    assert(mesh_context_destroy(other) == MESH_OK);
    mesh_value_release(graph);
    mesh_value_release(nil);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void csr_scc_live_envelope(void)
{
    enum { vertices = 8192 };
    const size_t offsets[vertices + 1] = {0};
    const MeshGraphCsrInput input = {vertices, 0, offsets, NULL};
    const MeshRequest request = {.operation_id = "graph.scc"};
    const size_t caps[] = {390000, sizeof(size_t) == 4 ? 420000 : 680000};
    for (size_t i = 0; i < sizeof caps / sizeof caps[0]; ++i) {
        MeshConfig config = mesh_config_default();
        config.budget.live_bytes = caps[i];
        MeshContext *ctx = NULL;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        MeshValue *graph = csr_input(ctx, &input);
        const MeshValue *args[] = {graph};
        MeshGraph *program = NULL;
        MeshNodeId in, out;
        assert(mesh_graph_create(ctx, &program) == MESH_OK);
        assert(mesh_graph_input(program, 0, &in) == MESH_OK);
        assert(mesh_graph_add(program, &request, &in, 1, &out) == MESH_OK);
        assert(mesh_graph_set_outputs(program, &out, 1) == MESH_OK);
        MeshPlan *plan = NULL;
        const MeshApiStatus status = mesh_plan_compile(ctx, program, args, 1, NULL, &plan);
        if (!i) {
            assert(status == MESH_BUDGET && !plan);
        } else {
            assert(status == MESH_OK && plan);
            MeshValue *labels = NULL;
            assert(mesh_plan_run(ctx, plan, args, 1, &labels, 1) == MESH_OK);
            assert(mesh_context_usage(ctx).peak_bytes <= caps[i]);
            mesh_plan_release(plan);
            mesh_graph_release(program);
            program = NULL;
            mesh_value_release(graph);
            graph = NULL;
            MeshBlob blob = {0};
            assert(mesh_value_export(ctx, labels, "array/row-major-u64", NULL, 0, &blob) == MESH_OK);
            assert(blob.size == vertices * sizeof(uint64_t));
            const uint64_t *values = blob.data;
            bool seen[vertices] = {false};
            for (size_t n = 0; n < vertices; ++n) {
                assert(values[n] < vertices && !seen[values[n]]);
                seen[values[n]] = true;
            }
            mesh_blob_release(ctx, &blob);
            mesh_value_release(labels);
        }
        mesh_graph_release(program);
        mesh_value_release(graph);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
}

static void csr_output_caps(void)
{
    const size_t offsets[] = {0, 1, 2, 3, 3}, destinations[] = {1, 2, 3};
    const MeshGraphCsrInput input = {4, 3, offsets, destinations};
    const MeshAttr query[] = {{.key = "source", .kind = MESH_ATTR_U64},
                              {.key = "target", .kind = MESH_ATTR_U64, .as.u64 = 3}};
    const MeshRequest requests[] = {
        {"graph.reachability", query, 1}, {"graph.witness_path", query, 2}, {.operation_id = "graph.scc"},
    };
    const char *implementations[] = {"S36.csr.reachability.v1", "S36.csr.witness_path.v1", "S36.csr.scc.v1"};
    const size_t lengths[] = {1, 4, 4};
    for (size_t route = 0; route < sizeof requests / sizeof requests[0]; ++route) {
        const size_t bytes = lengths[route] * sizeof(uint64_t);
        for (size_t cap = bytes - 1; cap <= bytes; ++cap) {
            MeshConfig config = mesh_config_default();
            config.budget.output_bytes = cap;
            MeshContext *ctx = NULL;
            assert(mesh_context_create(&config, &ctx) == MESH_OK);
            MeshValue *graph = csr_input(ctx, &input);
            MeshValue *result = csr_call(ctx, implementations[route], &requests[route], graph);
            mesh_value_release(graph);
            MeshBlob blob = {0};
            const MeshAccounting before = mesh_context_usage(ctx);
            const MeshApiStatus status = mesh_value_export(ctx, result, "array/row-major-u64", NULL, 0, &blob);
            if (cap < bytes)
                assert(status == MESH_BUDGET && !blob.data && !blob.size &&
                       mesh_context_usage(ctx).emitted_bytes == before.emitted_bytes);
            else {
                assert(status == MESH_OK && blob.size == bytes &&
                       mesh_context_usage(ctx).emitted_bytes - before.emitted_bytes == bytes);
                mesh_blob_release(ctx, &blob);
            }
            mesh_value_release(result);
            assert(mesh_context_destroy(ctx) == MESH_OK);
        }
    }
}

static void csr_work_caps(void)
{
    enum { vertices = 8192, edges = vertices - 1 };
    size_t offsets[vertices + 1], destinations[edges];
    for (size_t i = 0; i < edges; ++i) {
        offsets[i] = i;
        destinations[i] = i + 1;
    }
    offsets[edges] = offsets[vertices] = edges;
    const MeshGraphCsrInput chain = {vertices, edges, offsets, destinations};
    MeshConfig config = mesh_config_default();
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *source = csr_input(ctx, &chain);
    const size_t import_work = mesh_context_usage(ctx).charged_work;
    assert(import_work >= 2 * (vertices + 1 + edges) * sizeof(size_t));
    for (size_t cap = import_work - 1; cap <= import_work; ++cap) {
        MeshContext *trial = NULL;
        config.budget.work_units = cap;
        assert(mesh_context_create(&config, &trial) == MESH_OK);
        if (cap < import_work) {
            check_csr_bad_import(trial, &chain, source, MESH_BUDGET);
        } else {
            MeshValue *copy = csr_input(trial, &chain);
            assert(mesh_context_usage(trial).charged_work == import_work);
            mesh_value_release(copy);
        }
        assert(mesh_context_destroy(trial) == MESH_OK);
    }
    mesh_value_release(source);
    assert(mesh_context_destroy(ctx) == MESH_OK);

    const MeshAttr query[] = {{.key = "source", .kind = MESH_ATTR_U64},
                              {.key = "target", .kind = MESH_ATTR_U64, .as.u64 = vertices - 1}};
    const MeshRequest requests[] = {{"graph.reachability", query, 1}, {"graph.witness_path", query, 2},
                                    {.operation_id = "graph.scc"}};
    const char *pins[] = {"S36.csr.reachability.v1", "S36.csr.witness_path.v1", "S36.csr.scc.v1"};
    for (size_t k = 0; k < sizeof requests / sizeof requests[0]; ++k)
        for (unsigned routed = 0; routed < 2; ++routed) {
            const char *pin = routed ? NULL : pins[k];
            size_t work = 0;
            for (unsigned trial = 0; trial < 3; ++trial) {
                config.budget.work_units = trial == 0 ? SIZE_MAX : work - (trial == 2);
                assert(mesh_context_create(&config, &ctx) == MESH_OK);
                MeshValue *input = csr_input(ctx, &chain);
                if (trial == 2) {
                    csr_rejected(ctx, pin, &requests[k], input, input, MESH_BUDGET);
                } else {
                    MeshValue *result = csr_call(ctx, pin, &requests[k], input);
                    const size_t charged = mesh_context_usage(ctx).charged_work;
                    if (trial == 0) {
                        assert(charged > import_work);
                        work = charged;
                        MeshBlob blob = {0};
                        const size_t length = k == 0 ? vertices / 64 : vertices;
                        assert(mesh_value_export(ctx, result, "array/row-major-u64", NULL, 0, &blob) == MESH_OK);
                        assert(blob.size == length * sizeof(uint64_t));
                        const uint64_t *values = blob.data;
                        bool seen[vertices] = {false};
                        for (size_t i = 0; i < length; ++i) {
                            if (k == 0) assert(values[i] == UINT64_MAX);
                            else if (k == 1) assert(values[i] == i);
                            else {
                                assert(values[i] < vertices && !seen[values[i]]);
                                seen[values[i]] = true;
                            }
                        }
                        mesh_blob_release(ctx, &blob);
                    } else {
                        assert(charged == work);
                    }
                    mesh_value_release(result);
                }
                mesh_value_release(input);
                assert(mesh_context_destroy(ctx) == MESH_OK);
            }
        }
}

typedef struct { size_t calls, fail_at, outstanding; } CsrFault;

static void *csr_alloc(void *user, size_t bytes)
{
    CsrFault *fault = user;
    if (++fault->calls == fault->fail_at)
        return NULL;
    void *memory = malloc(bytes);
    assert(memory != NULL);
    ++fault->outstanding;
    return memory;
}

static void *csr_realloc(void *user, void *memory, size_t bytes)
{
    if (!memory)
        return csr_alloc(user, bytes);
    CsrFault *fault = user;
    if (++fault->calls == fault->fail_at)
        return NULL;
    void *result = realloc(memory, bytes);
    assert(result != NULL);
    return result;
}

static void csr_free(void *user, void *memory)
{
    CsrFault *fault = user;
    assert(memory && fault->outstanding);
    --fault->outstanding;
    free(memory);
}

static void csr_allocation_sweep(void)
{
    const size_t offsets[] = {0, 1, 3, 4, 4}, destinations[] = {1, 0, 2, 3};
    const MeshGraphCsrInput input = {4, 4, offsets, destinations};
    const MeshAttr query[] = {{.key = "source", .kind = MESH_ATTR_U64},
                              {.key = "target", .kind = MESH_ATTR_U64, .as.u64 = 3}};
    const MeshRequest requests[] = {
        {"graph.reachability", query, 1}, {"graph.witness_path", query, 2}, {.operation_id = "graph.scc"},
    };
    const char *implementations[] = {"S36.csr.reachability.v1", "S36.csr.witness_path.v1", "S36.csr.scc.v1"};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    CsrFault fault = {0};
    config.allocator = (MeshAllocator){&fault, csr_alloc, csr_realloc, csr_free};
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    const size_t start = fault.calls;
    MeshValue *value = csr_input(ctx, &input);
    const size_t imports = fault.calls - start, live = fault.outstanding;
    assert(imports > 0);
    for (size_t i = 1; i <= imports; ++i) {
        fault.fail_at = fault.calls + i;
        const size_t work = mesh_context_usage(ctx).charged_work;
        check_csr_bad_import(ctx, &input, value, MESH_NOMEM);
        assert(fault.calls >= fault.fail_at && fault.outstanding == live && mesh_context_usage(ctx).charged_work > work);
        fault.fail_at = 0;
    }
    size_t calls = 0;
    for (size_t route = 0; route < sizeof requests / sizeof requests[0]; ++route) {
        const size_t prior = fault.calls;
        MeshValue *result = csr_call(ctx, implementations[route], &requests[route], value);
        const size_t count = fault.calls - prior;
        mesh_value_release(result);
        assert(count > 0 && fault.outstanding == live);
        for (size_t i = 1; i <= count; ++i) {
            fault.fail_at = fault.calls + i;
            const size_t work = mesh_context_usage(ctx).charged_work;
            csr_rejected(ctx, implementations[route], &requests[route], value, value, MESH_NOMEM);
            assert(fault.calls >= fault.fail_at && fault.outstanding == live && mesh_context_usage(ctx).charged_work > work);
            fault.fail_at = 0;
        }
        calls += count;
    }
    mesh_value_release(value);
    assert(mesh_context_destroy(ctx) == MESH_OK && fault.outstanding == 0);
    printf("S36 allocation faults passed (%zu import and %zu route allocations).\n", imports, calls);
}

int main(void)
{
    multiword_traversal_oracle();
    csr_shape_and_ownership();
    csr_scc_live_envelope();
    csr_output_caps();
    csr_work_caps();
    csr_allocation_sweep();
    MeshConfig cfg = mesh_config_default();
    MeshContext *c = NULL;
    assert(mesh_context_create(&cfg, &c) == MESH_OK);
    size_t off[] = {0, 1, 3, 3}, dst[] = {1, 0, 2};
    MeshGraphCsrInput g = {3, 3, off, dst};
    MeshValue *v = NULL;
    assert(mesh_value_import(c, "graph.csr@1", &g, sizeof g, &v) == MESH_OK);
    MeshAttr a[] = {{.key = "source", .kind = MESH_ATTR_U64, .as.u64 = 0},
                    {.key = "target", .kind = MESH_ATTR_U64, .as.u64 = 2}};
    MeshValue *o = call(c, v, "graph.reachability", a, 1);
    MeshBlob b = {0};
    assert(mesh_value_export(c, o, "array/row-major-u64", NULL, 0, &b) == MESH_OK);
    assert(b.size == 8 && ((uint64_t *)b.data)[0] == 7);
    mesh_blob_release(c, &b);
    mesh_value_release(o);
    o = call(c, v, "graph.witness_path", a, 2);
    assert(mesh_value_export(c, o, "array/row-major-u64", NULL, 0, &b) == MESH_OK);
    assert(b.size == 24 && ((uint64_t *)b.data)[0] == 0 && ((uint64_t *)b.data)[1] == 1 &&
           ((uint64_t *)b.data)[2] == 2);
    mesh_blob_release(c, &b);
    mesh_value_release(o);
    o = call(c, v, "graph.scc", NULL, 0);
    assert(mesh_value_export(c, o, "array/row-major-u64", NULL, 0, &b) == MESH_OK);
    assert(b.size == 24 && ((uint64_t *)b.data)[0] == ((uint64_t *)b.data)[1] &&
           ((uint64_t *)b.data)[1] != ((uint64_t *)b.data)[2]);
    mesh_blob_release(c, &b);
    mesh_value_release(o);
    mesh_value_release(v);
    dst[0] = 3;
    assert(mesh_value_import(c, "graph.csr@1", &g, sizeof g, &v) == MESH_INVALID);
    dst[0] = 1;
    off[1] = 4;
    assert(mesh_value_import(c, "graph.csr@1", &g, sizeof g, &v) == MESH_INVALID);
    off[1] = 1;
    size_t isolated_offsets[] = {0, 0, 0};
    MeshGraphCsrInput isolated = {2, 0, isolated_offsets, NULL};
    assert(mesh_value_import(c, "graph.csr@1", &isolated, sizeof isolated, &v) == MESH_OK);
    a[0].as.u64 = 0;
    a[1].as.u64 = 1;
    MeshRequest req = {"graph.witness_path", a, 2};
    const MeshValue *inputs[] = {v};
    o = NULL;
    assert(mesh_call(c, &req, inputs, 1, NULL, &o) == MESH_INVALID && !o);
    a[1].as.u64 = 0;
    o = call(c, v, "graph.witness_path", a, 2);
    assert(mesh_value_export(c, o, "array/row-major-u64", NULL, 0, &b) == MESH_OK);
    assert(b.size == sizeof(uint64_t) && ((uint64_t *)b.data)[0] == 0);
    mesh_blob_release(c, &b);
    mesh_value_release(o);
    mesh_value_release(v);
    assert(mesh_context_destroy(c) == MESH_OK);
    return 0;
}
