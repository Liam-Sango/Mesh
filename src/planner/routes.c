/* Search operand conversions and implementations together. Break ties among visited
 * candidates by stored size, conversion count and implementation IDs, in that order. */
#include "planner/steps.h"
#include "specialists/legacy/routes.h"
#include "registry/extension.h"
#include "core/vector.h"
#include <string.h>

MeshApiStatus mesh_plan_probe_route(const MeshBuiltinRoute *route, const MeshMetadata *const *inputs,
                                    const MeshRequest *request, MeshMetadata *meta, MeshApiBound *bound)
{
    MeshApiStatus status =
        (route->module ? route->module->probe : mesh_api_probe_builtin)(route, inputs, request, meta, bound);
    if (status != MESH_OK || meta->kind < MESH_KIND_NUM_Z || meta->kind > MESH_KIND_NUM_MINPLUS)
        return status;
    const MeshMetadata scalar =
        mesh_native_scalar_metadata(meta->info.domain, meta->info.coefficient_bits_upper);
    if (meta->retained_bytes < scalar.retained_bytes) {
        const size_t delta = scalar.retained_bytes - meta->retained_bytes;
        if (!mesh_api_add_size(bound->live_bytes, delta, &bound->live_bytes))
            return MESH_BUDGET;
        meta->retained_bytes = scalar.retained_bytes;
        meta->info.stored_bytes = scalar.info.stored_bytes;
        meta->info.bounds_known &= scalar.info.bounds_known;
    }
    return MESH_OK;
}

static bool lower_cost(MeshApiBound a, MeshApiBound b, bool memory)
{
    if (memory && a.live_bytes != b.live_bytes)
        return a.live_bytes < b.live_bytes;
    if (a.work != b.work)
        return a.work < b.work;
    return a.live_bytes < b.live_bytes;
}

typedef struct {
    MeshContext *ctx;
    const MeshPolicy *policy;
    MeshPolicy conversion_policy;
    const MeshMetadata *original[MESH_API_INPUTS], *formed[MESH_API_INPUTS];
    Node option, best;
    const MeshBuiltinRoute **conversions;
    size_t conversion_count, conversion_bytes;
    size_t *visits;
    bool pinned, limited, budget_refusal;
    MeshApiStatus reason;
    const char *why;
    ConsiderRoute consider;
    void *search;
} RouteSearch;

/* Compare the execution order of implementation IDs, including conversion steps. */
static const char *next_implementation(const Node *node, size_t *operand, size_t *step)
{
    while (*operand < node->ninputs) {
        const Conversion *conversion = &node->conversions[*operand];
        if (*step < conversion->count)
            return conversion->steps[(*step)++]->implementation_id;
        ++*operand;
        *step = 0;
    }
    if ((*operand)++ == node->ninputs)
        return node->route->implementation_id;
    return NULL;
}

int mesh_plan_compare_implementations(const Node *left, const Node *right)
{
    size_t a = 0, b = 0, a_step = 0, b_step = 0;
    for (;;) {
        const char *x = next_implementation(left, &a, &a_step);
        const char *y = next_implementation(right, &b, &b_step);
        if (!x || !y)
            return (x != NULL) - (y != NULL);
        const int comparison = strcmp(x, y);
        if (comparison)
            return comparison;
    }
}

size_t mesh_plan_conversion_steps(const Node *node)
{
    size_t steps = 0;
    for (size_t i = 0; i < node->ninputs; ++i)
        steps += node->conversions[i].count;
    return steps;
}

static bool route_better(const Node *a, const Node *b, bool memory)
{
    if (!b->route)
        return true;
    if (lower_cost(a->bound, b->bound, memory))
        return true;
    if (lower_cost(b->bound, a->bound, memory))
        return false;
    if (a->meta.info.stored_bytes != b->meta.info.stored_bytes)
        return a->meta.info.stored_bytes < b->meta.info.stored_bytes;
    const size_t a_steps = mesh_plan_conversion_steps(a), b_steps = mesh_plan_conversion_steps(b);
    if (a_steps != b_steps)
        return a_steps < b_steps;
    return mesh_plan_compare_implementations(a, b) < 0;
}

