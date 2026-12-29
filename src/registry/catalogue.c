/* Enumerate routes in stable specialist order and render descriptions without running extension
 * callbacks. */
#include "api/blob.h"
#include "api/native.h"
#include "registry/extension.h"
#include "core/interval.h"

#include <stdio.h>
#include <string.h>

/* Keep enumeration in catalogue order even when a module implements
 * nonconsecutive IDs or contributes several routes to one specialist. */
#include "registry/specialists.h"

/* The generated index verifies every catalogue ID has a built-in route. */
size_t mesh_registry_specialist_count(const MeshContext *ctx)
{
    const size_t count = sizeof specialist_ids / sizeof specialist_ids[0];
    return ctx ? count + mesh_extension_specialist_count(ctx) : 0;
}

const char *mesh_registry_specialist_id(const MeshContext *ctx, size_t index)
{
    if (!ctx)
        return NULL;
    const size_t count = sizeof specialist_ids / sizeof specialist_ids[0];
    return index < count ? specialist_ids[index] : mesh_extension_specialist_id(ctx, index - count);
}

typedef struct {
    char *data;
    size_t size, limit;
    MeshContext *meter;
    MeshApiStatus status;
} RegistryText;

static bool registry_work(RegistryText *text, size_t units)
{
    if (text->meter && text->status == MESH_OK && units)
        text->status = mesh_api_charge(text->meter, units);
    return text->status == MESH_OK;
}

/* Each byte pass includes the terminator if reached. Pay the next four-byte
 * unit before its first byte, never reading ahead across a string boundary. */
static int registry_compare(RegistryText *text, const char *left, const char *right)
{
    if (!text->meter)
        return strcmp(left, right);
    for (size_t i = 0;; ++i) {
        if (!registry_work(text, 2 + (i % 4 == 0 ? 2 : 0)))
            return 0;
        const unsigned char a = (unsigned char)left[i], b = (unsigned char)right[i];
        if (a != b) {
            if (!registry_work(text, 1))
                return 0;
            return a < b ? -1 : 1;
        }
        if (!registry_work(text, 1) || !a)
            return 0;
    }
}

static const char *registry_format(const MeshContext *ctx, MeshKind kind)
{
    return mesh_extension_kind(kind) ? mesh_extension_format_id(ctx, kind)
                                     : mesh_api_metadata(kind, 0, 0, 0).info.format_id;
}

typedef struct {
    const char *key, *contract;
} RegistryContract;

#include "registry/contracts.h"

static const char *find_contract(RegistryText *text, const RegistryContract *table, size_t count, const char *key)
{
    size_t first = 0;
    while (first < count) {
        if (!registry_work(text, 5)) /* visit, midpoint arithmetic and lookup */
            return NULL;
        size_t middle = first + (count - first) / 2;
        int order = registry_compare(text, key, table[middle].key);
        if (!registry_work(text, 1))
            return NULL;
        if (!order)
            return table[middle].contract;
        if (!registry_work(text, 1))
            return NULL;
        if (order < 0)
            count = middle;
        else {
            if (!registry_work(text, 1))
                return NULL;
            first = middle + 1;
        }
    }
    return NULL;
}

static const char *builtin_contract(RegistryText *text, const MeshBuiltinRoute *route)
{
    const char *specific = find_contract(text, registry_route_contracts,
                                         sizeof registry_route_contracts / sizeof registry_route_contracts[0],
                                         route->implementation_id);
    if (specific || text->status != MESH_OK)
        return specific;
    char key[128];
    if (text->meter) {
        size_t offset = 0;
        const char *parts[] = {route->specialist_id, route->operation_id};
        for (size_t i = 0; i < 2; ++i) {
            if (!registry_work(text, 1))
                return NULL;
            for (size_t j = 0;; ++j) {
                if (offset == sizeof key || !registry_work(text, 2 + (j % 4 == 0)))
                    return NULL;
                const char c = parts[i][j];
                if (!registry_work(text, offset % 4 == 0))
                    return NULL;
                key[offset++] = !c && !i ? ' ' : c;
                if (!c)
                    break;
            }
        }
    } else {
        int n = snprintf(key, sizeof key, "%s %s", route->specialist_id, route->operation_id);
        if (n < 0 || (size_t)n >= sizeof key)
            return NULL;
    }
    return find_contract(text, registry_contracts, sizeof registry_contracts / sizeof registry_contracts[0], key);
}

static bool registry_append(RegistryText *text, const char *data, size_t size)
{
    if (size > text->limit - text->size) {
        mesh_api_resource_failure(text->meter, MESH_RESOURCE_OUTPUT, size, text->limit - text->size);
        text->status = MESH_BUDGET;
        return false;
    }
    if (text->data && text->meter) {
        const size_t work = mesh_api_byte_work(text->size + size) - mesh_api_byte_work(text->size);
        if (!registry_work(text, work))
            return false;
    }
    if (text->data)
        memcpy(text->data + text->size, data, size);
    text->size += size;
    return true;
}

