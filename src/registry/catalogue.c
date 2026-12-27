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

static bool specialist_registered(const char *id)
{
    for (size_t i = 0;; ++i) {
        const MeshBuiltinRoute *route = mesh_api_route_at(i);
        if (!route)
            return false;
        if (strcmp(id, route->specialist_id) == 0)
            return true;
    }
}

size_t mesh_registry_specialist_count(const MeshContext *ctx)
{
    if (!ctx)
        return 0;
    size_t count = 0;
    for (size_t i = 0; i < sizeof specialist_ids / sizeof specialist_ids[0]; ++i) {
        count += specialist_registered(specialist_ids[i]);
    }
    return count + mesh_extension_specialist_count(ctx);
}

const char *mesh_registry_specialist_id(const MeshContext *ctx, size_t index)
{
    if (!ctx)
        return NULL;
    for (size_t i = 0; i < sizeof specialist_ids / sizeof specialist_ids[0]; ++i) {
        if (!specialist_registered(specialist_ids[i]))
            continue;
        if (!index--)
            return specialist_ids[i];
    }
    return mesh_extension_specialist_id(ctx, index);
}

static bool registry_match(const char *id, const MeshBuiltinRoute *route)
{
    return !strcmp(id, route->specialist_id) || !strcmp(id, route->implementation_id);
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

static const char *find_contract(const RegistryContract *table, size_t count, const char *key)
{
    size_t first = 0;
    while (first < count) {
        size_t middle = first + (count - first) / 2;
        int order = strcmp(key, table[middle].key);
        if (!order)
            return table[middle].contract;
        if (order < 0)
            count = middle;
        else
            first = middle + 1;
    }
    return NULL;
}

static const char *builtin_contract(const MeshBuiltinRoute *route)
{
    const char *specific = find_contract(registry_route_contracts,
                                         sizeof registry_route_contracts / sizeof registry_route_contracts[0],
                                         route->implementation_id);
    if (specific)
        return specific;
    char key[128];
    int n = snprintf(key, sizeof key, "%s %s", route->specialist_id, route->operation_id);
    if (n < 0 || (size_t)n >= sizeof key)
        return NULL;
    return find_contract(registry_contracts, sizeof registry_contracts / sizeof registry_contracts[0], key);
}

typedef struct {
    char *data;
    size_t size, limit;
} RegistryText;

static bool registry_append(RegistryText *text, const char *data, size_t size)
{
    if (size > text->limit - text->size)
        return false;
    if (text->data)
        memcpy(text->data + text->size, data, size);
    text->size += size;
    return true;
}

static bool registry_append_quoted(RegistryText *text, const char *value)
{
    if (!registry_append(text, "\"", 1))
        return false;
    for (; *value; ++value) {
        const unsigned char c = (unsigned char)*value;
        if (c == '\\' || c == '"') {
            if (!registry_append(text, "\\", 1) || !registry_append(text, value, 1))
                return false;
        } else if (c < 32) {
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
        contract = builtin_contract(route);

    char inputs[128] = "(none)";
    size_t bytes = 0;
    for (size_t j = 0; j < route->input_count; ++j) {
        int n = snprintf(inputs + bytes, sizeof inputs - bytes, "%s%s", j ? "," : "",
                         registry_format(ctx, route->inputs[j]));
        if (n < 0 || (size_t)n >= sizeof inputs - bytes)
            return MESH_INTERNAL;
        bytes += (size_t)n;
    }
    const char *output = registry_format(ctx, route->output);
    if (!strcmp(route->specialist_id, "S31") && route->output == MESH_KIND_NUM_NAT)
        output = "scalar.by-domain";
    const char *guarantee = route->guarantee == MESH_PRECISION_EXACT      ? "exact"
                            : route->guarantee == MESH_PRECISION_ENCLOSED ? "enclosed"
                                                                          : "ieee64";
    char line[512];
    const int n = snprintf(line, sizeof line, "%s %s %s %s -> %s %s status=%s%s", route->specialist_id,
                           route->implementation_id, route->operation_id, inputs, output, guarantee,
                           availability, reason);
    if (n < 0 || (size_t)n >= sizeof line)
        return MESH_INTERNAL;
    if (!registry_append(text, line, (size_t)n) ||
        (signature && (!registry_append(text, " signature=", sizeof " signature=" - 1) ||
                       !registry_append_quoted(text, signature))) ||
        !registry_append(text, " contract=", sizeof " contract=" - 1) ||
        !(contract ? registry_append_quoted(text, contract) : registry_append(text, "unspecified", 11)) ||
        !registry_append(text, "\n", 1))
        return MESH_BUDGET;
    return MESH_OK;
}

static MeshApiStatus describe_routes(MeshContext *ctx, const char *id, bool interval_environment,
                                     RegistryText *text)
{
    bool matched = false;
    for (size_t i = 0;; ++i) {
        const MeshBuiltinRoute *route = mesh_api_context_route_at(ctx, i);
        if (!route)
            break;
        if (!text->data) {
            MeshApiStatus status = mesh_api_charge(ctx, 128);
            if (status != MESH_OK)
                return status;
        }
        if (!registry_match(id, route))
            continue;
        matched = true;
        const size_t before = text->size, limit = text->limit;
        if (!text->data) {
            const size_t available = ctx->config.budget.work_units - mesh_context_usage(ctx).charged_work;
            if (available < limit - before)
                text->limit = before + available;
        }
        MeshApiStatus status = describe_route(ctx, route, interval_environment, text);
        if (!text->data) {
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

MeshApiStatus mesh_registry_describe(MeshContext *ctx, const char *id, MeshBlob *out)
{
    if (!ctx || !id || !out)
        return mesh_api_fail(ctx, MESH_INVALID, UINT32_MAX, NULL, NULL, NULL);
    mesh_api_clear_diagnostic(ctx);
    const bool interval_environment = mesh_interval_supports_rounding();
    RegistryText text = {.limit = ctx->config.budget.output_bytes - ctx->emitted_bytes};
    MeshApiStatus status = describe_routes(ctx, id, interval_environment, &text);

    /* Charge the write pass and admit scratch and the output blob together. */
    size_t work, live;
    if (status == MESH_OK && (!mesh_api_mul_size(text.size, 2, &live) || !mesh_api_add_size(live, 1, &work) ||
                              !mesh_api_add_size(work, sizeof(OwnedBlob), &live)))
        status = MESH_BUDGET;
    if (status == MESH_OK)
        status = mesh_api_admit(ctx, work, live);
    if (status == MESH_OK)
        status = mesh_api_charge(ctx, text.size);
    void *scratch = NULL;
    const size_t bytes = text.size;
    if (status == MESH_OK)
        status = mesh_api_alloc(ctx, bytes, &scratch);
    if (status == MESH_OK) {
        text = (RegistryText){.data = scratch, .limit = bytes};
        status = describe_routes(ctx, id, interval_environment, &text);
        if (status == MESH_OK)
            status = mesh_api_blob(ctx, text.data, text.size, out);
    }
    mesh_api_free(ctx, scratch, bytes);
    return status == MESH_OK ? status : mesh_api_fail(ctx, status, UINT32_MAX, NULL, NULL, NULL);
}
