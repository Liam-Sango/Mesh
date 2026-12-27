#include <mesh/mesh.h>
#include <mesh/formats/process.h>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <fenv.h>
#include <inttypes.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int64_t call(MeshContext *ctx,MeshValue *v,const char *op,uint64_t n){
    MeshAttr a={.key="n",.kind=MESH_ATTR_U64,.as.u64=n}; MeshRequest r={op,&a,1};
    const MeshValue *in[]={v};MeshValue *out=NULL;int64_t x=0;
    assert(mesh_call(ctx,&r,in,1,NULL,&out)==MESH_OK);assert(mesh_value_get_i64(ctx,out,&x)==MESH_OK);mesh_value_release(out);return x;
}
static void canonical(MeshContext *ctx, MeshValue *v, const char *expected)
{
    MeshBlob b={0};
    assert(mesh_value_export(ctx,v,"text/canonical",NULL,0,&b)==MESH_OK);
    assert(!strcmp(b.data,expected));
    mesh_blob_release(ctx,&b);
}

static void dyadic_text(char text[64], int64_t numerator, uint64_t denominator)
{
    while (denominator > 1 && numerator % 2 == 0) {
        numerator /= 2;
        denominator /= 2;
    }
    if (denominator == 1) snprintf(text, 64, "%" PRId64, numerator);
    else snprintf(text, 64, "%" PRId64 "/%" PRIu64, numerator, denominator);
}

static void process_fraction(MeshContext *ctx, MeshValue *value, bool enclosed,
                             int64_t numerator, uint64_t denominator)
{
    if (enclosed) {
        MeshInterval bounds;
        const double expected = (double)numerator / (double)denominator;
        assert(mesh_value_get_interval(ctx, value, &bounds) == MESH_OK);
        assert(isfinite(bounds.lower) && isfinite(bounds.upper));
        assert(bounds.lower <= expected && expected <= bounds.upper);
        assert(bounds.upper - bounds.lower < 1e-10);
    } else {
        uint64_t a = (uint64_t)(numerator < 0 ? -numerator : numerator), b = denominator;
        while (b) {
            const uint64_t r = a % b;
            a = b;
            b = r;
        }
        numerator /= (int64_t)a;
        denominator /= a;
        char text[64];
        if (denominator == 1)
            snprintf(text, sizeof text, "%" PRId64, numerator);
        else
            snprintf(text, sizeof text, "%" PRId64 "/%" PRIu64, numerator, denominator);
        canonical(ctx, value, text);
    }
    mesh_value_release(value);
}

static MeshValue *process_entry(MeshContext *ctx, MeshValue *vector, size_t i, const MeshPolicy *policy)
{
    MeshAxisGroup axis;
    assert(mesh_value_axis_group(vector, "domain", i, &axis) == MESH_OK && axis.id_base == i && axis.count == 1);
    const MeshAttr index = {"index", MESH_ATTR_U64, {.u64 = i}};
    const MeshRequest request = {"vector.entry", &index, 1};
    const MeshValue *args[] = {vector};
    MeshValue *entry = NULL;
    assert(mesh_call(ctx, &request, args, 1, policy, &entry) == MESH_OK);
    return entry;
}

static MeshValue *recurrence_query(MeshContext *ctx, MeshValue *v, const char *op, uint64_t index)
{
    const MeshAttr n = {.key = "n", .kind = MESH_ATTR_U64, .as.u64 = index};
    const MeshRequest request = {op, &n, 1};
    const MeshValue *in[] = {v};
    MeshValue *result = NULL;
    assert(mesh_call_specialist(ctx, "S30", &request, in, 1, NULL, &result) == MESH_OK);
    return result;
}

static void check_binary_recurrence(void)
{
    const uint32_t one = 1;
    const MeshNumberInput unit = {.numerator = {1, 1, &one}}, zero = {0};
    const MeshNumberInput coefficients[] = {unit, unit, zero}, initial[] = {unit, zero, zero};
    const MeshRecurrenceInput input = {MESH_DOMAIN_GF2, 3, coefficients, initial};
    enum { PERIOD = 7, ORDER = 3 };
    unsigned sequence[PERIOD + ORDER] = {1, 0, 0}, prefix[PERIOD + 1] = {0};
    for (size_t i = ORDER; i < PERIOD + ORDER; ++i)
        sequence[i] = sequence[i - 3] ^ sequence[i - 2];
    for (size_t i = 0; i < ORDER; ++i)
        assert(sequence[PERIOD + i] == sequence[i]);
    for (size_t i = 0; i < PERIOD; ++i)
        prefix[i + 1] = prefix[i] ^ sequence[i];

    const char *operations[] = {"sequence.term", "sequence.prefix_sum", "sequence.advance"};
    const char *pins[] = {"S30.recurrence.term.v1", "S30.recurrence.prefix_sum.v1", "S30.recurrence.advance.v1"};
    const uint64_t indices[] = {0, 1, 6, 7, 8, 63, 64, 65, UINT64_MAX};
    MeshConfig config = mesh_config_default();
    config.budget.max_coefficient_bits = 1;
    MeshContext *ctx = NULL;
    MeshValue *recurrence = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "sequence.linear_recurrence@1", &input, sizeof input, &recurrence) == MESH_OK);
    const MeshValue *args[] = {recurrence};
    for (size_t j = 0; j < sizeof indices / sizeof *indices; ++j) {
        const uint64_t n = indices[j];
        const size_t slot = (size_t)(n % PERIOD);
        const unsigned parity = prefix[slot] ^ ((n / PERIOD % 2) ? prefix[PERIOD] : 0);
        const MeshAttr attr = {.key = "n", .kind = MESH_ATTR_U64, .as.u64 = n};
        for (size_t i = 0; i < sizeof operations / sizeof *operations; ++i) {
            const MeshRequest request = {operations[i], &attr, 1};
            for (size_t pinned = 0; pinned < 2; ++pinned) {
                MeshValue *result = NULL;
                const MeshApiStatus status = pinned ? mesh_call_specialist(ctx, pins[i], &request, args, 1, NULL, &result)
                                                    : mesh_call(ctx, &request, args, 1, NULL, &result);
                if (status != MESH_OK)
                    fprintf(stderr, "%s at %" PRIu64 " (%s): %s (%s)\n", operations[i], n,
                            pinned ? "pinned" : "routed", mesh_status_string(status),
                            mesh_context_diagnostic(ctx).message);
                assert(status == MESH_OK);
                int64_t got;
                if (i < 2) {
                    assert(mesh_value_get_i64(ctx, result, &got) == MESH_OK);
                    assert(got == (i ? parity : sequence[slot]));
                } else {
                    for (size_t k = 0; k < ORDER; ++k) {
                        MeshValue *entry = process_entry(ctx, result, k, NULL);
                        assert(mesh_value_get_i64(ctx, entry, &got) == MESH_OK && got == sequence[slot + k]);
                        mesh_value_release(entry);
                    }
                }
                mesh_value_release(result);
            }
        }
    }
    mesh_value_release(recurrence);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    const size_t checks = sizeof indices / sizeof *indices;
    printf("registration_oracle S30.recurrence.term.v1 inputs=2 domain=2 case=periodic-binary-recurrence checks=%zu\n",
           checks);
    printf("registration_oracle S30.recurrence.prefix_sum.v1 inputs=2 domain=2 case=periodic-binary-recurrence checks=%zu\n",
           checks);
    printf("registration_oracle S30.recurrence.advance.v1 inputs=2 domain=2 case=periodic-binary-state checks=%zu\n",
           ORDER * checks);
}

static void check_signed_rational_recurrence(void)
{
    const uint32_t one = 1, two = 2, three = 3, four = 4;
    const MeshNumberInput coefficients[] = {
        {.numerator = {-1, 1, &one}, .denominator = {1, 1, &two}},
        {.numerator = {1, 1, &three}, .denominator = {1, 1, &four}},
    }, initial[] = {
        {.numerator = {1, 1, &three}, .denominator = {1, 1, &two}},
        {.numerator = {-1, 1, &one}},
    };
    MeshRecurrenceInput input = {MESH_DOMAIN_Q, 2, coefficients, initial};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = UINT32_MAX;
    MeshContext *ctx = NULL;
    MeshValue *v = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "sequence.linear_recurrence@1", &input, sizeof input, &v) == MESH_OK);
    const int64_t scale = INT64_C(1) << 16;
    int64_t sequential[7] = {3 * scale / 2, -scale};
    for (size_t j = 0; j < 5; ++j) {
        assert(sequential[j] % 2 == 0 && sequential[j + 1] % 4 == 0);
        sequential[j + 2] = -sequential[j] / 2 + 3 * (sequential[j + 1] / 4);
    }
    const size_t indices[] = {0, 2, 5};
    char expected[64];
    for (size_t j = 0; j < sizeof indices / sizeof indices[0]; ++j) {
        const size_t n = indices[j];
        MeshValue *term = recurrence_query(ctx, v, "sequence.term", n);
        dyadic_text(expected, sequential[n], (uint64_t)scale);
        canonical(ctx, term, expected);
        mesh_value_release(term);
        int64_t sum = 0;
        for (size_t i = 0; i < n; ++i) sum += sequential[i];
        MeshValue *prefix = recurrence_query(ctx, v, "sequence.prefix_sum", n);
        dyadic_text(expected, sum, (uint64_t)scale);
        canonical(ctx, prefix, expected);
        mesh_value_release(prefix);
    }
    MeshValue *state = recurrence_query(ctx, v, "sequence.advance", 5);
    const MeshValue *vector[] = {state};
    MeshAttr index = {.key = "index", .kind = MESH_ATTR_U64};
    const MeshRequest entry = {"vector.entry", &index, 1};
    for (size_t i = 0; i < 2; ++i) {
        MeshValue *value = NULL;
        index.as.u64 = i;
        assert(mesh_call(ctx, &entry, vector, 1, NULL, &value) == MESH_OK);
        dyadic_text(expected, sequential[5 + i], (uint64_t)scale);
        canonical(ctx, value, expected);
        mesh_value_release(value);
    }
    mesh_value_release(state);
    const MeshValue *in[] = {v};
    MeshValue *unchanged = v;
    const MeshAttr invalid_index = {.key = "n", .kind = MESH_ATTR_I64, .as.i64 = -1};
    const MeshRequest invalid = {"sequence.term", &invalid_index, 1};
    assert(mesh_call_specialist(ctx, "S30", &invalid, in, 1, NULL, &unchanged) == MESH_INVALID);
    assert(unchanged == v);
    input.order = 0;
    assert(mesh_value_import(ctx, "sequence.linear_recurrence@1", &input, sizeof input, &unchanged) == MESH_INVALID);
    assert(unchanged == v);
    mesh_value_release(v);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static uint64_t residue(int64_t value, uint64_t modulus)
{
    return value < 0 ? modulus - (uint64_t)-value : (uint64_t)value;
}

