/* Compute validation overhead from planned shapes and enforce it against the actual output,
 * including nested tuples. */
#include "planner/steps.h"
#include "specialists/discrete/discrete.h"
#include "specialists/algebra/symbolic.h"
#include "specialists/linear/tensor.h"
#include "core/vector.h"
#include <math.h>
#include <string.h>

bool mesh_plan_overhead(const MeshPlan *plan, const Node *nodes, MeshApiBound *bound)
{
    size_t node_work, output_work, node_bytes, output_bytes, interval_work = 0;
    if (tolerance_requested(&plan->policy)) {
        for (size_t i = 0; i < plan->noutputs; ++i) {
            const MeshMetadata *meta = &nodes[plan->outputs[i]].meta;
            size_t visits = 0, cost;
            if (meta->kind == MESH_KIND_TUPLE && !mesh_native_tolerance_items(meta, &visits))
                return false;
            if (interval_vector(meta))
                visits = meta->layout[MESH_VECTOR_LENGTH];
            if (!mesh_api_mul_size(visits, CHECK_INTERVAL_WORK, &cost) ||
                !mesh_api_add_size(interval_work, cost, &interval_work))
                return false;
        }
    }
    if (mesh_api_v2(plan->ctx)) {
        /* A sum of sequential capacity bounds is sufficient. The fixed
         * terms cover staging arrays, traversals and one reservation entry.
         * Runtime re-probes and dispatches consume one event each. */
        size_t conversion_work = 0;
        for (size_t i = 0; i < plan->count; ++i) {
            const Node *node = &nodes[i];
            if (!node->used || node->input)
                continue;
            size_t cost;
            if (!mesh_api_mul_size(mesh_plan_conversion_steps(node), 2, &cost) ||
                !mesh_api_add_size(conversion_work, cost, &conversion_work))
                return false;
        }
        return mesh_api_mul_size(plan->count, sizeof(MeshValue *) + sizeof(size_t), &node_bytes) &&
               mesh_api_mul_size(plan->noutputs, sizeof(MeshValue *), &output_bytes) &&
               mesh_api_add_size(node_bytes, output_bytes, &bound->live_bytes) &&
               mesh_api_mul_size(plan->count, 4 * MESH_API_INPUTS + 8, &node_work) &&
               mesh_api_mul_size(plan->noutputs, 6, &output_work) &&
               mesh_api_add_size(node_work, output_work, &node_work) &&
               mesh_api_add_size(node_work, mesh_api_byte_work(bound->live_bytes), &node_work) &&
               mesh_api_add_size(node_work, interval_work, &node_work) &&
               mesh_api_add_size(node_work, plan->signature_work, &node_work) &&
               mesh_api_add_size(node_work, conversion_work, &node_work) &&
               mesh_api_add_size(node_work, 8, &bound->work);
    }
    return mesh_api_mul_size(plan->count, sizeof(MeshValue *) + sizeof(size_t) + RUN_NODE_WORK, &node_work) &&
           mesh_api_mul_size(plan->noutputs, sizeof(MeshValue *) + RUN_OUTPUT_WORK, &output_work) &&
           mesh_api_add_size(node_work, output_work, &node_work) &&
           mesh_api_add_size(node_work, interval_work, &node_work) &&
           mesh_api_add_size(node_work, plan->signature_work, &bound->work) &&
           mesh_api_mul_size(plan->count, sizeof(MeshValue *) + sizeof(size_t), &node_bytes) &&
           mesh_api_mul_size(plan->noutputs, sizeof(MeshValue *), &output_bytes) &&
           mesh_api_add_size(node_bytes, output_bytes, &bound->live_bytes);
}

static bool interval_width_ok(MeshInterval interval, const MeshPolicy *p)
{
    long double lo = interval.lower, hi = interval.upper;
    long double minimum = lo <= 0 && hi >= 0 ? 0 : fminl(fabsl(lo), fabsl(hi));
    long double width = hi - lo;
    long double relative = p->use_rel_tolerance ? (long double)p->rel_tolerance * minimum : 0;
    /* Round conservatively even where long double has binary64 precision. */
    if (!isfinite(width))
        return false;
    if (width > 0)
        width = nextafterl(width, INFINITY);
    if (relative > 0)
        relative = nextafterl(relative, 0);
    long double allowance = (p->use_abs_tolerance ? p->abs_tolerance : 0) + relative;
    if (allowance > 0)
        allowance = nextafterl(allowance, 0);
    return width <= allowance;
}

