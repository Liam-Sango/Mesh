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
