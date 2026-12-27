/* S31 — weighted finite automata. */
/* Evaluate a word, repeat a word or sum over all words of a given length. Natural weights sum run
 * weights. A deterministic machine needs one destination per symbol and state. Weighted inputs
 * need start and end vectors and a matrix per symbol. */
/* For N states and word length L, deterministic evaluation costs O(L). Repetition uses O(N)
 * scratch. Weighted powering uses dense matrix products costing O(N³) each. */

#include "specialists/process/process_module.h"

MeshApiStatus mesh_process_probe_automaton(const MeshBuiltinRoute *r, const MeshMetadata *const *in,
                                           const MeshRequest *req, MeshMetadata *out, MeshApiBound *b)
{
    if (in[0]->layout[MESH_AUTOMATON_WEIGHTED]) {
        bool total = !strcmp(r->operation_id, "automata.total_length"),
             repeat = !strcmp(r->operation_id, "automata.repeat_word");
        const MeshAttr *word = mesh_native_attr(req, "word", MESH_ATTR_U64_LIST),
                       *length = mesh_native_attr(req, total ? "length" : "repeat", MESH_ATTR_U64);
        if ((total && (req->attr_count != 1 || !length)) ||
            (!total && (!word || req->attr_count != (repeat ? 2u : 1u) || (repeat && !length) ||
                        (word->as.u64_list.length && !word->as.u64_list.data))))
            return MESH_INVALID;
        size_t n = in[0]->layout[MESH_AUTOMATON_STATES], cells, bits, all, w, scratch, heap, ops, work, live,
               rounds = 1;
        MeshDomain domain = in[0]->info.domain;
        if (!mesh_api_mul_size(n, n, &cells))
            return MESH_RANGE;
        all = in[0]->info.terms_upper;
        uint64_t steps = total ? length->as.u64 : repeat ? length->as.u64 : 1;
        size_t wordlen = total ? 1 : word->as.u64_list.length;
        for (uint64_t z = steps; z; z >>= 1)
            rounds++;
        if (domain == MESH_DOMAIN_BOOL)
            bits = 1;
        else {
            size_t transitions = 0;
            if (wordlen &&
                (steps > SIZE_MAX || !mesh_api_mul_size((size_t)(steps ? steps : 1), wordlen, &transitions)))
                return MESH_BUDGET;
            const size_t alphabet = in[0]->layout[MESH_AUTOMATON_ALPHABET];
            size_t terms, state_steps, path_bits, symbol_bits;
            if (!mesh_api_add_size(transitions, 2, &terms))
                return MESH_BUDGET;
            if (domain == MESH_DOMAIN_MINPLUS) {
                /* Each finite minimum is one path cost. Its sum uses up to
                 * one coefficient per transition plus two endpoints. */
                if (!mesh_api_mul_size(terms, in[0]->info.coefficient_bits_upper, &bits) ||
                    !mesh_api_add_size(bits, mesh_api_ceil_log2(terms), &bits))
                    return MESH_BUDGET;
            } else {
                if (domain == MESH_DOMAIN_Q) {
                    /* Lift all path weights to a common denominator. Each
                     * selected entry replaces its denominator by its numerator. */
                    size_t entries, endpoints;
                    if (!mesh_api_mul_size(cells, alphabet, &entries) ||
                        !mesh_api_mul_size(entries, transitions, &entries) ||
                        !mesh_api_mul_size(n, 2, &endpoints) ||
                        !mesh_api_add_size(entries, endpoints, &terms))
                        return MESH_BUDGET;
                }
                /* Count every state sequence and, for totals, every word. */
                if (!mesh_api_mul_size(terms, in[0]->info.coefficient_bits_upper, &bits) ||
                    !mesh_api_add_size(transitions, 1, &state_steps) ||
                    !mesh_api_mul_size(state_steps, mesh_api_ceil_log2(n), &path_bits) ||
                    !mesh_api_mul_size(transitions, total ? mesh_api_ceil_log2(alphabet) : 0, &symbol_bits) ||
                    !mesh_api_add_size(bits, path_bits, &bits) ||
                    !mesh_api_add_size(bits, symbol_bits, &bits))
                    return MESH_BUDGET;
            }
        }
        if (!mesh_num_bound(domain, bits, &w, &scratch) || !mesh_api_add_size(wordlen, rounds, &ops) ||
            !mesh_api_mul_size(ops, 4, &ops) || !mesh_api_add_size(ops, 8, &ops) ||
            !mesh_api_add_size(ops, in[0]->layout[MESH_AUTOMATON_ALPHABET], &ops) ||
            !mesh_api_mul_size(ops, cells, &ops) || !mesh_api_mul_size(ops, n, &ops) ||
            !mesh_api_mul_size(ops, w, &work) || !mesh_api_add_size(work, 8192, &work) ||
            !mesh_api_mul_size(cells, 5 * sizeof(MeshNum), &live) || !mesh_api_mul_size(all, 8, &ops) ||
            !mesh_num_heap_bound(domain, bits, ops, &heap) || !mesh_api_add_size(live, heap, &live) ||
            !mesh_api_add_size(live, scratch, &live) || !mesh_api_add_size(live, 8192, &live))
            return MESH_RANGE;
        b->work = work;
        b->live_bytes = live;
        *out = mesh_native_scalar_metadata(domain, bits);
        return MESH_OK;
    }

    bool total = !strcmp(r->operation_id, "automata.total_length"),
         repeat = !strcmp(r->operation_id, "automata.repeat_word");
    const MeshAttr *word = mesh_native_attr(req, "word", MESH_ATTR_U64_LIST),
                   *length = mesh_native_attr(req, total ? "length" : "repeat", MESH_ATTR_U64);
    if ((total && (req->attr_count != 1 || !length)) ||
        (!total && (!word || req->attr_count != (repeat ? 2u : 1u) || (repeat && !length))))
        return MESH_INVALID;
    if (word && word->as.u64_list.length && !word->as.u64_list.data)
        return MESH_INVALID;
    const size_t n = in[0]->layout[MESH_AUTOMATON_STATES], alphabet = in[0]->layout[MESH_AUTOMATON_ALPHABET];
    const size_t wordlen = word ? word->as.u64_list.length : 0;
    size_t rounds = 0, bits = 1, visits, temp = 0;
    for (uint64_t k = length ? length->as.u64 : 0; k; k >>= 1)
        ++rounds;
    if (total) {
        const size_t lg = mesh_api_ceil_log2(alphabet);
        if (lg) {
            if (length->as.u64 > 61u / lg)
                return MESH_BUDGET;
            bits = (size_t)length->as.u64 * lg + 1;
        }
        size_t cells, cube, setup;
        if (!mesh_api_mul_size(n, n, &cells) || !mesh_api_mul_size(cells, n, &cube) ||
            !mesh_api_mul_size(cube, 2 * rounds + 1, &visits) || !mesh_api_mul_size(n, alphabet, &setup) ||
            !mesh_api_add_size(visits, setup, &visits) || !mesh_api_mul_size(visits, 64, &visits) ||
            !mesh_api_mul_size(cells, 3 * sizeof(int64_t), &temp))
            return MESH_RANGE;
    } else {
        /* Validate the word, then walk it once or build and power its state map. */
        visits = wordlen;
        if (repeat && wordlen && rounds) {
            size_t map_visits;
            if (!mesh_api_add_size(wordlen, rounds + 1, &map_visits) ||
                !mesh_api_mul_size(n, map_visits, &map_visits) ||
                !mesh_api_add_size(visits, map_visits, &visits) ||
                !mesh_api_mul_size(n, 2 * sizeof(size_t), &temp))
                return MESH_RANGE;
        } else if (!repeat && !mesh_api_add_size(visits, wordlen, &visits))
            return MESH_RANGE;
        if (!mesh_api_mul_size(visits, 16, &visits))
            return MESH_RANGE;
    }
    if (!mesh_api_add_size(visits, 8192, &b->work) || !mesh_api_add_size(temp, 8192, &b->live_bytes))
        return MESH_RANGE;
    *out = mesh_native_scalar_metadata(MESH_DOMAIN_NAT, bits);
    return MESH_OK;
}

