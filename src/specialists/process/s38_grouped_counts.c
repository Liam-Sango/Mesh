/* S38 — grouped count distributions. */
/* Compute probabilities for grouped independent Bernoulli counts from ∏ ((1−p_i)+p_i z)^m_i. Use
 * probabilities in [0,1]. The cutoff k includes the coefficient of degree k. */
/* Each truncated polynomial holds at most k+1 coefficients. A convolution costs O((k+1)²)
 * operations. Powering uses logarithmically many convolutions per group. */

#include "specialists/process/process_module.h"

MeshApiStatus mesh_process_probe_pgf(const MeshBuiltinRoute *r, const MeshMetadata *const *in,
                                     const MeshRequest *req, MeshMetadata *out, MeshApiBound *b)
{
    bool moments = !strcmp(r->operation_id, "distribution.moments12"),
         pmf = !strcmp(r->operation_id, "distribution.prefix_pmf");
    const MeshAttr *k = mesh_native_attr(req, "k", MESH_ATTR_U64);
    size_t length = 1, n = 1, bits, w, scratch, ops, work, live, groups = in[0]->layout[PGF_GROUPS];
    const size_t random = in[0]->layout[PGF_RANDOM_TRIALS];
    MeshDomain domain = in[0]->info.domain;
    if (moments) {
        if (req->attr_count)
            return MESH_INVALID;
        if (domain == MESH_DOMAIN_INTERVAL)
            bits = 64;
        else if (!mesh_api_mul_size(groups + 1, in[0]->info.coefficient_bits_upper + 64, &bits) ||
                 !mesh_api_mul_size(bits, 2, &bits))
            return MESH_RANGE;
    } else {
        if (!k || req->attr_count != 1 || k->as.u64 >= SIZE_MAX)
            return MESH_INVALID;
        length = (size_t)k->as.u64 + 1;
        n = mesh_process_pgf_active_prefix(in[0], length);
        if (!pmf && mesh_process_pgf_prefix_covers_support(in[0], n))
            n = 0;
        if (domain == MESH_DOMAIN_INTERVAL)
            bits = 64;
        else if (!n)
            bits = 1;
        else {
            if (!mesh_api_add_size(random, 1, &bits) ||
                !mesh_api_mul_size(bits, in[0]->info.coefficient_bits_upper + 2, &bits) ||
                !mesh_api_mul_size(bits, 4, &bits))
                return MESH_BUDGET;
        }
    }
    size_t rounds = 1;
    for (size_t z = random; z; z >>= 1)
        rounds++;
    size_t factor;
    if (!mesh_api_mul_size(rounds, 4, &factor))
        return MESH_RANGE;
    if (!mesh_num_bound(domain, bits, &w, &scratch) || !mesh_api_mul_size(n, n, &ops) ||
        !mesh_api_mul_size(ops, groups + 1, &ops) || !mesh_api_mul_size(ops, moments ? 16 : factor, &ops) ||
        !mesh_api_mul_size(ops, w, &work) || !mesh_api_add_size(work, 8192, &work) ||
        !mesh_api_mul_size(n, 4 * sizeof(MeshNum), &live) || !mesh_api_add_size(live, scratch, &live) ||
        !mesh_api_mul_size(n, 8, &ops) || !mesh_num_heap_bound(domain, bits, ops, &ops) ||
        !mesh_api_add_size(live, ops, &live) || !mesh_api_add_size(live, 8192, &live))
        return MESH_RANGE;
    /* Exact prefixes retain the probability width, while the arithmetic
     * reserve above also covers unreduced products during convolution. */
    const size_t output_bits = domain == MESH_DOMAIN_INTERVAL || !n ? bits : (size_t)in[0]->exponent_upper;
    if (moments) {
        *out = mesh_api_metadata(MESH_KIND_TUPLE, 0, 0, 0);
        out->info.guarantee = domain == MESH_DOMAIN_INTERVAL ? MESH_PRECISION_ENCLOSED : MESH_PRECISION_EXACT;
    } else if (pmf) {
        MeshApiStatus s = mesh_vector_metadata(domain, length, output_bits, out);
        if (s != MESH_OK)
            return s;
        if (!mesh_api_add_size(live, out->retained_bytes, &live) ||
            !mesh_api_mul_size(out->info.stored_bytes, 2, &ops) || !mesh_api_add_size(work, ops, &work))
            return MESH_RANGE;
    } else
        *out = mesh_native_scalar_metadata(domain, output_bits);
    b->work = work;
    b->live_bytes = live;
    return MESH_OK;
}

