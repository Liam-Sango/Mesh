/* S37 — finite markov chains. */
/* Advance a row distribution by a stochastic transition matrix, condition on selected states or
 * evaluate a signed reward. Initial and transition rows must sum to one exactly. Enclosed
 * execution starts from validated rational input. Conditioning requires positive selected
 * mass. */
/* For w states, a direct step uses O(w²) arithmetic. Binary powering uses O(w³ log(k+1))
 * operations for k positive steps. */

#include "specialists/process/process_module.h"

enum { MESH_MARKOV_STATES = 0, MESH_MARKOV_ENCLOSED = 1 };

static bool markov_schedule(size_t states, size_t cells, uint64_t steps, MarkovSchedule *schedule)
{
    size_t levels = 0, row_products = 0;
    for (uint64_t remaining = steps; remaining; remaining >>= 1) {
        ++levels;
        row_products += (size_t)(remaining & 1);
    }
    size_t squares = levels ? levels - 1 : 0;
    size_t equivalent_rows;
    if (!mesh_api_mul_size(squares, states, &equivalent_rows) ||
        !mesh_api_add_size(equivalent_rows, row_products, &equivalent_rows))
        return false;
    if (steps <= equivalent_rows) {
        /* Applying T repeatedly costs less when there are few steps. */
        squares = 0;
        row_products = (size_t)steps;
    }
    size_t workspace = states, matrices;
    if ((row_products && !mesh_api_add_size(workspace, states, &workspace)) ||
        (squares &&
         (!mesh_api_mul_size(cells, 2, &matrices) || !mesh_api_add_size(workspace, matrices, &workspace))))
        return false;
    *schedule = (MarkovSchedule){squares, row_products, workspace};
    return true;
}

MeshApiStatus mesh_process_import_markov(MeshContext *ctx, const void *input, size_t size, MeshValue **out)
{
    if (!input || size != sizeof(MeshMarkovRationalInput))
        return MESH_INVALID;
    const MeshMarkovRationalInput *x = input;
    size_t n = x->states, cells, count, bytes, work, live, bits = 1;
    if (!n || !x->initial_numerators || !x->initial_denominators || !x->transition_numerators ||
        !x->transition_denominators)
        return MESH_INVALID;
    if (!mesh_api_mul_size(n, n, &cells) || !mesh_api_add_size(cells, n, &count) ||
        !mesh_api_mul_size(count, sizeof(MeshNum), &bytes) ||
        !mesh_api_add_size(bytes, sizeof(Markov), &bytes) || !mesh_api_mul_size(count, 65536, &work) ||
        !mesh_api_add_size(work, bytes + 4096, &work) || !mesh_api_mul_size(count, 256, &live) ||
        !mesh_api_add_size(live, bytes + 4096, &live))
        return MESH_RANGE;
    if (count > ctx->config.budget.max_terms)
        return MESH_BUDGET;
    MeshApiStatus s = mesh_api_admit(ctx, work, live);
    if (s != MESH_OK)
        return s;
    s = mesh_api_begin_kernel(ctx, work);
    if (s != MESH_OK)
        return s;
    MeshDenominatorBound initial = {.lcm = 1}, transitions = {.lcm = 1};
    for (size_t i = 0; i < count; i++) {
        uint64_t a = i < n ? x->initial_numerators[i] : x->transition_numerators[i - n],
                 b = i < n ? x->initial_denominators[i] : x->transition_denominators[i - n];
        if (!b || a > b) {
            s = MESH_INVALID;
            goto markov_done;
        }
        const uint64_t reduced = b / mesh_num_gcd_u64(a, b);
        mesh_num_denominator_add_u64(i < n ? &initial : &transitions, reduced);
        size_t z = mesh_process_uw(reduced);
        if (z > bits)
            bits = z;
    }
    MeshMetadata m = mesh_api_metadata(MESH_KIND_MARKOV, bytes, 0, count);
    m.layout[MESH_MARKOV_STATES] = n;
    m.layout[MARKOV_INITIAL_DENOMINATOR] = mesh_num_denominator_log2(initial);
    m.layout[MARKOV_TRANSITION_DENOMINATOR] = mesh_num_denominator_log2(transitions);
    m.info.domain = MESH_DOMAIN_Q;
    m.info.coefficient_bits_upper = bits;
    s = mesh_native_new(ctx, &m, bytes, out);
    if (s != MESH_OK)
        goto markov_done;
    Markov *p = (*out)->data.native.payload;
    p->n = n;
    for (size_t i = 0; i < count; i++) {
        uint64_t a = i < n ? x->initial_numerators[i] : x->transition_numerators[i - n],
                 b = i < n ? x->initial_denominators[i] : x->transition_denominators[i - n];
        s = mesh_process_rational_u64(ctx, a, b, &p->values[i]);
        if (s != MESH_OK)
            goto markov_fail;
    }
    for (size_t row = 0; row <= n; row++) {
        MeshNum sum = {0}, one = {0};
        s = mesh_num_i64(ctx, MESH_DOMAIN_Q, 0, &sum);
        for (size_t j = 0; s == MESH_OK && j < n; j++) {
            MeshNum z = {0};
            s = mesh_num_add(ctx, MESH_DOMAIN_Q, &sum, &p->values[row * n + j], &z);
            mesh_num_clear(ctx, &sum);
            sum = z;
        }
        if (s == MESH_OK)
            s = mesh_num_i64(ctx, MESH_DOMAIN_Q, 1, &one);
        int cmp = 0;
        if (s == MESH_OK)
            s = mesh_num_compare(ctx, MESH_DOMAIN_Q, &sum, &one, &cmp);
        mesh_num_clear(ctx, &sum);
        mesh_num_clear(ctx, &one);
        if (s != MESH_OK || cmp) {
            if (s == MESH_OK)
                s = MESH_INVALID;
            goto markov_fail;
        }
    }
    goto markov_done;
markov_fail:
    mesh_value_release(*out);
    *out = NULL;
markov_done:
    mesh_api_end_kernel(ctx);
    return s;
}