static void check_modular_recurrence_boundary(void)
{
    const uint64_t modulus = UINT64_MAX - 58;
    uint64_t coefficients[] = {modulus - 2, modulus - 3};
    const uint64_t initial[] = {modulus - 1, 2};
    MeshModularRecurrenceInput input = {2, modulus, coefficients, initial};
    MeshContext *ctx = NULL;
    MeshValue *v = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "sequence.linear_recurrence@1/modular-input", &input, sizeof input, &v) == MESH_OK);
    int64_t sequential[9] = {-1, 2};
    for (size_t j = 0; j < 7; ++j) sequential[j + 2] = -2 * sequential[j] - 3 * sequential[j + 1];
    int64_t sum = 0;
    char expected[64];
    for (size_t n = 0; n < 8; ++n) {
        MeshValue *term = recurrence_query(ctx, v, "sequence.term", n);
        snprintf(expected, sizeof expected, "%" PRIu64, residue(sequential[n], modulus));
        canonical(ctx, term, expected);
        mesh_value_release(term);
        MeshValue *prefix = recurrence_query(ctx, v, "sequence.prefix_sum", n);
        snprintf(expected, sizeof expected, "%" PRIu64, residue(sum, modulus));
        canonical(ctx, prefix, expected);
        mesh_value_release(prefix);
        sum += sequential[n];
    }
    /* Check the modular decoding contract independently of the nominal registry formats. */
    const MeshAttr index = {.key = "n", .kind = MESH_ATTR_U64, .as.u64 = 7};
    const MeshRequest requests[] = {{"sequence.term", &index, 1}, {"sequence.prefix_sum", &index, 1},
                                    {"sequence.advance", &index, 1}};
    const char *pins[] = {"S30.recurrence.term.v1", "S30.recurrence.prefix_sum.v1", "S30.recurrence.advance.v1"};
    const MeshValue *args[] = {v};
    for (size_t i = 0; i < 3; ++i) {
        MeshValue *output = NULL;
        MeshValueInfo info;
        assert(mesh_call_specialist(ctx, pins[i], &requests[i], args, 1, NULL, &output) == MESH_OK);
        assert(mesh_value_describe(output, &info) == MESH_OK && info.domain == MESH_DOMAIN_NAT);
        assert(!strcmp(info.format_id, i == 2 ? "vector.u64@1" : "scalar.natural@1"));
        if (i == 2) {
            MeshBlob data = {0};
            assert(mesh_value_export(ctx, output, "array/row-major-u64", NULL, 0, &data) == MESH_OK);
            assert(data.size == 2 * sizeof(uint64_t));
            const uint64_t *pair = data.data;
            assert(pair[0] == residue(sequential[7], modulus) && pair[1] == residue(sequential[8], modulus));
            mesh_blob_release(ctx, &data);
        } else {
            const int64_t value = i == 0 ? sequential[7] : sum - sequential[7];
            snprintf(expected, sizeof expected, "%" PRIu64, residue(value, modulus));
            canonical(ctx, output, expected);
        }
        mesh_value_release(output);
        printf("registration_oracle %s inputs=5 domain=1 case=modular-recurrence checks=%d\n",
               pins[i], i == 2 ? 2 : 1);
    }
    MeshValue *state = recurrence_query(ctx, v, "sequence.advance", 7);
    MeshBlob blob = {0};
    assert(mesh_value_export(ctx, state, "array/row-major-u64", NULL, 0, &blob) == MESH_OK);
    assert(blob.size == 2 * sizeof(uint64_t));
    const uint64_t *elements = blob.data;
    assert(elements[0] == residue(sequential[7], modulus) && elements[1] == residue(sequential[8], modulus));
    mesh_blob_release(ctx, &blob);
    mesh_value_release(state);
    MeshValue *unchanged = v;
    coefficients[0] = modulus;
    assert(mesh_value_import(ctx, "sequence.linear_recurrence@1/modular-input", &input, sizeof input, &unchanged) == MESH_INVALID);
    assert(unchanged == v);
    coefficients[0] = 0;
    input.modulus = 1;
    assert(mesh_value_import(ctx, "sequence.linear_recurrence@1/modular-input", &input, sizeof input, &unchanged) == MESH_INVALID);
    assert(unchanged == v);
    mesh_value_release(v);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_recurrence_coefficient_cap(void)
{
    const int64_t coefficient = 2, initial = 1;
    const MeshRecurrenceI64Input input = {1, &coefficient, &initial};
    const MeshAttr n = {.key = "n", .kind = MESH_ATTR_U64, .as.u64 = 7};
    const MeshRequest term = {"sequence.term", &n, 1};
    /* The order-one augmented power admits 52 bits for this request. */
    for (size_t cap = 51; cap <= 52; ++cap) {
        MeshConfig config = mesh_config_default();
        config.budget.max_coefficient_bits = cap;
        MeshContext *ctx = NULL;
        MeshValue *v = NULL;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        assert(mesh_value_import(ctx, "sequence.linear_recurrence@1", &input, sizeof input, &v) == MESH_OK);
        const MeshValue *in[] = {v};
        MeshValue *out = v;
        if (cap == 51) {
            assert(mesh_call_specialist(ctx, "S30", &term, in, 1, NULL, &out) == MESH_BUDGET);
            assert(out == v);
        } else {
            assert(mesh_call_specialist(ctx, "S30", &term, in, 1, NULL, &out) == MESH_OK);
            canonical(ctx, out, "128");
            mesh_value_release(out);
        }
        mesh_value_release(v);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
}

static void check_interval_recurrence(void)
{
    const MeshNumberInput coefficient = {.interval = {-0.5, 0.25}}, initial = {.interval = {1.0, 2.0}};
    const MeshRecurrenceInput input = {MESH_DOMAIN_INTERVAL, 1, &coefficient, &initial};
    MeshContext *ctx = NULL;
    MeshValue *v = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "sequence.linear_recurrence@1", &input, sizeof input, &v) == MESH_OK);
    const MeshValue *in[] = {v};
    MeshPolicy enclosed = mesh_policy_default();
    enclosed.precision = MESH_PRECISION_ENCLOSED;
    MeshAttr n = {.key = "n", .kind = MESH_ATTR_U64, .as.u64 = 2};
    MeshRequest request = {"sequence.term", &n, 1};
    MeshValue *out = v;
    assert(mesh_call_specialist(ctx, "S30", &request, in, 1, NULL, &out) != MESH_OK);
    assert(out == v);
    assert(mesh_call_specialist(ctx, "S30", &request, in, 1, &enclosed, &out) == MESH_OK);
    MeshInterval actual;
    /* For x in [1,2], c in [-1/2,1/4], the term at index two is x*c*c. */
    assert(mesh_value_get_interval(ctx, out, &actual) == MESH_OK && actual.lower <= 0 && actual.upper >= 0.5);
    mesh_value_release(out);
    out = NULL;
    request.operation_id = "sequence.prefix_sum";
    n.as.u64 = 3;
    assert(mesh_call_specialist(ctx, "S30", &request, in, 1, &enclosed, &out) == MESH_OK);
    /* The extrema of x*(1+c+c*c) over the same input are 3/4 and 21/8. */
    assert(mesh_value_get_interval(ctx, out, &actual) == MESH_OK && actual.lower <= 0.75 && actual.upper >= 2.625);
    mesh_value_release(out);
    out = NULL;
    request.operation_id = "sequence.advance";
    assert(mesh_call_specialist(ctx, "S30", &request, in, 1, &enclosed, &out) == MESH_OK);
    const MeshValue *state[] = {out};
    const MeshAttr index = {.key = "index", .kind = MESH_ATTR_U64, .as.u64 = 0};
    const MeshRequest entry = {"vector.entry", &index, 1};
    MeshValue *value = NULL;
    assert(mesh_call(ctx, &entry, state, 1, &enclosed, &value) == MESH_OK);
    assert(mesh_value_get_interval(ctx, value, &actual) == MESH_OK && actual.lower <= -0.25 && actual.upper >= 0.03125);
    mesh_value_release(value);
    mesh_value_release(out);
    mesh_value_release(v);
    const MeshNumberInput stopped = {.interval = {0.0, 0.0}};
    const MeshRecurrenceInput short_sequence = {MESH_DOMAIN_INTERVAL, 1, &stopped, &initial};
    assert(mesh_value_import(ctx, "sequence.linear_recurrence@1", &short_sequence,
                             sizeof short_sequence, &v) == MESH_OK);
    MeshValueInfo info;
    assert(mesh_value_describe(v, &info) == MESH_OK && info.coefficient_bits_upper == 64);
    const MeshValue *short_args[] = {v};
    n.as.u64 = UINT64_MAX;
    request.operation_id = "sequence.prefix_sum";
    assert(mesh_call(ctx, &request, short_args, 1, &enclosed, &out) == MESH_OK);
    assert(mesh_value_get_interval(ctx, out, &actual) == MESH_OK);
    /* The initial interval is the only nonzero term. */
    assert(isfinite(actual.lower) && isfinite(actual.upper) && actual.lower <= 1 && actual.upper >= 2);
    mesh_value_release(out);
    mesh_value_release(v);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void acceptance_routes(void)
{
    MeshConfig cfg=mesh_config_default(); cfg.budget.work_units=SIZE_MAX;
    MeshContext *ctx=NULL; assert(mesh_context_create(&cfg,&ctx)==MESH_OK);
    int64_t co[]={1,1}, init[]={0,1}; MeshRecurrenceI64Input recurrence={2,co,init};
    MeshValue *v=NULL,*advance=NULL,*pinned=NULL,*entry=NULL;
    assert(mesh_value_import(ctx,"sequence.linear_recurrence@1",&recurrence,sizeof recurrence,&v)==MESH_OK);
    MeshAttr n={.key="n",.kind=MESH_ATTR_U64,.as.u64=10}; MeshRequest request={"sequence.advance",&n,1};
    const MeshValue *one[]={v};
    assert(mesh_call(ctx,&request,one,1,NULL,&advance)==MESH_OK);
    assert(mesh_call_specialist(ctx,"S30",&request,one,1,NULL,&pinned)==MESH_OK);
    for(uint64_t i=0;i<2;i++) {
        MeshAttr index={.key="index",.kind=MESH_ATTR_U64,.as.u64=i}; MeshRequest get={"vector.entry",&index,1};
        const MeshValue *args[]={advance}; int64_t actual;
        assert(mesh_call(ctx,&get,args,1,NULL,&entry)==MESH_OK);
        assert(mesh_value_get_i64(ctx,entry,&actual)==MESH_OK && actual==(i?89:55));
        mesh_value_release(entry); entry=NULL; args[0]=pinned;
        assert(mesh_call(ctx,&get,args,1,NULL,&entry)==MESH_OK);
        assert(mesh_value_get_i64(ctx,entry,&actual)==MESH_OK && actual==(i?89:55));
        mesh_value_release(entry); entry=NULL;
    }
    mesh_value_release(pinned); mesh_value_release(advance); mesh_value_release(v);

    /* Rows 1 and 3 with weights 1 and 1: W=2, mean=2, population variance=1. */
    int64_t rows1[]={1},rows2[]={3}; uint64_t weights[]={1},repeats[]={1};
    MeshStatsInput first={1,1,rows1,weights,repeats},second={1,1,rows2,weights,repeats};
    MeshValue *a=NULL,*b=NULL,*sa=NULL,*sb=NULL,*merged=NULL,*moments=NULL,*mean=NULL,*variance=NULL;
    assert(mesh_value_import(ctx,"stats.weighted_summary@1",&first,sizeof first,&a)==MESH_OK);
    assert(mesh_value_import(ctx,"stats.weighted_summary@1",&second,sizeof second,&b)==MESH_OK);
    MeshRequest summarize={"stats.summarize",NULL,0}; const MeshValue *ia[]={a},*ib[]={b};
    assert(mesh_call(ctx,&summarize,ia,1,NULL,&sa)==MESH_OK);
    assert(mesh_call_specialist(ctx,"S39",&summarize,ib,1,NULL,&sb)==MESH_OK);
    MeshRequest merge={"stats.merge",NULL,0}; const MeshValue *parts[]={sa,sb};
    assert(mesh_call_specialist(ctx,"S39",&merge,parts,2,NULL,&merged)==MESH_OK);
    MeshRequest moments_req={"distribution.moments12",NULL,0}; const MeshValue *margs[]={merged};
    assert(mesh_call(ctx,&moments_req,margs,1,NULL,&moments)==MESH_OK);
    assert(mesh_tuple_get(ctx,moments,0,&mean)==MESH_OK && mesh_tuple_get(ctx,moments,1,&variance)==MESH_OK);
    MeshBlob data={0};
    assert(mesh_value_export(ctx,mean,"array/row-major-i64",NULL,0,&data)==MESH_OK && data.size==sizeof(int64_t) && ((const int64_t *)data.data)[0]==2);
    mesh_blob_release(ctx,&data);
    assert(mesh_value_export(ctx,variance,"array/row-major-i64",NULL,0,&data)==MESH_OK && data.size==sizeof(int64_t) && ((const int64_t *)data.data)[0]==1);
    mesh_blob_release(ctx,&data);
    mesh_value_release(variance);mesh_value_release(mean);mesh_value_release(moments);mesh_value_release(merged);
    mesh_value_release(sb);mesh_value_release(sa);mesh_value_release(b);mesh_value_release(a);

    /* After 3 transitions probabilities are (1/8,7/8); reward (2,-2) gives -3/2. */
    uint64_t pn[]={1,0},pd[]={1,1},tn[]={1,1,0,1},td[]={2,2,1,1};
    MeshMarkovRationalInput chain={2,pn,pd,tn,td}; v=NULL;
    assert(mesh_value_import(ctx,"distribution.markov@1",&chain,sizeof chain,&v)==MESH_OK);
    uint64_t numerators[]={2,2}, denominators[]={1,1}, negative[]={0,1};
    MeshAttr attrs[]={
        {.key="steps",.kind=MESH_ATTR_U64,.as.u64=3},
        {.key="numerators",.kind=MESH_ATTR_U64_LIST,.as.u64_list={numerators,2}},
        {.key="denominators",.kind=MESH_ATTR_U64_LIST,.as.u64_list={denominators,2}},
        {.key="negative",.kind=MESH_ATTR_U64_LIST,.as.u64_list={negative,2}}
    };
    MeshRequest expectation={"distribution.expectation",attrs,4}; const MeshValue *mc[]={v}; MeshValue *out=NULL;
    assert(mesh_call(ctx,&expectation,mc,1,NULL,&out)==MESH_OK); canonical(ctx,out,"-3/2"); mesh_value_release(out);out=NULL;
    assert(mesh_call_specialist(ctx,"S37",&expectation,mc,1,NULL,&out)==MESH_OK); canonical(ctx,out,"-3/2"); mesh_value_release(out);out=v;
    attrs[2].as.u64_list.length=1;
    assert(mesh_call(ctx,&expectation,mc,1,NULL,&out)!=MESH_OK && out==v);
    attrs[2].as.u64_list.length=2;
    mesh_value_release(v); v=NULL;
    assert(mesh_value_import(ctx,"distribution.markov@1/enclosed-input",&chain,sizeof chain,&v)==MESH_OK);
    mc[0]=v; out=NULL; MeshPolicy policy=mesh_policy_default(); policy.precision=MESH_PRECISION_ENCLOSED;
    assert(mesh_call(ctx,&expectation,mc,1,&policy,&out)==MESH_OK);
    MeshInterval bounds; assert(mesh_value_get_interval(ctx,out,&bounds)==MESH_OK && bounds.lower<=-1.5 && bounds.upper>=-1.5);
    mesh_value_release(out); mesh_value_release(v);
    assert(mesh_context_destroy(ctx)==MESH_OK);
}
static void check_grouped_deterministic_trials(void)
{
    const MeshBernoulliGroup groups[] = {{UINT64_MAX, 0, 17}, {5, 7, 7}, {3, 1, 2}};
    const MeshBernoulliPgfInput model = {3, groups};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    MeshValue *value = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "distribution.bernoulli_pgf@1", &model, sizeof model, &value) == MESH_OK);
    const MeshValue *args[] = {value};
    MeshAttr k = {.key = "k", .kind = MESH_ATTR_U64};
    const MeshRequest cdf = {"distribution.cdf_prefix", &k, 1};
    const MeshRequest pmf = {"distribution.prefix_pmf", &k, 1};
    const char *totals[] = {"0", "0", "0", "0", "0", "1/8", "1/2", "7/8", "1"};
    const char *density[] = {"0", "0", "0", "0", "0", "1/8", "3/8", "3/8", "1/8"};
    for (size_t cutoff = 0; cutoff < 9; ++cutoff) {
        MeshValue *out = NULL;
        k.as.u64 = cutoff;
        assert(mesh_call_specialist(ctx, "S38", &cdf, args, 1, NULL, &out) == MESH_OK);
        canonical(ctx, out, totals[cutoff]);
        mesh_value_release(out);
        assert(mesh_call(ctx, &pmf, args, 1, NULL, &out) == MESH_OK);
        const MeshValue *vec[] = {out};
        MeshAttr index = {.key = "index", .kind = MESH_ATTR_U64};
        const MeshRequest entry = {"vector.entry", &index, 1};
        for (size_t i = 0; i <= cutoff; ++i) {
            MeshValue *item = NULL;
            index.as.u64 = i;
            assert(mesh_call(ctx, &entry, vec, 1, NULL, &item) == MESH_OK);
            canonical(ctx, item, density[i]);
            mesh_value_release(item);
        }
        mesh_value_release(out);
    }
    mesh_value_release(value);
    const MeshBernoulliGroup enormous[] = {{UINT64_MAX, 1, 1}, {UINT64_MAX, 1, 2}, {3, 1, 1}};
    const MeshBernoulliPgfInput past_prefix = {3, enormous};
    assert(mesh_value_import(ctx, "distribution.bernoulli_pgf@1", &past_prefix, sizeof past_prefix, &value) == MESH_OK);
    args[0] = value;
    k.as.u64 = 2;
    MeshValue *out = NULL;
    assert(mesh_call(ctx, &cdf, args, 1, NULL, &out) == MESH_OK);
    canonical(ctx, out, "0");
    mesh_value_release(out);
    mesh_value_release(value);

    MeshBernoulliIntervalGroup intervals[] = {{UINT64_MAX, {0, 0}}, {2, {1, 1}}, {1, {0.25, 0.75}}};
    const MeshBernoulliIntervalPgfInput interval_model = {3, intervals};
    assert(mesh_value_import(ctx, "distribution.bernoulli_pgf@1/interval-input", &interval_model, sizeof interval_model,
                             &value) == MESH_OK);
    args[0] = value;
    out = value;
    assert(mesh_call(ctx, &cdf, args, 1, NULL, &out) != MESH_OK && out == value);
    MeshPolicy enclosed = mesh_policy_default();
    enclosed.precision = MESH_PRECISION_ENCLOSED;
    assert(mesh_call_specialist(ctx, "S38", &cdf, args, 1, &enclosed, &out) == MESH_OK);
    MeshInterval result;
    assert(mesh_value_get_interval(ctx, out, &result) == MESH_OK && result.lower <= 0.25 && result.upper >= 0.75);
    mesh_value_release(out);
    k.as.u64 = 1;
    assert(mesh_call(ctx, &pmf, args, 1, &enclosed, &out) == MESH_OK);
    const MeshValue *vec[] = {out};
    const MeshAttr idx = {.key = "index", .kind = MESH_ATTR_U64, .as.u64 = 1};
    const MeshRequest entry = {"vector.entry", &idx, 1};
    MeshValue *item = NULL;
    assert(mesh_call(ctx, &entry, vec, 1, &enclosed, &item) == MESH_OK);
    assert(mesh_value_get_interval(ctx, item, &result) == MESH_OK && result.lower == 0 && result.upper == 0);
    mesh_value_release(item);
    mesh_value_release(out);
    intervals[2].probability.upper = 1.5;
    out = value;
    assert(mesh_value_import(ctx, "distribution.bernoulli_pgf@1/interval-input", &interval_model, sizeof interval_model,
                             &out) == MESH_INVALID && out == value);
    mesh_value_release(value);
    assert(mesh_context_destroy(ctx) == MESH_OK);

    config.budget.max_terms = 2;
    const MeshBernoulliPgfInput deterministic = {1, enormous};
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "distribution.bernoulli_pgf@1", &deterministic, sizeof deterministic, &value) == MESH_OK);
    args[0] = value;
    out = value;
    k.as.u64 = 2;
    assert(mesh_call_specialist(ctx, "S38", &pmf, args, 1, NULL, &out) == MESH_BUDGET && out == value);
    k.as.u64 = 1;
    assert(mesh_call_specialist(ctx, "S38", &pmf, args, 1, NULL, &out) == MESH_OK);
    MeshValueInfo info;
    assert(mesh_value_describe(out, &info) == MESH_OK && info.logical_axis_count == 2);
    mesh_value_release(out);
    mesh_value_release(value);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static MeshApiStatus stats_call(MeshContext *ctx, const char *pin, const MeshRequest *request,
                                const MeshValue *const *inputs, size_t count, const MeshPolicy *policy, MeshValue **out)
{
    return pin ? mesh_call_specialist(ctx, pin, request, inputs, count, policy, out)
               : mesh_call(ctx, request, inputs, count, policy, out);
}