MeshApiStatus mesh_process_import_automaton(MeshContext *ctx, const void *input, size_t size, MeshValue **out)
{
    if (!input || size != sizeof(MeshDeterministicAutomatonInput))
        return MESH_INVALID;
    const MeshDeterministicAutomatonInput *x = input;
    size_t cells, bytes, work, live;
    if (!x->states || !x->alphabet || x->start >= x->states || !x->transition || !x->accept)
        return MESH_INVALID;
    if (!mesh_api_mul_size(x->states, x->alphabet, &cells) || !mesh_api_add_size(cells, x->states, &cells) ||
        !mesh_api_mul_size(cells, sizeof(size_t), &bytes) ||
        !mesh_api_add_size(bytes, sizeof(Automaton), &bytes) || !mesh_api_mul_size(bytes, 3, &work) ||
        !mesh_api_add_size(work, 4096, &work) || !mesh_api_add_size(bytes, sizeof(MeshValue), &live))
        return MESH_RANGE;
    if (cells > ctx->config.budget.max_terms)
        return MESH_BUDGET;
    MeshApiStatus s = mesh_api_admit(ctx, work, live);
    if (s != MESH_OK)
        return s;
    s = mesh_api_begin_kernel(ctx, work);
    if (s != MESH_OK)
        return s;
    for (size_t i = 0; i < x->states * x->alphabet; i++)
        if (x->transition[i] >= x->states) {
            s = MESH_INVALID;
            goto end_auto;
        }
    for (size_t i = 0; i < x->states; i++)
        if (x->accept[i] > 1) {
            s = MESH_INVALID;
            goto end_auto;
        }
    MeshMetadata m = mesh_api_metadata(MESH_KIND_AUTOMATON, bytes, 0, cells);
    m.layout[MESH_AUTOMATON_STATES] = x->states;
    m.layout[MESH_AUTOMATON_ALPHABET] = x->alphabet;
    m.info.coefficient_bits_upper = 1;
    s = mesh_native_new(ctx, &m, bytes, out);
    if (s == MESH_OK) {
        Automaton *p = (*out)->data.native.payload;
        p->states = x->states;
        p->alphabet = x->alphabet;
        p->start = x->start;
        memcpy(p->data, x->transition, (cells - x->states) * sizeof(size_t));
        for (size_t i = 0; i < x->states; i++)
            p->data[cells - x->states + i] = x->accept[i];
    }
end_auto:
    mesh_api_end_kernel(ctx);
    return s;
}

