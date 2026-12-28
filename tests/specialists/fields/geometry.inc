#ifndef MESH_BENCH_PROBE
static void check_instance_bounds_v2(MeshWorkPolicy work_policy);
#endif

static void instance_repeat_test(void)
{
    const uint64_t counts[] = {8, UINT64_C(1000000000000), UINT64_MAX};
    const MeshAccounting first = instance_repeat_run(1);
    for (size_t i = 0; i < sizeof counts / sizeof counts[0]; ++i) {
        const MeshAccounting usage = instance_repeat_run(counts[i]);
        assert(usage.charged_work == first.charged_work && usage.peak_bytes == first.peak_bytes);
    }
    printf("Grouped instance hull sweep: %zu work, %zu peak bytes through UINT64_MAX repeats.\n",
           first.charged_work, first.peak_bytes);
#ifndef MESH_BENCH_PROBE
    check_instance_bounds_v2(MESH_WORK_GUARANTEED);
    check_instance_bounds_v2(MESH_WORK_INCREMENTAL);
#endif
}

static void check_affine_axes(MeshValue *map)
{
    const char *spaces[] = {"input", "output", "domain"};
    for (size_t space = 0; space < sizeof spaces / sizeof *spaces; ++space) {
        for (size_t i = 0; i < 3; ++i) {
            MeshAxisGroup group;
            assert(mesh_value_axis_group(map, spaces[space], i, &group) == MESH_OK);
            assert(group.id_base == i && group.count == 1 && group.arity == 0);
        }
    }
    MeshAxisGroup group;
    assert(mesh_value_axis_group(map, "input", 3, &group) == MESH_INVALID);
    assert(mesh_value_axis_group(map, "unknown", 0, &group) == MESH_INVALID);
}

static void check_repeated_affine(void)
{
    const uint32_t one = 1;
    const MeshNumberInput plus = {.numerator = {1, 1, &one}}, minus = {.numerator = {-1, 1, &one}}, zero = {0};
    const MeshAffine3Input turn = {.domain = MESH_DOMAIN_Q,
                                  .matrix = {zero, minus, zero, plus, zero, zero, zero, zero, plus}};
    const MeshNumberInput coordinates[] = {minus, zero, plus};
    const MeshNumericVectorInput input = {MESH_DOMAIN_Q, 3, NULL, coordinates};
    MeshConfig cfg = mesh_config_default();
    cfg.budget.max_coefficient_bits = 128;
    MeshContext *ctx = NULL;
    MeshValue *map = NULL, *point = NULL;
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "geometry.affine3@1", &turn, sizeof turn, &map) == MESH_OK);
    assert(mesh_value_import(ctx, "vector.number@1", &input, sizeof input, &point) == MESH_OK);
    check_affine_axes(map);
    const MeshRequest compose = {.operation_id = "map.compose"};
    const MeshValue *ins[] = {map, map};
    MeshValue *square = NULL, *identity = NULL;
    assert(mesh_call_specialist(ctx, "S44.affine3.compose.v1", &compose, ins, 2, NULL, &square) == MESH_OK);
    ins[0] = ins[1] = square;
    assert(mesh_call_specialist(ctx, "S44.affine3.compose.v1", &compose, ins, 2, NULL, &identity) == MESH_OK);
    MeshValueInfo info;
    assert(mesh_value_describe(identity, &info) == MESH_OK && info.coefficient_bits_upper == 1);
    check_affine_axes(identity);
    MeshValue *result = call(ctx, "map.evaluate", identity, point);
    assert(entry(ctx, result, 0) == -1 && entry(ctx, result, 1) == 0 && entry(ctx, result, 2) == 1);
    mesh_value_release(result);
    mesh_value_release(identity);
    mesh_value_release(square);
    mesh_value_release(point);
    mesh_value_release(map);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    printf("registration_oracle S44.affine3.compose.v1 inputs=4,4 domain=4 case=repeated-quarter-turn-identity checks=3\n");
}