static bool eligible_conversion(const MeshBuiltinRoute *route, const MeshPolicy *policy)
{
    if (route->input_count != 1 || (route->dense && (policy->compact_only || !policy->allow_dense)) ||
        !precision_ok(policy->precision, route->guarantee))
        return false;
    if (mesh_extension_kind(route->output))
        return mesh_extension_is_conversion(route);
    return !strncmp(route->operation_id, "convert.", 8) ||
           !strcmp(route->implementation_id, "B11.grid.kronecker.v1");
}

static MeshApiStatus load_conversions(RouteSearch *search)
{
    MeshContext *ctx = search->ctx;
    size_t count = 0;
    for (size_t i = 0;; ++i) {
        const MeshBuiltinRoute *route = mesh_api_context_route_at(ctx, i);
        if (!route)
            break;
        const MeshApiStatus status = mesh_api_charge(ctx, 64);
        if (status != MESH_OK)
            return status;
        if (eligible_conversion(route, search->policy))
            ++count;
    }
    if (!count)
        return MESH_OK;
    if (!mesh_api_mul_size(count, sizeof *search->conversions, &search->conversion_bytes))
        return MESH_BUDGET;
    MeshApiStatus status = mesh_api_charge(ctx, search->conversion_bytes);
    if (status != MESH_OK)
        return status;
    search->conversions = mesh_plan_alloc(ctx, search->conversion_bytes, &status);
    if (!search->conversions)
        return status;
    for (size_t i = 0;; ++i) {
        const MeshBuiltinRoute *route = mesh_api_context_route_at(ctx, i);
        if (!route)
            break;
        status = mesh_api_charge(ctx, 64);
        if (status != MESH_OK)
            return status;
        if (!eligible_conversion(route, search->policy))
            continue;
        size_t position = search->conversion_count;
        while (position) {
            status = mesh_api_charge(ctx, 64);
            if (status != MESH_OK)
                return status;
            if (strcmp(search->conversions[position - 1]->implementation_id, route->implementation_id) <= 0)
                break;
            search->conversions[position] = search->conversions[position - 1];
            --position;
        }
        search->conversions[position] = route;
        ++search->conversion_count;
    }
    return MESH_OK;
}

static MeshApiStatus charge_probe(RouteSearch *search)
{
    if (!search->pinned && *search->visits >= search->ctx->config.budget.max_plan_candidates) {
        search->limited = true;
        return MESH_OK;
    }
    MeshApiStatus status = mesh_api_charge(search->ctx, PROBE_WORK);
    if (status == MESH_OK)
        ++*search->visits;
    return status;
}

static MeshApiStatus consider_formed_route(RouteSearch *search, MeshApiBound conversions)
{
    MeshApiStatus status = charge_probe(search);
    if (status != MESH_OK || search->limited)
        return status;
    Node *option = &search->option;
    const MeshBuiltinRoute *route = option->route;
    MeshMetadata meta;
    MeshApiBound bound;
    status = mesh_extension_kind(route->output)
                 ? mesh_extension_probe(search->ctx, route, search->formed, &option->req, search->policy,
                                        &meta, &bound)
                 : mesh_plan_probe_route(route, search->formed, &option->req, &meta, &bound);
    if (status != MESH_OK) {
        if (status == MESH_NOMEM)
            return status;
        if (status != MESH_NO_ROUTE && status != MESH_UNSUPPORTED) {
            search->reason = status;
            search->why = status == MESH_INVALID ? "invalid_attributes" : "probe_failure";
        }
        return MESH_OK;
    }
    if (!precision_ok(search->policy->precision, meta.info.guarantee)) {
        search->reason = MESH_GUARANTEE;
        search->why = "precision";
        return MESH_OK;
    }
    if (search->policy->result_format && strcmp(search->policy->result_format, meta.info.format_id)) {
        search->reason = MESH_NO_ROUTE;
        search->why = "incompatible_result";
        return MESH_OK;
    }
    if (mesh_api_check_metadata(search->ctx, &meta) != MESH_OK ||
        !combine_bound(bound, conversions, &bound) ||
        mesh_api_admit(search->ctx, bound.work, bound.live_bytes) != MESH_OK) {
        /* A compatible candidate exceeded the budget. A speculative
         * alternative failing its probe cannot invalidate that finding. */
        search->budget_refusal = true;
        return MESH_OK;
    }
    option->meta = meta;
    option->bound = bound;
    if (search->consider) {
        status = search->consider(search->search, option);
        if (status != MESH_OK)
            return status;
    }
    const size_t choice_steps =
        mesh_plan_conversion_steps(option) + mesh_plan_conversion_steps(&search->best);
    status = mesh_api_charge(search->ctx, 64 * (choice_steps + 1));
    if (status != MESH_OK)
        return status;
    if (route_better(option, &search->best, search->policy->prefer_memory)) {
        status = mesh_api_charge(search->ctx, sizeof search->best);
        if (status == MESH_OK)
            search->best = *option;
    }
    return status;
}