static void check_zero_weight_stats(void)
{
    int64_t rows[] = {1, 2, INT64_MAX, INT64_MIN, 3, -2, INT64_MIN, INT64_MAX};
    const uint64_t weights[] = {2, 0, 2, UINT64_MAX}, repeats[] = {3, UINT64_MAX, 3, 0};
    const MeshStatsInput left = {2, 2, rows, weights, repeats};
    const MeshStatsInput right = {2, 2, rows + 4, weights + 2, repeats + 2};
    const MeshStatsInput zero = {2, 1, rows + 2, weights + 1, repeats + 1};
    const MeshRequest summarize = {.operation_id = "stats.summarize"};
    const MeshRequest merge = {.operation_id = "stats.merge"};
    const MeshRequest moments = {.operation_id = "distribution.moments12"};
    MeshContext *ctx = NULL;
    MeshValue *a = NULL, *b = NULL, *empty = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "stats.weighted_summary@1", &left, sizeof left, &a) == MESH_OK);
    assert(mesh_value_import(ctx, "stats.weighted_summary@1", &right, sizeof right, &b) == MESH_OK);
    assert(mesh_value_import(ctx, "stats.weighted_summary@1", &zero, sizeof zero, &empty) == MESH_OK);
    rows[0] = rows[4] = 0;
    const int64_t expected_mean[] = {2, 0}, expected_cov[] = {1, -2, -2, 4};
    const int64_t *expected[] = {expected_mean, expected_cov};
    const size_t bytes[] = {sizeof expected_mean, sizeof expected_cov};
    for (unsigned pinned = 0; pinned <= 1; ++pinned) {
        const MeshValue *inputs[] = {a, b};
        MeshValue *partial = NULL, *combined = NULL, *out = NULL;
        assert(stats_call(ctx, pinned ? "S39.stats.summarize.v1" : NULL, &summarize, inputs, 1, NULL, &partial) == MESH_OK);
        assert(partial == a);
        inputs[0] = partial;
        assert(stats_call(ctx, pinned ? "S39.stats.merge.v1" : NULL, &merge, inputs, 2, NULL, &combined) == MESH_OK);
        inputs[0] = combined;
        assert(stats_call(ctx, pinned ? "S39.stats.moments12.v1" : NULL, &moments, inputs, 1, NULL, &out) == MESH_OK);
        for (size_t i = 0; i < 2; ++i) {
            MeshValue *v = NULL;
            MeshBlob blob = {0};
            assert(mesh_tuple_get(ctx, out, i, &v) == MESH_OK);
            assert(mesh_value_export(ctx, v, "array/row-major-i64", NULL, 0, &blob) == MESH_OK);
            assert(blob.size == bytes[i] && !memcmp(blob.data, expected[i], bytes[i]));
            mesh_blob_release(ctx, &blob);
            mesh_value_release(v);
        }
        mesh_value_release(out);
        mesh_value_release(combined);
        mesh_value_release(partial);
    }
    const MeshValue *inputs[] = {empty};
    MeshValue *unchanged = a;
    assert(mesh_call_specialist(ctx, "S39", &moments, inputs, 1, NULL, &unchanged) == MESH_INVALID && unchanged == a);
    mesh_value_release(empty);
    mesh_value_release(b);
    mesh_value_release(a);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    printf("registration_oracle S39.stats.summarize.v1 inputs=3 domain=3 case=integer-alias-identity checks=1\n");
    printf("registration_oracle S39.stats.merge.v1 inputs=3,3 domain=3 case=integer-weighted-merge checks=6\n");
    printf("registration_oracle S39.stats.moments12.v1 inputs=3 domain=3 case=integer-weighted-moments checks=6\n");
}

static void check_numeric_summary_alias_cap(void)
{
    const uint32_t one = 1, wide[] = {1, 0, 1};
    const MeshNumberInput row = {.numerator = {1, 3, wide}};
    const MeshNumberInput weight = {.numerator = {1, 1, &one}};
    const uint64_t repeats = UINT64_MAX;
    const MeshNumericStatsInput data = {MESH_DOMAIN_Q, 1, 1, &row, &weight, &repeats};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    config.budget.max_coefficient_bits = 1036;
    MeshContext *ctx = NULL;
    MeshValue *summary = NULL, *alias = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "stats.weighted_summary@1/numeric-input", &data, sizeof data, &summary) == MESH_OK);
    MeshValueInfo info;
    assert(mesh_value_describe(summary, &info) == MESH_OK && info.coefficient_bits_upper == 193);
    const MeshValue *args[] = {summary};
    const MeshRequest request = {.operation_id = "stats.summarize"};
    const size_t live = mesh_context_usage(ctx).live_bytes;
    const MeshApiStatus status = mesh_call_specialist(ctx, "S39.stats.summarize.v1", &request, args, 1, NULL, &alias);
    if (status != MESH_OK)
        fprintf(stderr, "S39 summarize at import width cap returned %s (%s)\n", mesh_status_string(status),
                mesh_context_diagnostic(ctx).message);
    assert(status == MESH_OK && alias == summary);
    mesh_value_release(summary);
    assert(mesh_context_usage(ctx).live_bytes == live);
    assert(mesh_value_describe(alias, &info) == MESH_OK && info.coefficient_bits_upper == 193);
    mesh_value_release(alias);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_markov_row_oracle(bool enclosed)
{
    const uint64_t initial[] = {2, 1, 1}, iden[] = {4, 4, 4};
    const uint64_t transition[] = {1, 1, 2, 2, 2, 0, 0, 3, 1}, tden[] = {4, 4, 4, 4, 4, 4, 4, 4, 4};
    const MeshMarkovRationalInput data = {3, initial, iden, transition, tden};
    const char *format = enclosed ? "distribution.markov@1/enclosed-input" : "distribution.markov@1";
    const uint64_t selected[] = {2, 0};
    const uint64_t rewards[] = {3, 1, 2};
    uint64_t denominators[] = {2, 4, 1}, sign[] = {1, 0, 1};
    const int64_t reward_in_quarters[] = {-6, 1, -8};
    MeshAttr steps = {"steps", MESH_ATTR_U64, {.u64 = 0}};
    MeshAttr reward[] = {steps, {"numerators", MESH_ATTR_U64_LIST, {.u64_list = {rewards, 3}}},
                         {"denominators", MESH_ATTR_U64_LIST, {.u64_list = {denominators, 3}}},
                         {"negative", MESH_ATTR_U64_LIST, {.u64_list = {sign, 3}}}};
    MeshAttr subset[] = {steps, {"indices", MESH_ATTR_U64_LIST, {.u64_list = {selected, 2}}}};
    const MeshRequest evolve = {"distribution.evolve", &steps, 1}, expectation = {"distribution.expectation", reward, 4},
                      condition = {"distribution.condition", subset, 2};
    MeshContext *ctx = NULL;
    MeshValue *source = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, format, &data, sizeof data, &source) == MESH_OK);
    const MeshValue *args[] = {source};
    MeshPolicy policy = mesh_policy_default();
    if (enclosed) policy.precision = MESH_PRECISION_ENCLOSED;

    int64_t distribution[] = {2, 1, 1};
    uint64_t denominator = 4;
    size_t evolved_checks = 0, reward_checks = 0, conditioned_checks = 0;
    for (uint64_t n = 0; n <= 13; ++n) {
        if (n <= 3 || n == 13) {
            steps.as.u64 = reward[0].as.u64 = subset[0].as.u64 = n;
            MeshValue *state = NULL;
            const bool pinned = n % 2 == 0;
            const MeshApiStatus evolved = pinned ? mesh_call_specialist(ctx, "S37.markov.evolve.v1", &evolve, args, 1, &policy, &state) :
                                                   mesh_call(ctx, &evolve, args, 1, &policy, &state);
            assert(evolved == MESH_OK);
            for (size_t i = 0; i < 3; ++i)
                process_fraction(ctx, process_entry(ctx, state, i, &policy), enclosed, distribution[i], denominator);
            if (pinned) evolved_checks += 3;
            mesh_value_release(state);
        }

        if (n == 0 || n == 3 || n == 13) {
            MeshValue *value = NULL;
            const bool pinned = n != 13;
            const MeshApiStatus status = pinned ? mesh_call_specialist(ctx, "S37.markov.expectation.v1", &expectation, args, 1, &policy, &value) :
                                                  mesh_call(ctx, &expectation, args, 1, &policy, &value);
            if (status != MESH_OK)
                fprintf(stderr, "Markov reward after %" PRIu64 " steps: %s\n", n, mesh_status_string(status));
            assert(status == MESH_OK);
            int64_t sum = 0;
            for (size_t i = 0; i < 3; ++i) sum += distribution[i] * reward_in_quarters[i];
            process_fraction(ctx, value, enclosed, sum, denominator * 4);
            if (pinned) ++reward_checks;
        }
        if (n == 3 || n == 13) {
            MeshValue *conditional = NULL;
            assert(mesh_call_specialist(ctx, "S37.markov.condition.v1", &condition, args, 1, &policy, &conditional) == MESH_OK);
            const uint64_t mass = (uint64_t)(distribution[0] + distribution[2]);
            for (size_t i = 0; i < 3; ++i)
                process_fraction(ctx, process_entry(ctx, conditional, i, &policy), enclosed, i == 1 ? 0 : distribution[i], mass);
            conditioned_checks += 3;
            mesh_value_release(conditional);
        }

        int64_t next[3] = {0};
        for (size_t i = 0; i < 3; ++i)
            for (size_t j = 0; j < 3; ++j)
                next[j] += distribution[i] * (int64_t)transition[3 * i + j];
        memcpy(distribution, next, sizeof next);
        denominator *= 4;
    }
    const int domain = enclosed ? MESH_DOMAIN_INTERVAL : MESH_DOMAIN_Q;
    printf("registration_oracle S37.markov.evolve.v1 inputs=%d domain=%d case=three-state-row-recurrence checks=%zu\n",
           domain, domain, evolved_checks);
    printf("registration_oracle S37.markov.expectation.v1 inputs=%d domain=%d case=three-state-signed-reward checks=%zu\n",
           domain, domain, reward_checks);
    printf("registration_oracle S37.markov.condition.v1 inputs=%d domain=%d case=three-state-conditional-recurrence checks=%zu\n",
           domain, domain, conditioned_checks);
    /* Refusals charge admitted work. Give the malformed cases a fresh budget. */
    mesh_value_release(source);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, format, &data, sizeof data, &source) == MESH_OK);
    args[0] = source;
    const MeshAccounting before = mesh_context_usage(ctx);
    MeshValue *unchanged = source;
    denominators[2] = 0;
    assert(mesh_call_specialist(ctx, "S37.markov.expectation.v1", &expectation, args, 1, &policy, &unchanged) == MESH_INVALID);
    denominators[2] = 1;
    sign[2] = 2;
    assert(mesh_call_specialist(ctx, "S37.markov.expectation.v1", &expectation, args, 1, &policy, &unchanged) == MESH_INVALID);
    const uint64_t wrong_initial[] = {2, 1, 0};
    const MeshMarkovRationalInput wrong = {3, wrong_initial, iden, transition, tden};
    const MeshMarkovRationalInput too_large = {SIZE_MAX, initial, iden, transition, tden};
    assert(mesh_value_import(ctx, format, &wrong, sizeof wrong, &unchanged) == MESH_INVALID);
    assert(mesh_value_import(ctx, format, &too_large, sizeof too_large, &unchanged) == MESH_RANGE);
    assert(unchanged == source && mesh_context_usage(ctx).live_bytes == before.live_bytes &&
           mesh_context_usage(ctx).emitted_bytes == before.emitted_bytes);
    mesh_value_release(source);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_markov_rounding_guard(void)
{
    const int rounding = fegetround();
    if (rounding == -1)
        return;
    const uint64_t initial[] = {1, 0}, initial_den[] = {1, 1};
    const uint64_t matrix[] = {1, 1, 0, 1}, matrix_den[] = {2, 2, 1, 1};
    const MeshMarkovRationalInput input = {2, initial, initial_den, matrix, matrix_den};
    const MeshAttr steps = {.key = "steps", .kind = MESH_ATTR_U64, .as.u64 = 1};
    const MeshRequest evolve = {"distribution.evolve", &steps, 1};
    const char *pin = "S37.markov.evolve.v1";
    MeshContext *ctx = NULL;
    MeshValue *chain = NULL, *exact = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "distribution.markov@1/enclosed-input", &input, sizeof input, &chain) == MESH_OK);
    assert(mesh_value_import(ctx, "distribution.markov@1", &input, sizeof input, &exact) == MESH_OK);
    MeshPolicy enclosed = mesh_policy_default();
    enclosed.precision = MESH_PRECISION_ENCLOSED;
    const MeshValue *interval_args[] = {chain}, *exact_args[] = {exact};
    size_t refused = 0;
    for (size_t mode = 0; mode < 2; ++mode) {
        if (fesetround(FE_UPWARD) != 0)
            break;
        const MeshAccounting before = mesh_context_usage(ctx);
        MeshValue *unchanged = chain;
        const MeshApiStatus status = mode ? mesh_call(ctx, &evolve, interval_args, 1, &enclosed, &unchanged) :
                                           mesh_call_specialist(ctx, pin, &evolve, interval_args, 1, &enclosed, &unchanged);
        const MeshApiStatus diagnostic = mesh_context_diagnostic(ctx).code;
        const MeshAccounting after = mesh_context_usage(ctx);
        const int interval_rounding = fegetround();
        MeshValue *state = NULL;
        const MeshApiStatus exact_status = mode ? mesh_call(ctx, &evolve, exact_args, 1, NULL, &state) :
                                                 mesh_call_specialist(ctx, pin, &evolve, exact_args, 1, NULL, &state);
        const int exact_rounding = fegetround();
        assert(fesetround(rounding) == 0);
        assert(interval_rounding == FE_UPWARD && exact_rounding == FE_UPWARD);
        assert(status == MESH_GUARANTEE && diagnostic == status && unchanged == chain);
        assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes &&
               after.charged_work >= before.charged_work);
        assert(exact_status == MESH_OK);
        for (size_t i = 0; i < 2; ++i)
            process_fraction(ctx, process_entry(ctx, state, i, NULL), false, 1, 2);
        mesh_value_release(state);
        state = NULL;
        const MeshApiStatus retry = mode ? mesh_call(ctx, &evolve, interval_args, 1, &enclosed, &state) :
                                          mesh_call_specialist(ctx, pin, &evolve, interval_args, 1, &enclosed, &state);
        assert(retry == MESH_OK);
        for (size_t i = 0; i < 2; ++i)
            process_fraction(ctx, process_entry(ctx, state, i, &enclosed), true, 1, 2);
        mesh_value_release(state);
        ++refused;
    }
    mesh_value_release(exact);
    mesh_value_release(chain);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    printf("Markov evolution passed %zu MESH_GUARANTEE rounding refusals, exact controls, and enclosed retries.\n", refused);
}

static void pgf_enumerate(const unsigned probabilities[3], unsigned density[5])
{
    memset(density, 0, 5 * sizeof *density);
    for (unsigned points = 0; points < 8; ++points) {
        unsigned mass = 1, successes = 1; /* One trial always succeeds. */
        for (unsigned trial = 0; trial < 3; ++trial) {
            const unsigned success = (points >> trial) & 1;
            successes += success;
            mass *= success ? probabilities[trial] : 4 - probabilities[trial];
        }
        density[successes] += mass;
    }
}

static void check_pgf_number(MeshContext *ctx, MeshValue *value, bool enclosed, unsigned lower,
                             unsigned upper, unsigned denominator)
{
    if (!enclosed) {
        process_fraction(ctx, value, false, lower, denominator);
        return;
    }
    MeshInterval bounds;
    assert(mesh_value_get_interval(ctx, value, &bounds) == MESH_OK);
    assert(isfinite(bounds.lower) && isfinite(bounds.upper));
    assert(bounds.lower <= (double)lower / denominator && bounds.upper >= (double)upper / denominator);
    assert(bounds.upper - bounds.lower < 2);
    mesh_value_release(value);
}