static void pgf_tally(size_t *random, size_t *certain, uint64_t repeat, bool zero, bool one)
{
    if (zero)
        return;
    size_t *count = one ? certain : random;
    *count = repeat > SIZE_MAX - *count ? SIZE_MAX : *count + (size_t)repeat;
}

MeshApiStatus mesh_process_import_pgf(MeshContext *ctx, const void *input, size_t size, MeshValue **out)
{
    if (!input || size != sizeof(MeshBernoulliPgfInput))
        return MESH_INVALID;
    const MeshBernoulliPgfInput *x = input;
    size_t bytes, work, live, bits = 1, random = 0, certain = 0, probability_bits = 1;
    if (x->groups && !x->group)
        return MESH_INVALID;
    if (x->groups > ctx->config.budget.max_terms)
        return MESH_BUDGET;
    if (!mesh_api_mul_size(x->groups, sizeof(MeshBernoulliGroup), &bytes) ||
        !mesh_api_add_size(bytes, sizeof(Pgf), &bytes) || !mesh_api_mul_size(bytes, 3, &work) ||
        !mesh_api_add_size(work, 4096, &work) || !mesh_api_add_size(bytes, sizeof(MeshValue), &live))
        return MESH_RANGE;
    MeshApiStatus s = mesh_api_admit(ctx, work, live);
    if (s != MESH_OK)
        return s;
    s = mesh_api_begin_kernel(ctx, work);
    if (s != MESH_OK)
        return s;
    for (size_t i = 0; i < x->groups; i++) {
        MeshBernoulliGroup g = x->group[i];
        if (!g.denominator || g.numerator > g.denominator) {
            s = MESH_INVALID;
            goto pgf_end;
        }
        size_t b = mesh_process_uw(g.denominator);
        if (b > bits)
            bits = b;
        pgf_tally(&random, &certain, g.repeat, !g.numerator, g.numerator == g.denominator);
        if (g.numerator && g.numerator < g.denominator) {
            /* A common denominator is the product of the trial denominators.
             * Every exact mass is in [0,1], so this also bounds its numerator. */
            const size_t denominator_log = b - !(g.denominator & (g.denominator - 1));
            probability_bits = g.repeat > (SIZE_MAX - probability_bits) / denominator_log
                                   ? SIZE_MAX
                                   : probability_bits + (size_t)g.repeat * denominator_log;
        }
    }
    MeshMetadata m = mesh_api_metadata(MESH_KIND_PGF, bytes, 0, x->groups);
    m.layout[PGF_GROUPS] = x->groups;
    m.layout[PGF_RANDOM_TRIALS] = random;
    m.layout[PGF_CERTAIN_SUCCESSES] = certain;
    m.info.domain = MESH_DOMAIN_Q;
    m.info.coefficient_bits_upper = bits;
    m.exponent_upper = probability_bits;
    s = mesh_native_new(ctx, &m, bytes, out);
    if (s == MESH_OK) {
        Pgf *p = (*out)->data.native.payload;
        p->groups = x->groups;
        if (x->groups)
            memcpy(p->data, x->group, x->groups * sizeof(MeshBernoulliGroup));
    }
pgf_end:
    mesh_api_end_kernel(ctx);
    return s;
}