static MeshApiStatus search_operands(RouteSearch *search, size_t operand, MeshApiBound previous);

/* Explore only paths of this length. The mutable path belongs to one operand;
 * when it reaches its target, enumerate choices for the next operand. */
static MeshApiStatus search_conversion_depth(RouteSearch *search, size_t operand, size_t depth,
                                             MeshApiBound previous)
{
    Conversion *path = &search->option.conversions[operand];
    const MeshKind target = search->option.route->inputs[operand];
    for (size_t i = 0; i < search->conversion_count; ++i) {
        const MeshBuiltinRoute *route = search->conversions[i];
        MeshApiStatus status = mesh_api_charge(search->ctx, 8);
        if (status != MESH_OK)
            return status;
        if (route->inputs[0] != path->meta.kind || route->output == path->meta.kind ||
            (depth == 1) != (route->output == target))
            continue;
        status = mesh_api_charge(search->ctx, path->count);
        if (status != MESH_OK)
            return status;
        bool cycle = false;
        for (size_t j = 0; j < path->count; ++j)
            cycle |= route->output == path->steps[j]->inputs[0];
        if (cycle)
            continue;
        status = charge_probe(search);
        if (status != MESH_OK || search->limited)
            return status;
        const MeshMetadata *input[] = {&path->meta};
        const MeshRequest request = {.operation_id = route->operation_id};
        MeshMetadata meta;
        MeshApiBound bound;
        status = mesh_extension_kind(route->output)
                     ? mesh_extension_probe(search->ctx, route, input, &request, &search->conversion_policy,
                                            &meta, &bound)
                     : mesh_plan_probe_route(route, input, &request, &meta, &bound);
        if (status == MESH_NOMEM)
            return status;
        if (status != MESH_OK || meta.kind != route->output ||
            !precision_ok(search->policy->precision, meta.info.guarantee) ||
            mesh_api_check_metadata(search->ctx, &meta) != MESH_OK)
            continue;
        const MeshMetadata original = path->meta;
        const MeshApiBound earlier = path->bound;
        MeshApiBound combined;
        if (!combine_bound(earlier, bound, &combined))
            continue;
        path->meta = meta;
        path->bound = combined;
        path->steps[path->count++] = route;
        if (depth > 1) {
            status = search_conversion_depth(search, operand, depth - 1, previous);
        } else if (combine_bound(previous, combined, &bound)) {
            search->formed[operand] = &path->meta;
            status = search_operands(search, operand + 1, bound);
        }
        --path->count;
        path->meta = original;
        path->bound = earlier;
        if (status != MESH_OK || search->limited)
            return status;
    }
    return MESH_OK;
}

/* Finish one operand at a time. The next recursion level sees the converted metadata and the
 * accumulated bounds of the already selected paths. */