static void check_pgf_corner_oracle(bool enclosed)
{
    const MeshBernoulliGroup trials[] = {{2, 1, 4}, {1, 3, 4}, {1, 4, 4}};
    const MeshBernoulliPgfInput exact = {3, trials};
    const MeshBernoulliIntervalGroup intervals[] = {{2, {0.25, 0.5}}, {1, {0.5, 0.75}}, {1, {1, 1}}};
    const MeshBernoulliIntervalPgfInput spread = {3, intervals};
    unsigned minimum[5], maximum[5], cdf_low[5], cdf_high[5], mean_lo = 0, mean_hi = 0, var_lo = 0, var_hi = 0;
    /* A PMF is multi-affine in individual probabilities. Enumerate every
     * corner of that box, allowing the two repeated trials independently. */
    for (unsigned corner = 0; corner < (enclosed ? 8u : 1u); ++corner) {
        const unsigned prob[] = {enclosed ? 1 + (corner & 1u) : 1,
                                  enclosed ? 1 + (corner >> 1 & 1u) : 1,
                                  enclosed ? 2 + (corner >> 2 & 1u) : 3};
        unsigned density[5], cumulative = 0, mean = 0, second = 0;
        pgf_enumerate(prob, density);
        for (unsigned i = 0; i < 5; ++i) {
            cumulative += density[i];
            if (!corner || density[i] < minimum[i]) minimum[i] = density[i];
            if (!corner || density[i] > maximum[i]) maximum[i] = density[i];
            if (!corner || cumulative < cdf_low[i]) cdf_low[i] = cumulative;
            if (!corner || cumulative > cdf_high[i]) cdf_high[i] = cumulative;
            mean += i * density[i];
            second += i * i * density[i];
        }
        assert(cumulative == 64);
        const unsigned variance = second * 64 - mean * mean;
        if (!corner || mean < mean_lo) mean_lo = mean;
        if (!corner || mean > mean_hi) mean_hi = mean;
        if (!corner || variance < var_lo) var_lo = variance;
        if (!corner || variance > var_hi) var_hi = variance;
    }
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    MeshValue *source = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    const char *format = enclosed ? "distribution.bernoulli_pgf@1/interval-input" : "distribution.bernoulli_pgf@1";
    assert(mesh_value_import(ctx, format, enclosed ? (const void *)&spread : &exact,
                             enclosed ? sizeof spread : sizeof exact, &source) == MESH_OK);
    const MeshValue *args[] = {source};
    MeshPolicy policy = mesh_policy_default();
    if (enclosed) policy.precision = MESH_PRECISION_ENCLOSED;
    MeshAttr k = {"k", MESH_ATTR_U64, {.u64 = 0}};
    const MeshRequest pmf = {"distribution.prefix_pmf", &k, 1}, cdf = {"distribution.cdf_prefix", &k, 1};
    for (size_t cutoff = 0; cutoff < 5; ++cutoff) {
        k.as.u64 = cutoff;
        MeshValue *prefix = NULL;
        assert(mesh_call_specialist(ctx, "S38.pgf.prefix_pmf.v1", &pmf, args, 1, &policy, &prefix) == MESH_OK);
        for (size_t i = 0; i <= cutoff; ++i)
            check_pgf_number(ctx, process_entry(ctx, prefix, i, &policy), enclosed, minimum[i], maximum[i], 64);
        mesh_value_release(prefix);
        for (size_t pinned = 0; pinned < 2; ++pinned) {
            MeshValue *cumulative = NULL;
            const MeshApiStatus status = pinned ?
                mesh_call_specialist(ctx, "S38.pgf.cdf_prefix.v1", &cdf, args, 1, &policy, &cumulative) :
                mesh_call(ctx, &cdf, args, 1, &policy, &cumulative);
            assert(status == MESH_OK);
            check_pgf_number(ctx, cumulative, enclosed, cdf_low[cutoff], cdf_high[cutoff], 64);
        }
    }
    const MeshRequest moments = {.operation_id = "distribution.moments12"};
    MeshValue *result = NULL, *child = NULL;
    assert(mesh_call_specialist(ctx, "S38.pgf.moments12.v1", &moments, args, 1, &policy, &result) == MESH_OK);
    assert(mesh_tuple_get(ctx, result, 0, &child) == MESH_OK);
    check_pgf_number(ctx, child, enclosed, mean_lo, mean_hi, 64);
    assert(mesh_tuple_get(ctx, result, 1, &child) == MESH_OK);
    check_pgf_number(ctx, child, enclosed, var_lo, var_hi, 4096);
    mesh_value_release(result);
    const MeshRequest malformed = {"distribution.moments12", &k, 1};
    MeshValue *unchanged = source;
    assert(mesh_call_specialist(ctx, "S38.pgf.moments12.v1", &malformed, args, 1, &policy, &unchanged) == MESH_INVALID);
    k.as.u64 = SIZE_MAX;
    assert(mesh_call_specialist(ctx, "S38.pgf.cdf_prefix.v1", &cdf, args, 1, &policy, &unchanged) == MESH_INVALID);
    assert(unchanged == source);
    mesh_value_release(source);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    const int domain = enclosed ? MESH_DOMAIN_INTERVAL : MESH_DOMAIN_Q;
    printf("registration_oracle S38.pgf.prefix_pmf.v1 inputs=%d domain=%d case=grouped-pmf-corner-enumeration checks=15\n", domain, domain);
    printf("registration_oracle S38.pgf.cdf_prefix.v1 inputs=%d domain=%d case=grouped-cdf-corner-enumeration checks=5\n", domain, domain);
    printf("registration_oracle S38.pgf.moments12.v1 inputs=%d domain=%d case=grouped-moments-corner-enumeration checks=2\n",
           domain, MESH_DOMAIN_Z);
}

static MeshValue *pgf_shifted(MeshContext *ctx, bool enclosed, uint64_t forced, uint64_t uncertain)
{
    const MeshBernoulliGroup exact[] = {{forced, 1, 1}, {uncertain, 1, 2}, {UINT64_MAX, 0, 1}};
    const MeshBernoulliIntervalGroup interval[] = {{forced, {1, 1}}, {uncertain, {0.25, 0.75}}, {UINT64_MAX, {0, 0}}};
    const MeshBernoulliPgfInput q = {3, exact};
    const MeshBernoulliIntervalPgfInput i = {3, interval};
    MeshValue *value = NULL;
    assert(mesh_value_import(ctx, enclosed ? "distribution.bernoulli_pgf@1/interval-input" : "distribution.bernoulli_pgf@1",
                             enclosed ? (const void *)&i : &q, enclosed ? sizeof i : sizeof q, &value) == MESH_OK);
    return value;
}

static MeshApiStatus pgf_call(MeshContext *ctx, const char *pin, const MeshRequest *request,
                             const MeshPolicy *policy, MeshValue *input, MeshValue **output)
{
    const MeshValue *args[] = {input};
    return pin ? mesh_call_specialist(ctx, pin, request, args, 1, policy, output) :
                 mesh_call(ctx, request, args, 1, policy, output);
}

static void check_pgf_checkpoint(MeshContext *ctx, MeshValue *value, bool enclosed, int64_t expected)
{
    if (enclosed) {
        MeshInterval result;
        assert(mesh_value_get_interval(ctx, value, &result) == MESH_OK &&
               result.lower == (double)expected && result.upper == (double)expected);
    } else {
        int64_t result = -1;
        assert(mesh_value_get_i64(ctx, value, &result) == MESH_OK && result == expected);
    }
    mesh_value_release(value);
}

static void check_invalid_pgf_imports(void)
{
    const MeshBernoulliGroup exact[] = {{1, 1, 0}, {0, 0, 0}};
    const MeshBernoulliIntervalGroup intervals[] = {{1, {NAN, 0.5}}, {1, {0.5, NAN}}, {1, {0.75, 0.25}}};
    const MeshAttr cutoff = {.key = "k", .kind = MESH_ATTR_U64, .as.u64 = 1};
    const MeshRequest cdf = {"distribution.cdf_prefix", &cutoff, 1};
    MeshContext *ctx = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    size_t checked = 0;
    for (size_t d = 0; d < 2; ++d) {
        const bool enclosed = d != 0;
        const char *selector = enclosed ? "distribution.bernoulli_pgf@1/interval-input" : "distribution.bernoulli_pgf@1";
        MeshValue *retained = pgf_shifted(ctx, enclosed, 1, 1);
        const size_t count = enclosed ? sizeof intervals / sizeof *intervals : sizeof exact / sizeof *exact;
        for (size_t i = 0; i < count; ++i) {
            const MeshBernoulliGroup groups[] = {{1, 1, 2}, exact[enclosed ? 0 : i]};
            const MeshBernoulliIntervalGroup boxes[] = {{1, {0.5, 0.5}}, intervals[enclosed ? i : 0]};
            const MeshBernoulliPgfInput q = {2, groups};
            const MeshBernoulliIntervalPgfInput box = {2, boxes};
            MeshValue *unchanged = retained;
            const MeshAccounting before = mesh_context_usage(ctx);
            assert(mesh_value_import(ctx, selector, enclosed ? (const void *)&box : &q,
                                     enclosed ? sizeof box : sizeof q, &unchanged) == MESH_INVALID);
            assert(mesh_context_diagnostic(ctx).code == MESH_INVALID && unchanged == retained);
            const MeshAccounting after = mesh_context_usage(ctx);
            assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes &&
                   after.charged_work > before.charged_work);
            ++checked;
        }
        MeshPolicy policy = mesh_policy_default();
        if (enclosed) policy.precision = MESH_PRECISION_ENCLOSED;
        MeshValue *result = NULL;
        assert(pgf_call(ctx, "S38.pgf.cdf_prefix.v1", &cdf, &policy, retained, &result) == MESH_OK);
        check_pgf_number(ctx, result, enclosed, enclosed ? 1 : 2, enclosed ? 3 : 2, 4);
        mesh_value_release(retained);
    }
    assert(mesh_context_destroy(ctx) == MESH_OK);
    printf("Bernoulli PGF constructors preserved prior handles for %zu MESH_INVALID descriptors.\n", checked);
}

static void pgf_reject(MeshContext *ctx, const char *pin, const MeshRequest *request, const MeshPolicy *policy,
                       MeshValue *input, MeshValue *marker, MeshApiStatus expected)
{
    const MeshAccounting before = mesh_context_usage(ctx);
    MeshValue *out = marker;
    const MeshApiStatus status = pgf_call(ctx, pin, request, policy, input, &out);
    if (status != expected)
        fprintf(stderr, "%s expected %s, got %s (%s)\n", pin ? pin : request->operation_id, mesh_status_string(expected),
                mesh_status_string(status), mesh_context_diagnostic(ctx).message);
    assert(status == expected && out == marker && mesh_context_diagnostic(ctx).code == expected);
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
}

static void check_pgf_support_checkpoints(void)
{
    MeshAttr k = {"k", MESH_ATTR_U64, {.u64 = 0}};
    const MeshRequest cdf = {"distribution.cdf_prefix", &k, 1};
    const MeshRequest pmf = {"distribution.prefix_pmf", &k, 1};
    const uint64_t shifts[] = {3, (uint64_t)SIZE_MAX - 3};
    size_t passed = 0, max_work = 0;
    for (size_t mode = 0; mode < 2; ++mode) {
        const char *pin = mode ? NULL : "S38.pgf.cdf_prefix.v1";
        for (size_t d = 0; d < 2; ++d) {
            const bool enclosed = d != 0;
            MeshPolicy policy = mesh_policy_default();
            if (enclosed) policy.precision = MESH_PRECISION_ENCLOSED;
            MeshContext *ctx = NULL, *other = NULL;
            assert(mesh_context_create(NULL, &ctx) == MESH_OK && mesh_context_create(NULL, &other) == MESH_OK);
            for (size_t i = 0; i < sizeof shifts / sizeof *shifts; ++i) {
                MeshValue *input = pgf_shifted(ctx, enclosed, shifts[i], 2);
                const uint64_t cutoffs[] = {shifts[i] - 1, shifts[i] + 1, shifts[i] + 2, (uint64_t)SIZE_MAX - 1};
                const size_t queries = sizeof cutoffs / sizeof *cutoffs - (i != 0);
                for (size_t query = 0; query < queries; ++query) {
                    k.as.u64 = cutoffs[query];
                    MeshValue *out = NULL;
                    const MeshAccounting before = mesh_context_usage(ctx);
                    const MeshApiStatus status = pgf_call(ctx, pin, &cdf, &policy, input, &out);
                    if (status != MESH_OK)
                        fprintf(stderr, "S38 checkpoint k=%" PRIu64 ": %s\n", k.as.u64, mesh_status_string(status));
                    assert(status == MESH_OK);
                    if (query == 1) {
                        /* One below the end, omit only two simultaneous successes. */
                        check_pgf_number(ctx, out, enclosed, enclosed ? 7 : 12, enclosed ? 15 : 12, 16);
                    } else {
                        const MeshAccounting after = mesh_context_usage(ctx);
                        if (query >= 2 && after.charged_work - before.charged_work > max_work)
                            max_work = after.charged_work - before.charged_work;
                        assert(after.emitted_bytes == before.emitted_bytes);
                        check_pgf_checkpoint(ctx, out, enclosed, query != 0);
                    }
                    assert(mesh_context_usage(ctx).live_bytes == before.live_bytes);
                    ++passed;
                }
                k.as.u64 = SIZE_MAX;
                pgf_reject(ctx, pin, &cdf, &policy, input, input, MESH_INVALID);
                mesh_value_release(input);
            }
            /* The maximum possible success count exceeds SIZE_MAX here. The
             * cutoff includes only all three failures after the shift. */
            MeshValue *input = pgf_shifted(ctx, enclosed, (uint64_t)SIZE_MAX - 1, 3), *out = NULL;
            k.as.u64 = SIZE_MAX - 1;
            assert(pgf_call(ctx, pin, &cdf, &policy, input, &out) == MESH_OK);
            check_pgf_number(ctx, out, enclosed, enclosed ? 1 : 8, enclosed ? 27 : 8, 64);
            ++passed;
            MeshValue *foreign = pgf_shifted(other, enclosed, 3, 2);
            pgf_reject(ctx, pin, &cdf, &policy, foreign, input, MESH_INVALID);
            mesh_value_release(foreign);
            mesh_value_release(input);
            const MeshBernoulliPgfInput empty_q = {0};
            const MeshBernoulliIntervalPgfInput empty_i = {0};
            assert(mesh_value_import(ctx, enclosed ? "distribution.bernoulli_pgf@1/interval-input" : "distribution.bernoulli_pgf@1",
                                     enclosed ? (const void *)&empty_i : &empty_q,
                                     enclosed ? sizeof empty_i : sizeof empty_q, &input) == MESH_OK);
            k.as.u64 = 1000000;
            out = NULL;
            assert(pgf_call(ctx, pin, &cdf, &policy, input, &out) == MESH_OK);
            check_pgf_checkpoint(ctx, out, enclosed, 1);
            ++passed;
            mesh_value_release(input);
            assert(mesh_context_destroy(ctx) == MESH_OK && mesh_context_destroy(other) == MESH_OK);

            MeshConfig config = mesh_config_default();
            config.budget.max_terms = 3;
            config.budget.output_bytes = 0;
            assert(mesh_context_create(&config, &ctx) == MESH_OK);
            input = pgf_shifted(ctx, enclosed, 3, 2);
            k.as.u64 = 1000000;
            out = NULL;
            assert(pgf_call(ctx, pin, &cdf, &policy, input, &out) == MESH_OK);
            MeshValueInfo info;
            assert(mesh_value_describe(out, &info) == MESH_OK &&
                   info.domain == (enclosed ? MESH_DOMAIN_INTERVAL : MESH_DOMAIN_Q));
            if (enclosed) {
                MeshInterval sentinel = {-4, -3};
                assert(mesh_value_get_interval(ctx, out, &sentinel) == MESH_BUDGET && sentinel.lower == -4 && sentinel.upper == -3);
            } else {
                int64_t sentinel = -4;
                assert(mesh_value_get_i64(ctx, out, &sentinel) == MESH_BUDGET && sentinel == -4);
            }
            mesh_value_release(out);
            assert(mesh_context_usage(ctx).emitted_bytes == 0);
            k.as.u64 = 6;
            pgf_reject(ctx, mode ? NULL : "S38.pgf.prefix_pmf.v1", &pmf, &policy, input, input, MESH_BUDGET);
            mesh_value_release(input);
            assert(mesh_context_destroy(ctx) == MESH_OK);
            if (!mode) {
                const int domain = enclosed ? MESH_DOMAIN_INTERVAL : MESH_DOMAIN_Q;
                printf("registration_oracle S38.pgf.cdf_prefix.v1 inputs=%d domain=%d case=finite-support-checkpoints checks=9\n", domain, domain);
            }
        }
    }
    printf("S38 matched %zu support checkpoint oracles, with at most %zu work units per full-support call.\n",
           passed, max_work);
}