MeshApiStatus mesh_process_import_interval_pgf(MeshContext *ctx, const void *input, size_t size,
                                               MeshValue **out)
{
    if (!input || size != sizeof(MeshBernoulliIntervalPgfInput))
        return MESH_INVALID;
    const MeshBernoulliIntervalPgfInput *x = input;
    size_t bytes, work, live, random = 0, certain = 0;
    if (x->groups && !x->group)
        return MESH_INVALID;
    if (x->groups > ctx->config.budget.max_terms)
        return MESH_BUDGET;
    if (!mesh_api_mul_size(x->groups, sizeof(MeshBernoulliIntervalGroup), &bytes) ||
        !mesh_api_add_size(bytes, sizeof(IntervalPgf), &bytes) || !mesh_api_mul_size(bytes, 3, &work) ||
        !mesh_api_add_size(work, 4096, &work) || !mesh_api_add_size(bytes, sizeof(MeshValue), &live))
        return MESH_RANGE;
    MeshApiStatus s = mesh_api_admit(ctx, work, live);
    if (s != MESH_OK)
        return s;
    s = mesh_api_begin_kernel(ctx, work);
    if (s != MESH_OK)
        return s;
    for (size_t i = 0; i < x->groups; i++) {
        MeshBernoulliIntervalGroup g = x->group[i];
        if (!(g.probability.lower >= 0 && g.probability.upper <= 1 &&
              g.probability.lower <= g.probability.upper)) {
            s = MESH_INVALID;
            goto ipgf_end;
        }
        pgf_tally(&random, &certain, g.repeat, g.probability.upper == 0, g.probability.lower == 1);
    }
    MeshMetadata m = mesh_api_metadata(MESH_KIND_PGF, bytes, 0, x->groups);
    m.layout[PGF_GROUPS] = x->groups;
    m.layout[PGF_RANDOM_TRIALS] = random;
    m.layout[PGF_INTERVAL_MODE] = 1;
    m.layout[PGF_CERTAIN_SUCCESSES] = certain;
    m.info.domain = MESH_DOMAIN_INTERVAL;
    m.info.guarantee = MESH_PRECISION_ENCLOSED;
    m.info.coefficient_bits_upper = 64;
    s = mesh_native_new(ctx, &m, bytes, out);
    if (s == MESH_OK) {
        IntervalPgf *p = (*out)->data.native.payload;
        p->groups = x->groups;
        if (x->groups)
            memcpy(p->data, x->group, x->groups * sizeof(MeshBernoulliIntervalGroup));
    }
ipgf_end:
    mesh_api_end_kernel(ctx);
    return s;
}

static bool pgf_random_group(const MeshValue *value, size_t i)
{
    if (value->meta.layout[PGF_INTERVAL_MODE]) {
        const IntervalPgf *p = value->data.native.payload;
        return p->data[i].repeat && p->data[i].probability.upper > 0 && p->data[i].probability.lower < 1;
    }
    const Pgf *p = value->data.native.payload;
    return p->data[i].repeat && p->data[i].numerator && p->data[i].numerator < p->data[i].denominator;
}

size_t mesh_process_pgf_active_prefix(const MeshMetadata *meta, size_t length)
{
    const size_t certain = meta->layout[PGF_CERTAIN_SUCCESSES];
    return certain >= length ? 0 : length - certain;
}

bool mesh_process_pgf_prefix_covers_support(const MeshMetadata *meta, size_t active_length)
{
    /* The active prefix excludes the deterministic shift. Compare the
     * remaining length directly so saturated counts never imply full support. */
    return active_length > meta->layout[PGF_RANDOM_TRIALS];
}

static MeshApiStatus pgf_probability(MeshContext *ctx, const MeshValue *value, size_t i, MeshNum *out,
                                     uint64_t *repeat)
{
    if (value->meta.layout[PGF_INTERVAL_MODE]) {
        IntervalPgf *p = value->data.native.payload;
        MeshNumberInput v = {.interval = p->data[i].probability};
        *repeat = p->data[i].repeat;
        return mesh_num_import(ctx, MESH_DOMAIN_INTERVAL, &v, out);
    }
    Pgf *p = value->data.native.payload;
    *repeat = p->data[i].repeat;
    return mesh_process_rational_u64(ctx, p->data[i].numerator, p->data[i].denominator, out);
}

/* Accumulate only degrees below n. Higher powers cannot affect a later
 * prefix coefficient, even after repeated squaring. The caller clears out. */