static bool registry_string(RegistryText *text, const char *value)
{
    size_t n = 0;
    for (;; ++n) {
        if (!registry_work(text, 2 + (n % 4 == 0)))
            return false;
        if (!value[n])
            return registry_append(text, value, n);
    }
}

static bool registry_append_quoted(RegistryText *text, const char *value)
{
    if (!registry_append(text, "\"", 1))
        return false;
    for (size_t i = 0;; ++i, ++value) {
        if (!registry_work(text, 2 + (i % 4 == 0)))
            return false;
        if (!*value)
            break;
        if (!registry_work(text, 1))
            return false;
        const unsigned char c = (unsigned char)*value;
        const bool slash = c == '\\';
        if (!slash && !registry_work(text, 1))
            return false;
        if (slash || c == '"') {
            if (!registry_append(text, "\\", 1) || !registry_append(text, value, 1))
                return false;
        } else if (!registry_work(text, 1)) {
            return false;
        } else if (c < 32) {
            if (!registry_work(text, 4))
                return false;
            static const char hex[] = "0123456789abcdef";
            const char escape[] = {'\\', 'u', '0', '0', hex[c >> 4], hex[c & 15]};
            if (!registry_append(text, escape, sizeof escape))
                return false;
        } else if (!registry_append(text, value, 1)) {
            return false;
        }
    }
    return registry_append(text, "\"", 1);
}

static MeshApiStatus describe_route(const MeshContext *ctx, const MeshBuiltinRoute *route,
                                    bool interval_environment, RegistryText *text)
{
    const bool extension = mesh_extension_kind(route->output);
    const bool unavailable =
        !extension && route->guarantee == MESH_PRECISION_ENCLOSED && !interval_environment;
    const char *availability = extension ? "extension-probe" : unavailable ? "unavailable" : "available";
    const char *reason = unavailable ? " reason=fp-environment" : "";
    const char *signature = NULL, *contract = NULL;
    if (extension)
        mesh_extension_describe_route(route, &signature, &contract);
    else
        contract = builtin_contract(text, route);
    if (text->status != MESH_OK)
        return text->status;

    if (!registry_work(text, 1))
        return text->status;
    const char *output = registry_format(ctx, route->output);
    if (!registry_compare(text, route->specialist_id, "S31") && route->output == MESH_KIND_NUM_NAT)
        output = "scalar.by-domain";
    if (!registry_work(text, 1))
        return text->status;
    const char *guarantee = route->guarantee == MESH_PRECISION_EXACT      ? "exact"
                            : route->guarantee == MESH_PRECISION_ENCLOSED ? "enclosed"
                                                                          : "ieee64";
    if (text->meter) {
        const char *prefix[] = {route->specialist_id, " ", route->implementation_id, " ",
                                route->operation_id, " "};
        for (size_t i = 0; i < sizeof prefix / sizeof prefix[0]; ++i)
            if (!registry_work(text, 1) || !registry_string(text, prefix[i]))
                return text->status;
        if (!route->input_count && !registry_append(text, "(none)", 6))
            return text->status;
        for (size_t i = 0; i < route->input_count; ++i)
            if (!registry_work(text, 2) || (i && !registry_append(text, ",", 1)) ||
                !registry_string(text, registry_format(ctx, route->inputs[i])))
                return text->status;
        const char *suffix[] = {" -> ", output, " ", guarantee, " status=", availability, reason};
        for (size_t i = 0; i < sizeof suffix / sizeof suffix[0]; ++i)
            if (!registry_work(text, 1) || !registry_string(text, suffix[i]))
                return text->status;
    } else {
        char inputs[128] = "(none)";
        size_t bytes = 0;
        for (size_t j = 0; j < route->input_count; ++j) {
            int n = snprintf(inputs + bytes, sizeof inputs - bytes, "%s%s", j ? "," : "",
                             registry_format(ctx, route->inputs[j]));
            if (n < 0 || (size_t)n >= sizeof inputs - bytes)
                return MESH_INTERNAL;
            bytes += (size_t)n;
        }
        char line[512];
        const int n = snprintf(line, sizeof line, "%s %s %s %s -> %s %s status=%s%s", route->specialist_id,
                               route->implementation_id, route->operation_id, inputs, output, guarantee,
                               availability, reason);
        if (n < 0 || (size_t)n >= sizeof line)
            return MESH_INTERNAL;
        if (!registry_append(text, line, (size_t)n))
            return MESH_BUDGET;
    }
    if ((signature && (!registry_append(text, " signature=", sizeof " signature=" - 1) ||
                       !registry_append_quoted(text, signature))) ||
        !registry_append(text, " contract=", sizeof " contract=" - 1) ||
        !(contract ? registry_append_quoted(text, contract) : registry_append(text, "unspecified", 11)) ||
        !registry_append(text, "\n", 1))
        return text->status;
    return MESH_OK;
}

