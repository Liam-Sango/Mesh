/* Search operand conversions and implementations together. Break ties among visited
 * candidates by stored size, conversion count and implementation IDs, in that order. */
#include "planner/steps.h"
#include "specialists/legacy/routes.h"
#include "specialists/fields/field_wrapper.h"
#include "registry/extension.h"
#include "core/vector.h"
#include "core/execution.h"
#include <string.h>

MeshApiStatus mesh_plan_probe_route(MeshContext *ctx, const MeshBuiltinRoute *route,
                                    const MeshMetadata *const *inputs,
                                    const MeshRequest *request, MeshMetadata *meta, MeshApiBound *bound)
{
    MeshApiStatus status;
    if (!route->module)
        status = mesh_api_probe_builtin_for(ctx, route, inputs, request, meta, bound);
    else if (mesh_api_v2(ctx) && route->module->probe_metered)
        status = route->module->probe_metered(ctx, route, inputs, request, meta, bound);
    else
        status = route->module->probe(route, inputs, request, meta, bound);
    if (status == MESH_OK && mesh_api_v2(ctx) && !strcmp(route->specialist_id, "S49"))
        status = mesh_field_v2_bound(route, inputs[0], request, bound);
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
    bool pinned, limited, budget_refusal, visited_candidate;
    MeshApiStatus reason;
    MeshResourceKind refused_resource;
    size_t requested, available;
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
            return mesh_plan_step(conversion, (*step)++)->implementation_id;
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

bool mesh_plan_predict(const Node *node, size_t *estimate)
{
    /* Predict structural processing from the exposed result footprint. */
    if (mesh_extension_kind(node->route->output) || !node->meta.info.bounds_known)
        return false;
    return mesh_api_add_size(node->meta.info.terms_upper, mesh_plan_conversion_steps(node) + 1,
                             estimate);
}

static bool route_better(const Node *a, const Node *b, bool memory, bool v2)
{
    if (!b->route)
        return true;
    if (v2) {
        if (memory && a->bound.live_bytes != b->bound.live_bytes)
            return a->bound.live_bytes < b->bound.live_bytes;
        size_t x, y;
        const bool known_x = mesh_plan_predict(a, &x), known_y = mesh_plan_predict(b, &y);
        if (known_x != known_y)
            return known_x;
        if (known_x && x != y)
            return x < y;
        if (a->bound.live_bytes != b->bound.live_bytes)
            return a->bound.live_bytes < b->bound.live_bytes;
        return mesh_plan_compare_implementations(a, b) < 0;
    }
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

static MeshApiStatus eligible_conversion(MeshContext *ctx, const MeshBuiltinRoute *route,
                                         const MeshPolicy *policy, bool *eligible)
{
    *eligible = false;
    if (route->input_count != 1 || (route->dense && (policy->compact_only || !policy->allow_dense)) ||
        !precision_ok(policy->precision, route->guarantee))
        return MESH_OK;
    if (mesh_extension_kind(route->output)) {
        *eligible = mesh_extension_is_conversion(route);
        return MESH_OK;
    }
    if (strncmp(route->operation_id, "convert.", 8) &&
        strcmp(route->implementation_id, "B11.grid.kronecker.v1"))
        return MESH_OK;
    if (mesh_api_v2(ctx))
        return mesh_work_registered(ctx, route->implementation_id, eligible);
    *eligible = true;
    return MESH_OK;
}

static MeshApiStatus load_conversions(RouteSearch *search)
{
    MeshContext *ctx = search->ctx;
    MeshRouteRange candidates = mesh_registry_conversions();
    size_t count = 0;
    for (size_t i = 0;; ++i) {
        const MeshBuiltinRoute *route = mesh_registry_candidate(ctx, candidates, i);
        if (!route)
            break;
        const MeshApiStatus status = mesh_api_charge(ctx, mesh_api_v2(ctx) ? 1 : 64);
        if (status != MESH_OK)
            return status;
        bool eligible;
        MeshApiStatus enrollment = eligible_conversion(ctx, route, search->policy, &eligible);
        if (enrollment != MESH_OK)
            return enrollment;
        if (eligible)
            ++count;
    }
    if (!count)
        return MESH_OK;
    if (!mesh_api_mul_size(count, sizeof *search->conversions, &search->conversion_bytes))
        return MESH_BUDGET;
    MeshApiStatus status = mesh_plan_charge_pass(ctx, search->conversion_bytes);
    if (status != MESH_OK)
        return status;
    search->conversions = mesh_api_alloc_storage(ctx, search->conversion_bytes, &status);
    if (!search->conversions)
        return status;
    for (size_t i = 0;; ++i) {
        const MeshBuiltinRoute *route = mesh_registry_candidate(ctx, candidates, i);
        if (!route)
            break;
        status = mesh_api_charge(ctx, mesh_api_v2(ctx) ? 1 : 64);
        if (status != MESH_OK)
            return status;
        bool eligible;
        status = eligible_conversion(ctx, route, search->policy, &eligible);
        if (status != MESH_OK)
            return status;
        if (!eligible)
            continue;
        size_t position = search->conversion_count;
        while (position) {
            status = mesh_api_charge(ctx, mesh_api_v2(ctx) ? 1 : 64);
            if (status != MESH_OK)
                return status;
            const MeshBuiltinRoute *prior = search->conversions[position - 1];
            if (prior->inputs[0] < route->inputs[0] ||
                (prior->inputs[0] == route->inputs[0] &&
                 strcmp(prior->implementation_id, route->implementation_id) <= 0))
                break;
            search->conversions[position] = prior;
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
    MeshApiStatus status = mesh_api_charge(search->ctx, mesh_api_v2(search->ctx) ? 1 : PROBE_WORK);
    if (status == MESH_OK)
        ++*search->visits;
    return status;
}

static MeshApiStatus consider_formed_route(RouteSearch *search, AggregateBound conversions)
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
                 : mesh_plan_probe_route(search->ctx, route, search->formed, &option->req, &meta, &bound);
    if (status != MESH_OK) {
        if (status == MESH_NOMEM || (mesh_api_v2(search->ctx) && status == MESH_INTERNAL))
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
    const bool metadata_ok = mesh_api_check_metadata(search->ctx, &meta) == MESH_OK;
    AggregateBound total = {0};
    const bool representable = metadata_ok &&
                               combine_aggregate_bound(search->ctx, probed_bound(search->ctx, route, bound),
                                                       conversions, &total);
    if (representable)
        bound = total.bound;
    const bool v2 = mesh_api_v2(search->ctx);
    const size_t work = representable ? mesh_plan_admission_work(search->ctx, bound.work) : 0;
    if (!representable ||
        ((!v2 || !search->consider) && mesh_api_check_admit(search->ctx, work, bound.live_bytes) != MESH_OK)) {
        search->budget_refusal = true;
        if (v2) {
            const MeshBudget *limits = &search->ctx->config.budget;
            const size_t free_work = mesh_api_work_available(search->ctx);
            if (meta.info.coefficient_bits_upper > limits->max_coefficient_bits) {
                search->refused_resource = MESH_RESOURCE_COEFFICIENT_WIDTH;
                search->requested = meta.info.coefficient_bits_upper;
                search->available = limits->max_coefficient_bits;
            } else if (meta.info.terms_upper > limits->max_terms) {
                search->refused_resource = MESH_RESOURCE_TERMS;
                search->requested = meta.info.terms_upper;
                search->available = limits->max_terms;
            } else if (meta.info.rank_upper > limits->max_rank) {
                search->refused_resource = MESH_RESOURCE_RANK;
                search->requested = meta.info.rank_upper;
                search->available = limits->max_rank;
            } else if (meta.info.context_bits_upper > limits->max_context_bits) {
                search->refused_resource = MESH_RESOURCE_CONTEXT_WIDTH;
                search->requested = meta.info.context_bits_upper;
                search->available = limits->max_context_bits;
            } else if (!representable) {
                search->refused_resource = MESH_RESOURCE_ARITHMETIC_RANGE;
                search->requested = 0;
                search->available = 0;
            } else if (work > free_work) {
                search->refused_resource = MESH_RESOURCE_WORK;
                search->requested = work;
                search->available = free_work;
            } else {
                search->refused_resource = MESH_RESOURCE_LIVE_MEMORY;
                search->requested = bound.live_bytes;
                search->available = limits->live_bytes - mesh_context_usage(search->ctx).live_bytes;
            }
        }
        return MESH_OK;
    }
    option->meta = meta;
    option->bound = bound;
    option->work_overflow = total.work_overflow;
    if (search->consider) {
        /* The frontier retains its own winners. Do not keep a second
         * per-node winner that the frontier would immediately discard. */
        status = search->consider(search->search, option);
        if (status == MESH_OK)
            search->visited_candidate = true;
        return status;
    }
    const size_t choice_steps =
        mesh_plan_conversion_steps(option) + mesh_plan_conversion_steps(&search->best);
    status = mesh_api_charge(search->ctx, (mesh_api_v2(search->ctx) ? 1 : 64) * (choice_steps + 1));
    if (status != MESH_OK)
        return status;
    if (route_better(option, &search->best, search->policy->prefer_memory, mesh_api_v2(search->ctx))) {
        status = mesh_plan_charge_pass(search->ctx, sizeof search->best);
        if (status == MESH_OK) {
            mesh_plan_release_paths(search->ctx, &search->best);
            search->best = *option;
            mesh_plan_retain_paths(&search->best);
        }
    }
    return status;
}

static MeshApiStatus search_operands(RouteSearch *search, size_t operand, AggregateBound previous);

/* The target depth is fixed for this search branch. Reserve exactly its
 * remaining suffix and detach before changing a path retained by a winner. */
static MeshApiStatus push_step(MeshContext *ctx, Conversion *path, const MeshBuiltinRoute *route,
                               size_t depth)
{
    if (path->count < INLINE_CONVERSION_STEPS) {
        path->steps[path->count++] = route;
        return MESH_OK;
    }
    const size_t used = path->count - INLINE_CONVERSION_STEPS;
    if (!path->tail || path->tail->references > 1) {
        size_t bytes;
        if (!mesh_api_add_size(used, depth, &bytes) ||
            !mesh_api_mul_size(bytes, sizeof route, &bytes) ||
            !mesh_api_add_size(bytes, sizeof(ConversionTail), &bytes))
            return MESH_BUDGET;
        MeshApiStatus status = mesh_plan_charge_pass(ctx, bytes);
        if (status != MESH_OK)
            return status;
        ConversionTail *tail = mesh_api_alloc_storage(ctx, bytes, &status);
        if (!tail)
            return status;
        tail->references = 1;
        tail->bytes = bytes;
        if (used)
            memcpy((void *)tail->steps, path->tail->steps, used * sizeof route);
        mesh_plan_release_tail(ctx, path);
        path->tail = tail;
    }
    path->tail->steps[used] = route;
    ++path->count;
    return MESH_OK;
}

/* Each frame consumes one step and a finished path advances one operand. At most
 * MESH_API_INPUTS * MAX_CONVERSION_STEPS conversion frames can be active, plus
 * MESH_API_INPUTS + 1 operand frames. Store only the finished metadata in the path. */
static MeshApiStatus search_conversion_depth(RouteSearch *search, size_t operand, size_t depth,
                                             const MeshMetadata *input_meta, AggregateBound previous)
{
    Conversion *path = &search->option.conversions[operand];
    const MeshKind target = search->option.route->inputs[operand];
    /* The merged conversion table groups each source kind in the previous
     * implementation-ID tie order. Skip unrelated kinds without probing. */
    const MeshKind source = input_meta->kind;
    size_t first = 0, last = search->conversion_count;
    while (first < last) {
        MeshApiStatus status = mesh_api_charge(search->ctx, mesh_api_v2(search->ctx) ? 1 : 8);
        if (status != MESH_OK)
            return status;
        const size_t middle = first + (last - first) / 2;
        if (search->conversions[middle]->inputs[0] < source)
            first = middle + 1;
        else
            last = middle;
    }
    for (size_t i = first; i < search->conversion_count; ++i) {
        const MeshBuiltinRoute *route = search->conversions[i];
        MeshApiStatus status = mesh_api_charge(search->ctx, mesh_api_v2(search->ctx) ? 1 : 8);
        if (status != MESH_OK)
            return status;
        if (route->inputs[0] != source)
            break;
        if (route->output == source || (depth == 1) != (route->output == target))
            continue;
        status = mesh_api_charge(search->ctx, path->count);
        if (status != MESH_OK)
            return status;
        bool cycle = false;
        for (size_t j = 0; j < path->count; ++j)
            cycle |= route->output == mesh_plan_step(path, j)->inputs[0];
        if (cycle)
            continue;
        status = charge_probe(search);
        if (status != MESH_OK || search->limited)
            return status;
        const MeshMetadata *input[] = {input_meta};
        const MeshRequest request = {.operation_id = route->operation_id};
        MeshMetadata meta;
        MeshApiBound bound;
        status = mesh_extension_kind(route->output)
                     ? mesh_extension_probe(search->ctx, route, input, &request, &search->conversion_policy,
                                            &meta, &bound)
                     : mesh_plan_probe_route(search->ctx, route, input, &request, &meta, &bound);
        if (status == MESH_NOMEM || (mesh_api_v2(search->ctx) && status == MESH_INTERNAL))
            return status;
        if (status != MESH_OK || meta.kind != route->output ||
            !precision_ok(search->policy->precision, meta.info.guarantee) ||
            mesh_api_check_metadata(search->ctx, &meta) != MESH_OK)
            continue;
        const AggregateBound earlier = {path->bound, path->work_overflow};
        AggregateBound combined;
        if (!combine_aggregate_bound(search->ctx, earlier, probed_bound(search->ctx, route, bound), &combined)) {
            if (mesh_api_v2(search->ctx)) {
                search->budget_refusal = true;
                search->refused_resource = MESH_RESOURCE_ARITHMETIC_RANGE;
                search->requested = search->available = 0;
            }
            continue;
        }
        status = push_step(search->ctx, path, route, depth);
        if (status != MESH_OK)
            return status;
        path->bound = combined.bound;
        path->work_overflow = combined.work_overflow;
        if (depth > 1) {
            /* The parent frame keeps the step metadata alive while its descendants search. */
            status = search_conversion_depth(search, operand, depth - 1, &meta, previous);
        } else {
            AggregateBound total;
            if (combine_aggregate_bound(search->ctx, previous, combined, &total)) {
                path->meta = meta;
                search->formed[operand] = &path->meta;
                status = search_operands(search, operand + 1, total);
            } else if (mesh_api_v2(search->ctx)) {
                search->budget_refusal = true;
                search->refused_resource = MESH_RESOURCE_ARITHMETIC_RANGE;
                search->requested = search->available = 0;
            }
        }
        --path->count;
        if (path->count == INLINE_CONVERSION_STEPS)
            mesh_plan_release_tail(search->ctx, path);
        path->bound = earlier.bound;
        path->work_overflow = earlier.work_overflow;
        if (status != MESH_OK || search->limited)
            return status;
    }
    return MESH_OK;
}

/* Finish one operand at a time. The next recursion level sees the converted metadata and the
 * accumulated bounds of the already selected paths. */
static MeshApiStatus search_operands(RouteSearch *search, size_t operand, AggregateBound previous)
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
    path->work_overflow = false;
    size_t max_depth = search->ctx->config.budget.max_conversion_depth;
    if (max_depth > MAX_CONVERSION_STEPS)
        max_depth = MAX_CONVERSION_STEPS;
    if (max_depth > search->conversion_count)
        max_depth = search->conversion_count;
    for (size_t depth = 1; depth <= max_depth; ++depth) {
        const MeshApiStatus status = search_conversion_depth(search, operand, depth, input, previous);
        if (status != MESH_OK || search->limited)
            return status;
    }
    return MESH_OK;
}

/* For a one-operation graph the direct candidate is a complete plan. Include
 * staging, signature validation and any output tolerance checks in its cost. */
static bool single_route_fits(const MeshPlan *plan, Node *node, const Node *candidate, MeshApiBound *total)
{
    MeshApiBound overhead;
    const MeshMetadata saved = node->meta;
    node->meta = candidate->meta;
    const bool valid = mesh_plan_overhead(plan, plan->nodes, &overhead);
    node->meta = saved;
    return valid && combine_bound(overhead, candidate->bound, total) &&
           mesh_api_check_admit(plan->ctx, total->work, total->live_bytes) == MESH_OK;
}

MeshApiStatus mesh_plan_select_route(MeshPlan *plan, Node *node, Node *nodes, const MeshPolicy *policy,
                                     const char *pin, const char **why, ConsiderRoute consider, void *state)
{
    MeshContext *ctx = plan->ctx;
    const bool v2 = mesh_api_v2(ctx);
    size_t *visits = &plan->candidates;
    const size_t work_limit = ctx->execution->limits.work;
    if (v2)
        mesh_api_work_phase(ctx, (MeshNodeId)(node - nodes), "route_search");
    bool reserved = false;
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
        search.option.conversions[i] = (Conversion){0};
    }
    bool loaded = false, indirect = false;
    MeshRouteRange candidates;
    MeshApiStatus status = mesh_registry_lookup(ctx, pin ? pin : node->req.operation_id,
                                                pin != NULL, &candidates);
    if (status != MESH_OK)
        goto done;
    /* Do not spend speculative work on routes whose mismatching operands
     * lack a first or last conversion edge. Context extensions can add new edges. */
    /* Evaluate identity choices before spending probe capacity on conversions. */
    for (size_t pass = 0; pass < 2 && !search.limited; ++pass) {
        if (pass && (!indirect || pin || !ctx->config.budget.max_conversion_depth ||
                     !strncmp(node->req.operation_id, "convert.", 8)))
            break;
        if (pass && !consider && search.best.route && !v2) {
            /* Unpinned multi-operation graphs use the frontier. A partial
             * state there is not a fallback for the whole graph. Here the
             * direct winner has no tails and can stay in the plan while we
             * compare conversions. Bound charges at the execution layer so
             * extension probe work observes the same ceiling. */
            MeshApiBound total;
            if (single_route_fits(plan, node, &search.best, &total) &&
                total.work <= work_limit - ctx->execution->usage.work) {
                *node = search.best;
                /* A speculative probe must not strand an otherwise readable
                 * result. Leave room for one fixed-width scalar read (the
                 * 32-unit conversion and its emitted word). This reserves
                 * only available slack, never a new admission requirement. */
                const size_t slack = work_limit - total.work - ctx->execution->usage.work;
                const size_t read = 32 + sizeof(int64_t);
                ctx->execution->limits.work = work_limit - total.work - (slack < read ? slack : read);
                reserved = true;
            }
        }
        for (size_t i = 0; !search.limited; ++i) {
            const MeshBuiltinRoute *route = mesh_registry_candidate(ctx, candidates, i);
            if (!route)
                break;
            /* Built-in slots already match the lookup key. Only appended
             * extension routes require the full selector checks. */
            bool indexed = i < candidates.count;
            status = mesh_api_charge(ctx, v2 ? 1 : indexed ? (pin ? 40u : 8u) : 3u * 40u);
            if (status != MESH_OK)
                goto done;
            if (((pin || !indexed) && strcmp(route->operation_id, node->req.operation_id)) ||
                (!indexed && pin && strcmp(pin, route->specialist_id) && strcmp(pin, route->implementation_id)))
                continue;
            if (!strcmp(search.why, "missing_specialist"))
                search.why = "incompatible_input";
            if (route->input_count != node->ninputs)
                continue;
            bool direct = true, possible = true;
            for (size_t j = 0; j < route->input_count; ++j) {
                MeshKind source = search.original[j]->kind;
                if (source != route->inputs[j]) {
                    direct = false;
                    possible &= ctx->extensions || mesh_registry_conversion_possible(source, route->inputs[j]);
                }
            }
            if (!possible)
                continue;
            indirect |= !direct;
            if (direct == (pass != 0))
                continue;
            if (!pin &&
                (!ctx->config.budget.max_plan_states || *visits >= ctx->config.budget.max_plan_candidates)) {
                search.limited = true;
                break;
            }
            if (v2 && !mesh_extension_kind(route->output)) {
                bool enrolled;
                status = mesh_work_registered(ctx, route->implementation_id, &enrolled);
                if (status != MESH_OK)
                    goto done;
                if (!enrolled) {
                    search.why = "missing_v2_contract";
                    continue;
                }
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
            status = search_operands(&search, 0, (AggregateBound){0});
            if (status != MESH_OK)
                goto done;
        }
    }
done:
    if (!mesh_api_v2(ctx))
        ctx->execution->limits.work = work_limit;
    if (search.limited)
        plan->search_truncated = true;
    mesh_api_free(ctx, search.conversions, search.conversion_bytes);
    if (reserved && (status == MESH_BUDGET || status == MESH_OK)) {
        /* A better-scoring route can still need more live space or more
         * validation work. Recheck it after freeing the search table. */
        MeshApiBound total;
        status = MESH_OK;
        if (search.best.route == node->route || !single_route_fits(plan, node, &search.best, &total))
            goto cleanup;
    }
    if (status == MESH_OK && search.best.route) {
        /* Transfer the winning references to the compiled node. */
        *node = search.best;
        search.best.ninputs = 0;
    } else if (status == MESH_OK && !search.visited_candidate) {
        status = search.limited ? MESH_NO_ROUTE : search.budget_refusal ? MESH_BUDGET : search.reason;
        if (mesh_api_v2(ctx)) {
            if (search.limited)
                mesh_api_resource_failure(ctx, MESH_RESOURCE_SEARCH, 1, 0);
            else if (search.budget_refusal)
                mesh_api_resource_failure(ctx, search.refused_resource, search.requested, search.available);
            else if (!pin && indirect && !ctx->config.budget.max_conversion_depth)
                mesh_api_resource_failure(ctx, MESH_RESOURCE_CONVERSION_DEPTH, 1, 0);
        }
    }

cleanup:
    mesh_plan_release_paths(ctx, &search.best);
    *why = search.limited ? "search_limit" : status == MESH_BUDGET ? "budget" : search.why;
    return status;
}