MeshApiStatus mesh_process_import_weighted_automaton(MeshContext *ctx, const void *input, size_t size,
                                                     MeshValue **out)
{
    if (!input || size != sizeof(MeshWeightedAutomatonInput))
        return MESH_INVALID;
    const MeshWeightedAutomatonInput *x = input;
    size_t cells, count, bytes, bits = 1, work, live, w, scratch, heap;
    if (!x->states || !x->alphabet || !x->start || !x->end || !x->transitions)
        return MESH_INVALID;
    if (x->domain != MESH_DOMAIN_BOOL && x->domain != MESH_DOMAIN_NAT && x->domain != MESH_DOMAIN_Q &&
        x->domain != MESH_DOMAIN_MINPLUS)
        return MESH_UNSUPPORTED;
    size_t endpoints;
    if (!mesh_api_mul_size(x->states, 2, &endpoints) || !mesh_api_mul_size(x->states, x->states, &cells) ||
        !mesh_api_mul_size(cells, x->alphabet, &count) || !mesh_api_add_size(count, endpoints, &count) ||
        !mesh_api_mul_size(count, sizeof(MeshNum), &bytes) ||
        !mesh_api_add_size(bytes, sizeof(WeightedAutomaton), &bytes))
        return MESH_RANGE;
    if (count > ctx->config.budget.max_terms)
        return MESH_BUDGET;
    for (size_t i = 0; i < count; i++) {
        const MeshNumberInput *v = i < x->states   ? &x->start[i]
                                   : i < endpoints ? &x->end[i - x->states]
                                                   : &x->transitions[i - endpoints];
        const MeshIntegerInput *parts[] = {&v->numerator, &v->denominator};
        for (size_t j = 0; j < ((x->domain == MESH_DOMAIN_Q || x->domain == MESH_DOMAIN_MINPLUS) ? 2u : 1u);
             j++) {
            size_t z = parts[j]->limb_count;
            if (z && !parts[j]->limbs)
                return MESH_INVALID;
            if (z > SIZE_MAX / 32)
                return MESH_RANGE;
            if (z) {
                size_t b = (z - 1) * 32 + mesh_process_uw(parts[j]->limbs[z - 1]);
                if (b > bits)
                    bits = b;
            }
        }
    }
    if (!mesh_num_bound(x->domain, bits, &w, &scratch) || !mesh_api_mul_size(count, w, &work) ||
        !mesh_api_add_size(work, bytes, &work) || !mesh_api_add_size(work, 4096, &work) ||
        !mesh_num_heap_bound(x->domain, bits, count, &heap) || !mesh_api_add_size(bytes, heap, &live) ||
        !mesh_api_add_size(live, scratch, &live) || !mesh_api_add_size(live, sizeof(MeshValue), &live))
        return MESH_RANGE;
    MeshApiStatus s = mesh_api_admit(ctx, work, live);
    if (s != MESH_OK)
        return s;
    s = mesh_api_begin_kernel(ctx, work);
    if (s != MESH_OK)
        return s;
    MeshMetadata m = mesh_api_metadata(MESH_KIND_AUTOMATON, bytes, 0, count);
    m.layout[MESH_AUTOMATON_STATES] = x->states;
    m.layout[MESH_AUTOMATON_ALPHABET] = x->alphabet;
    m.layout[MESH_AUTOMATON_WEIGHTED] = 1;
    m.info.domain = x->domain;
    m.info.coefficient_bits_upper = bits;
    s = mesh_native_new(ctx, &m, bytes, out);
    if (s != MESH_OK)
        goto weighted_end;
    WeightedAutomaton *p = (*out)->data.native.payload;
    p->n = x->states;
    p->alphabet = x->alphabet;
    p->count = count;
    p->domain = x->domain;
    for (size_t i = 0; i < count; i++) {
        const MeshNumberInput *v = i < x->states       ? &x->start[i]
                                   : i < 2 * x->states ? &x->end[i - x->states]
                                                       : &x->transitions[i - 2 * x->states];
        s = mesh_num_import(ctx, x->domain, v, &p->data[i]);
        if (s == MESH_OK && x->domain == MESH_DOMAIN_Q && p->data[i].numerator.sign < 0)
            s = MESH_INVALID;
        if (s != MESH_OK) {
            mesh_value_release(*out);
            *out = NULL;
            break;
        }
        (*out)->meta.info.stored_bytes += mesh_num_heap_bytes(&p->data[i]);
        (*out)->meta.retained_bytes += mesh_num_heap_bytes(&p->data[i]);
    }
weighted_end:
    mesh_api_end_kernel(ctx);
    return s;
}