static MeshApiStatus qpoly_mul(MeshContext *ctx, MeshDomain domain, const MeshNum *a, const MeshNum *b,
                               MeshNum *out, size_t n)
{
    for (size_t k = 0; k < n; k++)
        for (size_t i = 0; i <= k; i++) {
            MeshNum term = {0}, z = {0};
            MeshApiStatus s = mesh_num_mul(ctx, domain, &a[i], &b[k - i], &term);
            if (s == MESH_OK)
                s = mesh_num_add(ctx, domain, &out[k], &term, &z);
            mesh_num_clear(ctx, &term);
            if (s != MESH_OK) {
                mesh_num_clear(ctx, &z);
                return s;
            }
            mesh_num_clear(ctx, &out[k]);
            out[k] = z;
        }
    return MESH_OK;
}

MeshApiStatus mesh_process_run_pgf(MeshContext *ctx, const MeshBuiltinRoute *r, const MeshValue *const *in,
                                   const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *im[] = {&in[0]->meta};
    MeshMetadata meta;
    MeshApiBound b;
    MeshApiStatus s = mesh_process_probe_pgf(r, im, req, &meta, &b);
    if (s != MESH_OK)
        return s;
    s = mesh_api_admit(ctx, b.work, b.live_bytes);
    if (s != MESH_OK)
        return s;
    s = mesh_api_begin_kernel(ctx, b.work);
    if (s != MESH_OK)
        return s;
    const size_t groups = in[0]->meta.layout[PGF_GROUPS];
    MeshDomain domain = in[0]->meta.info.domain;
    if (!strcmp(r->operation_id, "distribution.moments12")) {
        MeshNum mean = {0}, variance = {0};
        MeshValue *v[2] = {NULL, NULL};
        for (size_t i = 0; i < groups; i++) {
            uint64_t repeats = 0;
            MeshNum prob = {0}, one = {0}, q = {0}, repeat = {0}, m = {0}, var = {0}, z = {0};
            s = pgf_probability(ctx, in[0], i, &prob, &repeats);
            if (s == MESH_OK)
                s = mesh_num_i64(ctx, domain, 1, &one);
            if (s == MESH_OK)
                s = mesh_num_sub(ctx, domain, &one, &prob, &q);
            if (s == MESH_OK)
                s = mesh_num_u64(ctx, domain, repeats, &repeat);
            if (s == MESH_OK)
                s = mesh_num_mul(ctx, domain, &prob, &repeat, &m);
            if (s == MESH_OK)
                s = mesh_num_mul(ctx, domain, &m, &q, &var);
            if (s == MESH_OK)
                s = mesh_num_add(ctx, domain, &mean, &m, &z);
            if (s == MESH_OK) {
                mesh_num_clear(ctx, &mean);
                mean = z;
                memset(&z, 0, sizeof z);
                s = mesh_num_add(ctx, domain, &variance, &var, &z);
            }
            if (s == MESH_OK) {
                mesh_num_clear(ctx, &variance);
                variance = z;
                memset(&z, 0, sizeof z);
            }
            mesh_num_clear(ctx, &prob);
            mesh_num_clear(ctx, &one);
            mesh_num_clear(ctx, &q);
            mesh_num_clear(ctx, &repeat);
            mesh_num_clear(ctx, &m);
            mesh_num_clear(ctx, &var);
            mesh_num_clear(ctx, &z);
            if (s != MESH_OK)
                break;
        }
        if (s == MESH_OK)
            s = mesh_native_number(ctx, domain, &mean, &v[0]);
        if (s == MESH_OK)
            s = mesh_native_number(ctx, domain, &variance, &v[1]);
        if (s == MESH_OK)
            s = mesh_native_tuple(ctx, v, 2, out);
        if (s == MESH_OK && domain == MESH_DOMAIN_INTERVAL)
            (*out)->meta.info.guarantee = MESH_PRECISION_ENCLOSED;
        if (v[0])
            mesh_value_release(v[0]);
        if (v[1])
            mesh_value_release(v[1]);
        mesh_num_clear(ctx, &mean);
        mesh_num_clear(ctx, &variance);
    } else {
        const size_t length = (size_t)mesh_native_attr(req, "k", MESH_ATTR_U64)->as.u64 + 1;
        const size_t n = mesh_process_pgf_active_prefix(&in[0]->meta, length);
        const bool pmf = !strcmp(r->operation_id, "distribution.prefix_pmf");
        if (!pmf && mesh_process_pgf_prefix_covers_support(&in[0]->meta, n)) {
            MeshNum one = {0};
            s = mesh_num_i64(ctx, domain, 1, &one);
            if (s == MESH_OK)
                s = mesh_native_number(ctx, domain, &one, out);
            mesh_num_clear(ctx, &one);
            goto pgf_end;
        }
        const size_t bytes = 3 * n * sizeof(MeshNum);
        MeshNum *mem = NULL;
        if (n) {
            s = mesh_api_alloc(ctx, bytes, (void **)&mem);
            if (s != MESH_OK)
                goto pgf_end;
            memset(mem, 0, bytes);
            s = mesh_num_i64(ctx, domain, 1, &mem[0]);
        }
        /* The accumulator, current group power and scratch polynomial occupy disjoint slices. Terms
         * above the requested cutoff can never contribute to a lower degree. */
        MeshNum *result = mem, *base = mem ? mem + n : NULL, *tmp = mem ? mem + 2 * n : NULL;
        for (size_t g = 0; n && s == MESH_OK && g < groups; g++) {
            if (!pgf_random_group(in[0], g))
                continue;
            uint64_t repeats = 0;
            MeshNum prob = {0}, one = {0};
            s = pgf_probability(ctx, in[0], g, &prob, &repeats);
            if (s == MESH_OK)
                s = mesh_num_i64(ctx, domain, 1, &one);
            if (s == MESH_OK)
                s = mesh_num_sub(ctx, domain, &one, &prob, &base[0]);
            if (s == MESH_OK && n > 1)
                s = mesh_num_copy(ctx, &prob, &base[1]);
            mesh_num_clear(ctx, &prob);
            mesh_num_clear(ctx, &one);
            uint64_t k = repeats;
            while (s == MESH_OK && k) {
                if (k & 1) {
                    s = qpoly_mul(ctx, domain, result, base, tmp, n);
                    if (s != MESH_OK)
                        break;
                    mesh_process_clear_nums(ctx, result, n);
                    for (size_t j = 0; j < n; j++) {
                        result[j] = tmp[j];
                        memset(&tmp[j], 0, sizeof tmp[j]);
                    }
                }
                k >>= 1;
                if (k) {
                    s = qpoly_mul(ctx, domain, base, base, tmp, n);
                    if (s != MESH_OK)
                        break;
                    mesh_process_clear_nums(ctx, base, n);
                    for (size_t j = 0; j < n; j++) {
                        base[j] = tmp[j];
                        memset(&tmp[j], 0, sizeof tmp[j]);
                    }
                }
            }
            mesh_process_clear_nums(ctx, base, n);
        }
        if (s == MESH_OK && pmf) {
            uint64_t *ids;
            MeshNum *v;
            s = mesh_vector_new(ctx, &meta, out, &ids, &v);
            if (s == MESH_OK) {
                for (size_t i = 0; i < length; i++)
                    ids[i] = i;
                for (size_t i = 0; i < n; i++) {
                    v[length - n + i] = result[i];
                    memset(&result[i], 0, sizeof result[i]);
                }
            }
        } else if (s == MESH_OK) {
            MeshNum sum = {0};
            for (size_t i = 0; s == MESH_OK && i < n; i++) {
                MeshNum z = {0};
                s = mesh_num_add(ctx, domain, &sum, &result[i], &z);
                mesh_num_clear(ctx, &sum);
                sum = z;
            }
            if (s == MESH_OK)
                s = mesh_native_number(ctx, domain, &sum, out);
            mesh_num_clear(ctx, &sum);
        }
        if (mem) {
            mesh_process_clear_nums(ctx, mem, 3 * n);
            mesh_api_free(ctx, mem, bytes);
        }
    }
pgf_end:
    mesh_api_end_kernel(ctx);
    return s;
}