MeshApiStatus mesh_process_import_enclosed_markov(MeshContext *ctx, const void *input, size_t size,
                                                  MeshValue **out)
{
    MeshValue *exact = NULL;
    MeshApiStatus s = mesh_process_import_markov(ctx, input, size, &exact);
    if (s != MESH_OK)
        return s;
    Markov *p = exact->data.native.payload;
    size_t count = p->n * (p->n + 1), bytes = sizeof(Markov) + count * sizeof(MeshNum), work, live;
    if (!mesh_api_mul_size(count, 16384, &work) || !mesh_api_add_size(work, bytes + 4096, &work) ||
        !mesh_api_add_size(bytes, sizeof(MeshValue) + 4096, &live)) {
        mesh_value_release(exact);
        return MESH_RANGE;
    }
    s = mesh_api_admit(ctx, work, live);
    if (s != MESH_OK) {
        mesh_value_release(exact);
        return s;
    }
    s = mesh_api_begin_kernel(ctx, work);
    if (s != MESH_OK) {
        mesh_value_release(exact);
        return s;
    }
    MeshMetadata m = mesh_api_metadata(MESH_KIND_MARKOV, bytes, 0, count);
    m.layout[MESH_MARKOV_STATES] = p->n;
    m.layout[MESH_MARKOV_ENCLOSED] = 1;
    m.info.domain = MESH_DOMAIN_INTERVAL;
    m.info.guarantee = MESH_PRECISION_ENCLOSED;
    m.info.coefficient_bits_upper = 64;
    s = mesh_native_new(ctx, &m, bytes, out);
    if (s == MESH_OK) {
        Markov *z = (*out)->data.native.payload;
        z->n = p->n;
        for (size_t i = 0; i < count; i++) {
            s = mesh_num_enclose(ctx, &p->values[i], &z->values[i].interval);
            if (s != MESH_OK)
                break;
        }
        if (s != MESH_OK) {
            mesh_value_release(*out);
            *out = NULL;
        }
    }
    mesh_api_end_kernel(ctx);
    mesh_value_release(exact);
    return s;
}