enum { GEOMETRY_GROUPS = 3, GEOMETRY_DIM = 3, GEOMETRY_COEFFICIENTS = 12 };
static const int geometry_maps[GEOMETRY_GROUPS][GEOMETRY_COEFFICIENTS] = {
    {4, -6, 2, 0, 2, -8, -4, 0, 6, 5, -3, 2},
    {-2, 4, 0, 6, 0, 2, 2, -6, 4, -9, 7, -2},
    {0, 2, -4, -4, -2, 0, 8, 0, 2, 2, 8, 12},
};
static const int geometry_boxes[GEOMETRY_GROUPS][6] = {
    {-8, -1, 2, 4, 6, 2}, {0, -4, -2, 7, 2, 3}, {-3, -5, 0, 3, -5, 4},
};
static const int geometry_point[] = {-5, 3, 7};

typedef struct {
    MeshValue *map[GEOMETRY_GROUPS], *box[GEOMETRY_GROUPS], *point, *instances;
} GeometryValues;

static MeshApiStatus geometry_import(MeshContext *ctx, MeshDomain domain, const uint64_t *repeats, GeometryValues *v)
{
    const uint32_t four = 4;
    MeshAffine3InstanceGroup groups[GEOMETRY_GROUPS];
    MeshApiStatus status = MESH_OK;
    for (size_t g = 0; status == MESH_OK && g < GEOMETRY_GROUPS; ++g) {
        MeshAffine3Input map = {.domain = domain};
        uint32_t magnitudes[GEOMETRY_COEFFICIENTS];
        for (size_t i = 0; i < GEOMETRY_COEFFICIENTS; ++i) {
            MeshNumberInput *out = i < 9 ? &map.matrix[i] : &map.bias[i - 9];
            *out = piecewise_value(domain, &magnitudes[i], geometry_maps[g][i], &four);
        }
        if (domain == MESH_DOMAIN_INTERVAL) {
            map.matrix[0].interval.upper += 0.5;
            map.bias[1].interval.lower -= 0.25;
        }
        status = mesh_value_import(ctx, "geometry.affine3@1", &map, sizeof map, &v->map[g]);
        MeshNumberInput ends[6];
        uint32_t end_magnitudes[6];
        for (size_t i = 0; i < 6; ++i)
            ends[i] = piecewise_value(domain, &end_magnitudes[i], geometry_boxes[g][i], &four);
        const MeshBoxInput box = {domain, GEOMETRY_DIM, ends, ends + GEOMETRY_DIM};
        if (status == MESH_OK) status = mesh_value_import(ctx, "bounds.box@1", &box, sizeof box, &v->box[g]);
        groups[g] = (MeshAffine3InstanceGroup){v->map[g], v->box[g], repeats[g]};
    }
    if (status == MESH_OK) {
        MeshNumberInput entries[GEOMETRY_DIM];
        uint32_t magnitudes[GEOMETRY_DIM];
        for (size_t i = 0; i < GEOMETRY_DIM; ++i) {
            entries[i] = piecewise_value(domain, &magnitudes[i], geometry_point[i], &four);
            if (domain == MESH_DOMAIN_INTERVAL) entries[i].interval.upper += (double)(i + 1) / 4;
        }
        const MeshNumericVectorInput point = {domain, GEOMETRY_DIM, NULL, entries};
        status = mesh_value_import(ctx, "vector.number@1", &point, sizeof point, &v->point);
    }
    const MeshAffine3InstancesInput instances = {GEOMETRY_GROUPS, groups};
    if (status == MESH_OK)
        status = mesh_value_import(ctx, "geometry.affine3_instances@1", &instances, sizeof instances, &v->instances);
    return status;
}

static void geometry_release(GeometryValues *v)
{
    for (size_t i = 0; i < GEOMETRY_GROUPS; ++i) {
        mesh_value_release(v->map[i]);
        mesh_value_release(v->box[i]);
    }
    mesh_value_release(v->point);
    mesh_value_release(v->instances);
    *v = (GeometryValues){0};
}

static void dense_geometry(size_t group, size_t corner, const double in[3], double out[3])
{
    const int *a = geometry_maps[group];
    for (size_t i = 0; i < 3; ++i) {
        double y = a[9 + i] / 4.0;
        if (i == 1 && (corner & 2)) y -= 0.25;
        for (size_t j = 0; j < 3; ++j) {
            const size_t k = 3 * i + j;
            const double weight = a[k] / 4.0 + (!k && (corner & 1) ? 0.5 : 0.0);
            y += weight * in[j];
        }
        out[i] = y;
    }
}