MeshApiStatus mesh_process_run_weighted_automaton(MeshContext *ctx, const MeshBuiltinRoute *r,
                                                  const MeshValue *const *in, const MeshRequest *req,
                                                  MeshValue **out)
{
    const MeshMetadata *im[] = {&in[0]->meta};
    MeshMetadata meta;
    MeshApiBound bound;
    MeshApiStatus s = mesh_process_probe_automaton(r, im, req, &meta, &bound);
    if (s != MESH_OK)
        return s;
    s = mesh_api_admit(ctx, bound.work, bound.live_bytes);
    if (s != MESH_OK)
        return s;
    s = mesh_api_begin_kernel(ctx, bound.work);
    if (s != MESH_OK)
        return s;
    WeightedAutomaton *p = in[0]->data.native.payload;
    size_t n = p->n, cells = n * n, bytes = 3 * cells * sizeof(MeshNum);
    MeshDomain domain = p->domain;
    MeshNum *mem = NULL;
    s = mesh_api_alloc(ctx, bytes, (void **)&mem);
    if (s != MESH_OK)
        goto weighted_run_end;
    memset(mem, 0, bytes);
    MeshNum *base = mem, *acc = base + cells, *tmp = acc + cells, *trans = p->data + 2 * n;
    bool total = !strcmp(r->operation_id, "automata.total_length"),
         repeat = !strcmp(r->operation_id, "automata.repeat_word");
    if (domain == MESH_DOMAIN_MINPLUS)
        for (size_t i = 0; i < 2 * cells; i++)
            mem[i].positive_infinity = true;
    for (size_t i = 0; i < n; i++) {
        mesh_num_clear(ctx, &acc[i * n + i]);
        s = mesh_num_i64(ctx, domain, domain == MESH_DOMAIN_MINPLUS ? 0 : 1, &acc[i * n + i]);
        if (s != MESH_OK)
            goto weighted_run_end;
    }
    uint64_t exponent = 1;
    /* Summing letter matrices before powering combines the weights of all runs of the
     * requested length. For repetition, power the ordered product for one word. */
    if (total) {
        for (size_t a = 0; a < p->alphabet; a++)
            for (size_t i = 0; i < cells; i++) {
                MeshNum z = {0};
                s = mesh_num_add(ctx, domain, &base[i], &trans[a * cells + i], &z);
                if (s != MESH_OK) {
                    mesh_num_clear(ctx, &z);
                    goto weighted_run_end;
                }
                mesh_num_clear(ctx, &base[i]);
                base[i] = z;
            }
        exponent = mesh_native_attr(req, "length", MESH_ATTR_U64)->as.u64;
    } else {
        const MeshAttr *word = mesh_native_attr(req, "word", MESH_ATTR_U64_LIST);
        for (size_t i = 0; i < n; i++) {
            mesh_num_clear(ctx, &base[i * n + i]);
            s = mesh_num_i64(ctx, domain, domain == MESH_DOMAIN_MINPLUS ? 0 : 1, &base[i * n + i]);
            if (s != MESH_OK)
                goto weighted_run_end;
        }
        for (size_t j = 0; j < word->as.u64_list.length; j++) {
            uint64_t a = word->as.u64_list.data[j];
            if (a >= p->alphabet) {
                s = MESH_INVALID;
                goto weighted_run_end;
            }
            s = mesh_process_nmatmul(ctx, domain, base, trans + a * cells, tmp, n);
            if (s != MESH_OK)
                goto weighted_run_end;
            mesh_process_clear_nums(ctx, base, cells);
            for (size_t i = 0; i < cells; i++) {
                base[i] = tmp[i];
                memset(&tmp[i], 0, sizeof tmp[i]);
            }
        }
        if (repeat)
            exponent = mesh_native_attr(req, "repeat", MESH_ATTR_U64)->as.u64;
    }
    while (exponent) {
        if (exponent & 1) {
            s = mesh_process_nmatmul(ctx, domain, acc, base, tmp, n);
            if (s != MESH_OK)
                goto weighted_run_end;
            mesh_process_clear_nums(ctx, acc, cells);
            for (size_t i = 0; i < cells; i++) {
                acc[i] = tmp[i];
                memset(&tmp[i], 0, sizeof tmp[i]);
            }
        }
        exponent >>= 1;
        if (exponent) {
            s = mesh_process_nmatmul(ctx, domain, base, base, tmp, n);
            if (s != MESH_OK)
                goto weighted_run_end;
            mesh_process_clear_nums(ctx, base, cells);
            for (size_t i = 0; i < cells; i++) {
                base[i] = tmp[i];
                memset(&tmp[i], 0, sizeof tmp[i]);
            }
        }
    }
    {
        MeshNum sum = {0};
        if (domain == MESH_DOMAIN_MINPLUS)
            sum.positive_infinity = true;
        for (size_t i = 0; i < n; i++)
            for (size_t j = 0; j < n; j++) {
                MeshNum x = {0}, y = {0}, z = {0};
                s = mesh_num_mul(ctx, domain, &p->data[i], &acc[i * n + j], &x);
                if (s == MESH_OK)
                    s = mesh_num_mul(ctx, domain, &x, &p->data[n + j], &y);
                if (s == MESH_OK)
                    s = mesh_num_add(ctx, domain, &sum, &y, &z);
                mesh_num_clear(ctx, &x);
                mesh_num_clear(ctx, &y);
                if (s != MESH_OK) {
                    mesh_num_clear(ctx, &z);
                    mesh_num_clear(ctx, &sum);
                    goto weighted_run_end;
                }
                mesh_num_clear(ctx, &sum);
                sum = z;
            }
        s = mesh_native_number(ctx, domain, &sum, out);
        mesh_num_clear(ctx, &sum);
    }
weighted_run_end:
    if (mem) {
        mesh_process_clear_nums(ctx, mem, 3 * cells);
        mesh_api_free(ctx, mem, bytes);
    }
    mesh_api_end_kernel(ctx);
    return s;
}

