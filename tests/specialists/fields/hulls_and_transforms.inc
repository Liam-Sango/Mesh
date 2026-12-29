static void check_geometry_oracles(MeshDomain domain, bool pinned)
{
    const uint64_t repeats[] = {7, UINT64_MAX, 1};
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    GeometryValues data = {0};
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    assert(geometry_import(ctx, domain, repeats, &data) == MESH_OK);
    const bool interval = domain == MESH_DOMAIN_INTERVAL;
    MeshPolicy policy = mesh_policy_default();
    if (interval) policy.precision = MESH_PRECISION_ENCLOSED;
    MeshInterval vectors[2][3], hulls[GEOMETRY_GROUPS + 1][3];
    geometry_oracle(interval, vectors, hulls);
    MeshValue *composition = NULL, *result = NULL;
    const MeshValue *in[] = {data.map[0], data.map[1]};
    assert(geometry_call(ctx, pinned ? geometry_pins[0] : NULL, &geometry_operations[0], in, 2, &policy,
                         &composition) == MESH_OK);
    check_affine_axes(composition);
    in[1] = data.point;
    for (size_t i = 0; i < 2; ++i) {
        assert(geometry_call(ctx, pinned ? geometry_pins[1] : NULL, &geometry_operations[1], in, 2, &policy,
                             &result) == MESH_OK);
        check_geometry_vector(ctx, result, domain, &policy, vectors[i]);
        mesh_value_release(result);
        in[0] = composition;
    }
    mesh_value_release(composition);
    for (size_t i = 0; i < GEOMETRY_GROUPS; ++i) {
        in[0] = data.map[i];
        in[1] = data.box[i];
        assert(geometry_call(ctx, pinned ? geometry_pins[2] : NULL, &geometry_operations[2], in, 2, &policy,
                             &result) == MESH_OK);
        check_geometry_hull(ctx, result, domain, &policy, hulls[i]);
        mesh_value_release(result);
    }
    MeshValue *instances = data.instances;
    data.instances = NULL;
    geometry_release(&data);
    assert(mesh_context_destroy(ctx) == MESH_INVALID);
    in[0] = instances;
    assert(geometry_call(ctx, pinned ? geometry_pins[3] : NULL, &geometry_operations[3], in, 1, &policy,
                         &result) == MESH_OK);
    check_geometry_hull(ctx, result, domain, &policy, hulls[GEOMETRY_GROUPS]);
    mesh_value_release(result);
    mesh_value_release(instances);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    if (pinned) {
        const int d = domain;
        printf("registration_oracle %s inputs=%d,%d domain=%d case=dense-composed-affine-point checks=%d\n",
               geometry_pins[0], d, d, d, GEOMETRY_DIM);
        printf("registration_oracle %s inputs=%d,%d domain=%d case=dense-affine-point-values checks=%d\n",
               geometry_pins[1], d, d, d, 2 * GEOMETRY_DIM);
        printf("registration_oracle %s inputs=%d,%d domain=%d case=corner-transformed-boxes checks=%d\n",
               geometry_pins[2], d, d, d, 2 * GEOMETRY_DIM * GEOMETRY_GROUPS);
        printf("registration_oracle %s inputs=%d domain=%d case=corner-repeated-instance-union checks=%d\n",
               geometry_pins[3], d, d, 2 * GEOMETRY_DIM);
    }
}