static void extend_geometry_range(MeshInterval bounds[3], const double point[3])
{
    for (size_t i = 0; i < 3; ++i) {
        if (point[i] < bounds[i].lower) bounds[i].lower = point[i];
        if (point[i] > bounds[i].upper) bounds[i].upper = point[i];
    }
}

static void geometry_oracle(bool interval, MeshInterval vectors[2][3], MeshInterval hulls[GEOMETRY_GROUPS + 1][3])
{
    for (size_t i = 0; i < GEOMETRY_DIM; ++i) {
        vectors[0][i] = vectors[1][i] = (MeshInterval){INFINITY, -INFINITY};
        for (size_t g = 0; g <= GEOMETRY_GROUPS; ++g) hulls[g][i] = (MeshInterval){INFINITY, -INFINITY};
    }
    for (size_t c = 0; c < (interval ? 4u : 1u); ++c) {
        for (size_t p = 0; p < (interval ? 8u : 1u); ++p) {
            double point[3], middle[3], mapped[3];
            for (size_t i = 0; i < 3; ++i)
                point[i] = (geometry_point[i] + ((p >> i) & 1 ? (int)i + 1 : 0)) / 4.0;
            dense_geometry(0, c, point, mapped);
            extend_geometry_range(vectors[0], mapped);
            for (size_t h = 0; h < (interval ? 4u : 1u); ++h) {
                dense_geometry(1, h, point, middle);
                dense_geometry(0, c, middle, mapped);
                extend_geometry_range(vectors[1], mapped);
            }
        }
        for (size_t g = 0; g < GEOMETRY_GROUPS; ++g) {
            for (size_t p = 0; p < 8; ++p) {
                double point[3], mapped[3];
                for (size_t i = 0; i < 3; ++i)
                    point[i] = geometry_boxes[g][i + (((p >> i) & 1u) ? 3 : 0)] / 4.0;
                dense_geometry(g, c, point, mapped);
                extend_geometry_range(hulls[g], mapped);
                extend_geometry_range(hulls[GEOMETRY_GROUPS], mapped);
            }
        }
    }
}

static MeshApiStatus geometry_call(MeshContext *ctx, const char *pin, const MeshRequest *request,
                                   const MeshValue *const *in, size_t n, const MeshPolicy *policy, MeshValue **out)
{
    return pin ? mesh_call_specialist(ctx, pin, request, in, n, policy, out)
               : mesh_call(ctx, request, in, n, policy, out);
}

static const MeshRequest geometry_operations[] = {{.operation_id = "map.compose"}, {.operation_id = "map.evaluate"},
                                                  {.operation_id = "geometry.aabb_transform"},
                                                  {.operation_id = "geometry.instance_bounds"}};
static const char *geometry_pins[] = {"S44.affine3.compose.v1", "S44.affine3.evaluate.v1", "S44.affine3.aabb.v1",
                                     "S44.affine3.instance_bounds.v1"};

static void check_geometry_number(MeshContext *ctx, MeshValue *value, MeshDomain domain, MeshInterval expected)
{
    if (domain == MESH_DOMAIN_INTERVAL) {
        MeshInterval actual;
        assert(mesh_value_get_interval(ctx, value, &actual) == MESH_OK);
        assert(isfinite(actual.lower) && isfinite(actual.upper) && actual.lower <= expected.lower &&
               actual.upper >= expected.upper);
    } else {
        int64_t numerator = (int64_t)(expected.lower * 64), denominator = 64;
        assert(expected.lower == expected.upper && (double)numerator / (double)denominator == expected.lower);
        while (denominator > 1 && numerator % 2 == 0) {
            numerator /= 2;
            denominator /= 2;
        }
        char exact[48];
        if (denominator == 1) snprintf(exact, sizeof exact, "%" PRId64, numerator);
        else snprintf(exact, sizeof exact, "%" PRId64 "/%" PRId64, numerator, denominator);
        MeshBlob text = {0};
        assert(mesh_value_export(ctx, value, "text/canonical", NULL, 0, &text) == MESH_OK);
        assert(!strcmp(text.data, exact));
        mesh_blob_release(ctx, &text);
    }
    mesh_value_release(value);
}