static void check_pgf_wide_exact_prefix(void)
{
    const MeshBernoulliGroup group[] = {{2, 1, 1}, {66, 1, 2}};
    const MeshBernoulliPgfInput input = {2, group};
    const MeshAttr k = {"k", MESH_ATTR_U64, {.u64 = 3}};
    const MeshRequest queries[] = {{"distribution.cdf_prefix", &k, 1}, {"distribution.prefix_pmf", &k, 1}};
    const char *pins[] = {"S38.pgf.cdf_prefix.v1", "S38.pgf.prefix_pmf.v1"};
    const char *cdf_expected = "67/73786976294838206464";
    const char *density[] = {"0", "0", "1/73786976294838206464", "33/36893488147419103232"};
    for (size_t mode = 0; mode < 2; ++mode) {
        for (size_t operation = 0; operation < sizeof queries / sizeof *queries; ++operation) {
            const char *pin = mode ? NULL : pins[operation];
            for (size_t limit = 66; limit <= 67; ++limit) {
                MeshConfig config = mesh_config_default();
                config.budget.work_units = SIZE_MAX;
                config.budget.max_coefficient_bits = limit;
                MeshContext *ctx = NULL;
                MeshValue *source = NULL;
                assert(mesh_context_create(&config, &ctx) == MESH_OK);
                assert(mesh_value_import(ctx, "distribution.bernoulli_pgf@1", &input, sizeof input, &source) == MESH_OK);
                if (limit == 66) {
                    pgf_reject(ctx, pin, &queries[operation], NULL, source, source, MESH_BUDGET);
                } else {
                    MeshValue *result = NULL;
                    assert(pgf_call(ctx, pin, &queries[operation], NULL, source, &result) == MESH_OK);
                    if (!operation) {
                        canonical(ctx, result, cdf_expected);
                    } else {
                        for (size_t i = 0; i < sizeof density / sizeof *density; ++i) {
                            MeshValue *entry = process_entry(ctx, result, i, NULL);
                            canonical(ctx, entry, density[i]);
                            mesh_value_release(entry);
                        }
                    }
                    mesh_value_release(result);
                }
                mesh_value_release(source);
                assert(mesh_context_destroy(ctx) == MESH_OK);
            }
        }
    }
    printf("registration_oracle S38.pgf.cdf_prefix.v1 inputs=4 domain=4 case=wide-exact-cdf checks=1\n");
    printf("registration_oracle S38.pgf.prefix_pmf.v1 inputs=4 domain=4 case=wide-exact-prefix checks=4\n");
}

static void check_pgf_subnormal_interval(void)
{
    const double unit = 0x1p-1074;
    const MeshBernoulliIntervalGroup group = {2, {unit, unit}};
    const MeshBernoulliIntervalPgfInput input = {1, &group};
    MeshAttr k = {"k", MESH_ATTR_U64, {.u64 = 2}};
    const MeshRequest cdf = {"distribution.cdf_prefix", &k, 1}, pmf = {"distribution.prefix_pmf", &k, 1};
    const MeshRequest moments = {.operation_id = "distribution.moments12"};
    /* With p=2^-1074, the exact PMF is ((1-p)^2, 2p(1-p), p^2).
     * Each value lies strictly between the indicated adjacent doubles. */
    const double lower[] = {nextafter(1, 0), unit, 0}, upper[] = {1, 2 * unit, unit};
    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_ENCLOSED;
    for (size_t mode = 0; mode < 2; ++mode) {
        MeshContext *ctx = NULL;
        MeshValue *source = NULL, *result = NULL;
        assert(mesh_context_create(NULL, &ctx) == MESH_OK);
        assert(mesh_value_import(ctx, "distribution.bernoulli_pgf@1/interval-input", &input, sizeof input, &source) == MESH_OK);
        k.as.u64 = 2;
        assert(pgf_call(ctx, mode ? NULL : "S38.pgf.prefix_pmf.v1", &pmf, &policy, source, &result) == MESH_OK);
        for (size_t i = 0; i < sizeof lower / sizeof *lower; ++i) {
            MeshValue *entry = process_entry(ctx, result, i, &policy);
            MeshInterval interval;
            assert(mesh_value_get_interval(ctx, entry, &interval) == MESH_OK);
            assert(interval.lower <= lower[i] && interval.upper >= upper[i]);
            assert(interval.upper - interval.lower <= (i ? 16 * unit : 0x1p-48));
            mesh_value_release(entry);
        }
        mesh_value_release(result);
        result = NULL;
        k.as.u64 = 0;
        assert(pgf_call(ctx, mode ? NULL : "S38.pgf.cdf_prefix.v1", &cdf, &policy, source, &result) == MESH_OK);
        MeshInterval interval;
        assert(mesh_value_get_interval(ctx, result, &interval) == MESH_OK &&
               interval.lower <= lower[0] && interval.upper >= upper[0]);
        mesh_value_release(result);
        result = NULL;
        assert(pgf_call(ctx, mode ? NULL : "S38.pgf.moments12.v1", &moments, &policy, source, &result) == MESH_OK);
        const double minimum[] = {2 * unit, unit};
        for (size_t i = 0; i < sizeof minimum / sizeof *minimum; ++i) {
            MeshValue *part = NULL;
            assert(mesh_tuple_get(ctx, result, i, &part) == MESH_OK);
            assert(mesh_value_get_interval(ctx, part, &interval) == MESH_OK &&
                   interval.lower <= minimum[i] && interval.upper >= 2 * unit && interval.upper - interval.lower <= 16 * unit);
            mesh_value_release(part);
        }
        mesh_value_release(result);
        mesh_value_release(source);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
    printf("registration_oracle S38.pgf.prefix_pmf.v1 inputs=7 domain=7 case=subnormal-prefix checks=3\n");
    printf("registration_oracle S38.pgf.cdf_prefix.v1 inputs=7 domain=7 case=subnormal-cdf checks=1\n");
    printf("registration_oracle S38.pgf.moments12.v1 inputs=7 domain=3 case=subnormal-moments checks=2\n");
}

static void check_pgf_symbolic_moments(void)
{
    const MeshBernoulliGroup exact[] = {{UINT64_MAX, 1, 1}, {2, 1, 1}, {2, 1, 2}};
    const MeshBernoulliIntervalGroup interval[] = {{UINT64_MAX, {1, 1}}, {2, {1, 1}}, {2, {0.25, 0.75}}};
    const MeshBernoulliPgfInput q = {3, exact};
    const MeshBernoulliIntervalPgfInput i = {3, interval};
    const MeshRequest moments = {.operation_id = "distribution.moments12"};
    for (size_t d = 0; d < 2; ++d) {
        const bool enclosed = d != 0;
        const char *selector = enclosed ? "distribution.bernoulli_pgf@1/interval-input" : "distribution.bernoulli_pgf@1";
        MeshPolicy policy = mesh_policy_default();
        if (enclosed) policy.precision = MESH_PRECISION_ENCLOSED;
        for (size_t mode = 0; mode < 2; ++mode) {
            MeshContext *ctx = NULL;
            MeshValue *source = NULL, *result = NULL, *mean = NULL, *variance = NULL;
            assert(mesh_context_create(NULL, &ctx) == MESH_OK);
            assert(mesh_value_import(ctx, selector, enclosed ? (const void *)&i : &q,
                                     enclosed ? sizeof i : sizeof q, &source) == MESH_OK);
            assert(pgf_call(ctx, mode ? NULL : "S38.pgf.moments12.v1", &moments, &policy, source, &result) == MESH_OK);
            assert(mesh_tuple_get(ctx, result, 0, &mean) == MESH_OK && mesh_tuple_get(ctx, result, 1, &variance) == MESH_OK);
            if (enclosed) {
                MeshInterval bounds;
                /* The mean lies strictly between 2^64 and its next binary64
                 * value, and p(1-p) for the uncertain trials peaks at p=1/2. */
                assert(mesh_value_get_interval(ctx, mean, &bounds) == MESH_OK && bounds.lower <= 0x1p64 &&
                       bounds.upper >= nextafter(0x1p64, INFINITY) && bounds.upper - bounds.lower < 0x1p17);
                assert(mesh_value_get_interval(ctx, variance, &bounds) == MESH_OK && bounds.lower <= 0.375 &&
                       bounds.upper >= 0.5 && bounds.upper - bounds.lower < 2);
            } else {
                canonical(ctx, mean, "18446744073709551618");
                canonical(ctx, variance, "1/2");
            }
            mesh_value_release(variance);
            mesh_value_release(mean);
            mesh_value_release(result);
            mesh_value_release(source);
            assert(mesh_context_destroy(ctx) == MESH_OK);
        }
        const int domain = enclosed ? MESH_DOMAIN_INTERVAL : MESH_DOMAIN_Q;
        printf("registration_oracle S38.pgf.moments12.v1 inputs=%d domain=%d case=symbolic-shift-moments checks=2\n",
               domain, MESH_DOMAIN_Z);
    }
}

typedef struct { size_t attempted, live, fail_at; } ProcessFaultAllocator;

static void *process_fault_alloc(void *opaque, size_t bytes)
{
    ProcessFaultAllocator *allocator = opaque;
    if (++allocator->attempted == allocator->fail_at)
        return NULL;
    void *memory = malloc(bytes ? bytes : 1);
    if (memory)
        ++allocator->live;
    return memory;
}

static void process_fault_free(void *opaque, void *memory)
{
    ProcessFaultAllocator *allocator = opaque;
    if (memory) {
        assert(allocator->live > 0);
        --allocator->live;
    }
    free(memory);
}

static void *process_fault_realloc(void *opaque, void *memory, size_t bytes)
{
    ProcessFaultAllocator *allocator = opaque;
    if (!memory)
        return process_fault_alloc(opaque, bytes);
    if (!bytes) {
        process_fault_free(opaque, memory);
        return NULL;
    }
    return ++allocator->attempted == allocator->fail_at ? NULL : realloc(memory, bytes);
}

static void check_pgf_checkpoint_faults(void)
{
    const MeshAttr k = {"k", MESH_ATTR_U64, {.u64 = 1000000}};
    const MeshRequest cdf = {"distribution.cdf_prefix", &k, 1};
    size_t failures = 0;
    for (size_t d = 0; d < 2; ++d) {
        const bool enclosed = d != 0;
        MeshPolicy policy = mesh_policy_default();
        if (enclosed) policy.precision = MESH_PRECISION_ENCLOSED;
        for (size_t mode = 0; mode < 2; ++mode) {
            const char *pin = mode ? NULL : "S38.pgf.cdf_prefix.v1";
            MeshConfig config = mesh_config_default();
            ProcessFaultAllocator allocator = {0};
            config.allocator = (MeshAllocator){&allocator, process_fault_alloc, process_fault_realloc, process_fault_free};
            MeshContext *ctx = NULL;
            assert(mesh_context_create(&config, &ctx) == MESH_OK);
            MeshValue *input = pgf_shifted(ctx, enclosed, 3, 2), *result = NULL;
            const size_t attempted = allocator.attempted, live = allocator.live;
            assert(pgf_call(ctx, pin, &cdf, &policy, input, &result) == MESH_OK);
            const size_t allocations = allocator.attempted - attempted;
            check_pgf_checkpoint(ctx, result, enclosed, 1);
            assert(allocator.live == live && allocations > 0);
            size_t prior_work = 0;
            for (size_t fail = 1; fail <= allocations; ++fail) {
                const size_t before_work = mesh_context_usage(ctx).charged_work;
                allocator.fail_at = allocator.attempted + fail;
                pgf_reject(ctx, pin, &cdf, &policy, input, input, MESH_NOMEM);
                const size_t charged = mesh_context_usage(ctx).charged_work - before_work;
                assert(allocator.attempted >= allocator.fail_at && allocator.live == live && charged >= prior_work);
                prior_work = charged;
                allocator.fail_at = 0;
            }
            assert(prior_work > 0);
            failures += allocations;
            mesh_value_release(input);
            assert(mesh_context_destroy(ctx) == MESH_OK && allocator.live == 0);
        }
    }
    printf("S38 full-support CDF passed %zu allocation failures across exact/enclosed pinned and routed calls.\n", failures);
}

static MeshNumberInput statistics_atom(bool enclosed, int units, int upper, uint32_t *magnitude)
{
    static const uint32_t four = 4;
    MeshNumberInput value = {0};
    if (enclosed) {
        value.interval = (MeshInterval){units / 4.0, upper / 4.0};
    } else if (units) {
        *magnitude = (uint32_t)(units < 0 ? -units : units);
        value.numerator = (MeshIntegerInput){units < 0 ? -1 : 1, 1, magnitude};
        value.denominator = (MeshIntegerInput){1, 1, &four};
    }
    return value;
}

static void check_weighted_population_oracle(bool enclosed)
{
    const int point_rows[] = {-4, 6, 8, -2, 2, -8}, point_weights[] = {2, 6, 4};
    const uint64_t repeats[] = {2, 1, 1};
    uint32_t magnitudes[9];
    MeshNumberInput rows[6], weights[3];
    for (size_t i = 0; i < 6; ++i)
        rows[i] = statistics_atom(enclosed, point_rows[i], point_rows[i] + (i == 0 || i == 5), &magnitudes[i]);
    for (size_t i = 0; i < 3; ++i)
        weights[i] = statistics_atom(enclosed, point_weights[i], point_weights[i] + (i == 1), &magnitudes[6 + i]);
    const MeshDomain domain = enclosed ? MESH_DOMAIN_INTERVAL : MESH_DOMAIN_Q;
    const MeshNumericStatsInput a = {domain, 2, 1, rows, weights, repeats};
    const MeshNumericStatsInput b = {domain, 2, 2, rows + 2, weights + 1, repeats + 1};
    const char *format = "stats.weighted_summary@1/numeric-input";
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    MeshValue *left = NULL, *right = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, format, &a, sizeof a, &left) == MESH_OK);
    assert(mesh_value_import(ctx, format, &b, sizeof b, &right) == MESH_OK);
    const MeshRequest summarize = {.operation_id = "stats.summarize"}, merge = {.operation_id = "stats.merge"},
                      moments = {.operation_id = "distribution.moments12"};
    MeshPolicy policy = mesh_policy_default();
    if (enclosed) policy.precision = MESH_PRECISION_ENCLOSED;
    const MeshValue *left_args[] = {left};
    MeshValue *alias = NULL, *combined = NULL, *result = NULL;
    assert(mesh_call_specialist(ctx, "S39.stats.summarize.v1", &summarize, left_args, 1, &policy, &alias) == MESH_OK);
    assert(alias == left);
    mesh_value_release(left);
    const MeshValue *parts[] = {alias, right};
    assert(mesh_call_specialist(ctx, "S39.stats.merge.v1", &merge, parts, 2, &policy, &combined) == MESH_OK);
    const MeshValue *full[] = {combined};
    assert(mesh_call(ctx, &moments, full, 1, &policy, &result) == MESH_OK);
    MeshValue *mean = NULL, *covariance = NULL;
    assert(mesh_tuple_get(ctx, result, 0, &mean) == MESH_OK && mesh_tuple_get(ctx, result, 1, &covariance) == MESH_OK);
    MeshInterval bounds[6];
    if (enclosed)
        for (size_t i = 0; i < 6; ++i) {
            MeshValue *entry = process_entry(ctx, i < 2 ? mean : covariance, i < 2 ? i : i - 2, &policy);
            assert(mesh_value_get_interval(ctx, entry, &bounds[i]) == MESH_OK);
            assert(isfinite(bounds[i].lower) && isfinite(bounds[i].upper));
            assert(bounds[i].upper - bounds[i].lower < 5);
            mesh_value_release(entry);
        }

    /* Expand the four actual rows in an independent integer oracle. Each
     * value and weight is an integer number of quarters. */
    for (unsigned corner = 0; corner < (enclosed ? 8u : 1u); ++corner) {
        int64_t first[] = {0, 0}, second[] = {0, 0, 0, 0}, total = 0;
        for (size_t group = 0; group < 3; ++group) {
            const int64_t x = (int64_t)point_rows[2 * group] + (group == 0 ? (corner & 1u) : 0);
            const int64_t y = (int64_t)point_rows[2 * group + 1] + (group == 2 ? ((corner >> 1) & 1u) : 0);
            const int64_t w = point_weights[group] + (group == 1 ? ((corner >> 2) & 1u) : 0);
            for (uint64_t i = 0; i < repeats[group]; ++i) {
                total += w;
                first[0] += w * x;
                first[1] += w * y;
                second[0] += w * x * x;
                second[1] += w * x * y;
                second[2] += w * y * x;
                second[3] += w * y * y;
            }
        }
        for (size_t i = 0; i < 6; ++i) {
            const size_t position = i < 2 ? i : i - 2;
            const int64_t numerator = i < 2 ? first[position] :
                second[position] * total - first[position / 2] * first[position % 2];
            const uint64_t denominator = (uint64_t)(i < 2 ? 4 * total : 16 * total * total);
            if (enclosed) {
                const double expected = (double)numerator / (double)denominator;
                assert(bounds[i].lower <= expected && expected <= bounds[i].upper);
            } else {
                process_fraction(ctx, process_entry(ctx, i < 2 ? mean : covariance, position, &policy),
                                 false, numerator, denominator);
            }
        }
    }
    mesh_value_release(covariance);
    mesh_value_release(mean);
    mesh_value_release(result);
    mesh_value_release(combined);
    const MeshAccounting before = mesh_context_usage(ctx);
    weights[0] = statistics_atom(enclosed, -1, 1, &magnitudes[6]);
    MeshValue *unchanged = alias;
    assert(mesh_value_import(ctx, format, &a, sizeof a, &unchanged) == MESH_INVALID);
    const MeshNumericStatsInput too_large = {domain, 2, SIZE_MAX, rows, weights, repeats};
    assert(mesh_value_import(ctx, format, &too_large, sizeof too_large, &unchanged) == MESH_RANGE);
    weights[0] = statistics_atom(enclosed, 2, 2, &magnitudes[6]);
    const MeshNumericStatsInput wrong_dimension = {domain, 1, 1, rows, weights, repeats};
    MeshValue *different = NULL;
    assert(mesh_value_import(ctx, format, &wrong_dimension, sizeof wrong_dimension, &different) == MESH_OK);
    const MeshValue *bad[] = {alias, different};
    assert(mesh_call_specialist(ctx, "S39.stats.merge.v1", &merge, bad, 2, &policy, &unchanged) == MESH_INVALID);
    mesh_value_release(different);
    assert(unchanged == alias && mesh_context_usage(ctx).live_bytes == before.live_bytes);
    assert(mesh_context_usage(ctx).emitted_bytes == before.emitted_bytes);
    mesh_value_release(right);
    mesh_value_release(alias);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static MeshValue *numeric_summary(MeshContext *ctx, MeshDomain domain, size_t dimensions, size_t groups,
                                  const MeshNumberInput *rows, const MeshNumberInput *weights, const uint64_t *repeats)
{
    const MeshNumericStatsInput input = {domain, dimensions, groups, rows, weights, repeats};
    MeshValue *summary = NULL;
    assert(mesh_value_import(ctx, "stats.weighted_summary@1/numeric-input", &input, sizeof input, &summary) == MESH_OK);
    return summary;
}