MeshApiStatus mesh_process_probe_markov(const MeshBuiltinRoute *route, const MeshMetadata *input,
                                        const MeshRequest *request, MeshMetadata *out, MeshApiBound *bound)
{
    const bool condition = !strcmp(route->operation_id, "distribution.condition");
    const bool expect = !strcmp(route->operation_id, "distribution.expectation");
    const MeshAttr *steps = mesh_native_attr(request, "steps", MESH_ATTR_U64);
    const MeshAttr *indices = mesh_native_attr(request, "indices", MESH_ATTR_U64_LIST);
    const MeshAttr *numerators = mesh_native_attr(request, "numerators", MESH_ATTR_U64_LIST);
    const MeshAttr *denominators = mesh_native_attr(request, "denominators", MESH_ATTR_U64_LIST);
    const MeshAttr *negative = mesh_native_attr(request, "negative", MESH_ATTR_U64_LIST);
    const size_t states = input->layout[MESH_MARKOV_STATES];
    if (condition) {
        if (request->attr_count != (steps ? 2u : 1u) || !indices || indices->as.u64_list.length > states ||
            (indices->as.u64_list.length && !indices->as.u64_list.data))
            return MESH_INVALID;
    } else if (!steps || request->attr_count != (expect ? (negative ? 4u : 3u) : 1u) ||
               (expect &&
                (!numerators || !denominators || numerators->as.u64_list.length != states ||
                 denominators->as.u64_list.length != states || !numerators->as.u64_list.data ||
                 !denominators->as.u64_list.data ||
                 (negative && (negative->as.u64_list.length != states || !negative->as.u64_list.data))))) {
        return MESH_INVALID;
    }

    const uint64_t count = steps ? steps->as.u64 : 0;
    const MeshDomain domain = input->info.domain;
    size_t probability_bits = 64;
    if (domain == MESH_DOMAIN_Q) {
        /* Every intermediate row lifts to I T^k. Each partial matrix power
         * uses an exponent at most k. Nonnegative partial sums are at most 1. */
        const size_t transition_bits = input->layout[MARKOV_TRANSITION_DENOMINATOR];
        size_t power_bits = 0;
        if (transition_bits && (count > SIZE_MAX / transition_bits ||
                                !mesh_api_mul_size((size_t)count, transition_bits, &power_bits)))
            return MESH_BUDGET;
        if (!mesh_api_add_size(input->layout[MARKOV_INITIAL_DENOMINATOR], power_bits, &probability_bits) ||
            !mesh_api_add_size(probability_bits, 1, &probability_bits))
            return MESH_BUDGET;
    }

    size_t cells, matrix_terms, row_terms, ops, bytes, work, live, scratch, unit_work, heap;
    MarkovSchedule schedule;
    if (!mesh_api_mul_size(states, states, &cells) || !markov_schedule(states, cells, count, &schedule) ||
        !mesh_api_mul_size(cells, schedule.squares, &matrix_terms) ||
        !mesh_api_mul_size(matrix_terms, states, &matrix_terms) ||
        !mesh_api_mul_size(cells, schedule.row_products, &row_terms) ||
        !mesh_api_add_size(matrix_terms, row_terms, &ops) || !mesh_api_mul_size(ops, 4, &ops) ||
        !mesh_api_mul_size(states, condition ? 24 : 8, &work) || !mesh_api_add_size(ops, work, &ops) ||
        !mesh_num_bound(domain, probability_bits, &unit_work, &scratch) ||
        !mesh_api_mul_size(ops, unit_work, &work) ||
        !mesh_api_mul_size(schedule.workspace, sizeof(MeshNum), &bytes) ||
        !mesh_api_add_size(work, bytes, &work) || !mesh_api_add_size(work, 8192, &work) ||
        !mesh_api_mul_size(schedule.workspace, 4, &ops) || !mesh_api_add_size(ops, 16, &ops) ||
        !mesh_num_heap_bound(domain, probability_bits, ops, &heap) ||
        !mesh_api_add_size(bytes, heap, &live) || !mesh_api_add_size(live, scratch, &live) ||
        !mesh_api_add_size(live, 8192, &live))
        return MESH_RANGE;

    if (expect) {
        size_t reward_bits = probability_bits;
        if (domain == MESH_DOMAIN_Q) {
            /* A common reward denominator is a product of n u64 values.
             * Add one u64 width for the largest absolute reward. */
            if (!mesh_api_add_size(states, 1, &ops) || !mesh_api_mul_size(ops, 64, &ops) ||
                !mesh_api_add_size(reward_bits, ops, &reward_bits))
                return MESH_BUDGET;
        }
        /* The interval route also constructs each input reward as Q before
         * enclosing it. Reserve that conversion in the reward phase. */
        if (!mesh_num_bound(MESH_DOMAIN_Q, reward_bits, &unit_work, &scratch) ||
            !mesh_api_mul_size(states, 16, &ops) || !mesh_api_mul_size(ops, unit_work, &ops) ||
            !mesh_api_add_size(work, ops, &work) || !mesh_num_heap_bound(domain, reward_bits, 16, &heap) ||
            !mesh_api_add_size(live, heap, &live) || !mesh_api_add_size(live, scratch, &live))
            return MESH_RANGE;
        *out = mesh_native_scalar_metadata(domain, reward_bits);
    } else {
        const MeshApiStatus status = mesh_vector_metadata(domain, states, probability_bits, out);
        if (status != MESH_OK)
            return status;
    }
    if (!mesh_api_add_size(live, out->retained_bytes, &live) ||
        !mesh_api_add_size(work, out->info.stored_bytes, &work))
        return MESH_RANGE;
    *bound = (MeshApiBound){work, live};
    return MESH_OK;
}

