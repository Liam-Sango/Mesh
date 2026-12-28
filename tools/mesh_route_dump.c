/* Developer-only static client. Read the original tables independently of
 * the generated indexes so even an outdated index can be regenerated. */
#include "registry/modules.h"
#include "specialists/legacy/routes.h"
#include <stdio.h>
#include <string.h>

/* Verify that every indexed bucket returns exactly the old linear scan,
 * including pointer identity and registration order of tied candidates. */
static bool check_bucket(const char *key, bool selector)
{
    MeshRouteRange range;
    if (mesh_registry_lookup(NULL, key, selector, &range) != MESH_OK)
        return false;
    size_t matched = 0;
    for (size_t i = 0;; ++i) {
        const MeshBuiltinRoute *r = mesh_api_route_at(i);
        if (!r)
            return matched == range.count;
        const bool hit = selector ? !strcmp(key, r->implementation_id) || !strcmp(key, r->specialist_id)
                                  : !strcmp(key, r->operation_id);
        if (hit && mesh_registry_candidate(NULL, range, matched++) != r)
            return false;
    }
}

/* Lookup must charge for key comparisons, fail cleanly below the measured
 * cap and leave the context with no additional live storage. */
static bool check_budget(const char *key, bool selector)
{
    size_t work = mesh_config_default().budget.work_units;
    for (size_t trial = 0; trial < 3; ++trial) {
        MeshConfig config = mesh_config_default();
        config.budget.work_units = trial == 2 ? work - 1 : work;
        MeshContext *ctx = NULL;
        if (mesh_context_create(&config, &ctx) != MESH_OK)
            return false;
        const size_t initial = mesh_context_usage(ctx).live_bytes;
        MeshRouteRange range;
        MeshApiStatus status = mesh_registry_lookup(ctx, key, selector, &range);
        MeshAccounting used = mesh_context_usage(ctx);
        if (mesh_context_destroy(ctx) != MESH_OK || used.live_bytes != initial ||
            used.charged_work > config.budget.work_units)
            return false;
        if (trial == 2)
            return status == MESH_BUDGET && !range.count && !range.slots;
        if (status != MESH_OK || !range.count || !used.charged_work)
            return false;
        work = used.charged_work;
    }
    return false;
}

/* A false negative in either endpoint filter can hide a valid indirect
 * route. Reconstruct both sets from the declarations and require every
 * conversion to occur exactly once, including the legacy grid bridge. */
static bool check_conversions(void)
{
    bool sources[MESH_KIND_LIMIT] = {false}, targets[MESH_KIND_LIMIT] = {false};
    MeshRouteRange range = mesh_registry_conversions();
    size_t count = 0;
    for (size_t i = 0;; ++i) {
        const MeshBuiltinRoute *r = mesh_api_route_at(i);
        if (!r)
            break;
        if (r->input_count != 1 || (strncmp(r->operation_id, "convert.", 8) &&
                                     strcmp(r->implementation_id, "B11.grid.kronecker.v1")))
            continue;
        sources[r->inputs[0]] = targets[r->output] = true;
        size_t hits = 0;
        for (size_t j = 0; j < range.count; ++j)
            hits += mesh_registry_candidate(NULL, range, j) == r;
        if (hits != 1)
            return false;
        ++count;
    }
    for (size_t i = 0; i < MESH_KIND_LIMIT; ++i)
        for (size_t j = 0; j < MESH_KIND_LIMIT; ++j)
            if (mesh_registry_conversion_possible((MeshKind)i, (MeshKind)j) != (sources[i] && targets[j]))
                return false;
    return count == range.count;
}

static bool check_index(void)
{
    if (!check_budget(mesh_api_routes[0].operation_id, false) ||
        !check_budget(mesh_api_routes[0].implementation_id, true)) {
        fprintf(stderr, "Lookup accounting or rollback failed\n");
        return false;
    }
    size_t slot = 0;
    for (size_t group = 0;; ++group) {
        const MeshNativeModule *m = group ? mesh_registry_module_at(group - 1) : NULL;
        if (group && !m)
            return mesh_api_route_at(slot) == NULL && check_conversions();
        const MeshBuiltinRoute *routes = m ? m->routes : mesh_api_routes;
        const size_t count = m ? m->route_count : mesh_api_route_count;
        for (size_t i = 0; i < count; ++i) {
            const MeshBuiltinRoute *r = routes + i;
            if (mesh_api_route_at(slot++) != r || !check_bucket(r->operation_id, false) ||
                !check_bucket(r->implementation_id, true) || !check_bucket(r->specialist_id, true)) {
                fprintf(stderr, "Incorrect index for %s\n", r->implementation_id);
                return false;
            }
        }
    }
}

static int dump(size_t group, const MeshNativeModule *owner, const MeshBuiltinRoute *routes, size_t count)
{
    for (size_t i = 0; i < count; ++i) {
        const MeshBuiltinRoute *r = &routes[i];
        if (r->module != owner || r->input_count > MESH_API_INPUTS || r->output >= MESH_KIND_LIMIT) {
            fprintf(stderr, "Invalid module, arity or result for %s\n", r->implementation_id);
            return 1;
        }
        for (size_t j = 0; j < r->input_count; ++j)
            if (r->inputs[j] >= MESH_KIND_LIMIT)
                return 1;
        printf("%zu %zu %s %s %s %zu %d %d\n", group, i, r->specialist_id, r->implementation_id,
               r->operation_id, r->input_count, r->input_count ? (int)r->inputs[0] : -1, (int)r->output);
    }
    return 0;
}

int main(int argc, char **argv)
{
    if (argc == 2 && !strcmp(argv[1], "--check"))
        return check_index() ? 0 : 1;
    if (argc != 1)
        return 2;
    if (dump(0, NULL, mesh_api_routes, mesh_api_route_count))
        return 1;
    for (size_t i = 0;; ++i) {
        const MeshNativeModule *module = mesh_registry_module_at(i);
        if (!module)
            break;
        if (dump(i + 1, module, module->routes, module->route_count))
            return 1;
    }
    for (size_t kind = MESH_KIND_NUM_Z; kind < MESH_KIND_LIMIT; ++kind) {
        const MeshNativeModule *owner = mesh_native_owner((MeshKind)kind);
        size_t i = 0;
        while (mesh_registry_module_at(i) && mesh_registry_module_at(i) != owner)
            ++i;
        if (!owner || !mesh_registry_module_at(i)) {
            fprintf(stderr, "No registered payload owner for kind %zu\n", kind);
            return 1;
        }
    }
    return ferror(stdout) != 0;
}