static void stats_reject(MeshContext *ctx, const char *pin, const MeshRequest *request, const MeshPolicy *policy,
                         const MeshValue *const *operands, size_t count, MeshValue *marker, MeshApiStatus expected)
{
    const MeshAccounting before = mesh_context_usage(ctx);
    MeshValue *out = marker;
    const MeshApiStatus status = stats_call(ctx, pin, request, operands, count, policy, &out);
    if (status != expected)
        fprintf(stderr, "%s expected %s, got %s (%s)\n", pin ? pin : request->operation_id,
                mesh_status_string(expected), mesh_status_string(status), mesh_context_diagnostic(ctx).message);
    assert(status == expected && out == marker && mesh_context_diagnostic(ctx).code == expected);
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
}

static void check_q_summary_repeated_merge(void)
{
    const uint32_t one = 1, two = 2, three = 3;
    const MeshNumberInput rows[] = {{.numerator = {-1, 1, &one}, .denominator = {1, 1, &two}},
                                    {.numerator = {1, 1, &three}, .denominator = {1, 1, &two}}};
    const MeshNumberInput weights[] = {{.numerator = {1, 1, &one}}, {.numerator = {1, 1, &one}}};
    const uint64_t repeats[] = {1, 1};
    const MeshRequest merge = {.operation_id = "stats.merge"}, moments = {.operation_id = "distribution.moments12"};
    const size_t expected_width[] = {3, 4, 5, 6};
    size_t max_work = 0;
    for (size_t mode = 0; mode < 2; ++mode) {
        MeshContext *ctx = NULL;
        assert(mesh_context_create(NULL, &ctx) == MESH_OK);
        MeshValue *summary = numeric_summary(ctx, MESH_DOMAIN_Q, 1, 2, rows, weights, repeats);
        MeshValueInfo initial;
        assert(mesh_value_describe(summary, &initial) == MESH_OK && initial.coefficient_bits_upper == 3);
        /* The ith doubling scales (W,S,T)=(2,1,5/2) by 2^i. All its limbs
         * fit inline, and the mean 1/2 and variance 1 remain invariant. */
        for (size_t i = 0; i < sizeof expected_width / sizeof *expected_width; ++i) {
            const MeshValue *args[] = {summary, summary};
            MeshValue *merged = NULL;
            const size_t before = mesh_context_usage(ctx).charged_work;
            assert(stats_call(ctx, mode ? NULL : "S39.stats.merge.v1", &merge, args, 2, NULL, &merged) == MESH_OK);
            const size_t work = mesh_context_usage(ctx).charged_work - before;
            if (work > max_work)
                max_work = work;
            MeshValueInfo info;
            assert(mesh_value_describe(merged, &info) == MESH_OK && info.coefficient_bits_upper == expected_width[i] &&
                   info.stored_bytes == initial.stored_bytes);
            mesh_value_release(summary);
            summary = merged;
        }
        const MeshValue *args[] = {summary};
        MeshValue *result = NULL, *mean = NULL, *covariance = NULL;
        assert(stats_call(ctx, mode ? NULL : "S39.stats.moments12.v1", &moments, args, 1, NULL, &result) == MESH_OK);
        assert(mesh_tuple_get(ctx, result, 0, &mean) == MESH_OK && mesh_tuple_get(ctx, result, 1, &covariance) == MESH_OK);
        process_fraction(ctx, process_entry(ctx, mean, 0, NULL), false, 1, 2);
        process_fraction(ctx, process_entry(ctx, covariance, 0, NULL), false, 1, 1);
        mesh_value_release(covariance);
        mesh_value_release(mean);
        mesh_value_release(result);
        mesh_value_release(summary);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
    printf("S39 repeated exact merges used at most %zu work units per pinned/routed call at the default cap.\n", max_work);
    printf("registration_oracle S39.stats.merge.v1 inputs=4,4 domain=4 case=repeated-merge-exact-width checks=4\n");
    printf("registration_oracle S39.stats.moments12.v1 inputs=4 domain=3 case=repeated-merge-invariant-covariance checks=2\n");
}

static void check_three_feature_summary(bool enclosed)
{
    enum { DIMENSIONS = 3, GROUPS = 3 };
    const int quarters[GROUPS][DIMENSIONS] = {{-4, 6, 3}, {8, -2, -5}, {2, -8, 7}};
    const int weight_quarters[] = {2, 6, 10};
    const uint64_t repeats[] = {2, 3, 1};
    const MeshDomain domain = enclosed ? MESH_DOMAIN_INTERVAL : MESH_DOMAIN_Q;
    uint32_t magnitudes[GROUPS][DIMENSIONS + 1];
    MeshNumberInput rows[GROUPS][DIMENSIONS], weights[GROUPS];
    int64_t mass[GROUPS], total = 0;
    for (size_t g = 0; g < GROUPS; ++g) {
        for (size_t j = 0; j < DIMENSIONS; ++j)
            rows[g][j] = statistics_atom(enclosed, quarters[g][j], quarters[g][j], &magnitudes[g][j]);
        weights[g] = statistics_atom(enclosed, weight_quarters[g], weight_quarters[g], &magnitudes[g][DIMENSIONS]);
        mass[g] = weight_quarters[g] * (int64_t)repeats[g];
        total += mass[g];
    }
    const MeshRequest summarize = {.operation_id = "stats.summarize"}, merge = {.operation_id = "stats.merge"},
                      moments = {.operation_id = "distribution.moments12"};
    MeshPolicy policy = mesh_policy_default();
    if (enclosed) policy.precision = MESH_PRECISION_ENCLOSED;
    for (size_t mode = 0; mode < 2; ++mode) {
        MeshConfig config = mesh_config_default();
        config.budget.work_units = SIZE_MAX;
        MeshContext *ctx = NULL, *other = NULL;
        assert(mesh_context_create(&config, &ctx) == MESH_OK && mesh_context_create(&config, &other) == MESH_OK);
        MeshValue *leaf[GROUPS], *alias = NULL;
        for (size_t g = 0; g < GROUPS; ++g)
            leaf[g] = numeric_summary(ctx, domain, DIMENSIONS, 1, rows[g], weights + g, repeats + g);
        const MeshValue *args[] = {leaf[0], leaf[1]};
        const size_t live = mesh_context_usage(ctx).live_bytes;
        const char *merge_pin = mode ? NULL : "S39.stats.merge.v1";
        assert(stats_call(ctx, mode ? NULL : "S39.stats.summarize.v1", &summarize, args, 1, &policy, &alias) == MESH_OK);
        assert(alias == leaf[0]);
        mesh_value_release(leaf[0]);
        leaf[0] = alias;
        assert(mesh_context_usage(ctx).live_bytes == live);
        for (size_t association = 0; association < 2; ++association) {
            const size_t last = association ? 0 : 2;
            args[0] = leaf[association];
            args[1] = leaf[association + 1];
            MeshValue *partial = NULL, *full = NULL, *result = NULL, *mean = NULL, *covariance = NULL;
            assert(stats_call(ctx, merge_pin, &merge, args, 2, &policy, &partial) == MESH_OK);
            args[0] = association ? leaf[last] : partial;
            args[1] = association ? partial : leaf[last];
            assert(stats_call(ctx, merge_pin, &merge, args, 2, &policy, &full) == MESH_OK);
            args[0] = full;
            assert(stats_call(ctx, mode ? NULL : "S39.stats.moments12.v1", &moments, args, 1, &policy, &result) == MESH_OK);
            assert(mesh_tuple_get(ctx, result, 0, &mean) == MESH_OK && mesh_tuple_get(ctx, result, 1, &covariance) == MESH_OK);
            for (size_t i = 0; i < DIMENSIONS; ++i) {
                int64_t numerator = 0;
                for (size_t g = 0; g < GROUPS; ++g)
                    numerator += mass[g] * quarters[g][i];
                process_fraction(ctx, process_entry(ctx, mean, i, &policy), enclosed, numerator, (uint64_t)(4 * total));
                for (size_t j = 0; j < DIMENSIONS; ++j) {
                    /* The covariance oracle sums weighted pairwise differences
                     * directly. The scale is exact because total is a power of two. */
                    int64_t pair_sum = 0;
                    for (size_t a = 0; a < GROUPS; ++a)
                        for (size_t b = a + 1; b < GROUPS; ++b)
                            pair_sum += mass[a] * mass[b] * (quarters[a][i] - quarters[b][i]) * (quarters[a][j] - quarters[b][j]);
                    process_fraction(ctx, process_entry(ctx, covariance, i * DIMENSIONS + j, &policy), enclosed,
                                     pair_sum, (uint64_t)(16 * total * total));
                }
            }
            mesh_value_release(covariance);
            mesh_value_release(mean);
            mesh_value_release(result);
            mesh_value_release(full);
            mesh_value_release(partial);
        }
        MeshValue *foreign = numeric_summary(other, domain, DIMENSIONS, 1, rows[1], weights + 1, repeats + 1);
        args[0] = leaf[0];
        args[1] = foreign;
        stats_reject(ctx, merge_pin, &merge, &policy, args, 2, leaf[0], MESH_INVALID);
        mesh_value_release(foreign);
        for (size_t g = 0; g < GROUPS; ++g)
            mesh_value_release(leaf[g]);
        assert(mesh_context_destroy(ctx) == MESH_OK && mesh_context_destroy(other) == MESH_OK);
    }
    const int d = domain;
    printf("registration_oracle S39.stats.summarize.v1 inputs=%d domain=%d case=three-feature-alias-identity checks=1\n", d, d);
    printf("registration_oracle S39.stats.merge.v1 inputs=%d,%d domain=%d case=three-feature-merge-associativity checks=24\n", d, d, d);
    printf("registration_oracle S39.stats.moments12.v1 inputs=%d domain=3 case=three-feature-pairwise-covariance checks=24\n", d);
}

static void wide_stats_leaves(MeshContext *ctx, MeshValue **first, MeshValue **second)
{
    const uint32_t one = 1, three = 3;
    const MeshNumberInput x = {.numerator = {1, 1, &one}}, y = {.numerator = {1, 1, &three}};
    const uint64_t repeats = UINT64_MAX;
    *first = numeric_summary(ctx, MESH_DOMAIN_Q, 1, 1, &x, &x, &repeats);
    *second = numeric_summary(ctx, MESH_DOMAIN_Q, 1, 1, &y, &x, &repeats);
}

static bool wide_stats_merge_fits(const char *pin, size_t cap)
{
    MeshConfig config = mesh_config_default();
    config.budget.work_units = cap;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *first = NULL, *second = NULL;
    wide_stats_leaves(ctx, &first, &second);
    MeshValue *out = first;
    const MeshValue *operands[] = {first, second};
    const MeshRequest merge = {.operation_id = "stats.merge"};
    const MeshAccounting before = mesh_context_usage(ctx);
    const MeshApiStatus status = stats_call(ctx, pin, &merge, operands, 2, NULL, &out);
    if (status == MESH_OK) {
        assert(out != first);
        mesh_value_release(out);
    } else {
        assert(status == MESH_BUDGET && out == first && mesh_context_diagnostic(ctx).code == MESH_BUDGET);
    }
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes && after.charged_work <= cap);
    mesh_value_release(second);
    mesh_value_release(first);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    return status == MESH_OK;
}

static size_t stats_route_faults(MeshContext *ctx, ProcessFaultAllocator *allocator, const char *pin,
                                 const MeshRequest *request, const MeshValue *const *operands, size_t count,
                                 MeshValue *marker, size_t allocations)
{
    const size_t live = allocator->live;
    size_t prior_work = 0;
    for (size_t i = 1; i <= allocations; ++i) {
        allocator->fail_at = allocator->attempted + i;
        const size_t before = mesh_context_usage(ctx).charged_work;
        stats_reject(ctx, pin, request, NULL, operands, count, marker, MESH_NOMEM);
        const size_t charged = mesh_context_usage(ctx).charged_work - before;
        assert(allocator->attempted >= allocator->fail_at && allocator->live == live && charged >= prior_work);
        prior_work = charged;
        allocator->fail_at = 0;
    }
    assert(prior_work > 0);
    return allocations;
}