/* Use the same schedule as the probe so the choice between repeated
 * steps and matrix powers respects the admitted workspace bound. */
MeshApiStatus mesh_process_run_markov(MeshContext *ctx, const MeshBuiltinRoute *r, const MeshValue *const *in,
                                      const MeshRequest *req, MeshValue **out)
{
    MeshMetadata meta;
    MeshApiBound bound;
    MeshApiStatus s = mesh_process_probe_markov(r, &in[0]->meta, req, &meta, &bound);
    if (s != MESH_OK)
        return s;
    const Markov *chain = in[0]->data.native.payload;
    const MeshDomain domain = in[0]->meta.info.domain;
    const size_t n = chain->n;
    const MeshAttr *step_attr = mesh_native_attr(req, "steps", MESH_ATTR_U64);
    const uint64_t steps = step_attr ? step_attr->as.u64 : 0;
    const bool condition = !strcmp(r->operation_id, "distribution.condition");
    const bool expect = !strcmp(r->operation_id, "distribution.expectation");
    size_t cells, bytes;
    MarkovSchedule schedule;
    if (!mesh_api_mul_size(n, n, &cells) || !markov_schedule(n, cells, steps, &schedule) ||
        !mesh_api_mul_size(schedule.workspace, sizeof(MeshNum), &bytes))
        return MESH_RANGE;
    s = mesh_api_admit(ctx, bound.work, bound.live_bytes);
    if (s != MESH_OK)
        return s;
    s = mesh_api_begin_kernel(ctx, bound.work);
    if (s != MESH_OK)
        return s;

    MeshNum *mem = NULL;
    s = mesh_api_alloc(ctx, bytes, (void **)&mem);
    if (s != MESH_OK)
        goto markov_end;
    memset(mem, 0, bytes);
    MeshNum *dist = mem, *next_row = mem + n;
    for (size_t i = 0; i < n; ++i) {
        s = mesh_num_copy(ctx, &chain->values[i], &dist[i]);
        if (s != MESH_OK)
            goto markov_end;
    }

    /* The first power borrows the immutable transition matrix. Only subsequent powers need writable
     * storage. Keep that distinction in the scratch estimate. */
    const MeshNum *transition = chain->values + n;
    const MeshNum *power = transition;
    const bool squaring = schedule.squares != 0;
    MeshNum *matrices = squaring ? mem + 2 * n : NULL;
    size_t slot = 0;
    for (uint64_t remaining = steps; remaining; remaining = squaring ? remaining >> 1 : remaining - 1) {
        if (!squaring || (remaining & 1)) {
            s = mesh_process_nmatmul_rows(ctx, domain, dist, power, next_row, 1, n);
            if (s != MESH_OK)
                goto markov_end;
            mesh_process_clear_nums(ctx, dist, n);
            MeshNum *old = dist;
            dist = next_row;
            next_row = old;
        }
        if (squaring && remaining > 1) {
            MeshNum *next_power = matrices + slot * cells;
            s = mesh_process_nmatmul(ctx, domain, power, power, next_power, n);
            if (s != MESH_OK)
                goto markov_end;
            if (power != transition)
                mesh_process_clear_nums(ctx, matrices + (slot ^ 1) * cells, cells);
            power = next_power;
            slot ^= 1;
        }
    }
    if (condition) {
        const MeshAttr *ids = mesh_native_attr(req, "indices", MESH_ATTR_U64_LIST);
        MeshNum sum = {0};
        s = mesh_num_i64(ctx, domain, 0, &sum);
        for (size_t j = 0; s == MESH_OK && j < ids->as.u64_list.length; j++) {
            uint64_t i = ids->as.u64_list.data[j];
            if (i >= n) {
                s = MESH_INVALID;
                break;
            }
            for (size_t z = 0; z < j; z++)
                if (ids->as.u64_list.data[z] == i) {
                    s = MESH_INVALID;
                    break;
                }
            if (s != MESH_OK)
                break;
            MeshNum next = {0};
            s = mesh_num_add(ctx, domain, &sum, &dist[i], &next);
            mesh_num_clear(ctx, &sum);
            sum = next;
        }
        if (s == MESH_OK && ((domain == MESH_DOMAIN_INTERVAL && sum.interval.lower <= 0) ||
                             (domain == MESH_DOMAIN_Q && mesh_num_is_zero(domain, &sum))))
            s = MESH_INVALID;
        for (size_t i = 0; s == MESH_OK && i < n; i++) {
            bool selected = false;
            for (size_t j = 0; j < ids->as.u64_list.length; j++)
                if (ids->as.u64_list.data[j] == i)
                    selected = true;
            if (selected) {
                MeshNum z = {0};
                s = mesh_num_div(ctx, domain, &dist[i], &sum, &z);
                if (s == MESH_OK) {
                    mesh_num_clear(ctx, &dist[i]);
                    dist[i] = z;
                }
            } else
                mesh_num_clear(ctx, &dist[i]);
        }
        mesh_num_clear(ctx, &sum);
        if (s != MESH_OK)
            goto markov_end;
    }
    if (expect) {
        const MeshAttr *num = mesh_native_attr(req, "numerators", MESH_ATTR_U64_LIST),
                       *den = mesh_native_attr(req, "denominators", MESH_ATTR_U64_LIST),
                       *negative = mesh_native_attr(req, "negative", MESH_ATTR_U64_LIST);
        MeshNum sum = {0};
        for (size_t i = 0; i < n; i++) {
            MeshNum reward = {0}, term = {0}, z = {0};
            s = mesh_process_rational_u64(ctx, num->as.u64_list.data[i], den->as.u64_list.data[i], &reward);
            if (s == MESH_OK && domain == MESH_DOMAIN_INTERVAL) {
                MeshInterval enclosure = {0};
                s = mesh_num_enclose(ctx, &reward, &enclosure);
                mesh_num_clear(ctx, &reward);
                reward.interval = enclosure;
            }
            if (s == MESH_OK && negative) {
                if (negative->as.u64_list.data[i] > 1)
                    s = MESH_INVALID;
                else if (negative->as.u64_list.data[i]) {
                    MeshNum neg = {0};
                    s = mesh_num_neg(ctx, domain, &reward, &neg);
                    if (s == MESH_OK) {
                        mesh_num_clear(ctx, &reward);
                        reward = neg;
                    }
                }
            }
            if (s == MESH_OK)
                s = mesh_num_mul(ctx, domain, &dist[i], &reward, &term);
            if (s == MESH_OK)
                s = mesh_num_add(ctx, domain, &sum, &term, &z);
            mesh_num_clear(ctx, &reward);
            mesh_num_clear(ctx, &term);
            if (s != MESH_OK) {
                mesh_num_clear(ctx, &z);
                mesh_num_clear(ctx, &sum);
                goto markov_end;
            }
            mesh_num_clear(ctx, &sum);
            sum = z;
        }
        s = mesh_native_number(ctx, domain, &sum, out);
        mesh_num_clear(ctx, &sum);
    } else {
        uint64_t *ids;
        MeshNum *entries;
        s = mesh_vector_new(ctx, &meta, out, &ids, &entries);
        if (s == MESH_OK)
            for (size_t i = 0; i < n; i++) {
                ids[i] = i;
                entries[i] = dist[i];
                memset(&dist[i], 0, sizeof dist[i]);
            }
    }
markov_end:
    if (mem) {
        mesh_process_clear_nums(ctx, mem, schedule.workspace);
        mesh_api_free(ctx, mem, bytes);
    }
    mesh_api_end_kernel(ctx);
    return s;
}