static MeshApiStatus describe_routes(MeshContext *ctx, const char *id, bool interval_environment,
                                     RegistryText *text)
{
    MeshRouteRange candidates;
    MeshApiStatus lookup = mesh_registry_lookup(text->data && !text->meter ? NULL : ctx, id, true, &candidates);
    if (lookup != MESH_OK)
        return lookup;
    bool matched = false;
    for (size_t i = 0;; ++i) {
        if (!registry_work(text, 2))
            return text->status;
        const MeshBuiltinRoute *route = mesh_registry_candidate(ctx, candidates, i);
        if (!route)
            break;
        if (!text->data && !text->meter) {
            MeshApiStatus status = mesh_api_charge(ctx, 128);
            if (status != MESH_OK)
                return status;
        }
        if (registry_compare(text, id, route->specialist_id) &&
            registry_compare(text, id, route->implementation_id))
            continue;
        if (!registry_work(text, 1))
            return text->status;
        matched = true;
        const size_t before = text->size, limit = text->limit;
        if (!text->data && !text->meter) {
            const size_t available = ctx->config.budget.work_units - mesh_context_usage(ctx).charged_work;
            if (available < limit - before)
                text->limit = before + available;
        }
        MeshApiStatus status = describe_route(ctx, route, interval_environment, text);
        if (!text->data && !text->meter) {
            const MeshApiStatus charged = mesh_api_charge(ctx, text->size - before);
            if (status == MESH_OK)
                status = charged;
            text->limit = limit;
        }
        if (status != MESH_OK)
            return status;
    }
    return matched ? MESH_OK : MESH_UNSUPPORTED;
}

static MeshApiStatus describe(MeshContext *ctx, const char *id, MeshBlob *out)
{
    if (!ctx || !id || !out)
        return mesh_api_fail(ctx, MESH_INVALID, UINT32_MAX, NULL, NULL, NULL);
    mesh_api_clear_diagnostic(ctx);
    MeshContext *meter = mesh_api_v2(ctx) ? ctx : NULL;
    bool interval_environment;
    if (meter) {
        MeshApiStatus probe = mesh_api_from_core(mesh_interval_metered_support(meter, &interval_environment));
        if (probe != MESH_OK)
            return mesh_api_fail(ctx, probe, UINT32_MAX, NULL, NULL, NULL);
    } else {
        interval_environment = mesh_interval_supports_rounding();
    }
    RegistryText text = {.limit = ctx->config.budget.output_bytes - ctx->emitted_bytes, .meter = meter};
    MeshApiStatus status = describe_routes(ctx, id, interval_environment, &text);

    /* Admit both live buffers. V1 prepays the write pass. V2 meters it in place. */
    size_t work = 0, live = 0;
    if (status == MESH_OK && (!mesh_api_mul_size(text.size, 2, &live) || !mesh_api_add_size(live, 1, &work) ||
                              !mesh_api_add_size(work, sizeof(OwnedBlob), &live)))
        status = MESH_BUDGET;
    if (status == MESH_OK)
        status = mesh_api_admit(ctx, meter ? 1 : work, live);
    if (status == MESH_OK && !meter)
        status = mesh_api_charge(ctx, text.size);
    void *scratch = NULL;
    const size_t bytes = text.size;
    if (status == MESH_OK)
        status = mesh_api_alloc(ctx, bytes, &scratch);
    if (status == MESH_OK) {
        text = (RegistryText){.data = scratch, .limit = bytes, .meter = meter};
        status = describe_routes(ctx, id, interval_environment, &text);
        if (status == MESH_OK)
            status = mesh_api_blob(ctx, text.data, text.size, out);
    }
    mesh_api_free(ctx, scratch, bytes);
    return status == MESH_OK ? status : mesh_api_fail(ctx, status, UINT32_MAX, NULL, NULL, NULL);
}

MeshApiStatus mesh_registry_describe(MeshContext *ctx, const char *id, MeshBlob *out)
{
    if (!mesh_api_v2(ctx))
        return describe(ctx, id, out);
    mesh_api_work_enter(ctx);
    mesh_api_work_stage(ctx, "registry_description");
    MeshApiStatus status = mesh_api_charge(ctx, 1);
    if (status == MESH_OK)
        status = describe(ctx, id, out);
    else
        status = mesh_api_fail(ctx, status, UINT32_MAX, NULL, NULL, NULL);
    return mesh_api_work_leave(ctx, status);
}