static void check_wide_stats_allocations(void)
{
    const MeshRequest merge = {.operation_id = "stats.merge"}, moments = {.operation_id = "distribution.moments12"};
    size_t failures = 0;
    for (size_t mode = 0; mode < 2; ++mode) {
        const char *merge_pin = mode ? NULL : "S39.stats.merge.v1";
        const char *moments_pin = mode ? NULL : "S39.stats.moments12.v1";
        MeshConfig config = mesh_config_default();
        config.budget.work_units = SIZE_MAX;
        ProcessFaultAllocator allocator = {0};
        config.allocator = (MeshAllocator){&allocator, process_fault_alloc, process_fault_realloc, process_fault_free};
        MeshContext *ctx = NULL;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        MeshValue *first = NULL, *second = NULL, *merged = NULL;
        const MeshAccounting initial = mesh_context_usage(ctx);
        wide_stats_leaves(ctx, &first, &second);
        MeshValueInfo lhs, rhs;
        assert(mesh_value_describe(first, &lhs) == MESH_OK && mesh_value_describe(second, &rhs) == MESH_OK);
        const MeshAccounting before = mesh_context_usage(ctx);
        const size_t headers = before.live_bytes - initial.live_bytes - lhs.stored_bytes - rhs.stored_bytes;
        const MeshValue *args[] = {first, second};
        size_t attempted = allocator.attempted;
        assert(stats_call(ctx, merge_pin, &merge, args, 2, NULL, &merged) == MESH_OK);
        const size_t merge_allocations = allocator.attempted - attempted;
        const size_t work = mesh_context_usage(ctx).charged_work;
        MeshValueInfo info;
        /* With M=UINT64_MAX the summary is (2M,4M,10M). Its widest
         * coefficient has 68 bits, and actual heap bytes remain in use. */
        assert(mesh_value_describe(merged, &info) == MESH_OK && info.coefficient_bits_upper == 68);
        assert(mesh_context_usage(ctx).live_bytes - before.live_bytes == info.stored_bytes + headers / 2);
        assert(info.stored_bytes > lhs.stored_bytes);
        const MeshValue *full[] = {merged};
        MeshValue *result = NULL, *mean = NULL, *covariance = NULL;
        attempted = allocator.attempted;
        assert(stats_call(ctx, moments_pin, &moments, full, 1, NULL, &result) == MESH_OK);
        const size_t moment_allocations = allocator.attempted - attempted;
        assert(mesh_tuple_get(ctx, result, 0, &mean) == MESH_OK && mesh_tuple_get(ctx, result, 1, &covariance) == MESH_OK);
        process_fraction(ctx, process_entry(ctx, mean, 0, NULL), false, 2, 1);
        process_fraction(ctx, process_entry(ctx, covariance, 0, NULL), false, 1, 1);
        mesh_value_release(covariance);
        mesh_value_release(mean);
        mesh_value_release(result);
        failures += stats_route_faults(ctx, &allocator, merge_pin, &merge, args, 2, merged, merge_allocations);
        failures += stats_route_faults(ctx, &allocator, moments_pin, &moments, full, 1, merged, moment_allocations);
        mesh_value_release(merged);
        mesh_value_release(second);
        mesh_value_release(first);
        assert(mesh_context_destroy(ctx) == MESH_OK && allocator.live == 0);
        size_t low = before.charged_work, high = work;
        assert(!wide_stats_merge_fits(merge_pin, low) && wide_stats_merge_fits(merge_pin, high));
        while (high - low > 1) {
            const size_t middle = low + (high - low) / 2;
            if (wide_stats_merge_fits(merge_pin, middle)) high = middle;
            else low = middle;
        }
        printf("S39 wide exact merge %s refused and admitted at adjacent work caps %zu/%zu.\n",
               mode ? "routed" : "pinned", low, high);
    }
    printf("S39 wide exact merge and covariance passed %zu pinned/routed allocation failures.\n", failures);
    printf("registration_oracle S39.stats.merge.v1 inputs=4,4 domain=4 case=multilimb-summary-width checks=1\n");
    printf("registration_oracle S39.stats.moments12.v1 inputs=4 domain=3 case=multilimb-weighted-covariance checks=2\n");
}

static void check_markov_condition(void)
{
    const uint64_t initial[] = {1, 0, 0}, initial_den[] = {1, 1, 1};
    uint64_t transitions[] = {1, 1, 2, 0, 1, 0, 0, 0, 1};
    const uint64_t transition_den[] = {4, 4, 4, 1, 1, 1, 1, 1, 1};
    const MeshMarkovRationalInput model = {3, initial, initial_den, transitions, transition_den};
    const char *formats[] = {"distribution.markov@1", "distribution.markov@1/enclosed-input"};
    for (unsigned mode = 0; mode < 2; ++mode) {
        MeshConfig config = mesh_config_default();
        config.budget.work_units = SIZE_MAX;
        MeshContext *ctx = NULL;
        MeshValue *process = NULL;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        assert(mesh_value_import(ctx, formats[mode], &model, sizeof model, &process) == MESH_OK);
        const MeshValue *inputs[] = {process};
        MeshPolicy policy = mesh_policy_default();
        if (mode)
            policy.precision = MESH_PRECISION_ENCLOSED;
        uint64_t indices[] = {2, 0};
        MeshAttr attrs[] = {
            {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {indices, 2}},
            {.key = "steps", .kind = MESH_ATTR_U64, .as.u64 = 1},
        };
        const MeshRequest condition = {"distribution.condition", attrs, 2};
        const char *pin = "S37.markov.condition.v1";
        for (unsigned pinned = 0; pinned < 2; ++pinned) {
            MeshValue *state = NULL;
            const MeshApiStatus s = pinned ? mesh_call_specialist(ctx, pin, &condition, inputs, 1, &policy, &state)
                                           : mesh_call(ctx, &condition, inputs, 1, &policy, &state);
            assert(s == MESH_OK);
            const MeshValue *vector[] = {state};
            MeshAttr index = {.key = "index", .kind = MESH_ATTR_U64};
            const MeshRequest entry = {"vector.entry", &index, 1};
            const char *fractions[] = {"1/3", "0", "2/3"};
            const double floor[] = {0x1.5555555555555p-2, 0.0, 0x1.5555555555555p-1};
            for (size_t i = 0; i < 3; ++i) {
                MeshValue *scalar = NULL;
                index.as.u64 = i;
                assert(mesh_call(ctx, &entry, vector, 1, &policy, &scalar) == MESH_OK);
                if (mode) {
                    MeshInterval bounds;
                    assert(mesh_value_get_interval(ctx, scalar, &bounds) == MESH_OK);
                    const double ceil = i == 1 ? 0.0 : nextafter(floor[i], INFINITY);
                    assert(bounds.lower <= floor[i] && bounds.upper >= ceil);
                } else {
                    canonical(ctx, scalar, fractions[i]);
                }
                mesh_value_release(scalar);
            }
            mesh_value_release(state);
        }
        MeshValue *unchanged = process;
        indices[1] = indices[0];
        assert(mesh_call_specialist(ctx, pin, &condition, inputs, 1, &policy, &unchanged) == MESH_INVALID);
        assert(unchanged == process);
        indices[1] = 3;
        assert(mesh_call_specialist(ctx, pin, &condition, inputs, 1, &policy, &unchanged) == MESH_INVALID);
        assert(unchanged == process);
        attrs[0].as.u64_list.length = 1;
        attrs[1].as.u64 = 0;
        assert(mesh_call_specialist(ctx, pin, &condition, inputs, 1, &policy, &unchanged) == MESH_INVALID);
        assert(unchanged == process);
        transitions[0] = 2;
        assert(mesh_value_import(ctx, formats[mode], &model, sizeof model, &unchanged) == MESH_INVALID);
        assert(unchanged == process);
        transitions[0] = 1;
        mesh_value_release(process);
        assert(mesh_context_destroy(ctx) == MESH_OK);
        const int domain = mode ? MESH_DOMAIN_INTERVAL : MESH_DOMAIN_Q;
        printf("registration_oracle S37.markov.condition.v1 inputs=%d domain=%d case=non-dyadic-selected-mass checks=3\n",
               domain, domain);
    }
}

static void check_markov_u64_steps(void)
{
    const uint64_t initial[] = {2, 3, 0}, initial_den[] = {4, 6, 1};
    const uint64_t transitions[] = {0, UINT64_MAX, 0, 0, 0, 19, 7, 0, 0};
    const uint64_t transition_den[] = {1, UINT64_MAX, 1, 1, 1, 19, 7, 1, 1};
    const MeshMarkovRationalInput model = {3, initial, initial_den, transitions, transition_den};
    MeshContext *ctx = NULL;
    MeshValue *process = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "distribution.markov@1", &model, sizeof model, &process) == MESH_OK);
    const MeshValue *inputs[] = {process};
    const MeshAttr steps = {.key = "steps", .kind = MESH_ATTR_U64, .as.u64 = UINT64_MAX - 1};
    const MeshRequest evolve = {"distribution.evolve", &steps, 1};
    /* The transition is a three-cycle and UINT64_MAX-1 is two modulo three. */
    const char *expected[] = {"1/2", "0", "1/2"};
    for (unsigned pinned = 0; pinned < 2; ++pinned) {
        MeshValue *state = NULL;
        const MeshApiStatus s = pinned ? mesh_call_specialist(ctx, "S37.markov.evolve.v1", &evolve, inputs, 1, NULL, &state)
                                       : mesh_call(ctx, &evolve, inputs, 1, NULL, &state);
        assert(s == MESH_OK);
        const MeshValue *vector[] = {state};
        MeshAttr index = {.key = "index", .kind = MESH_ATTR_U64};
        const MeshRequest entry = {"vector.entry", &index, 1};
        for (size_t i = 0; i < 3; ++i) {
            MeshValue *scalar = NULL;
            index.as.u64 = i;
            assert(mesh_call(ctx, &entry, vector, 1, NULL, &scalar) == MESH_OK);
            canonical(ctx, scalar, expected[i]);
            mesh_value_release(scalar);
        }
        mesh_value_release(state);
    }
    mesh_value_release(process);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    printf("registration_oracle S37.markov.evolve.v1 inputs=4 domain=4 case=uint64-step-cycle checks=3\n");
}

static void check_markov_wide_reward(void)
{
    const uint64_t one = 1, numerator = UINT64_MAX, denominator = UINT64_MAX - 2;
    const MeshMarkovRationalInput data = {1, &one, &one, &one, &one};
    const MeshAttr attributes[] = {
        {"steps", MESH_ATTR_U64, {.u64 = 0}},
        {"numerators", MESH_ATTR_U64_LIST, {.u64_list = {&numerator, 1}}},
        {"denominators", MESH_ATTR_U64_LIST, {.u64_list = {&denominator, 1}}},
        {"negative", MESH_ATTR_U64_LIST, {.u64_list = {&one, 1}}},
    };
    const MeshRequest reward = {"distribution.expectation", attributes, 4};
    for (unsigned enclosed = 0; enclosed < 2; ++enclosed) {
        MeshContext *ctx = NULL;
        MeshValue *chain = NULL, *value = NULL;
        assert(mesh_context_create(NULL, &ctx) == MESH_OK);
        const char *format = enclosed ? "distribution.markov@1/enclosed-input" : "distribution.markov@1";
        assert(mesh_value_import(ctx, format, &data, sizeof data, &chain) == MESH_OK);
        const MeshValue *args[] = {chain};
        MeshPolicy policy = mesh_policy_default();
        policy.precision = enclosed ? MESH_PRECISION_ENCLOSED : MESH_PRECISION_EXACT;
        assert(mesh_call_specialist(ctx, "S37.markov.expectation.v1", &reward, args, 1, &policy, &value) == MESH_OK);
        if (enclosed) {
            MeshInterval result;
            assert(mesh_value_get_interval(ctx, value, &result) == MESH_OK);
            /* The reward lies strictly between these adjacent binary64 values. */
            assert(result.lower <= nextafter(-1, -INFINITY) && result.upper >= -1);
            assert(result.lower > -1.000000000001 && result.upper < -0.999999999999);
        } else {
            canonical(ctx, value, "-18446744073709551615/18446744073709551613");
        }
        mesh_value_release(value);
        mesh_value_release(chain);
        assert(mesh_context_destroy(ctx) == MESH_OK);
        const int domain = enclosed ? MESH_DOMAIN_INTERVAL : MESH_DOMAIN_Q;
        printf("registration_oracle S37.markov.expectation.v1 inputs=%d domain=%d case=full-width-signed-reward checks=1\n",
               domain, domain);
    }
}