static MeshApiStatus validate_tolerance(MeshContext *ctx, const MeshValue *value, const MeshPolicy *policy, size_t *remaining)
{
    if (!*remaining)
        return MESH_STALE_PLAN;
    --*remaining;
    MeshApiStatus status = mesh_plan_v2_charge(ctx, 1);
    if (status != MESH_OK)
        return status;
    if (value->meta.kind == MESH_KIND_TUPLE) {
        for (size_t i = 0; i < value->data.tuple.count; ++i) {
            status = validate_tolerance(ctx, value->data.tuple.items[i], policy, remaining);
            if (status != MESH_OK)
                return status;
        }
    } else if (interval_vector(&value->meta)) {
        size_t count;
        const uint64_t *ids;
        const MeshNum *entries;
        if (mesh_vector_view(value, &count, &ids, &entries) != MESH_OK || count > *remaining)
            return MESH_STALE_PLAN;
        *remaining -= count;
        for (size_t i = 0; i < count; ++i) {
            status = mesh_plan_v2_charge(ctx, 1);
            if (status != MESH_OK)
                return status;
            if (!interval_width_ok(entries[i].interval, policy))
                return MESH_GUARANTEE;
        }
    } else if (value->meta.kind == MESH_KIND_INTERVAL) {
        if (!interval_width_ok(value->data.interval, policy))
            return MESH_GUARANTEE;
    } else if (value->meta.info.guarantee == MESH_PRECISION_ENCLOSED) {
        /* A compact enclosure without a width check cannot certify a
         * requested tolerance. Only published roots reach this check. */
        return MESH_GUARANTEE;
    }
    return MESH_OK;
}

MeshApiStatus mesh_plan_output_tolerance(MeshContext *ctx, const MeshValue *value, const MeshMetadata *planned,
                                         const MeshPolicy *policy)
{
    if (!precision_ok(policy->precision, value->meta.info.guarantee))
        return MESH_GUARANTEE;
    if (!tolerance_requested(policy))
        return MESH_OK;
    size_t available, required;
    if (!mesh_native_tolerance_items(planned, &available) ||
        !mesh_native_tolerance_items(&value->meta, &required) || required > available)
        return MESH_STALE_PLAN;
    return validate_tolerance(ctx, value, policy, &available);
}

/* Execution can tighten conservative estimates. Never accept a change of scalar domain or precision,
 * or an increase beyond the planned resource bounds. */
bool mesh_plan_metadata_within(const MeshMetadata *actual, const MeshMetadata *limit)
{
    const MeshValueInfo *a = &actual->info, *b = &limit->info;
    return actual->kind == limit->kind && a->domain == b->domain && a->guarantee == b->guarantee &&
           a->bounds_known && actual->retained_bytes <= limit->retained_bytes &&
           a->stored_bytes <= b->stored_bytes && a->coefficient_bits_upper <= b->coefficient_bits_upper &&
           a->terms_upper <= b->terms_upper && a->rank_upper <= b->rank_upper &&
           a->context_bits_upper <= b->context_bits_upper &&
           (!b->logical_axis_count_known ||
            (a->logical_axis_count_known && a->logical_axis_count == b->logical_axis_count)) &&
           actual->exponent_upper <= limit->exponent_upper && (!limit->unit_mass || actual->unit_mass) &&
           (!limit->normalized_enclosure || actual->normalized_enclosure) &&
           (!limit->integer_entries || actual->integer_entries) &&
           actual->factor_table_bits_upper <= limit->factor_table_bits_upper &&
           ((actual->kind != MESH_KIND_POLY_BOOL && actual->kind != MESH_KIND_WALSH) ||
            actual->layout[MESH_SYMBOLIC_CANDIDATES] <= limit->layout[MESH_SYMBOLIC_CANDIDATES]) &&
           (actual->kind != MESH_KIND_HAAR ||
            (actual->layout[MESH_HAAR_SIZE] == limit->layout[MESH_HAAR_SIZE] &&
             actual->layout[MESH_HAAR_COEFFICIENT_BITS] <= limit->layout[MESH_HAAR_COEFFICIENT_BITS] &&
             actual->layout[MESH_HAAR_ERROR_BITS] <= limit->layout[MESH_HAAR_ERROR_BITS])) &&
           (actual->kind != MESH_KIND_RELATION || a->domain != MESH_DOMAIN_Q ||
            mesh_plan_relation_bounds_fit(actual, limit)) &&
           (actual->kind != MESH_KIND_TT ||
            (a->domain != MESH_DOMAIN_Q && a->domain != MESH_DOMAIN_Z && a->domain != MESH_DOMAIN_NAT) ||
            mesh_plan_tt_bounds_fit(actual, limit));
}