MeshApiStatus mesh_process_run_automaton(MeshContext *ctx, const MeshBuiltinRoute *r,
                                         const MeshValue *const *in, const MeshRequest *req, MeshValue **out)
{
    if (r->input_count != 1)
        return MESH_INVALID;
    const MeshMetadata *im[] = {&in[0]->meta};
    MeshMetadata meta;
    MeshApiBound b;
    MeshApiStatus s = mesh_process_probe_automaton(r, im, req, &meta, &b);
    if (s != MESH_OK)
        return s;
    s = mesh_api_admit(ctx, b.work, b.live_bytes);
    if (s != MESH_OK)
        return s;
    s = mesh_api_begin_kernel(ctx, b.work);
    if (s != MESH_OK)
        return s;
    Automaton *p = in[0]->data.native.payload;
    size_t n = p->states, alpha = p->alphabet, bytes = 0;
    void *mem = NULL;
    int64_t result = 0;
    size_t *accept = p->data + alpha * n;
    if (!strcmp(r->operation_id, "automata.total_length")) {
        const size_t cells = n * n;
        bytes = cells * 3 * sizeof(int64_t);
        s = mesh_api_alloc(ctx, bytes, &mem);
        if (s != MESH_OK)
            goto auto_done;
        memset(mem, 0, bytes);
        int64_t *base = mem, *acc = base + cells, *tmp = acc + cells;
        for (size_t i = 0; i < n; i++)
            acc[i * n + i] = 1;
        for (size_t a = 0; a < alpha; a++)
            for (size_t i = 0; i < n; i++)
                base[i * n + p->data[a * n + i]]++;
        uint64_t k = mesh_native_attr(req, "length", MESH_ATTR_U64)->as.u64;
        while (k) {
            if (k & 1) {
                if (!mesh_process_product(acc, base, tmp, n)) {
                    s = MESH_RANGE;
                    goto auto_done;
                }
                memcpy(acc, tmp, cells * sizeof(int64_t));
            }
            k >>= 1;
            if (k) {
                if (!mesh_process_product(base, base, tmp, n)) {
                    s = MESH_RANGE;
                    goto auto_done;
                }
                memcpy(base, tmp, cells * sizeof(int64_t));
            }
        }
        for (size_t i = 0; i < n; i++)
            if (accept[i] && !mesh_process_plus(result, acc[p->start * n + i], &result)) {
                s = MESH_RANGE;
                goto auto_done;
            }
    } else {
        const MeshAttr *word = mesh_native_attr(req, "word", MESH_ATTR_U64_LIST);
        size_t state = p->start;
        for (size_t j = 0; j < word->as.u64_list.length; j++)
            if (word->as.u64_list.data[j] >= alpha) {
                s = MESH_INVALID;
                goto auto_done;
            }
        if (!strcmp(r->operation_id, "automata.evaluate_word")) {
            for (size_t j = 0; j < word->as.u64_list.length; j++)
                state = p->data[word->as.u64_list.data[j] * n + state];
        } else {
            uint64_t k = mesh_native_attr(req, "repeat", MESH_ATTR_U64)->as.u64;
            if (k && word->as.u64_list.length) {
                bytes = n * 2 * sizeof(size_t);
                s = mesh_api_alloc(ctx, bytes, &mem);
                if (s != MESH_OK)
                    goto auto_done;
                size_t *map = mem, *next = map + n;
                for (size_t i = 0; i < n; i++) {
                    size_t v = i;
                    for (size_t j = 0; j < word->as.u64_list.length; j++)
                        v = p->data[word->as.u64_list.data[j] * n + v];
                    map[i] = v;
                }
                while (k) {
                    if (k & 1)
                        state = map[state];
                    k >>= 1;
                    if (k) {
                        for (size_t i = 0; i < n; i++)
                            next[i] = map[map[i]];
                        size_t *previous = map;
                        map = next;
                        next = previous;
                    }
                }
            }
        }
        result = (int64_t)accept[state];
    }
    {
        MeshNum x = {0};
        s = mesh_num_i64(ctx, MESH_DOMAIN_NAT, result, &x);
        if (s == MESH_OK)
            s = mesh_native_number(ctx, MESH_DOMAIN_NAT, &x, out);
        mesh_num_clear(ctx, &x);
    }
auto_done:
    if (mem)
        mesh_api_free(ctx, mem, bytes);
    mesh_api_end_kernel(ctx);
    return s;
}