static MeshApiStatus search_operands(RouteSearch *search, size_t operand, MeshApiBound previous)
{
    if (operand == search->option.ninputs)
        return consider_formed_route(search, previous);
    const MeshMetadata *input = search->original[operand];
    if (input->kind == search->option.route->inputs[operand]) {
        search->formed[operand] = input;
        return search_operands(search, operand + 1, previous);
    }
    Conversion *path = &search->option.conversions[operand];
    path->meta = *input;
    path->bound = (MeshApiBound){0};
    path->count = 0;
    size_t max_depth = search->ctx->config.budget.max_conversion_depth;
    if (max_depth > MAX_CONVERSION_STEPS)
        max_depth = MAX_CONVERSION_STEPS;
    if (max_depth > search->conversion_count)
        max_depth = search->conversion_count;
    for (size_t depth = 1; depth <= max_depth; ++depth) {
        const MeshApiStatus status = search_conversion_depth(search, operand, depth, previous);
        if (status != MESH_OK || search->limited)
            return status;
    }
    return MESH_OK;
}

MeshApiStatus mesh_plan_select_route(MeshContext *ctx, Node *node, Node *nodes, const MeshPolicy *policy,
                                     const char *pin, size_t *visits, const char **why,
                                     ConsiderRoute consider, void *state)
{
    RouteSearch search = {.ctx = ctx,
                          .policy = policy,
                          .conversion_policy = *policy,
                          .option = *node,
                          .visits = visits,
                          .pinned = pin != NULL,
                          .reason = MESH_NO_ROUTE,
                          .why = "missing_specialist",
                          .consider = consider,
                          .search = state};
    search.conversion_policy.result_format = NULL;
    for (size_t i = 0; i < node->ninputs; ++i) {
        search.original[i] = &nodes[node->inputs[i]].meta;
        search.option.conversions[i].count = 0;
    }
    MeshApiStatus status = MESH_OK;
    bool loaded = false;
    /* Evaluate identity choices before spending probe capacity on conversions. */
    for (size_t pass = 0; pass < 2 && !search.limited; ++pass) {
        if (pass && (pin || !ctx->config.budget.max_conversion_depth ||
                     !strncmp(node->req.operation_id, "convert.", 8)))
            break;
        for (size_t i = 0; !search.limited; ++i) {
            const MeshBuiltinRoute *route = mesh_api_context_route_at(ctx, i);
            if (!route)
                break;
            status = mesh_api_charge(ctx, 3u * 40u);
            if (status != MESH_OK)
                goto done;
            if (strcmp(route->operation_id, node->req.operation_id) ||
                (pin && strcmp(pin, route->specialist_id) && strcmp(pin, route->implementation_id)))
                continue;
            if (!strcmp(search.why, "missing_specialist"))
                search.why = "incompatible_input";
            if (route->input_count != node->ninputs)
                continue;
            bool direct = true;
            for (size_t j = 0; j < route->input_count; ++j)
                direct &= search.original[j]->kind == route->inputs[j];
            if (direct == (pass != 0))
                continue;
            if (!pin &&
                (!ctx->config.budget.max_plan_states || *visits >= ctx->config.budget.max_plan_candidates)) {
                search.limited = true;
                break;
            }
            if (route->dense && (policy->compact_only || !policy->allow_dense)) {
                search.why = "explicit_output_disabled";
                continue;
            }
            if (!precision_ok(policy->precision, route->guarantee)) {
                search.reason = MESH_GUARANTEE;
                search.why = "precision";
                continue;
            }
            if (!direct && !loaded) {
                status = load_conversions(&search);
                if (status != MESH_OK)
                    goto done;
                loaded = true;
            }
            search.option.route = route;
            status = search_operands(&search, 0, (MeshApiBound){0});
            if (status != MESH_OK)
                goto done;
        }
    }
    if (search.best.route) {
        *node = search.best;
    } else {
        status = search.limited ? MESH_NO_ROUTE : search.budget_refusal ? MESH_BUDGET : search.reason;
    }

done:
    mesh_api_free(ctx, search.conversions, search.conversion_bytes);
    *why = search.limited ? "search_limit" : status == MESH_BUDGET ? "budget" : search.why;
    return status;
}