static void check_markov_denominator_cap(void)
{
    const uint64_t d[] = {UINT64_C(4294967291), UINT64_C(4294967279), UINT64_C(4294967231)};
    const uint64_t initial[] = {1, 0, 0}, one[] = {1, 1, 1};
    const uint64_t transitions[] = {1, d[0] - 1, 0, 1, d[1] - 1, 0, 1, d[2] - 1, 0};
    const uint64_t denominators[] = {d[0], d[0], 1, d[1], d[1], 1, d[2], d[2], 1};
    const MeshMarkovRationalInput model = {3, initial, one, transitions, denominators};
    const MeshAttr steps = {.key = "steps", .kind = MESH_ATTR_U64, .as.u64 = 1};
    const MeshRequest evolve = {"distribution.evolve", &steps, 1};
    /* The first two denominators fit in u64 together. The third row adds
     * both of its nonzero entry denominators to the logarithmic fallback. */
    for (size_t cap = 128; cap <= 129; ++cap) {
        MeshConfig config = mesh_config_default();
        config.budget.work_units = SIZE_MAX;
        config.budget.max_coefficient_bits = cap;
        MeshContext *ctx = NULL;
        MeshValue *process = NULL;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        assert(mesh_value_import(ctx, "distribution.markov@1", &model, sizeof model, &process) == MESH_OK);
        const MeshValue *inputs[] = {process};
        MeshValue *state = process;
        const MeshApiStatus s = mesh_call_specialist(ctx, "S37.markov.evolve.v1", &evolve, inputs, 1, NULL, &state);
        if (cap == 128) {
            assert(s == MESH_BUDGET && state == process);
        } else {
            assert(s == MESH_OK);
            const MeshValue *vector[] = {state};
            MeshAttr index = {.key = "index", .kind = MESH_ATTR_U64};
            const MeshRequest entry = {"vector.entry", &index, 1};
            const char *expected[] = {"1/4294967291", "4294967290/4294967291", "0"};
            for (size_t i = 0; i < 3; ++i) {
                MeshValue *scalar = NULL;
                index.as.u64 = i;
                assert(mesh_call(ctx, &entry, vector, 1, NULL, &scalar) == MESH_OK);
                canonical(ctx, scalar, expected[i]);
                mesh_value_release(scalar);
            }
            mesh_value_release(state);
        }
        mesh_value_release(process);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
    printf("registration_oracle S37.markov.evolve.v1 inputs=4 domain=4 case=wide-denominator-admission checks=3\n");
}

int main(void){
    check_numeric_summary_alias_cap();
    check_weighted_population_oracle(false);
    check_weighted_population_oracle(true);
    check_q_summary_repeated_merge();
    check_three_feature_summary(false);
    check_three_feature_summary(true);
    check_wide_stats_allocations();
    check_markov_row_oracle(false);
    check_markov_row_oracle(true);
    check_markov_rounding_guard();
    check_pgf_corner_oracle(false);
    check_pgf_corner_oracle(true);
    check_pgf_support_checkpoints();
    check_invalid_pgf_imports();
    check_pgf_wide_exact_prefix();
    check_pgf_subnormal_interval();
    check_pgf_symbolic_moments();
    check_pgf_checkpoint_faults();
    check_binary_recurrence();
    check_signed_rational_recurrence();
    check_modular_recurrence_boundary();
    check_recurrence_coefficient_cap();
    check_interval_recurrence();
    check_grouped_deterministic_trials();
    check_zero_weight_stats();
    check_markov_condition();
    check_markov_u64_steps();
    check_markov_wide_reward();
    check_markov_denominator_cap();
    MeshContext *ctx=NULL; MeshValue *v=NULL;int64_t c[]={1,1},initial[]={0,1};
    MeshRecurrenceI64Input in={2,c,initial};assert(mesh_context_create(NULL,&ctx)==MESH_OK);
    assert(mesh_value_import(ctx,"sequence.linear_recurrence@1",&in,sizeof in,&v)==MESH_OK);
    assert(call(ctx,v,"sequence.term",10)==55);assert(call(ctx,v,"sequence.prefix_sum",10)==88);
    assert(call(ctx,v,"sequence.term",0)==0);assert(call(ctx,v,"sequence.prefix_sum",0)==0);
    mesh_value_release(v);v=NULL;
    MeshDagEdge edges[]={{0,1,1},{0,2,1},{1,3,1},{2,3,1}};
    MeshDagInput dag={4,4,0,3,edges};
    assert(mesh_value_import(ctx,"graph.dag@1",&dag,sizeof dag,&v)==MESH_OK);
    const MeshValue *inputs[]={v};MeshValue *result=NULL;int64_t got=0;
    MeshRequest count={"graph.path_total",NULL,0};
    assert(mesh_call(ctx,&count,inputs,1,NULL,&result)==MESH_OK);
    assert(mesh_value_get_i64(ctx,result,&got)==MESH_OK && got==2);mesh_value_release(result);
    MeshRequest shortest={"graph.shortest_path",NULL,0};result=NULL;
    assert(mesh_call(ctx,&shortest,inputs,1,NULL,&result)==MESH_OK);
    MeshValue *distance=NULL;assert(mesh_tuple_get(ctx,result,0,&distance)==MESH_OK);
    assert(mesh_value_get_i64(ctx,distance,&got)==MESH_OK && got==2);mesh_value_release(distance);mesh_value_release(result);
    mesh_value_release(v);v=NULL;
    MeshDagEdge weighted_edges[]={{0,1,2},{0,2,1},{1,3,3},{2,3,1}};MeshDagInput weighted={4,4,0,3,weighted_edges};
    assert(mesh_value_import(ctx,"graph.dag@1",&weighted,sizeof weighted,&v)==MESH_OK);const MeshValue *weighted_in[]={v};result=NULL;
    assert(mesh_call(ctx,&count,weighted_in,1,NULL,&result)==MESH_OK);assert(mesh_value_get_i64(ctx,result,&got)==MESH_OK && got==7);mesh_value_release(result);mesh_value_release(v);v=NULL;
    size_t transitions[]={0,1,1,0};uint8_t accepting[]={1,0};
    MeshDeterministicAutomatonInput automaton={2,2,0,transitions,accepting};
    assert(mesh_value_import(ctx,"automata.weighted@1",&automaton,sizeof automaton,&v)==MESH_OK);
    const MeshValue *ain[]={v}; MeshValue *total=NULL;
    MeshAttr length={.key="length",.kind=MESH_ATTR_U64,.as.u64=5};MeshRequest total_req={"automata.total_length",&length,1};
    assert(mesh_call(ctx,&total_req,ain,1,NULL,&total)==MESH_OK);
    assert(mesh_value_get_i64(ctx,total,&got)==MESH_OK && got==16);mesh_value_release(total);
    mesh_value_release(v);v=NULL;
    int64_t rows[]={1,3};uint64_t weights[]={1,1},repeats[]={1,1};MeshStatsInput stats={1,2,rows,weights,repeats};
    assert(mesh_value_import(ctx,"stats.weighted_summary@1",&stats,sizeof stats,&v)==MESH_OK);
    const MeshValue *sin[]={v};MeshRequest moments={"distribution.moments12",NULL,0};result=NULL;
    assert(mesh_call(ctx,&moments,sin,1,NULL,&result)==MESH_OK);
    MeshValue *mean=NULL,*cov=NULL;MeshBlob blob={0};
    assert(mesh_tuple_get(ctx,result,0,&mean)==MESH_OK);assert(mesh_tuple_get(ctx,result,1,&cov)==MESH_OK);
    assert(mesh_value_export(ctx,mean,"array/row-major-i64",NULL,0,&blob)==MESH_OK && ((const int64_t *)blob.data)[0]==2);mesh_blob_release(ctx,&blob);
    assert(mesh_value_export(ctx,cov,"array/row-major-i64",NULL,0,&blob)==MESH_OK && ((const int64_t *)blob.data)[0]==1);mesh_blob_release(ctx,&blob);
    mesh_value_release(mean);mesh_value_release(cov);mesh_value_release(result);mesh_value_release(v);
    uint64_t pn[]={1,0},pd[]={1,1},tn[]={1,1,0,1},td[]={2,2,1,1};MeshMarkovRationalInput mc={2,pn,pd,tn,td};v=NULL;
    assert(mesh_value_import(ctx,"distribution.markov@1",&mc,sizeof mc,&v)==MESH_OK);
    const MeshValue *min[]={v};MeshAttr steps={.key="steps",.kind=MESH_ATTR_U64,.as.u64=3};MeshRequest evolve={"distribution.evolve",&steps,1};result=NULL;
    assert(mesh_call(ctx,&evolve,min,1,NULL,&result)==MESH_OK);
    MeshAttr index={.key="index",.kind=MESH_ATTR_U64,.as.u64=0};MeshRequest entry={"vector.entry",&index,1};const MeshValue *vin[]={result};MeshValue *first=NULL;
    assert(mesh_call(ctx,&entry,vin,1,NULL,&first)==MESH_OK);blob=(MeshBlob){0};assert(mesh_value_export(ctx,first,"text/canonical",NULL,0,&blob)==MESH_OK);assert(!strcmp(blob.data,"1/8"));
    mesh_blob_release(ctx,&blob);mesh_value_release(first);first=NULL;
    index.as.u64=1;assert(mesh_call(ctx,&entry,vin,1,NULL,&first)==MESH_OK);assert(mesh_value_export(ctx,first,"text/canonical",NULL,0,&blob)==MESH_OK);assert(!strcmp(blob.data,"7/8"));mesh_blob_release(ctx,&blob);mesh_value_release(first);mesh_value_release(result);
    uint64_t selected[]={1};MeshAttr selection={.key="indices",.kind=MESH_ATTR_U64_LIST,.as.u64_list={selected,1}};MeshRequest condition={"distribution.condition",&selection,1};
    result=NULL;assert(mesh_call(ctx,&condition,min,1,NULL,&result)==MESH_INVALID);
    mesh_value_release(v);
    assert(mesh_context_destroy(ctx)==MESH_OK);ctx=NULL;assert(mesh_context_create(NULL,&ctx)==MESH_OK);
    MeshBernoulliGroup group={3,1,2};MeshBernoulliPgfInput pgf={1,&group};v=NULL;
    assert(mesh_value_import(ctx,"distribution.bernoulli_pgf@1",&pgf,sizeof pgf,&v)==MESH_OK);
    const MeshValue *pin[]={v};MeshAttr k={.key="k",.kind=MESH_ATTR_U64,.as.u64=2};MeshRequest cdf={"distribution.cdf_prefix",&k,1};result=NULL;
    assert(mesh_call(ctx,&cdf,pin,1,NULL,&result)==MESH_OK);blob=(MeshBlob){0};assert(mesh_value_export(ctx,result,"text/canonical",NULL,0,&blob)==MESH_OK);assert(!strcmp(blob.data,"7/8"));mesh_blob_release(ctx,&blob);mesh_value_release(result);result=NULL;
    MeshRequest prefix={"distribution.prefix_pmf",&k,1};assert(mesh_call(ctx,&prefix,pin,1,NULL,&result)==MESH_OK);
    const MeshValue *pvin[]={result};index.as.u64=1;first=NULL;assert(mesh_call(ctx,&entry,pvin,1,NULL,&first)==MESH_OK);
    assert(mesh_value_export(ctx,first,"text/canonical",NULL,0,&blob)==MESH_OK && !strcmp(blob.data,"3/8"));mesh_blob_release(ctx,&blob);mesh_value_release(first);mesh_value_release(result);mesh_value_release(v);
    assert(mesh_context_destroy(ctx)==MESH_OK);ctx=NULL;assert(mesh_context_create(NULL,&ctx)==MESH_OK);
    uint32_t one=1;MeshNumberInput nc[2]={{{1,1,&one},{0}, {0,0},false},{{1,1,&one},{0},{0,0},false}};
    MeshNumberInput ni[2]={{{0},{0},{0,0},false},{{1,1,&one},{0},{0,0},false}};
    MeshRecurrenceInput nr={MESH_DOMAIN_GF2,2,nc,ni};v=NULL;
    assert(mesh_value_import(ctx,"sequence.linear_recurrence@1",&nr,sizeof nr,&v)==MESH_OK);
    assert(call(ctx,v,"sequence.term",10)==1);assert(call(ctx,v,"sequence.prefix_sum",10)==0);
    mesh_value_release(v);v=NULL;
    uint32_t two=2;MeshNumberInput half={.numerator={1,1,&one},.denominator={1,1,&two}},unit={.numerator={1,1,&one}};
    nr=(MeshRecurrenceInput){MESH_DOMAIN_Q,1,&half,&unit};assert(mesh_value_import(ctx,"sequence.linear_recurrence@1",&nr,sizeof nr,&v)==MESH_OK);
    MeshAttr ni3={.key="n",.kind=MESH_ATTR_U64,.as.u64=3};MeshRequest term={"sequence.term",&ni3,1};const MeshValue *qin[]={v};result=NULL;
    assert(mesh_call(ctx,&term,qin,1,NULL,&result)==MESH_OK);blob=(MeshBlob){0};assert(mesh_value_export(ctx,result,"text/canonical",NULL,0,&blob)==MESH_OK && !strcmp(blob.data,"1/8"));mesh_blob_release(ctx,&blob);mesh_value_release(result);mesh_value_release(v);
    uint64_t mc_coeff[]={1,1},mc_init[]={0,1};MeshModularRecurrenceInput mod={2,7,mc_coeff,mc_init};v=NULL;
    assert(mesh_value_import(ctx,"sequence.linear_recurrence@1/modular-input",&mod,sizeof mod,&v)==MESH_OK);
    assert(call(ctx,v,"sequence.term",10)==6);assert(call(ctx,v,"sequence.prefix_sum",10)==4);mesh_value_release(v);
    assert(mesh_context_destroy(ctx)==MESH_OK);ctx=NULL;assert(mesh_context_create(NULL,&ctx)==MESH_OK);
    MeshNumberInput ih={.interval={0.5,0.5}},iu={.interval={1,1}};nr=(MeshRecurrenceInput){MESH_DOMAIN_INTERVAL,1,&ih,&iu};v=NULL;
    assert(mesh_value_import(ctx,"sequence.linear_recurrence@1",&nr,sizeof nr,&v)==MESH_OK);const MeshValue *iin[]={v};
    MeshPolicy enclosed=mesh_policy_default();enclosed.precision=MESH_PRECISION_ENCLOSED;result=NULL;
    assert(mesh_call(ctx,&term,iin,1,&enclosed,&result)==MESH_OK);MeshInterval iv;assert(mesh_value_get_interval(ctx,result,&iv)==MESH_OK && iv.lower<=0.125 && iv.upper>=0.125);
    mesh_value_release(result);mesh_value_release(v);assert(mesh_context_destroy(ctx)==MESH_OK);ctx=NULL;assert(mesh_context_create(NULL,&ctx)==MESH_OK);
    v=NULL;assert(mesh_value_import(ctx,"distribution.bernoulli_pgf@1",&pgf,sizeof pgf,&v)==MESH_OK);const MeshValue *pin2[]={v};result=NULL;
    assert(mesh_call(ctx,&moments,pin2,1,NULL,&result)==MESH_OK);mean=NULL;cov=NULL;assert(mesh_tuple_get(ctx,result,0,&mean)==MESH_OK);assert(mesh_tuple_get(ctx,result,1,&cov)==MESH_OK);
    assert(mesh_value_export(ctx,mean,"text/canonical",NULL,0,&blob)==MESH_OK && !strcmp(blob.data,"3/2"));mesh_blob_release(ctx,&blob);
    assert(mesh_value_export(ctx,cov,"text/canonical",NULL,0,&blob)==MESH_OK && !strcmp(blob.data,"3/4"));mesh_blob_release(ctx,&blob);
    mesh_value_release(mean);mesh_value_release(cov);mesh_value_release(result);mesh_value_release(v);assert(mesh_context_destroy(ctx)==MESH_OK);ctx=NULL;assert(mesh_context_create(NULL,&ctx)==MESH_OK);
    MeshNumberInput trans={.numerator={1,1,&two}};MeshWeightedAutomatonInput wa={MESH_DOMAIN_NAT,1,1,&unit,&unit,&trans};v=NULL;
    assert(mesh_value_import(ctx,"automata.weighted@1/numeric-input",&wa,sizeof wa,&v)==MESH_OK);const MeshValue *wain[]={v};length.as.u64=3;result=NULL;
    assert(mesh_call(ctx,&total_req,wain,1,NULL,&result)==MESH_OK);assert(mesh_value_get_i64(ctx,result,&got)==MESH_OK && got==8);
    mesh_value_release(result);mesh_value_release(v);assert(mesh_context_destroy(ctx)==MESH_OK);ctx=NULL;assert(mesh_context_create(NULL,&ctx)==MESH_OK);
    uint32_t three=3;MeshNumberInput qr[]={{.numerator={1,1,&one}},{.numerator={1,1,&three}}};MeshNumberInput qw[]={unit,unit};
    MeshNumericStatsInput qs={MESH_DOMAIN_Q,1,2,qr,qw,repeats};v=NULL;assert(mesh_value_import(ctx,"stats.weighted_summary@1/numeric-input",&qs,sizeof qs,&v)==MESH_OK);
    const MeshValue *qsin[]={v};result=NULL;assert(mesh_call(ctx,&moments,qsin,1,NULL,&result)==MESH_OK);mean=NULL;assert(mesh_tuple_get(ctx,result,0,&mean)==MESH_OK);
    assert(mesh_value_export(ctx,mean,"array/row-major-i64",NULL,0,&blob)==MESH_OK && ((const int64_t*)blob.data)[0]==2);mesh_blob_release(ctx,&blob);mesh_value_release(mean);mesh_value_release(result);mesh_value_release(v);
    assert(mesh_context_destroy(ctx)==MESH_OK);ctx=NULL;assert(mesh_context_create(NULL,&ctx)==MESH_OK);
    MeshNumberInput ir[]={ {.interval={1,1}}, {.interval={3,3}} },iw[]={ {.interval={1,1}}, {.interval={1,1}} };qs=(MeshNumericStatsInput){MESH_DOMAIN_INTERVAL,1,2,ir,iw,repeats};v=NULL;
    assert(mesh_value_import(ctx,"stats.weighted_summary@1/numeric-input",&qs,sizeof qs,&v)==MESH_OK);const MeshValue *isin[]={v};result=NULL;
    assert(mesh_call(ctx,&moments,isin,1,&enclosed,&result)==MESH_OK);mean=NULL;assert(mesh_tuple_get(ctx,result,0,&mean)==MESH_OK);const MeshValue *ms[]={mean};index.as.u64=0;first=NULL;
    assert(mesh_call(ctx,&entry,ms,1,&enclosed,&first)==MESH_OK);assert(mesh_value_get_interval(ctx,first,&iv)==MESH_OK && iv.lower<=2 && iv.upper>=2);
    mesh_value_release(first);mesh_value_release(mean);mesh_value_release(result);mesh_value_release(v);assert(mesh_context_destroy(ctx)==MESH_OK);ctx=NULL;assert(mesh_context_create(NULL,&ctx)==MESH_OK);
    MeshBernoulliIntervalGroup ig={3,{0.5,0.5}};MeshBernoulliIntervalPgfInput ip={1,&ig};v=NULL;
    assert(mesh_value_import(ctx,"distribution.bernoulli_pgf@1/interval-input",&ip,sizeof ip,&v)==MESH_OK);const MeshValue *ipin[]={v};result=NULL;
    assert(mesh_call(ctx,&cdf,ipin,1,&enclosed,&result)==MESH_OK);assert(mesh_value_get_interval(ctx,result,&iv)==MESH_OK && iv.lower<=0.875 && iv.upper>=0.875);
    mesh_value_release(result);mesh_value_release(v);assert(mesh_context_destroy(ctx)==MESH_OK);ctx=NULL;assert(mesh_context_create(NULL,&ctx)==MESH_OK);
    v=NULL;assert(mesh_value_import(ctx,"distribution.markov@1/enclosed-input",&mc,sizeof mc,&v)==MESH_OK);const MeshValue *ic[]={v};result=NULL;
    assert(mesh_call(ctx,&evolve,ic,1,&enclosed,&result)==MESH_OK);const MeshValue *ev[]={result};index.as.u64=0;first=NULL;assert(mesh_call(ctx,&entry,ev,1,&enclosed,&first)==MESH_OK);
    assert(mesh_value_get_interval(ctx,first,&iv)==MESH_OK && iv.lower<=0.125 && iv.upper>=0.125);mesh_value_release(first);mesh_value_release(result);mesh_value_release(v);
    assert(mesh_context_destroy(ctx)==MESH_OK);ctx=NULL;assert(mesh_context_create(NULL,&ctx)==MESH_OK);v=NULL;
    assert(mesh_value_import(ctx,"distribution.markov@1",&mc,sizeof mc,&v)==MESH_OK);const MeshValue *cc[]={v};
    MeshAttr selected_after[]={selection,{.key="steps",.kind=MESH_ATTR_U64,.as.u64=1}};MeshRequest after={"distribution.condition",selected_after,2};result=NULL;
    assert(mesh_call(ctx,&after,cc,1,NULL,&result)==MESH_OK);const MeshValue *cv[]={result};index.as.u64=1;first=NULL;assert(mesh_call(ctx,&entry,cv,1,NULL,&first)==MESH_OK);
    assert(mesh_value_get_i64(ctx,first,&got)==MESH_OK && got==1);mesh_value_release(first);mesh_value_release(result);mesh_value_release(v);assert(mesh_context_destroy(ctx)==MESH_OK);acceptance_routes();return 0;
}