static void check_geometry_group_cap(void)
{
    const uint64_t repeated[] = {1, 4, UINT64_MAX};
    for (size_t cap = 4; cap <= 5; ++cap) {
        MeshConfig cfg = mesh_config_default();
        cfg.budget.max_terms = cap;
        MeshContext *ctx = NULL;
        GeometryValues v = {0};
        assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
        assert(geometry_import(ctx, MESH_DOMAIN_Q, repeated, &v) == MESH_OK);
        const MeshAffine3InstanceGroup groups[] = {
            {v.map[0], v.box[0], 1}, {v.map[1], v.box[1], 1}, {v.map[2], v.box[2], 1},
            {v.map[1], v.box[0], UINT64_MAX}, {v.map[0], v.box[2], 1},
        };
        const MeshAffine3InstancesInput schema = {5, groups};
        MeshValue *result = v.instances;
        const MeshAccounting before = mesh_context_usage(ctx);
        const MeshApiStatus status = mesh_value_import(ctx, "geometry.affine3_instances@1", &schema, sizeof schema, &result);
        if (cap == 4) {
            const MeshAccounting after = mesh_context_usage(ctx);
            assert(status == MESH_BUDGET && result == v.instances && after.live_bytes == before.live_bytes);
        } else {
            MeshValueInfo info;
            assert(status == MESH_OK && mesh_value_describe(result, &info) == MESH_OK && info.terms_upper == 5);
            mesh_value_release(result);
        }
        geometry_release(&v);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
}

static void check_geometry_guards(void)
{
    const uint64_t repeated[] = {1, 4, UINT64_MAX};
    MeshContext *ctx = NULL, *foreign = NULL;
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = SIZE_MAX;
    GeometryValues q = {0}, interval = {0}, outside = {0};
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    assert(mesh_context_create(&cfg, &foreign) == MESH_OK);
    assert(geometry_import(ctx, MESH_DOMAIN_Q, repeated, &q) == MESH_OK);
    assert(geometry_import(ctx, MESH_DOMAIN_INTERVAL, repeated, &interval) == MESH_OK);
    assert(geometry_import(foreign, MESH_DOMAIN_Q, repeated, &outside) == MESH_OK);
    const MeshValue *args[] = {q.map[0], outside.map[0]};
    MeshValue *result = q.map[0];
    assert(geometry_call(ctx, geometry_pins[0], &geometry_operations[0], args, 2, NULL, &result) == MESH_INVALID &&
           result == q.map[0]);
    args[1] = interval.map[0];
    assert(geometry_call(ctx, geometry_pins[0], &geometry_operations[0], args, 2, NULL, &result) == MESH_INVALID &&
           result == q.map[0]);
    args[0] = interval.map[0];
    args[1] = interval.point;
    assert(geometry_call(ctx, geometry_pins[1], &geometry_operations[1], args, 2, NULL, &result) == MESH_GUARANTEE &&
           result == q.map[0]);
    const MeshNumberInput zeros[3] = {{.numerator = {0}}, {.numerator = {0}}, {.numerator = {0}}};
    const uint64_t wrong_labels[] = {0, 2, 1};
    MeshNumericVectorInput point = {MESH_DOMAIN_Q, 3, wrong_labels, zeros};
    args[0] = q.map[0];
    for (size_t length = 3; length >= 2; --length) {
        point.length = length;
        MeshValue *bad_point = NULL;
        assert(mesh_value_import(ctx, "vector.number@1", &point, sizeof point, &bad_point) == MESH_OK);
        args[1] = bad_point;
        assert(geometry_call(ctx, geometry_pins[1], &geometry_operations[1], args, 2, NULL, &result) == MESH_INVALID &&
               result == q.map[0]);
        mesh_value_release(bad_point);
    }
    const MeshBoxInput fewer_axes = {MESH_DOMAIN_Q, 2, zeros, zeros};
    MeshValue *not_three = NULL;
    assert(mesh_value_import(ctx, "bounds.box@1", &fewer_axes, sizeof fewer_axes, &not_three) == MESH_OK);
    args[1] = not_three;
    assert(geometry_call(ctx, geometry_pins[2], &geometry_operations[2], args, 2, NULL, &result) == MESH_INVALID &&
           result == q.map[0]);
    MeshAffine3Input nonfinite = {.domain = MESH_DOMAIN_INTERVAL};
    nonfinite.bias[2].interval = (MeshInterval){0, INFINITY};
    assert(mesh_value_import(ctx, "geometry.affine3@1", &nonfinite, sizeof nonfinite, &result) == MESH_INVALID &&
           result == q.map[0]);
    const MeshAffine3InstanceGroup invalid[] = {
        {q.map[1], q.box[1], 0}, {outside.map[1], q.box[1], 1}, {q.map[1], outside.box[1], 1},
        {interval.map[1], interval.box[1], 1}, {q.map[1], not_three, 1},
    };
    for (size_t i = 0; i < sizeof invalid / sizeof *invalid; ++i) {
        const MeshAffine3InstanceGroup groups[] = {{q.map[0], q.box[0], 3}, invalid[i]};
        const MeshAffine3InstancesInput data = {2, groups};
        const MeshAccounting before = mesh_context_usage(ctx);
        assert(mesh_value_import(ctx, "geometry.affine3_instances@1", &data, sizeof data, &result) == MESH_INVALID &&
               result == q.map[0]);
        const MeshAccounting after = mesh_context_usage(ctx);
        assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
    }
    mesh_value_release(not_three);
    geometry_release(&outside);
    geometry_release(&interval);
    geometry_release(&q);
    assert(mesh_context_destroy(foreign) == MESH_OK);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static size_t geometry_arguments(const GeometryValues *v, size_t op, const MeshValue **arguments)
{
    arguments[0] = op == 3 ? v->instances : v->map[0];
    const MeshValue *seconds[] = {v->map[1], v->point, v->box[0], NULL};
    arguments[1] = seconds[op];
    return op == 3 ? 1 : 2;
}

static void check_geometry_plan_bound(MeshDomain domain)
{
    const uint64_t repeated[] = {5, UINT64_MAX, 1};
    GeometryValues value = {0};
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    assert(geometry_import(ctx, domain, repeated, &value) == MESH_OK);
    MeshPolicy policy = mesh_policy_default();
    if (domain == MESH_DOMAIN_INTERVAL) policy.precision = MESH_PRECISION_ENCLOSED;
    for (size_t operation = 2; operation < 4; ++operation) {
        const MeshValue *in[2];
        const size_t n = geometry_arguments(&value, operation, in);
        MeshGraph *graph = NULL;
        MeshNodeId nodes[2], result;
        assert(mesh_graph_create(ctx, &graph) == MESH_OK);
        for (size_t i = 0; i < n; ++i) assert(mesh_graph_input(graph, i, &nodes[i]) == MESH_OK);
        assert(mesh_graph_add(graph, &geometry_operations[operation], nodes, n, &result) == MESH_OK);
        assert(mesh_graph_set_outputs(graph, &result, 1) == MESH_OK);
        MeshPlan *plan = NULL;
        assert(mesh_plan_compile(ctx, graph, in, n, &policy, &plan) == MESH_OK);
        MeshBlob explain = {0};
        assert(mesh_plan_explain(ctx, plan, &explain) == MESH_OK);
        const char *bound = strstr(explain.data, "work_upper=");
        size_t admitted = 0;
        assert(mesh_test_read_work_upper(bound, &admitted));
        mesh_blob_release(ctx, &explain);
        mesh_graph_release(graph);
        const MeshAccounting before = mesh_context_usage(ctx);
        MeshValue *hull = NULL;
        assert(mesh_plan_run(ctx, plan, in, n, &hull, 1) == MESH_OK);
        const MeshAccounting after = mesh_context_usage(ctx);
        assert(after.charged_work - before.charged_work <= admitted);
        mesh_value_release(hull);
        mesh_plan_release(plan);
    }
    geometry_release(&value);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static MeshApiStatus geometry_budget_trial(const MeshConfig *cfg, MeshDomain domain, size_t operation)
{
    const uint64_t repeated[] = {5, UINT64_MAX, 1};
    GeometryValues v = {0};
    MeshContext *ctx = NULL;
    MeshApiStatus status = mesh_context_create(cfg, &ctx);
    if (status != MESH_OK) return status;
    status = geometry_import(ctx, domain, repeated, &v);
    if (status == MESH_OK) {
        const MeshValue *args[2];
        const size_t n = geometry_arguments(&v, operation, args);
        MeshPolicy policy = mesh_policy_default();
        if (domain == MESH_DOMAIN_INTERVAL) policy.precision = MESH_PRECISION_ENCLOSED;
        const MeshAccounting before = mesh_context_usage(ctx);
        MeshValue *result = v.map[0];
        status = geometry_call(ctx, geometry_pins[operation], &geometry_operations[operation], args, n, &policy, &result);
        if (status == MESH_OK) {
            mesh_value_release(result);
        } else {
            const MeshAccounting after = mesh_context_usage(ctx);
            assert(status == MESH_BUDGET && result == v.map[0] && after.live_bytes == before.live_bytes &&
                   after.emitted_bytes == before.emitted_bytes);
        }
    }
    geometry_release(&v);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    return status;
}

static void check_geometry_budgets(MeshDomain domain)
{
    for (size_t operation = 0; operation < sizeof geometry_operations / sizeof *geometry_operations; ++operation) {
        for (size_t live = 0; live < 2; ++live) {
            MeshConfig cfg = mesh_config_default();
            size_t *cap = live ? &cfg.budget.live_bytes : &cfg.budget.work_units;
            size_t lower = 0, upper = *cap;
            assert(geometry_budget_trial(&cfg, domain, operation) == MESH_OK);
            while (upper - lower > 1) {
                *cap = lower + (upper - lower) / 2;
                const MeshApiStatus status = geometry_budget_trial(&cfg, domain, operation);
                assert(status == MESH_BUDGET || status == MESH_OK);
                if (status == MESH_OK) upper = *cap;
                else lower = *cap;
            }
            *cap = upper;
            assert(geometry_budget_trial(&cfg, domain, operation) == MESH_OK);
            *cap = lower;
            assert(geometry_budget_trial(&cfg, domain, operation) == MESH_BUDGET);
        }
    }
}

typedef struct { size_t calls, fail_at, live; } GeometryAllocator;

static void *geometry_alloc(void *user, size_t bytes)
{
    GeometryAllocator *a = user;
    if (++a->calls == a->fail_at) return NULL;
    void *value = malloc(bytes);
    if (value) ++a->live;
    return value;
}

static void geometry_free(void *user, void *value)
{
    GeometryAllocator *a = user;
    if (value) {
        assert(a->live);
        --a->live;
        free(value);
    }
}

static void *geometry_realloc(void *user, void *value, size_t bytes)
{
    GeometryAllocator *a = user;
    if (!value) return geometry_alloc(user, bytes);
    if (++a->calls == a->fail_at) return NULL;
    if (bytes) return realloc(value, bytes);
    geometry_free(user, value);
    return NULL;
}

static void check_geometry_fault(MeshContext *ctx, GeometryAllocator *a, MeshAccounting before, size_t live,
                                 MeshApiStatus status, MeshValue *result, MeshValue *marker, const char *id)
{
    a->fail_at = 0;
    if (status != MESH_NOMEM)
        fprintf(stderr, "%s allocation failure: %s (%s)\n", id, mesh_status_string(status),
                mesh_context_diagnostic(ctx).message);
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(status == MESH_NOMEM && result == marker && a->live == live && after.live_bytes == before.live_bytes &&
           after.emitted_bytes == before.emitted_bytes && after.charged_work >= before.charged_work);
}

static MeshApiStatus piecewise_partial_trial(const MeshConfig *limits, bool join, size_t fault,
                                             size_t *allocations, bool *entered)
{
    GeometryAllocator allocator = {0};
    MeshConfig config = *limits;
    config.allocator = (MeshAllocator){&allocator, geometry_alloc, geometry_realloc, geometry_free};
    MeshContext *ctx = NULL;
    MeshApiStatus status = mesh_context_create(&config, &ctx);
    *entered = false;
    if (status != MESH_OK)
        return status;
    MeshValue *field = cubic_join_field(ctx, MESH_DOMAIN_Q);
    const MeshRequest partial = {.operation_id = "calculus.partial"}, evaluate = {.operation_id = "function.evaluate"};
    const char *partial_pin = "S42.piecewise.partial.v1";
    for (size_t order = 1; status == MESH_OK && order <= 3; ++order) {
        const MeshValue *args[] = {field};
        MeshValue *next = NULL;
        status = mesh_call_specialist(ctx, partial_pin, &partial, args, 1, NULL, &next);
        if (status == MESH_OK) {
            mesh_value_release(field);
            field = next;
        }
    }
    MeshValue *point = NULL;
    const MeshNumberInput zero = {0};
    if (status == MESH_OK && join)
        status = mesh_value_import(ctx, "scalar.rational@1", &zero, sizeof zero, &point);
    if (status == MESH_OK) {
        *entered = true;
        const MeshValue *args[] = {field, point};
        const MeshAccounting before = mesh_context_usage(ctx);
        const size_t live = allocator.live;
        const size_t start = allocator.calls;
        allocator.fail_at = fault ? start + fault : 0;
        MeshValue *result = field;
        status = mesh_call_specialist(ctx, join ? "S42.piecewise.evaluate.q.v1" : partial_pin,
                                     join ? &evaluate : &partial, args, join ? 2 : 1, NULL, &result);
        *allocations = allocator.calls - start;
        if (fault) {
            check_geometry_fault(ctx, &allocator, before, live, status, result, field, "repeated S42");
        } else if (status == MESH_OK) {
            mesh_value_release(result);
        } else {
            const MeshAccounting after = mesh_context_usage(ctx);
            assert(status == MESH_BUDGET && result == field && allocator.live == live);
            assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
            assert(after.charged_work >= before.charged_work);
        }
    }
    mesh_value_release(point);
    mesh_value_release(field);
    assert(mesh_context_destroy(ctx) == MESH_OK && allocator.live == 0);
    return status;
}

static void check_repeated_piecewise_limits(void)
{
    size_t total = 0, caps_during_call = 0;
    for (unsigned join = 0; join < 2; ++join) {
        MeshConfig config = mesh_config_default();
        config.budget.work_units = SIZE_MAX;
        size_t allocations;
        bool entered;
        assert(piecewise_partial_trial(&config, join, 0, &allocations, &entered) == MESH_OK && entered);
        const size_t expected = allocations;
        total += expected;
        for (size_t i = 1; i <= expected; ++i)
            assert(piecewise_partial_trial(&config, join, i, &allocations, &entered) == MESH_NOMEM && entered);
        for (unsigned live = 0; live < 2; ++live) {
            MeshConfig limited = config;
            size_t *cap = live ? &limited.budget.live_bytes : &limited.budget.work_units;
            /* Both limits keep enough capacity to import the small root. */
            size_t lower = live ? 8192 : 100000, upper = *cap;
            while (upper - lower > 1) {
                *cap = lower + (upper - lower) / 2;
                const MeshApiStatus status = piecewise_partial_trial(&limited, join, 0, &allocations, &entered);
                assert(status == MESH_OK || status == MESH_BUDGET);
                if (status == MESH_OK)
                    upper = *cap;
                else
                    lower = *cap;
            }
            *cap = upper;
            assert(piecewise_partial_trial(&limited, join, 0, &allocations, &entered) == MESH_OK && entered);
            *cap = upper - 1;
            assert(piecewise_partial_trial(&limited, join, 0, &allocations, &entered) == MESH_BUDGET);
            caps_during_call += entered;
        }
    }
    printf("Repeated piecewise partials and joins passed %zu allocation failures and four adjacent caps (%zu at call).\n",
           total, caps_during_call);
}

static size_t geometry_import_faults(MeshContext *ctx, GeometryAllocator *a, const char *id, const void *data,
                                     size_t size, MeshValue *marker)
{
    const size_t start = a->calls;
    MeshValue *result = NULL;
    assert(mesh_value_import(ctx, id, data, size, &result) == MESH_OK);
    const size_t allocations = a->calls - start;
    assert(allocations);
    mesh_value_release(result);
    for (size_t fault = 1; fault <= allocations; ++fault) {
        const MeshAccounting before = mesh_context_usage(ctx);
        const size_t live = a->live;
        a->fail_at = a->calls + fault;
        result = marker;
        const MeshApiStatus status = mesh_value_import(ctx, id, data, size, &result);
        check_geometry_fault(ctx, a, before, live, status, result, marker, id);
    }
    return allocations;
}

static size_t piecewise_import_rejection(MeshContext *ctx, GeometryAllocator *allocator, MeshValue *retained,
                                         const MeshPiecewisePolynomialInput *input, size_t size,
                                         MeshApiStatus expected, bool allocated)
{
    const char *format = "field.piecewise_polynomial@1";
    const size_t calls = allocator->calls, live = allocator->live;
    const MeshAccounting before = mesh_context_usage(ctx);
    MeshValue *result = retained;
    assert(mesh_value_import(ctx, format, input, size, &result) == expected && result == retained);
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(allocator->live == live && after.live_bytes == before.live_bytes &&
           after.emitted_bytes == before.emitted_bytes && after.charged_work >= before.charged_work);
    const size_t reached = allocator->calls - calls;
    assert((reached != 0) == allocated);
    if (!allocated) {
        allocator->fail_at = calls + 1;
        assert(mesh_value_import(ctx, format, input, size, &result) == expected && result == retained);
        assert(allocator->calls == calls && allocator->live == live);
        allocator->fail_at = 0;
    }
    for (size_t fault = 1; fault <= reached; ++fault) {
        const MeshAccounting checkpoint = mesh_context_usage(ctx);
        allocator->fail_at = allocator->calls + fault;
        result = retained;
        const MeshApiStatus status = mesh_value_import(ctx, format, input, size, &result);
        assert(allocator->calls >= allocator->fail_at);
        check_geometry_fault(ctx, allocator, checkpoint, live, status, result, retained, format);
    }
    return reached;
}

static void check_piecewise_retained(MeshContext *ctx, MeshValue *field, MeshDomain domain)
{
    const bool exact = domain == MESH_DOMAIN_Q;
    const char *pin = exact ? "S42.piecewise.evaluate.q.v1" : "S42.piecewise.evaluate.interval.v1";
    const MeshRequest evaluate = {.operation_id = "function.evaluate"};
    MeshPolicy policy = mesh_policy_default();
    if (!exact) policy.precision = MESH_PRECISION_ENCLOSED;
    const int points[] = {0, 2};
    const char *values[] = {"1208925819614629174706177", "1208925819614629174706182"};
    const MeshInterval expected[] = {{0.5, 1}, {5.5, 6}};
    const uint32_t one = 1;
    for (size_t i = 0; i < sizeof points / sizeof *points; ++i) {
        uint32_t magnitude;
        const MeshNumberInput input = piecewise_value(domain, &magnitude, points[i], &one);
        MeshValue *point = import_piecewise_point(ctx, domain, &input);
        const MeshValue *operands[] = {field, point};
        for (size_t pinned = 0; pinned < 2; ++pinned) {
            MeshValue *value = NULL;
            const MeshApiStatus status = pinned ? mesh_call_specialist(ctx, pin, &evaluate, operands, 2, &policy, &value)
                                                : mesh_call(ctx, &evaluate, operands, 2, &policy, &value);
            assert(status == MESH_OK);
            if (exact) {
                check_piecewise_result(ctx, value, domain, values[i], 0);
            } else {
                MeshInterval enclosure;
                assert(mesh_value_get_interval(ctx, value, &enclosure) == MESH_OK);
                assert(enclosure.lower <= expected[i].lower && enclosure.upper >= expected[i].upper &&
                       enclosure.upper - enclosure.lower < 0.500001);
                mesh_value_release(value);
            }
        }
        mesh_value_release(point);
    }
    const int d = domain;
    printf("registration_oracle %s inputs=%d,%d domain=%d case=retained-coefficient-evaluation checks=%zu\n",
           pin, d, d, d, sizeof points / sizeof *points);
}

static void check_retained_piecewise_join(MeshContext *ctx, MeshValue *field)
{
    const MeshRequest partial = {.operation_id = "calculus.partial"};
    const MeshValue *source[] = {field};
    MeshValue *derivative = NULL;
    assert(mesh_call_specialist(ctx, "S42.piecewise.partial.v1", &partial, source, 1, NULL, &derivative) == MESH_OK);
    mesh_value_release(field);
    /* At x=1, C+2x and C+1+x² agree and both have derivative 2. */
    const uint32_t one = 1;
    const MeshNumberInput knot = {.numerator = {1, 1, &one}};
    MeshValue *point = import_piecewise_point(ctx, MESH_DOMAIN_Q, &knot);
    const MeshValue *operands[] = {derivative, point};
    const MeshRequest evaluate = {.operation_id = "function.evaluate"};
    MeshValue *result = NULL;
    assert(mesh_call_specialist(ctx, "S42.piecewise.evaluate.q.v1", &evaluate, operands, 2, NULL, &result) == MESH_OK);
    check_piecewise_result(ctx, result, MESH_DOMAIN_Q, "2", 2);
    mesh_value_release(point);
    mesh_value_release(derivative);
    printf("registration_oracle S42.piecewise.partial.v1 inputs=4 domain=4 case=retained-wide-smooth-join checks=1\n");
    printf("registration_oracle S42.piecewise.evaluate.q.v1 inputs=4,4 domain=4 case=retained-wide-smooth-join checks=1\n");
}

static void check_piecewise_import_semantics(void)
{
    const MeshDomain domains[] = {MESH_DOMAIN_Q, MESH_DOMAIN_INTERVAL};
    size_t prechecked = 0, rejected = 0, allocations = 0;
    for (size_t mode = 0; mode < sizeof domains / sizeof *domains; ++mode) {
        const MeshDomain domain = domains[mode];
        const bool exact = domain == MESH_DOMAIN_Q;
        uint32_t first[] = {1, 0, UINT32_C(1) << 16}, second[] = {2, 0, UINT32_C(1) << 16};
        uint32_t last[] = {16, 0, UINT32_C(1) << 16}, one = 1, two = 2;
        MeshNumberInput breaks[] = {
            exact ? (MeshNumberInput){.numerator = {-1, 1, &two}} : (MeshNumberInput){.interval = {-2, -2}},
            exact ? (MeshNumberInput){.numerator = {1, 1, &one}} : (MeshNumberInput){.interval = {1, 1}},
            exact ? (MeshNumberInput){.numerator = {1, 3, last}} : (MeshNumberInput){.interval = {3, 3}},
        };
        MeshPolynomialTermInput left[] = {
            {0, exact ? (MeshNumberInput){.numerator = {1, 3, first}} : (MeshNumberInput){.interval = {0.5, 1}}},
            {1, exact ? (MeshNumberInput){.numerator = {1, 1, &two}} : (MeshNumberInput){.interval = {2, 2}}},
        };
        MeshPolynomialTermInput right[] = {
            {0, exact ? (MeshNumberInput){.numerator = {1, 3, second}} : (MeshNumberInput){.interval = {1.5, 2}}},
            {2, exact ? (MeshNumberInput){.numerator = {1, 1, &one}} : (MeshNumberInput){.interval = {1, 1}}},
        };
        MeshUnivariateInput cells[] = {{domain, 2, left}, {domain, 2, right}};
        const MeshPiecewisePolynomialInput model = {domain, 2, breaks, cells};
        GeometryAllocator allocator = {0};
        MeshConfig config = mesh_config_default();
        config.budget.work_units = SIZE_MAX;
        config.allocator = (MeshAllocator){&allocator, geometry_alloc, geometry_realloc, geometry_free};
        MeshContext *ctx = NULL;
        MeshValue *retained = NULL;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        assert(mesh_value_import(ctx, "field.piecewise_polynomial@1", &model, sizeof model, &retained) == MESH_OK);

        const struct { MeshPiecewisePolynomialInput input; MeshApiStatus status; } early[] = {
            {{domain, 0, breaks, cells}, MESH_INVALID},
            {{domain, 2, NULL, cells}, MESH_INVALID},
            {{domain, 2, breaks, NULL}, MESH_INVALID},
            {{MESH_DOMAIN_Z, 2, breaks, cells}, MESH_UNSUPPORTED},
            {{domain, SIZE_MAX, breaks, cells}, MESH_RANGE},
        };
        for (size_t i = 0; i < sizeof early / sizeof *early; ++i) {
            piecewise_import_rejection(ctx, &allocator, retained, &early[i].input, sizeof model, early[i].status, false);
            ++prechecked;
        }
        piecewise_import_rejection(ctx, &allocator, retained, &model, sizeof model - 1, MESH_INVALID, false);
        ++prechecked;

        const MeshNumberInput malformed_knots[] = {breaks[0], breaks[1],
            exact ? (MeshNumberInput){.numerator = {1, 1, NULL}} : (MeshNumberInput){.interval = {2, 3}}};
        MeshNumberInput altered_breaks[] = {breaks[0], breaks[1], breaks[2]};
        MeshPiecewisePolynomialInput broken = {domain, 2, altered_breaks, cells};
        for (size_t i = 0; i < sizeof malformed_knots / sizeof *malformed_knots; ++i) {
            altered_breaks[2] = malformed_knots[i];
            allocations += piecewise_import_rejection(ctx, &allocator, retained, &broken, sizeof broken, MESH_INVALID, true);
            ++rejected;
        }

        MeshPolynomialTermInput altered_terms[] = {right[0], right[1]};
        const struct { MeshUnivariateInput cell; MeshApiStatus status; } bad_cells[] = {
            {{MESH_DOMAIN_NAT, 2, right}, MESH_INVALID},
            {{domain, 2, NULL}, MESH_INVALID},
            {{domain, SIZE_MAX, right}, MESH_BUDGET},
        };
        MeshUnivariateInput altered_cells[] = {cells[0], cells[1]};
        broken.breakpoints = breaks;
        broken.cells = altered_cells;
        for (size_t i = 0; i < sizeof bad_cells / sizeof *bad_cells; ++i) {
            altered_cells[1] = bad_cells[i].cell;
            allocations += piecewise_import_rejection(ctx, &allocator, retained, &broken, sizeof broken, bad_cells[i].status, true);
            ++rejected;
        }
        altered_cells[1] = (MeshUnivariateInput){domain, 2, altered_terms};
        const MeshNumberInput zero = {0};
        const MeshPolynomialTermInput bad_terms[] = {
            {0, right[1].coefficient}, {2, zero},
            {2, exact ? (MeshNumberInput){.numerator = {1, 3, second}, .denominator = {-1, 1, &two}}
                      : (MeshNumberInput){.interval = {2, 1}}},
        };
        for (size_t i = 0; i < sizeof bad_terms / sizeof *bad_terms; ++i) {
            altered_terms[1] = bad_terms[i];
            allocations += piecewise_import_rejection(ctx, &allocator, retained, &broken, sizeof broken, MESH_INVALID, true);
            ++rejected;
        }
        altered_terms[0] = right[1];
        altered_terms[1] = right[0];
        allocations += piecewise_import_rejection(ctx, &allocator, retained, &broken, sizeof broken, MESH_INVALID, true);
        ++rejected;

        /* Isolate the join's admission from the earlier wide evaluations. */
        MeshContext *join_context = NULL;
        MeshValue *join_source = NULL;
        if (exact) {
            MeshConfig join_config = mesh_config_default();
            join_config.budget.work_units = SIZE_MAX;
            assert(mesh_context_create(&join_config, &join_context) == MESH_OK);
            assert(mesh_value_import(join_context, "field.piecewise_polynomial@1", &model, sizeof model,
                                     &join_source) == MESH_OK);
        }
        memset(breaks, 0, sizeof breaks);
        memset(cells, 0, sizeof cells);
        memset(left, 0, sizeof left);
        memset(right, 0, sizeof right);
        memset(first, 0, sizeof first);
        memset(second, 0, sizeof second);
        memset(last, 0, sizeof last);
        one = 0;
        two = 0;
        check_piecewise_retained(ctx, retained, domain);
        mesh_value_release(retained);
        assert(mesh_context_destroy(ctx) == MESH_OK && allocator.live == 0);
        if (exact) {
            check_retained_piecewise_join(join_context, join_source);
            assert(mesh_context_destroy(join_context) == MESH_OK);
        }
    }
    printf("Piecewise typed imports checked %zu preallocation refusals, %zu late refusals, and %zu injected failures.\n",
           prechecked, rejected, allocations);
}

static size_t check_geometry_faults(MeshDomain domain)
{
    const uint64_t repeated[] = {5, UINT64_MAX, 1};
    GeometryValues v = {0};
    GeometryAllocator allocator = {0};
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = SIZE_MAX;
    cfg.allocator = (MeshAllocator){&allocator, geometry_alloc, geometry_realloc, geometry_free};
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    assert(geometry_import(ctx, domain, repeated, &v) == MESH_OK);
    MeshPolicy policy = mesh_policy_default();
    if (domain == MESH_DOMAIN_INTERVAL) policy.precision = MESH_PRECISION_ENCLOSED;
    const uint32_t wide[] = {1, 0, 1};
    MeshAffine3Input map = {.domain = domain};
    if (domain == MESH_DOMAIN_Q) map.matrix[0].numerator = (MeshIntegerInput){1, 3, wide};
    else map.matrix[0].interval = (MeshInterval){-1.5, -0.25};
    size_t swept = geometry_import_faults(ctx, &allocator, "geometry.affine3@1", &map, sizeof map, v.map[0]);
    const MeshAffine3InstanceGroup groups[] = {
        {v.map[0], v.box[0], 1}, {v.map[1], v.box[1], 4}, {v.map[2], v.box[2], UINT64_MAX},
    };
    const MeshAffine3InstancesInput instances = {3, groups};
    swept += geometry_import_faults(ctx, &allocator, "geometry.affine3_instances@1", &instances, sizeof instances, v.instances);
    for (size_t op = 0; op < sizeof geometry_operations / sizeof *geometry_operations; ++op) {
        const MeshValue *args[2];
        const size_t n = geometry_arguments(&v, op, args);
        const size_t start = allocator.calls;
        MeshValue *result = NULL;
        assert(geometry_call(ctx, geometry_pins[op], &geometry_operations[op], args, n, &policy, &result) == MESH_OK);
        const size_t allocations = allocator.calls - start;
        assert(allocations);
        mesh_value_release(result);
        for (size_t fault = 1; fault <= allocations; ++fault) {
            const MeshAccounting before = mesh_context_usage(ctx);
            const size_t live = allocator.live;
            allocator.fail_at = allocator.calls + fault;
            result = v.map[0];
            const MeshApiStatus status = geometry_call(ctx, geometry_pins[op], &geometry_operations[op], args, n,
                                                       &policy, &result);
            check_geometry_fault(ctx, &allocator, before, live, status, result, v.map[0], geometry_pins[op]);
        }
        swept += allocations;
    }
    geometry_release(&v);
    assert(mesh_context_destroy(ctx) == MESH_OK && allocator.live == 0);
    return swept;
}

enum { TRANSLATION_BATCH = 32, TRANSLATION_PROBES = 8, TRANSLATION_CORNERS = 32 };
typedef struct { int64_t low, high; } DyadicRange;
typedef struct {
    DyadicRange map[2][GEOMETRY_COEFFICIENTS];
    DyadicRange point[TRANSLATION_PROBES][GEOMETRY_DIM];
} TranslationFixture;
typedef struct {
    DyadicRange exact[TRANSLATION_PROBES][GEOMETRY_DIM];
    DyadicRange boxed[TRANSLATION_PROBES][GEOMETRY_DIM];
} TranslationOracle;

static TranslationFixture translation_fixture(size_t index)
{
    TranslationFixture result = {0};
    for (size_t map = 0; map < 2; ++map) {
        for (size_t i = 0; i < GEOMETRY_COEFFICIENTS; ++i) {
            const int64_t value = geometry_maps[(index + map) % GEOMETRY_GROUPS][i] +
                                  (int64_t)((index * (i + 3 + map) + 3 * map) % 7) - 3;
            const bool uncertain = i >= 9 || i == map || i == 5 + map;
            result.map[map][i] = (DyadicRange){value, value + (uncertain ? (int64_t)((index + i + map) % 3 + 1) : 0)};
        }
    }
    for (size_t point = 1; point <= 6; ++point) {
        const int64_t unit = point % 2 ? 4 : -4;
        result.point[point][(point - 1) / 2] = (DyadicRange){unit, unit};
    }
    for (size_t axis = 0; axis < GEOMETRY_DIM; ++axis) {
        const int64_t value = geometry_point[axis] + (int64_t)((index + axis) % 3) - 1;
        result.point[7][axis] = (DyadicRange){value, value + (int64_t)axis + 1};
    }
    return result;
}

static void include_dyadic(DyadicRange *range, int64_t point)
{
    if (point < range->low) range->low = point;
    if (point > range->high) range->high = point;
}

static void translation_corner(const DyadicRange *map, size_t corner, int64_t *out)
{
    for (size_t i = 0; i < GEOMETRY_COEFFICIENTS; ++i) {
        const bool varied = map[i].low != map[i].high;
        out[i] = varied && (corner & 1u) ? map[i].high : map[i].low;
        if (varied) corner >>= 1;
    }
}

static void dyadic_affine_action(const int64_t *map, const int64_t *point, int64_t point_scale, int64_t *out)
{
    for (size_t row = 0; row < GEOMETRY_DIM; ++row) {
        out[row] = map[9 + row] * point_scale;
        for (size_t col = 0; col < GEOMETRY_DIM; ++col) out[row] += map[3 * row + col] * point[col];
    }
}

/* The input coefficients and coordinates are exact quarter units. Matrix
 * products use sixteenths and each complete applied corner uses sixty-fourths. */
static TranslationOracle translation_oracle(const TranslationFixture *fixture)
{
    TranslationOracle result = {0};
    DyadicRange composed[GEOMETRY_COEFFICIENTS];
    for (size_t i = 0; i < GEOMETRY_COEFFICIENTS; ++i) composed[i] = (DyadicRange){INT64_MAX, INT64_MIN};
    for (size_t i = 0; i < TRANSLATION_PROBES; ++i)
        for (size_t j = 0; j < GEOMETRY_DIM; ++j) result.exact[i][j] = (DyadicRange){INT64_MAX, INT64_MIN};
    for (size_t outer = 0; outer < TRANSLATION_CORNERS; ++outer) {
        int64_t a[GEOMETRY_COEFFICIENTS];
        translation_corner(fixture->map[0], outer, a);
        for (size_t inner = 0; inner < TRANSLATION_CORNERS; ++inner) {
            int64_t b[GEOMETRY_COEFFICIENTS], translation[GEOMETRY_DIM];
            translation_corner(fixture->map[1], inner, b);
            dyadic_affine_action(a, b + 9, 4, translation);
            for (size_t row = 0; row < GEOMETRY_DIM; ++row) {
                include_dyadic(&composed[9 + row], translation[row]);
                for (size_t col = 0; col < GEOMETRY_DIM; ++col) {
                    int64_t value = 0;
                    for (size_t k = 0; k < GEOMETRY_DIM; ++k) value += a[3 * row + k] * b[3 * k + col];
                    include_dyadic(&composed[3 * row + col], value);
                }
            }
            for (size_t probe = 0; probe < TRANSLATION_PROBES; ++probe)
                for (size_t p = 0; p < (probe == 7 ? 8u : 1u); ++p) {
                    int64_t point[GEOMETRY_DIM], intermediate[GEOMETRY_DIM], out[GEOMETRY_DIM];
                    for (size_t k = 0; k < GEOMETRY_DIM; ++k) {
                        const DyadicRange input = fixture->point[probe][k];
                        point[k] = (p >> k) & 1u ? input.high : input.low;
                    }
                    dyadic_affine_action(b, point, 4, intermediate);
                    dyadic_affine_action(a, intermediate, 16, out);
                    for (size_t k = 0; k < GEOMETRY_DIM; ++k) include_dyadic(&result.exact[probe][k], out[k]);
                }
        }
    }
    /* Each composed coefficient has an individual interval. Evaluate the
     * independent box of coefficient hulls to bound loss of correlation. */
    for (size_t probe = 0; probe < TRANSLATION_PROBES; ++probe)
        for (size_t row = 0; row < GEOMETRY_DIM; ++row) {
            DyadicRange total = {4 * composed[9 + row].low, 4 * composed[9 + row].high};
            for (size_t col = 0; col < GEOMETRY_DIM; ++col) {
                const DyadicRange coeff = composed[3 * row + col], x = fixture->point[probe][col];
                DyadicRange product = {INT64_MAX, INT64_MIN};
                include_dyadic(&product, coeff.low * x.low);
                include_dyadic(&product, coeff.low * x.high);
                include_dyadic(&product, coeff.high * x.low);
                include_dyadic(&product, coeff.high * x.high);
                total.low += product.low;
                total.high += product.high;
            }
            result.boxed[probe][row] = total;
        }
    return result;
}

static MeshNumberInput translation_number(DyadicRange value)
{
    return (MeshNumberInput){.interval = {(double)value.low / 4, (double)value.high / 4}};
}

static MeshApiStatus translation_map(MeshContext *ctx, const DyadicRange *entries, MeshValue **out)
{
    MeshAffine3Input input = {.domain = MESH_DOMAIN_INTERVAL};
    for (size_t i = 0; i < 9; ++i) input.matrix[i] = translation_number(entries[i]);
    for (size_t i = 0; i < 3; ++i) input.bias[i] = translation_number(entries[9 + i]);
    return mesh_value_import(ctx, "geometry.affine3@1", &input, sizeof input, out);
}

static MeshApiStatus translation_point(MeshContext *ctx, const DyadicRange *range, const uint64_t *labels, MeshValue **out)
{
    MeshNumberInput entries[GEOMETRY_DIM];
    for (size_t i = 0; i < GEOMETRY_DIM; ++i) entries[i] = translation_number(range[i]);
    const MeshNumericVectorInput input = {MESH_DOMAIN_INTERVAL, GEOMETRY_DIM, labels, entries};
    return mesh_value_import(ctx, "vector.number@1", &input, sizeof input, out);
}

static void check_translation_point(MeshContext *ctx, const MeshValue *value, const MeshPolicy *policy,
                                    const TranslationOracle *oracle, size_t probe)
{
    const MeshValue *inputs[] = {value};
    for (uint64_t row = 0; row < GEOMETRY_DIM; ++row) {
        const MeshAttr index = {.key = "index", .kind = MESH_ATTR_U64, .as.u64 = row};
        const MeshRequest entry = {"vector.entry", &index, 1};
        MeshValue *component = NULL;
        MeshInterval actual;
        assert(mesh_call(ctx, &entry, inputs, 1, policy, &component) == MESH_OK);
        assert(mesh_value_get_interval(ctx, component, &actual) == MESH_OK);
        const DyadicRange exact = oracle->exact[probe][row], box = oracle->boxed[probe][row];
        assert(isfinite(actual.lower) && isfinite(actual.upper));
        assert(actual.lower <= (double)exact.low / 64 && (double)exact.high / 64 <= actual.upper);
        assert((double)box.low / 64 - 1e-10 <= actual.lower && actual.upper <= (double)box.high / 64 + 1e-10);
        mesh_value_release(component);
    }
}

static MeshApiStatus translation_plan(MeshContext *ctx, const MeshValue *const *sample, const MeshPolicy *policy,
                                      MeshPlan **out)
{
    MeshGraph *graph = NULL;
    MeshNodeId inputs[3], outputs[2];
    MeshApiStatus status = mesh_graph_create(ctx, &graph);
    for (size_t i = 0; status == MESH_OK && i < 3; ++i) status = mesh_graph_input(graph, i, &inputs[i]);
    if (status == MESH_OK) status = mesh_graph_add(graph, &geometry_operations[0], inputs, 2, &outputs[0]);
    if (status == MESH_OK) {
        const MeshNodeId args[] = {outputs[0], inputs[2]};
        status = mesh_graph_add(graph, &geometry_operations[1], args, 2, &outputs[1]);
    }
    if (status == MESH_OK) status = mesh_graph_set_outputs(graph, outputs, 2);
    if (status == MESH_OK) status = mesh_plan_compile(ctx, graph, sample, 3, policy, out);
    mesh_graph_release(graph);
    return status;
}

static void check_translation_batch(void)
{
    MeshConfig config = mesh_config_default();
    config.budget.work_units = 2000000000u;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_ENCLOSED;
    MeshPlan *plan = NULL;
    for (size_t batch = 0; batch < TRANSLATION_BATCH; ++batch) {
        const TranslationFixture fixture = translation_fixture(batch);
        const TranslationOracle oracle = translation_oracle(&fixture);
        MeshValue *outer = NULL, *inner = NULL, *point = NULL;
        assert(translation_map(ctx, fixture.map[0], &outer) == MESH_OK);
        assert(translation_map(ctx, fixture.map[1], &inner) == MESH_OK);
        assert(translation_point(ctx, fixture.point[7], NULL, &point) == MESH_OK);
        const MeshValue *inputs[] = {outer, inner, point};
        if (!plan) assert(translation_plan(ctx, inputs, &policy, &plan) == MESH_OK);
        if (!batch) {
            const uint64_t reordered[] = {0, 2, 1};
            MeshValue *wrong = NULL;
            assert(translation_point(ctx, fixture.point[7], reordered, &wrong) == MESH_OK);
            const MeshValue *bad[] = {outer, inner, wrong};
            MeshValue *unchanged[] = {outer, point};
            const MeshAccounting before = mesh_context_usage(ctx);
            assert(mesh_plan_run(ctx, plan, bad, 3, unchanged, 2) == MESH_STALE_PLAN);
            assert(unchanged[0] == outer && unchanged[1] == point);
            const MeshValue *bad_eval[] = {outer, wrong};
            for (size_t mode = 0; mode < 2; ++mode)
                assert(geometry_call(ctx, mode ? geometry_pins[1] : NULL, &geometry_operations[1], bad_eval, 2,
                                     &policy, &unchanged[1]) == MESH_INVALID && unchanged[1] == point);
            const MeshAccounting after = mesh_context_usage(ctx);
            assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
            mesh_value_release(wrong);
        }
        MeshValue *observed[2] = {NULL, NULL}, *maps[2] = {NULL, NULL};
        assert(mesh_plan_run(ctx, plan, inputs, 3, observed, 2) == MESH_OK);
        for (size_t mode = 0; mode < 2; ++mode)
            assert(geometry_call(ctx, mode ? geometry_pins[0] : NULL, &geometry_operations[0], inputs, 2,
                                 &policy, &maps[mode]) == MESH_OK);
        mesh_value_release(inner);
        mesh_value_release(outer);
        check_affine_axes(observed[0]);
        check_translation_point(ctx, observed[1], &policy, &oracle, 7);
        mesh_value_release(observed[1]);
        mesh_value_release(observed[0]);
        for (size_t probe = 0; probe < TRANSLATION_PROBES; ++probe) {
            MeshValue *coordinate = point;
            if (probe != 7) assert(translation_point(ctx, fixture.point[probe], NULL, &coordinate) == MESH_OK);
            for (size_t mode = 0; mode < 2; ++mode) {
                check_affine_axes(maps[mode]);
                const MeshValue *args[] = {maps[mode], coordinate};
                MeshValue *value = NULL;
                assert(geometry_call(ctx, mode ? geometry_pins[1] : NULL, &geometry_operations[1], args, 2,
                                     &policy, &value) == MESH_OK);
                check_translation_point(ctx, value, &policy, &oracle, probe);
                mesh_value_release(value);
            }
            if (probe != 7) mesh_value_release(coordinate);
        }
        mesh_value_release(maps[1]);
        mesh_value_release(maps[0]);
        mesh_value_release(point);
    }
    mesh_plan_release(plan);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    printf("registration_oracle S44.affine3.compose.v1 inputs=7,7 domain=7 case=translated-corner-batch checks=%d\n",
           TRANSLATION_BATCH * TRANSLATION_PROBES * GEOMETRY_DIM);
    printf("registration_oracle S44.affine3.evaluate.v1 inputs=7,7 domain=7 case=translated-corner-batch checks=%d\n",
           TRANSLATION_BATCH * TRANSLATION_PROBES * GEOMETRY_DIM);
}

static MeshApiStatus translation_run_trial(const MeshConfig *limits, size_t fault, bool narrow,
                                           size_t *allocations, bool *ran)
{
    GeometryAllocator allocator = {0};
    MeshConfig config = *limits;
    config.allocator = (MeshAllocator){&allocator, geometry_alloc, geometry_realloc, geometry_free};
    MeshContext *ctx = NULL;
    *allocations = 0;
    *ran = false;
    MeshApiStatus status = mesh_context_create(&config, &ctx);
    if (status != MESH_OK) return status;
    const TranslationFixture fixture = translation_fixture(0);
    MeshValue *outer = NULL, *inner = NULL, *point = NULL;
    status = translation_map(ctx, fixture.map[0], &outer);
    if (status == MESH_OK) status = translation_map(ctx, fixture.map[1], &inner);
    if (status == MESH_OK) status = translation_point(ctx, fixture.point[7], NULL, &point);
    const MeshValue *inputs[] = {outer, inner, point};
    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_ENCLOSED;
    policy.use_abs_tolerance = narrow;
    MeshPlan *plan = NULL;
    if (status == MESH_OK) status = translation_plan(ctx, inputs, &policy, &plan);
    if (status == MESH_OK) {
        *ran = true;
        MeshValue *outputs[] = {outer, point};
        const size_t start = allocator.calls, live = allocator.live;
        const MeshAccounting before = mesh_context_usage(ctx);
        allocator.fail_at = fault ? start + fault : 0;
        status = mesh_plan_run(ctx, plan, inputs, 3, outputs, 2);
        *allocations = allocator.calls - start;
        allocator.fail_at = 0;
        if (status == MESH_OK) {
            assert(!fault && !narrow && outputs[0] != outer && outputs[1] != point);
            mesh_value_release(outputs[1]);
            mesh_value_release(outputs[0]);
        } else {
            assert(status == (fault ? MESH_NOMEM : narrow ? MESH_GUARANTEE : MESH_BUDGET));
            assert(outputs[0] == outer && outputs[1] == point && allocator.live == live);
            const MeshAccounting after = mesh_context_usage(ctx);
            assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes &&
                   after.charged_work >= before.charged_work);
            if (fault) {
                assert(*allocations >= fault);
                assert(mesh_plan_run(ctx, plan, inputs, 3, outputs, 2) == MESH_OK);
                mesh_value_release(outputs[1]);
                mesh_value_release(outputs[0]);
            }
        }
    }
    mesh_plan_release(plan);
    mesh_value_release(point);
    mesh_value_release(inner);
    mesh_value_release(outer);
    assert(mesh_context_destroy(ctx) == MESH_OK && allocator.live == 0);
    return status;
}

static void check_translation_limits(void)
{
    const MeshConfig defaults = mesh_config_default();
    size_t allocations;
    bool ran;
    assert(translation_run_trial(&defaults, 0, false, &allocations, &ran) == MESH_OK && ran && allocations);
    const size_t faults = allocations;
    for (size_t i = 1; i <= faults; ++i)
        assert(translation_run_trial(&defaults, i, false, &allocations, &ran) == MESH_NOMEM && ran);
    assert(translation_run_trial(&defaults, 0, true, &allocations, &ran) == MESH_GUARANTEE && ran);
    for (size_t memory = 0; memory < 2; ++memory) {
        MeshConfig config = defaults;
        size_t *cap = memory ? &config.budget.live_bytes : &config.budget.work_units;
        size_t low = 0, high = *cap;
        while (high - low > 1) {
            *cap = low + (high - low) / 2;
            const MeshApiStatus status = translation_run_trial(&config, 0, false, &allocations, &ran);
            assert(status == MESH_OK || status == MESH_BUDGET);
            if (status == MESH_OK) high = *cap;
            else low = *cap;
        }
        *cap = low;
        assert(translation_run_trial(&config, 0, false, &allocations, &ran) == MESH_BUDGET);
        *cap = high;
        assert(translation_run_trial(&config, 0, false, &allocations, &ran) == MESH_OK && ran);
    }
    printf("Interval affine composition passed %zu allocation failures and two adjacent graph caps.\n", faults);
}

enum { GEOMETRIC_FIELD_COMPONENTS = 8, GEOMETRIC_FIELD_AXES = 4 };
static const uint64_t geometric_field_ids[] = {5, 71, 103, UINT64_MAX};
static const uint64_t geometric_field_shape[] = {2, 3, 2, 2};

static MeshValue *geometric_field_component(MeshContext *ctx, bool tensor, const uint64_t *ids, int index)
{
    const int64_t factors[] = {index + 1, -(index + 2), 1, 0, -2, -1, 2, 3, -3};
    MeshValue *value = NULL;
    if (tensor) {
        const uint64_t ranks[] = {1, 1, 1, 1, 1};
        const MeshTtI64Input input = {ids, geometric_field_shape, ranks, GEOMETRIC_FIELD_AXES, factors, 9};
        assert(mesh_value_import(ctx, "function.tt@1", &input, sizeof input, &value) == MESH_OK);
    } else {
        const MeshCpI64Input input = {ids, geometric_field_shape, GEOMETRIC_FIELD_AXES, 1, factors, 9};
        assert(mesh_value_import(ctx, "function.cp@1", &input, sizeof input, &value) == MESH_OK);
    }
    return value;
}

static void check_geometric_field_alias(MeshContext *ctx, bool tensor, MeshValue *value, int index)
{
    const char *pin = tensor ? "S18" : "S15";
    const int64_t middle[] = {1, 0, -2};
    for (size_t i = 0; i < GEOMETRIC_FIELD_AXES; ++i) {
        MeshAxisGroup axis;
        assert(mesh_value_axis_group(value, "domain", i, &axis) == MESH_OK);
        assert(axis.id_base == geometric_field_ids[i] && axis.arity == geometric_field_shape[i]);
    }
    for (uint64_t x = 0; x < 2; ++x)
        for (uint64_t y = 0; y < 3; ++y)
            for (uint64_t z = 0; z < 2; ++z)
                for (uint64_t t = 0; t < 2; ++t) {
                    const uint64_t point[] = {x, y, z, t};
                    const int64_t expected = (x ? -(index + 2) : index + 1) * middle[y] *
                                             (z ? 2 : -1) * (t ? -3 : 3);
                    assert(field_evaluate(ctx, value, pin, point, GEOMETRIC_FIELD_AXES) == expected);
                }
}

static size_t check_multi_component_b10(bool tensor)
{
    const char *format = "field.cp_or_tt@1/vector-input";
    const char *pin = tensor ? "S49.field.to_tt.v1" : "S49.field.to_cp.v1";
    const uint64_t selected[] = {51, UINT64_MAX, 0, 131, 37, 2, 109, 17};
    GeometryAllocator allocator = {0};
    MeshConfig config = mesh_config_default();
    config.allocator = (MeshAllocator){&allocator, geometry_alloc, geometry_realloc, geometry_free};
    MeshContext *ctx = NULL, *foreign = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_context_create(NULL, &foreign) == MESH_OK);
    MeshValue *source[GEOMETRIC_FIELD_COMPONENTS], *field = NULL, *replacement = NULL;
    uint64_t labels[GEOMETRIC_FIELD_COMPONENTS];
    const MeshValue *components[GEOMETRIC_FIELD_COMPONENTS];
    for (size_t i = 0; i < GEOMETRIC_FIELD_COMPONENTS; ++i) {
        source[i] = geometric_field_component(ctx, tensor, geometric_field_ids, (int)i);
        labels[i] = selected[i];
        components[i] = source[i];
    }
    const size_t last = GEOMETRIC_FIELD_COMPONENTS - 1;
    components[last] = source[0];
    const MeshStructuredVectorFieldInput input = {GEOMETRIC_FIELD_COMPONENTS, labels, components};
    assert(mesh_value_import(ctx, format, &input, sizeof input, &field) == MESH_OK);
    const size_t faults = geometry_import_faults(ctx, &allocator, format, &input, sizeof input, field);
    const uint64_t swapped[] = {5, 71, UINT64_MAX, 103};
    MeshValue *invalid[] = {geometric_field_component(ctx, tensor, swapped, 7),
                            geometric_field_component(foreign, tensor, geometric_field_ids, 7)};
    for (size_t i = 0; i < 2; ++i) {
        components[last] = invalid[i];
        MeshValue *marker = field;
        const MeshAccounting before = mesh_context_usage(ctx);
        assert(mesh_value_import(ctx, format, &input, sizeof input, &marker) == MESH_INVALID && marker == field);
        const MeshAccounting after = mesh_context_usage(ctx);
        assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
    }
    mesh_value_release(invalid[1]);
    mesh_value_release(invalid[0]);
    assert(mesh_context_destroy(foreign) == MESH_OK);
    for (size_t i = 0; i < GEOMETRIC_FIELD_COMPONENTS; ++i) {
        labels[i] = selected[last - i];
        components[i] = source[last - i];
    }
    assert(mesh_value_import(ctx, format, &input, sizeof input, &replacement) == MESH_OK);
    memset(labels, 0, sizeof labels);
    for (size_t i = 0; i < GEOMETRIC_FIELD_COMPONENTS; ++i) components[i] = NULL;
    for (size_t i = 0; i < GEOMETRIC_FIELD_COMPONENTS; ++i) mesh_value_release(source[i]);

    const MeshValue *initial[] = {field}, *reordered[] = {replacement};
    MeshAttr label = {.key = "component", .kind = MESH_ATTR_U64};
    const MeshRequest unwrap = {"convert.function", &label, 1};
    for (size_t i = 0; i < GEOMETRIC_FIELD_COMPONENTS; ++i) {
        label.as.u64 = selected[i];
        for (size_t mode = 0; mode < 2; ++mode) {
            MeshValue *value = NULL;
            assert(geometry_call(ctx, mode ? pin : NULL, &unwrap, initial, 1, NULL, &value) == MESH_OK);
            assert(value == source[i == last ? 0 : i]);
            mesh_value_release(value);
        }
    }
    printf("registration_oracle %s inputs=3 domain=3 case=signed-labelled-component-selection checks=%d\n",
           pin, GEOMETRIC_FIELD_COMPONENTS);
    MeshGraph *graph = NULL;
    MeshPlan *plan = NULL;
    MeshNodeId slot, outputs[2];
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    assert(mesh_graph_input(graph, 0, &slot) == MESH_OK);
    label.as.u64 = selected[0];
    assert(mesh_graph_add(graph, &unwrap, &slot, 1, &outputs[0]) == MESH_OK);
    label.as.u64 = selected[last];
    assert(mesh_graph_add(graph, &unwrap, &slot, 1, &outputs[1]) == MESH_OK);
    label.as.u64 = UINT64_MAX;
    assert(mesh_graph_set_outputs(graph, outputs, 2) == MESH_OK);
    assert(mesh_plan_compile(ctx, graph, initial, 1, NULL, &plan) == MESH_OK);
    mesh_graph_release(graph);
    MeshValue *original[2] = {NULL, NULL}, *replayed[2] = {NULL, NULL};
    assert(mesh_plan_run(ctx, plan, initial, 1, original, 2) == MESH_OK);
    assert(original[0] == source[0] && original[1] == source[0]);
    assert(mesh_plan_run(ctx, plan, reordered, 1, replayed, 2) == MESH_OK);
    assert(replayed[0] == source[0] && replayed[1] == source[last]);
    mesh_value_release(replacement);
    mesh_value_release(field);
    mesh_plan_release(plan);
    mesh_value_release(original[0]);
    check_geometric_field_alias(ctx, tensor, original[1], 0);
    mesh_value_release(original[1]);
    check_geometric_field_alias(ctx, tensor, replayed[0], 0);
    check_geometric_field_alias(ctx, tensor, replayed[1], (int)last);
    mesh_value_release(replayed[0]);
    mesh_value_release(replayed[1]);
    assert(mesh_context_destroy(ctx) == MESH_OK && allocator.live == 0);
    return faults;
}