static void check_geometry_vector(MeshContext *ctx, const MeshValue *v, MeshDomain domain, const MeshPolicy *policy,
                                  const MeshInterval expected[3])
{
    const MeshValue *in[] = {v};
    for (uint64_t i = 0; i < GEOMETRY_DIM; ++i) {
        const MeshAttr index = {.key = "index", .kind = MESH_ATTR_U64, .as.u64 = i};
        const MeshRequest entry = {"vector.entry", &index, 1};
        MeshValue *value = NULL;
        assert(mesh_call(ctx, &entry, in, 1, policy, &value) == MESH_OK);
        check_geometry_number(ctx, value, domain, expected[i]);
    }
}

static void check_geometry_hull(MeshContext *ctx, const MeshValue *v, MeshDomain domain, const MeshPolicy *policy,
                                const MeshInterval expected[3])
{
    const MeshValue *in[] = {v};
    for (uint64_t i = 0; i < GEOMETRY_DIM; ++i) {
        for (size_t upper = 0; upper < 2; ++upper) {
            const MeshAttr attrs[] = {{.key = "axis", .kind = MESH_ATTR_U64, .as.u64 = i},
                                     {.key = "upper", .kind = MESH_ATTR_BOOL, .as.boolean = upper != 0}};
            const MeshRequest endpoint = {"bounds.endpoint", attrs, 2};
            MeshValue *value = NULL;
            assert(mesh_call(ctx, &endpoint, in, 1, policy, &value) == MESH_OK);
            const double want = upper ? expected[i].upper : expected[i].lower;
            if (domain == MESH_DOMAIN_INTERVAL) {
                MeshInterval actual;
                assert(mesh_value_get_interval(ctx, value, &actual) == MESH_OK);
                assert(isfinite(actual.lower) && isfinite(actual.upper));
                const double found = upper ? actual.upper : actual.lower;
                assert((upper ? found >= want : found <= want) && fabs(found - want) < 1e-10);
                mesh_value_release(value);
            } else {
                check_geometry_number(ctx, value, domain, (MeshInterval){want, want});
            }
        }
    }
}

#ifndef MESH_BENCH_PROBE
static void *instance_test_alloc(void *user, size_t bytes)
{
    bool *fail = user;
    if (*fail) {
        *fail = false;
        return NULL;
    }
    return malloc(bytes);
}

static void *instance_test_realloc(void *user, void *value, size_t bytes)
{
    bool *fail = user;
    if (*fail) {
        *fail = false;
        return NULL;
    }
    return realloc(value, bytes);
}

static void instance_test_free(void *user, void *value)
{
    (void)user;
    free(value);
}

