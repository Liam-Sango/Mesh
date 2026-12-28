/* S80. A node of length L stores left sum minus right sum. Label zero
 * stores the total sum, while details have binary heap labels 1..N-1.
 * Children therefore recover their sums as (sum +/- detail)/2. */
#include "api/native.h"
#include "specialists/linear/dense_q.h"

#include <string.h>

#define Q MESH_DOMAIN_Q
#define ROUTE(NAME, IN, OUT) \
    {"S80", "S80.haar." #NAME ".v1", "haar." #NAME, 1, {MESH_KIND_##IN}, \
     MESH_KIND_##OUT, MESH_PRECISION_EXACT, &mesh_haar_module, false}

static const MeshBuiltinRoute routes[] = {
    ROUTE(analyze, NUM_VECTOR, HAAR),
    ROUTE(sparse, NUM_VECTOR, HAAR),
    ROUTE(reconstruct, HAAR, NUM_VECTOR),
    ROUTE(point, HAAR, NUM_Q),
    ROUTE(threshold, HAAR, HAAR),
    ROUTE(error, HAAR, NUM_Q)
};
#undef ROUTE

typedef struct {
    size_t label;
    MeshNum value;
} Coefficient;

typedef struct {
    MeshNum squared_error;
    Coefficient entries[];
} Haar;

static void destroy(MeshValue *value)
{
    Haar *h = value->data.native.payload;
    if (!h)
        return;
    mesh_num_clear(value->context, &h->squared_error);
    for (size_t i = 0; i < value->meta.info.terms_upper; ++i)
        mesh_num_clear(value->context, &h->entries[i].value);
}


static MeshApiStatus field_meta(size_t n, size_t count, size_t bits, size_t error_bits,
                                bool integral, MeshMetadata *out)
{
    size_t bytes, heap, error_heap;
    if (!mesh_api_mul_size(count, sizeof(Coefficient), &bytes) ||
        !mesh_api_add_size(bytes, sizeof(Haar), &bytes) ||
        !mesh_num_heap_bound(Q, bits, count, &heap) ||
        !mesh_num_heap_bound(Q, error_bits, 1, &error_heap) ||
        !mesh_api_add_size(heap, error_heap, &heap))
        return MESH_RANGE;
    *out = mesh_api_metadata(MESH_KIND_HAAR, bytes, 0, 0);
    out->layout[MESH_HAAR_SIZE] = n;
    out->layout[MESH_HAAR_COEFFICIENT_BITS] = bits;
    out->layout[MESH_HAAR_ERROR_BITS] = error_bits;
    out->integer_entries = integral;
    out->info.terms_upper = count;
    out->info.coefficient_bits_upper = bits > error_bits ? bits : error_bits;
    return mesh_api_add_size(out->retained_bytes, heap, &out->retained_bytes) ? MESH_OK : MESH_RANGE;
}

static MeshApiStatus probe(const MeshBuiltinRoute *route, const MeshMetadata *const *inputs,
                           const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    const MeshMetadata *in = inputs[0];
    if (in->info.domain != Q)
        return MESH_UNSUPPORTED;
    const char *name = !strcmp(route->operation_id, "haar.sparse") ? "size" :
                       !strcmp(route->operation_id, "haar.point") ? "index" :
                       !strcmp(route->operation_id, "haar.threshold") ? "limit" : NULL;
    const MeshAttr *attr = name ? mesh_native_attr(req, name, MESH_ATTR_U64) : NULL;
    if (req->attr_count != (size_t)(name != NULL) || (name && !attr))
        return MESH_INVALID;

    const bool vector = in->kind == MESH_KIND_NUM_VECTOR;
    size_t n = vector ? in->layout[MESH_VECTOR_LENGTH] : in->layout[0];
    const size_t count = vector ? n : in->info.terms_upper;
    if (vector && attr) {
        if (attr->as.u64 > SIZE_MAX)
            return MESH_RANGE;
        n = (size_t)attr->as.u64;
    }
    if (!n || (n & (n - 1)) || count > n)
        return MESH_INVALID;
    const size_t depth = mesh_api_ceil_log2(n);
    const bool integral = in->integer_entries;
    const size_t input_bits = vector ? in->info.coefficient_bits_upper
                                     : in->layout[MESH_HAAR_COEFFICIENT_BITS];
    size_t bits = input_bits, error_bits = vector ? 0 : in->layout[MESH_HAAR_ERROR_BITS];
    size_t visits = count, work = 0, temporary = bits;
    MeshApiStatus s;
    if (vector) {
        if (!dense_cost_add(MESH_DOMAIN_Z, bits, count, &work))
            return MESH_RANGE;
        if (!attr) {
            /* Disjoint child subtrees share at most the product of their
             * original denominators. Charge each level at its own width. */
            for (size_t width = 2, level = 1; level <= depth; width *= 2, ++level) {
                bits = input_bits;
                if ((!integral && !mesh_api_mul_size(width, bits, &bits)) ||
                    !mesh_api_add_size(bits, level, &bits) ||
                    !dense_cost_add(integral ? MESH_DOMAIN_Z : Q, bits, 2 * (n / width), &work))
                    return MESH_RANGE;
            }
            temporary = bits;
        }
        s = field_meta(n, count, bits, 0, integral, out);
    } else if (route->output == MESH_KIND_HAAR) {
        size_t square_bits;
        if (!mesh_api_mul_size(bits, 2, &square_bits))
            return MESH_RANGE;
        if (integral) {
            /* All earlier and new weighted squares share the denominator N. */
            const size_t magnitude = square_bits > error_bits ? square_bits : error_bits;
            if (!mesh_api_add_size(magnitude, 2 * depth + 2, &error_bits))
                return MESH_RANGE;
        } else {
            /* Clear each squared denominator, the previous loss denominator
             * and one common factor N for all dyadic weights. */
            if (!mesh_api_mul_size(count, square_bits, &square_bits) ||
                !mesh_api_add_size(square_bits, error_bits, &error_bits) ||
                !mesh_api_add_size(error_bits, 2 * depth + 2, &error_bits))
                return MESH_RANGE;
        }
        const size_t compare_bits = bits > 64 ? bits : 64;
        if (!mesh_api_add_size(compare_bits, 64, &temporary) ||
            !dense_cost_add(MESH_DOMAIN_Z, temporary, count, &work))
            return MESH_RANGE;
        if (temporary < error_bits)
            temporary = error_bits;
        /* Even an empty field copies the prior loss. Each integer copy
         * charges one plus its limb count, and the cutoff costs one. */
        const size_t previous = in->layout[MESH_HAAR_ERROR_BITS];
        const size_t copy_work = 2 * (previous / 32 + (previous % 32 != 0)) + 3;
        size_t steps;
        if (!mesh_api_mul_size(count, 4, &steps) ||
            !mesh_api_add_size(work, copy_work, &work) ||
            !dense_cost_add(Q, error_bits, steps, &work))
            return MESH_RANGE;
        s = field_meta(n, count, bits, error_bits, integral, out);
    } else if (route->output == MESH_KIND_NUM_VECTOR || attr) {
        if (attr && attr->as.u64 >= n)
            return MESH_RANGE;
        /* The weights on one path sum to one. A shared dyadic factor
         * handles every level, with at most one denominator per detail. */
        const size_t terms = count < depth + 1 ? count : depth + 1;
        if ((!integral && !mesh_api_mul_size(terms, bits, &bits)) ||
            !mesh_api_add_size(bits, depth + 2, &bits))
            return MESH_RANGE;
        temporary = bits;
        size_t steps, children = depth;
        if (attr) {
            visits = (depth + 1) * (mesh_api_ceil_log2(count) + 2);
            *out = mesh_native_scalar_metadata(Q, bits);
            s = MESH_OK;
        } else {
            visits = n;
            children = 2 * (n - 1);
            s = mesh_vector_metadata(Q, n, bits, out);
        }
        if (!mesh_api_mul_size(children, 2, &steps) ||
            !mesh_api_add_size(steps, 3, &steps) ||
            !dense_cost_add(Q, bits, steps, &work))
            return MESH_RANGE;
    } else {
        visits = 1;
        temporary = error_bits;
        *out = mesh_native_scalar_metadata(Q, error_bits);
        s = MESH_OK;
        if (!dense_cost_add(MESH_DOMAIN_Z, error_bits, 2, &work))
            return MESH_RANGE;
    }
    if (s != MESH_OK)
        return s;
    size_t structural;
    if (!mesh_api_mul_size(visits + 1, 16, &structural) ||
        !mesh_api_add_size(work, structural, &work))
        return MESH_RANGE;
    s = dense_bound_with_work(out, temporary, work, vector ? depth + 2 : 2, bound);
    if (s != MESH_OK || !mesh_api_add_size(bound->live_bytes, visits, &bound->live_bytes))
        return MESH_RANGE;
    return MESH_OK;
}

/* The recursion depth is at most the bit width of size_t. A completed
 * subtree leaves only its sum in scratch and its details in the output. */
static MeshApiStatus analyze(MeshContext *ctx, const MeshNum *samples, size_t n, size_t node,
                             Coefficient *dst, MeshNum *sum)
{
    MeshApiStatus s = dense_visit(ctx, 1);
    if (s != MESH_OK)
        return s;
    if (n == 1)
        return mesh_num_copy(ctx, samples, sum);
    MeshNum left = {0}, right = {0};
    s = analyze(ctx, samples, n / 2, 2 * node, dst, &left);
    if (s == MESH_OK)
        s = analyze(ctx, samples + n / 2, n / 2, 2 * node + 1, dst, &right);
    dst[node].label = node;
    if (s == MESH_OK)
        s = mesh_num_sub(ctx, Q, &left, &right, &dst[node].value);
    if (s == MESH_OK)
        s = mesh_num_add(ctx, Q, &left, &right, sum);
    mesh_num_clear(ctx, &left);
    mesh_num_clear(ctx, &right);
    return s;
}

static MeshApiStatus construct(MeshContext *ctx, const MeshValue *input, const MeshMetadata *m,
                               bool sparse, MeshValue **out)
{
    size_t count;
    const uint64_t *labels;
    const MeshNum *values;
    MeshApiStatus s = mesh_vector_view(input, &count, &labels, &values);
    if (s != MESH_OK)
        return s;
    for (size_t i = 0; i < count; ++i) {
        s = dense_visit(ctx, 2);
        if (s != MESH_OK)
            return s;
        if (labels[i] >= m->layout[0])
            return MESH_INVALID;
        if (i) {
            s = dense_visit(ctx, 1);
            if (s != MESH_OK)
                return s;
            if (labels[i] <= labels[i - 1])
                return MESH_INVALID;
        }
    }
    /* Destruction visits every coefficient in the initialized payload. */
#ifdef MESH_BENCH_RECOUNT
    if (mesh_api_v2(ctx))
        mesh_recount_expected((m->info.stored_bytes - sizeof(Haar)) / sizeof(Coefficient));
#endif
    s = dense_visit(ctx, m->info.terms_upper);
    if (s == MESH_OK)
        s = mesh_native_new(ctx, m, m->info.stored_bytes, out);
    if (s != MESH_OK)
        return s;
    Haar *h = (*out)->data.native.payload;
    if (!sparse)
        return analyze(ctx, values, count, 1, h->entries, &h->entries[0].value);
    for (size_t i = 0; i < count && s == MESH_OK; ++i) {
        s = dense_visit(ctx, 1);
        if (s != MESH_OK)
            break;
        h->entries[i].label = (size_t)labels[i];
        s = mesh_num_copy(ctx, values + i, &h->entries[i].value);
    }
    return s;
}

static MeshApiStatus child(MeshContext *ctx, const MeshNum *total, const MeshNum *detail,
                           const MeshNum *two, bool right, MeshNum *out)
{
    MeshNum tmp = {0};
    MeshApiStatus s = right ? mesh_num_sub(ctx, Q, total, detail, &tmp)
                            : mesh_num_add(ctx, Q, total, detail, &tmp);
    if (s == MESH_OK)
        s = mesh_num_div(ctx, Q, &tmp, two, out);
    mesh_num_clear(ctx, &tmp);
    return s;
}

static const MeshNum zero;

static MeshApiStatus lookup(MeshContext *ctx, const Coefficient *a, size_t count, size_t label,
                            const MeshNum **out)
{
    size_t lo = 0, hi = count;
    while (lo < hi) {
        const MeshApiStatus s = dense_visit(ctx, 2);
        if (s != MESH_OK)
            return s;
        size_t mid = lo + (hi - lo) / 2;
        if (a[mid].label < label)
            lo = mid + 1;
        else
            hi = mid;
    }
#ifdef MESH_BENCH_RECOUNT
    if (mesh_api_v2(ctx))
        mesh_recount_expected(lo == count ? 0 : 1);
#endif
    const MeshApiStatus s = dense_visit(ctx, lo < count);
    if (s == MESH_OK)
        *out = lo < count && a[lo].label == label ? &a[lo].value : &zero;
    return s;
}

static MeshApiStatus point(MeshContext *ctx, const Coefficient *a, size_t count, size_t n,
                           size_t index, MeshValue **out)
{
    MeshNum sum = {0}, two = {0};
    MeshApiStatus s = mesh_num_u64(ctx, Q, 2, &two);
    const MeshNum *detail;
    if (s == MESH_OK)
        s = lookup(ctx, a, count, 0, &detail);
    if (s == MESH_OK)
        s = mesh_num_copy(ctx, detail, &sum);
    for (size_t node = 1; s == MESH_OK && n > 1; n /= 2) {
        s = dense_visit(ctx, 4); /* Visit, halve, mask and compare. */
        if (s != MESH_OK)
            break;
        bool right = (index & (n / 2)) != 0;
        MeshNum next = {0};
        s = lookup(ctx, a, count, node, &detail);
        if (s == MESH_OK)
            s = child(ctx, &sum, detail, &two, right, &next);
        mesh_num_clear(ctx, &sum);
        sum = next;
        if (s == MESH_OK)
            s = dense_visit(ctx, 2);
        if (s == MESH_OK)
            node = node * 2 + right;
    }
    if (s == MESH_OK)
        s = mesh_native_number(ctx, Q, &sum, out);
    mesh_num_clear(ctx, &sum);
    mesh_num_clear(ctx, &two);
    return s;
}

/* Expand one level in place, from right to left to preserve unread sums.
 * The sorted label cursor avoids a separate binary search per detail. */
static MeshApiStatus reconstruct(MeshContext *ctx, const Coefficient *a, size_t count,
                                 const MeshMetadata *meta, MeshValue **out)
{
    uint64_t *labels;
    MeshNum *v, two = {0};
    size_t n = meta->layout[MESH_VECTOR_LENGTH];
    MeshApiStatus s = mesh_vector_new(ctx, meta, out, &labels, &v);
    if (s != MESH_OK)
        return s;
#ifdef MESH_BENCH_RECOUNT
    if (mesh_api_v2(ctx))
        mesh_recount_expected((*out)->meta.info.stored_bytes / (sizeof(uint64_t) + sizeof(MeshNum)));
#endif
    s = dense_visit(ctx, n);
    if (s != MESH_OK)
        return s;
    for (size_t i = 0; i < n; ++i)
        labels[i] = i;
    size_t pos = 0;
    if (count && !a[0].label)
        s = mesh_num_copy(ctx, &a[pos++].value, v);
    if (s == MESH_OK)
        s = mesh_num_u64(ctx, Q, 2, &two);
    for (size_t level = 1; s == MESH_OK && level < n; level *= 2) {
        s = dense_visit(ctx, 1);
        if (s != MESH_OK)
            break;
        size_t start = pos;
        while (pos < count) {
            s = dense_visit(ctx, 2);
            if (s != MESH_OK || a[pos].label >= 2 * level)
                break;
            ++pos;
        }
        size_t cursor = pos;
        for (size_t i = level; s == MESH_OK && i-- > 0;) {
            s = dense_visit(ctx, 1);
            if (s != MESH_OK)
                break;
            const MeshNum *detail = cursor > start && a[cursor - 1].label == level + i
                                    ? &a[--cursor].value : &zero;
            MeshNum total = v[i];
            v[i] = zero;
            s = child(ctx, &total, detail, &two, false, &v[2 * i]);
            if (s == MESH_OK)
                s = child(ctx, &total, detail, &two, true, &v[2 * i + 1]);
            mesh_num_clear(ctx, &total);
        }
    }
    mesh_num_clear(ctx, &two);
    return s;
}

/* A discarded detail d contributes +/-d/L on L samples. Different
 * details are orthogonal, including those discarded on earlier calls. */
static MeshApiStatus discard(MeshContext *ctx, const MeshNum *d, size_t length, MeshNum *loss)
{
    MeshNum square = {0}, block = {0}, term = {0}, total = {0};
    MeshApiStatus s = mesh_num_mul(ctx, Q, d, d, &square);
    if (s == MESH_OK)
        s = mesh_num_u64(ctx, Q, length, &block);
    if (s == MESH_OK)
        s = mesh_num_div(ctx, Q, &square, &block, &term);
    if (s == MESH_OK)
        s = mesh_num_add(ctx, Q, loss, &term, &total);
    if (s == MESH_OK) {
        mesh_num_clear(ctx, loss);
        *loss = total;
    }
    mesh_num_clear(ctx, &square);
    mesh_num_clear(ctx, &block);
    mesh_num_clear(ctx, &term);
    return s;
}

static MeshApiStatus threshold(MeshContext *ctx, const Haar *src, size_t count, size_t n,
                               uint64_t limit, const MeshMetadata *plan, MeshValue **out)
{
    MeshNum cutoff = {0}, loss = {0};
    unsigned char *keep = NULL;
    size_t retained = 0;
    MeshApiStatus s = mesh_num_u64(ctx, Q, limit, &cutoff);
    if (s == MESH_OK && count)
        s = mesh_api_alloc(ctx, count, (void **)&keep);
    if (s == MESH_OK)
        s = mesh_num_copy(ctx, &src->squared_error, &loss);
    size_t length = n, next = 2;
    for (size_t i = 0; s == MESH_OK && i < count; ++i) {
        s = dense_visit(ctx, 1);
        if (s != MESH_OK)
            break;
        const Coefficient *entry = src->entries + i;
        for (;;) {
            s = dense_visit(ctx, 2);
            if (s != MESH_OK || entry->label < next)
                break;
            s = dense_visit(ctx, 2);
            if (s != MESH_OK)
                break;
            length /= 2;
            next *= 2;
        }
        if (s != MESH_OK)
            break;
        MeshNum magnitude = entry->value; /* Borrow the limbs. */
        if (magnitude.numerator.sign < 0)
            magnitude.numerator.sign = 1;
        int cmp = 0;
        s = mesh_num_compare(ctx, Q, &magnitude, &cutoff, &cmp);
        if (s != MESH_OK)
            break;
        keep[i] = entry->label == 0 || cmp > 0;
        if (keep[i])
            ++retained;
        else
            s = discard(ctx, &magnitude, length, &loss);
    }
    MeshMetadata meta;
    if (s == MESH_OK)
        s = field_meta(n, retained, plan->layout[MESH_HAAR_COEFFICIENT_BITS],
                       plan->layout[MESH_HAAR_ERROR_BITS], plan->integer_entries, &meta);
    if (s == MESH_OK) {
#ifdef MESH_BENCH_RECOUNT
        if (mesh_api_v2(ctx))
            mesh_recount_expected((meta.info.stored_bytes - sizeof(Haar)) / sizeof(Coefficient));
#endif
        s = dense_visit(ctx, retained);
    }
    if (s == MESH_OK)
        s = mesh_native_new(ctx, &meta, meta.info.stored_bytes, out);
    if (s == MESH_OK) {
        Haar *h = (*out)->data.native.payload;
        h->squared_error = loss;
        loss = zero;
        for (size_t i = 0, j = 0; s == MESH_OK && i < count; ++i) {
            s = dense_visit(ctx, 1);
            if (s == MESH_OK && keep[i]) {
                h->entries[j].label = src->entries[i].label;
                s = mesh_num_copy(ctx, &src->entries[i].value, &h->entries[j++].value);
            }
        }
    }
    mesh_api_free(ctx, keep, count);
    mesh_num_clear(ctx, &loss);
    mesh_num_clear(ctx, &cutoff);
    return s;
}

static MeshApiStatus run(MeshContext *ctx, const MeshBuiltinRoute *route, const MeshValue *const *inputs,
                         const MeshRequest *req, MeshValue **out)
{
    const MeshValue *in = inputs[0];
    MeshMetadata meta;
    MeshApiBound bound;
    MeshApiStatus s = probe(route, (const MeshMetadata *[]){&in->meta}, req, &meta, &bound);
    if (s == MESH_OK)
        s = mesh_api_admit_phase(ctx, bound.work, bound.live_bytes);
    if (s != MESH_OK)
        return s;
    size_t n = in->meta.layout[0], count = in->meta.info.terms_upper;
    const Haar *h = in->data.native.payload;
    const MeshAttr *index = mesh_native_attr(req, "index", MESH_ATTR_U64);
    size_t visits = index ? (mesh_api_ceil_log2(n) + 1) * (mesh_api_ceil_log2(count) + 2) :
                    meta.kind == MESH_KIND_NUM_Q ? 1 :
                    meta.kind == MESH_KIND_NUM_VECTOR ? n : count;
    s = mesh_api_v2(ctx) ? MESH_OK : mesh_api_charge(ctx, (visits + 1) * 16);
    if (s != MESH_OK)
        return s;
    mesh_api_work_stage(ctx, "Haar coefficients");
    MeshValue *result = NULL;
    if (in->meta.kind == MESH_KIND_NUM_VECTOR)
        s = construct(ctx, in, &meta, req->attr_count != 0, &result);
    else if (meta.kind == MESH_KIND_HAAR)
        s = threshold(ctx, h, count, n, mesh_native_attr(req, "limit", MESH_ATTR_U64)->as.u64,
                      &meta, &result);
    else if (index)
        s = point(ctx, h->entries, count, n, (size_t)index->as.u64, &result);
    else if (meta.kind == MESH_KIND_NUM_VECTOR)
        s = reconstruct(ctx, h->entries, count, &meta, &result);
    else
        s = mesh_native_number(ctx, Q, &h->squared_error, &result);
    if (s != MESH_OK) {
        mesh_value_release(result);
        return s;
    }
    if (meta.kind == MESH_KIND_HAAR) {
        mesh_api_work_stage(ctx, "Haar result validation");
#ifdef MESH_BENCH_RECOUNT
        if (mesh_api_v2(ctx))
            mesh_recount_expected(2 * ((result->meta.info.stored_bytes - sizeof(Haar)) / sizeof(Coefficient)));
#endif
        s = dense_visit(ctx, 2 * result->meta.info.terms_upper);
        if (s != MESH_OK) {
            mesh_value_release(result);
            return s;
        }
        const Haar *field = result->data.native.payload;
        size_t bits = 0;
        const size_t error_bits = mesh_num_bits(Q, &field->squared_error);
        for (size_t i = 0; i < result->meta.info.terms_upper; ++i) {
            size_t width = mesh_num_bits(Q, &field->entries[i].value);
            if (width > bits)
                bits = width;
        }
        result->meta.layout[MESH_HAAR_COEFFICIENT_BITS] = bits;
        result->meta.layout[MESH_HAAR_ERROR_BITS] = error_bits;
        result->meta.info.coefficient_bits_upper = bits > error_bits ? bits : error_bits;
    }
    *out = result;
    return MESH_OK;
}

const MeshNativeModule mesh_haar_module = {
    routes, sizeof routes / sizeof routes[0], NULL, probe, run, NULL, NULL, destroy, NULL};