static void check_instance_bounds_v2(MeshWorkPolicy work_policy)
{
    bool fail = false;
    MeshContextConfigV2 config = {
        .version = MESH_CONTEXT_CONFIG_V2_VERSION, .config = mesh_config_default(),
        .work_model = MESH_WORK_MODEL_V2, .work_policy = work_policy, .work_limit = SIZE_MAX,
    };
    config.config.allocator = (MeshAllocator){&fail, instance_test_alloc, instance_test_realloc, instance_test_free};
    MeshContext *ctx = NULL;
    assert(mesh_context_create_v2(&config, &ctx) == MESH_OK);
    MeshAffine3Input identity = {.domain = MESH_DOMAIN_INTERVAL};
    for (size_t i = 0; i < 3; ++i)
        identity.matrix[3 * i + i].interval = (MeshInterval){1, 1};
    MeshValue *transform = NULL, *boxes[2] = {0};
    assert(mesh_value_import(ctx, "geometry.affine3@1", &identity, sizeof identity, &transform) == MESH_OK);
    for (size_t k = 0; k < 2; ++k) {
        MeshNumberInput lower[3] = {0}, upper[3] = {0};
        const double radius = (double)(k + 1);
        for (size_t i = 0; i < 3; ++i) {
            lower[i].interval = (MeshInterval){-radius, -radius};
            upper[i].interval = (MeshInterval){radius, radius};
        }
        const MeshBoxInput spec = {MESH_DOMAIN_INTERVAL, 3, lower, upper};
        assert(mesh_value_import(ctx, "bounds.box@1", &spec, sizeof spec, &boxes[k]) == MESH_OK);
    }
    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_ENCLOSED;
    /* Same capacity and allocation work. A malformed group must stop
     * charging at that group, without prepaying the unvisited suffix. */
    size_t rejected[2];
    for (size_t i = 0; i < 2; ++i) {
        MeshAffine3InstanceGroup groups[] = {
            {transform, boxes[0], 1}, {transform, boxes[0], 1}, {transform, boxes[0], 1}};
        groups[i + 1].repeats = 0;
        const MeshAffine3InstancesInput input = {3, groups};
        MeshValue *marker = transform;
        MeshAccounting before = mesh_context_usage(ctx);
        assert(mesh_value_import(ctx, "geometry.affine3_instances@1", &input, sizeof input, &marker)
               == MESH_INVALID);
        MeshAccounting after = mesh_context_usage(ctx);
        assert(after.live_bytes == before.live_bytes && marker == transform);
        rejected[i] = after.charged_work - before.charged_work;
    }
    assert(rejected[1] == rejected[0] + 1);
    size_t work[4];
    for (size_t k = 0; k < 4; ++k) {
        const MeshAffine3InstanceGroup groups[] = {{transform, boxes[0], 1},
                                                 {transform, boxes[k == 2], k ? UINT64_MAX : 1}};
        const MeshAffine3InstancesInput spec = {k == 3 ? 1 : 2, groups};
        MeshValue *instances = NULL;
        assert(mesh_value_import(ctx, "geometry.affine3_instances@1", &spec, sizeof spec, &instances) == MESH_OK);
        const MeshValue *inputs[] = {instances};
        if (k == 2) {
            MeshValue *marker = transform;
            const MeshAccounting before = mesh_context_usage(ctx);
            fail = true;
            assert(mesh_call_specialist(ctx, geometry_pins[3], &geometry_operations[3],
                                        inputs, 1, &policy, &marker) == MESH_NOMEM);
            const MeshAccounting after = mesh_context_usage(ctx);
            assert(!fail && marker == transform && after.live_bytes == before.live_bytes &&
                   after.emitted_bytes == before.emitted_bytes && after.charged_work > before.charged_work);
        }
        MeshValue *hull = NULL;
        const size_t before = mesh_context_usage(ctx).charged_work;
        assert(mesh_call_specialist(ctx, geometry_pins[3], &geometry_operations[3], inputs, 1, &policy, &hull)
               == MESH_OK);
        work[k] = mesh_context_usage(ctx).charged_work - before;
        const double radius = k == 2 ? 2 : 1;
        const MeshInterval expected[] = {{-radius, radius}, {-radius, radius}, {-radius, radius}};
        check_geometry_hull(ctx, hull, MESH_DOMAIN_INTERVAL, &policy, expected);
        mesh_value_release(hull);
        mesh_value_release(instances);
    }
    /* Repeat counts leave the work invariant. Widening both endpoints on
     * three axes adds six interval copies after the same comparisons. */
    assert(work[0] == work[1] && work[2] == work[1] + 6);
    /* The second identical group needs one child hull, a group visit and
     * six endpoint visits and comparisons. The public child call includes
     * dispatch and therefore gives a conservative independent ceiling.
     * Restoring the old aggregate charge would exceed it. */
    const MeshValue *child_inputs[] = {transform, boxes[0]};
    MeshValue *child = NULL;
    const size_t before_child = mesh_context_usage(ctx).charged_work;
    assert(mesh_call_specialist(ctx, geometry_pins[2], &geometry_operations[2], child_inputs, 2,
                                &policy, &child) == MESH_OK);
    const size_t child_work = mesh_context_usage(ctx).charged_work - before_child;
    assert(work[0] > work[3] && work[0] - work[3] <= child_work + 13);
    mesh_value_release(child);
    mesh_value_release(boxes[1]);
    mesh_value_release(boxes[0]);
    mesh_value_release(transform);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}
#endif
