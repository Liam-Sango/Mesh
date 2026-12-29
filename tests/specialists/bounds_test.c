#include <mesh/mesh.h>
#include <mesh/formats/bounds.h>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
static MeshValue *apply(MeshContext *c, const char *op, MeshValue *a, MeshValue *b,
                        const MeshPolicy *policy)
{
    MeshRequest r = {op, NULL, 0};
    const MeshValue *args[] = {a, b};
    MeshValue *v = NULL;
    MeshApiStatus s = mesh_call(c, &r, args, b ? 2 : 1, policy, &v);
    if (s != MESH_OK) {
        MeshDiagnostic d = mesh_context_diagnostic(c);
        fprintf(stderr, "%s %d %s\n", op, s, d.message);
    }
    assert(s == MESH_OK);
    return v;
}
static MeshValue *endpoint(MeshContext *c, MeshValue *v, size_t axis, bool upper, const MeshPolicy *policy, bool pinned)
{
    MeshAttr attrs[] = {{.key = "axis", .kind = MESH_ATTR_U64, .as.u64 = axis},
                        {.key = "upper", .kind = MESH_ATTR_BOOL, .as.boolean = upper}};
    MeshRequest r = {"bounds.endpoint", attrs, 2};
    const MeshValue *args[] = {v};
    MeshValue *x = NULL;
    const MeshApiStatus status = pinned ? mesh_call_specialist(c, "S43.box.endpoint.v1", &r, args, 1, policy, &x) :
                                          mesh_call(c, &r, args, 1, policy, &x);
    assert(status == MESH_OK);
    return x;
}
static int64_t integer(MeshContext *c, MeshValue *v)
{
    int64_t x;
    assert(mesh_value_get_i64(c, v, &x) == MESH_OK);
    mesh_value_release(v);
    return x;
}

static MeshNumberInput bound_input(MeshDomain domain, uint32_t *magnitude, int units,
                                   const uint32_t *denominator)
{
    *magnitude = (uint32_t)(units < 0 ? -units : units);
    MeshNumberInput number = {0};
    if (domain == MESH_DOMAIN_INTERVAL) {
        const double point = (double)units / *denominator;
        number.interval = (MeshInterval){point, point};
    } else if (units) {
        number.numerator = (MeshIntegerInput){units < 0 ? -1 : 1, 1, magnitude};
        number.denominator = (MeshIntegerInput){1, 1, denominator};
    }
    return number;
}

static void check_bound_scalar(MeshContext *ctx, MeshValue *scalar, MeshDomain domain,
                               int numerator, int denominator)
{
    if (domain == MESH_DOMAIN_INTERVAL) {
        MeshInterval point;
        assert(mesh_value_get_interval(ctx, scalar, &point) == MESH_OK);
        const double expected = (double)numerator / denominator;
        assert(isfinite(point.lower) && point.lower == point.upper && fabs(point.lower - expected) < 1e-12);
    } else {
        while (denominator > 1 && numerator % 2 == 0) {
            numerator /= 2;
            denominator /= 2;
        }
        char expected[48];
        if (denominator == 1)
            snprintf(expected, sizeof expected, "%d", numerator);
        else
            snprintf(expected, sizeof expected, "%d/%d", numerator, denominator);
        MeshBlob text = {0};
        assert(mesh_value_export(ctx, scalar, "text/canonical", NULL, 0, &text) == MESH_OK);
        assert(!strcmp(text.data, expected));
        mesh_blob_release(ctx, &text);
    }
    mesh_value_release(scalar);
}

static void check_range_endpoints(MeshContext *ctx, MeshValue *box, MeshDomain domain, size_t axis,
                                  int minimum, int maximum, int denominator, const MeshPolicy *policy, bool pinned)
{
    MeshValue *lower = endpoint(ctx, box, axis, false, policy, pinned);
    MeshValue *upper = endpoint(ctx, box, axis, true, policy, pinned);
    if (domain == MESH_DOMAIN_INTERVAL) {
        MeshInterval lo, hi = {0};
        assert(mesh_value_get_interval(ctx, lower, &lo) == MESH_OK && mesh_value_get_interval(ctx, upper, &hi) == MESH_OK);
        assert(lo.lower <= (double)minimum / denominator && hi.upper >= (double)maximum / denominator);
    }
    check_bound_scalar(ctx, lower, domain, minimum, denominator);
    check_bound_scalar(ctx, upper, domain, maximum, denominator);
}

static void check_bounds_domains(MeshDomain domain)
{
    const int a_lo[] = {-3, 0, -2}, a_hi[] = {1, 4, -2}, b_lo[] = {-1, 4, -3}, b_hi[] = {1, 6, 0};
    const int coeff[] = {-2, 0, 3, 1, -3, 0}, bias[] = {1, -3};
    uint32_t magnitudes[20];
    const uint32_t two = 2, four = 4;
    MeshNumberInput al[3], ah[3], bl[3], bh[3], matrix[6], offsets[2];
    for (size_t i = 0; i < 3; ++i) {
        al[i] = bound_input(domain, &magnitudes[i], a_lo[i], &two);
        ah[i] = bound_input(domain, &magnitudes[3 + i], a_hi[i], &two);
        bl[i] = bound_input(domain, &magnitudes[6 + i], b_lo[i], &two);
        bh[i] = bound_input(domain, &magnitudes[9 + i], b_hi[i], &two);
    }
    for (size_t i = 0; i < 6; ++i) matrix[i] = bound_input(domain, &magnitudes[12 + i], coeff[i], &two);
    for (size_t i = 0; i < 2; ++i) offsets[i] = bound_input(domain, &magnitudes[18 + i], bias[i], &four);
    const MeshNumberInput far_low[] = {bl[1], bl[1], bl[2]}, far_high[] = {bh[1], bh[1], bh[2]};
    const MeshBoxInput left = {domain, 3, al, ah}, right = {domain, 3, bl, bh}, far = {domain, 3, far_low, far_high};
    const MeshAffineBoundsInput affine = {domain, 2, 3, matrix, offsets, 6, 2};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    if (domain == MESH_DOMAIN_INTERVAL) config.budget.max_coefficient_bits = 64;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *a = NULL, *b = NULL, *disjoint = NULL, *map = NULL;
    assert(mesh_value_import(ctx, "bounds.box@1", &left, sizeof left, &a) == MESH_OK);
    assert(mesh_value_import(ctx, "bounds.box@1", &right, sizeof right, &b) == MESH_OK);
    assert(mesh_value_import(ctx, "bounds.box@1", &far, sizeof far, &disjoint) == MESH_OK);
    assert(mesh_value_import(ctx, "bounds.affine_map@1", &affine, sizeof affine, &map) == MESH_OK);
    MeshPolicy policy = mesh_policy_default();
    if (domain == MESH_DOMAIN_INTERVAL) policy.precision = MESH_PRECISION_ENCLOSED;

    int dot_lo = 0, dot_hi = 0, affine_lo[2] = {0}, affine_hi[2] = {0};
    for (unsigned x = 0; x < 8; ++x) {
        int corner[3];
        for (unsigned i = 0; i < 3; ++i) corner[i] = (x >> i) & 1u ? a_hi[i] : a_lo[i];
        for (size_t row = 0; row < 2; ++row) {
            int value = bias[row];
            for (size_t i = 0; i < 3; ++i) value += coeff[row * 3 + i] * corner[i];
            if (!x || value < affine_lo[row]) affine_lo[row] = value;
            if (!x || value > affine_hi[row]) affine_hi[row] = value;
        }
        for (unsigned y = 0; y < 8; ++y) {
            int value = 0;
            for (unsigned i = 0; i < 3; ++i) value += corner[i] * ((y >> i) & 1u ? b_hi[i] : b_lo[i]);
            if ((!x && !y) || value < dot_lo) dot_lo = value;
            if ((!x && !y) || value > dot_hi) dot_hi = value;
        }
    }

    const MeshValue *args[] = {a, b}, *far_args[] = {a, disjoint}, *mapped[] = {map, a};
    const MeshRequest intersect = {.operation_id = "bounds.intersect"}, dot = {.operation_id = "bounds.dot"},
                      transform = {.operation_id = "bounds.affine"}, empty = {.operation_id = "bounds.is_empty"};
    for (size_t pinned = 0; pinned < 2; ++pinned) {
        MeshValue *result = NULL;
        const MeshApiStatus intersection_status = pinned ?
            mesh_call_specialist(ctx, "S43.box.intersect.v1", &intersect, args, 2, &policy, &result) :
            mesh_call(ctx, &intersect, args, 2, &policy, &result);
        if (intersection_status != MESH_OK)
            fprintf(stderr, "S43 intersection in domain %d returned %s (%s)\n", (int)domain,
                    mesh_status_string(intersection_status), mesh_context_diagnostic(ctx).message);
        assert(intersection_status == MESH_OK);
        const MeshValue *box_args[] = {result};
        MeshValue *flag = NULL;
        const MeshApiStatus empty_status = pinned ?
            mesh_call_specialist(ctx, "S43.box.empty.v1", &empty, box_args, 1, &policy, &flag) :
            mesh_call(ctx, &empty, box_args, 1, &policy, &flag);
        assert(empty_status == MESH_OK);
        assert(integer(ctx, flag) == 0);
        check_range_endpoints(ctx, result, domain, 0, -1, 1, 2, &policy, pinned != 0);
        check_range_endpoints(ctx, result, domain, 1, 4, 4, 2, &policy, pinned != 0);
        check_range_endpoints(ctx, result, domain, 2, -2, -2, 2, &policy, pinned != 0);
        mesh_value_release(result);

        /* The first intervals of a and far are [-3/2,1/2] and [2,3]. */
        result = NULL;
        flag = NULL;
        const MeshApiStatus disjoint_status = pinned ?
            mesh_call_specialist(ctx, "S43.box.intersect.v1", &intersect, far_args, 2, &policy, &result) :
            mesh_call(ctx, &intersect, far_args, 2, &policy, &result);
        assert(disjoint_status == MESH_OK);
        box_args[0] = result;
        const MeshApiStatus is_empty = pinned ?
            mesh_call_specialist(ctx, "S43.box.empty.v1", &empty, box_args, 1, &policy, &flag) :
            mesh_call(ctx, &empty, box_args, 1, &policy, &flag);
        assert(is_empty == MESH_OK && integer(ctx, flag) == 1);
        if (pinned) {
            const MeshAttr attrs[] = {{.key = "axis", .kind = MESH_ATTR_U64, .as.u64 = 0},
                                      {.key = "upper", .kind = MESH_ATTR_BOOL, .as.boolean = false}};
            const MeshRequest invalid = {"bounds.endpoint", attrs, 2};
            MeshValue *unchanged = a;
            const MeshAccounting before = mesh_context_usage(ctx);
            assert(mesh_call_specialist(ctx, "S43.box.endpoint.v1", &invalid, box_args, 1, &policy, &unchanged) == MESH_INVALID);
            const MeshAccounting after = mesh_context_usage(ctx);
            assert(unchanged == a && before.live_bytes == after.live_bytes && before.emitted_bytes == after.emitted_bytes);
        }
        mesh_value_release(result);
        result = NULL;
        const MeshApiStatus dot_status = pinned ? mesh_call_specialist(ctx, "S43.box.dot.v1", &dot, args, 2, &policy, &result) :
            mesh_call(ctx, &dot, args, 2, &policy, &result);
        assert(dot_status == MESH_OK);
        check_range_endpoints(ctx, result, domain, 0, dot_lo, dot_hi, 4, &policy, pinned != 0);
        mesh_value_release(result);
        result = NULL;
        const MeshApiStatus affine_status = pinned ?
            mesh_call_specialist(ctx, "S43.box.affine.v1", &transform, mapped, 2, &policy, &result) :
            mesh_call(ctx, &transform, mapped, 2, &policy, &result);
        assert(affine_status == MESH_OK);
        for (size_t i = 0; i < 2; ++i)
            check_range_endpoints(ctx, result, domain, i, affine_lo[i], affine_hi[i], 4, &policy, pinned != 0);
        mesh_value_release(result);
    }

    MeshValue *unchanged = a;
    const MeshBoxInput backwards = {domain, 3, ah, al}, oversize = {domain, SIZE_MAX, al, ah};
    assert(mesh_value_import(ctx, "bounds.box@1", &backwards, sizeof backwards, &unchanged) == MESH_INVALID);
    assert(mesh_value_import(ctx, "bounds.box@1", &oversize, sizeof oversize, &unchanged) == MESH_RANGE);
    const MeshAffineBoundsInput wrong_shape = {domain, 2, 3, matrix, offsets, 5, 2};
    assert(mesh_value_import(ctx, "bounds.affine_map@1", &wrong_shape, sizeof wrong_shape, &unchanged) == MESH_INVALID);
    const MeshAttr type_error[] = {{"axis", MESH_ATTR_U64, {.u64 = 3}}, {"upper", MESH_ATTR_BOOL, {.boolean = true}}};
    const MeshRequest bad_endpoint = {"bounds.endpoint", type_error, 2};
    assert(mesh_call_specialist(ctx, "S43.box.endpoint.v1", &bad_endpoint, args, 1, &policy, &unchanged) == MESH_INVALID);
    if (domain == MESH_DOMAIN_INTERVAL) {
        al[0].interval.upper = al[0].interval.lower + 0.25;
        assert(mesh_value_import(ctx, "bounds.box@1", &left, sizeof left, &unchanged) == MESH_INVALID);
        assert(mesh_call_specialist(ctx, "S43.box.affine.v1", &transform, mapped, 2, NULL, &unchanged) == MESH_GUARANTEE);
    }
    assert(unchanged == a);
    mesh_value_release(map);
    mesh_value_release(disjoint);
    mesh_value_release(b);
    mesh_value_release(a);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    const int d = domain;
    printf("registration_oracle S43.box.dot.v1 inputs=%d,%d domain=%d case=independent-corner-dot-extrema checks=2\n", d, d, d);
    printf("registration_oracle S43.box.affine.v1 inputs=%d,%d domain=%d case=rectangular-affine-corner-extrema checks=4\n", d, d, d);
    printf("registration_oracle S43.box.intersect.v1 inputs=%d,%d domain=%d case=touching-and-disjoint-intersection checks=8\n", d, d, d);
    printf("registration_oracle S43.box.empty.v1 inputs=%d domain=0 case=touching-and-disjoint-emptiness checks=2\n", d);
    printf("registration_oracle S43.box.endpoint.v1 inputs=%d domain=%d case=intersection-and-corner-endpoints checks=12\n", d, d);
}

static void check_exact_intersection_width(void)
{
    const uint32_t one = 1, two = 2, three = 3;
    const MeshNumberInput lower = {.numerator = {1, 1, &one}, .denominator = {1, 1, &three}};
    const MeshNumberInput last = {.numerator = {1, 1, &three}};
    const MeshNumberInput negative = {.numerator = {-1, 1, &two}}, upper = {.numerator = {1, 1, &two}};
    const MeshBoxInput left = {MESH_DOMAIN_Q, 1, &lower, &last}, right = {MESH_DOMAIN_Q, 1, &negative, &upper};
    MeshConfig config = mesh_config_default();
    config.budget.max_coefficient_bits = 2;
    MeshContext *ctx = NULL;
    MeshValue *a = NULL, *b = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "bounds.box@1", &left, sizeof left, &a) == MESH_OK);
    assert(mesh_value_import(ctx, "bounds.box@1", &right, sizeof right, &b) == MESH_OK);
    const MeshValue *args[] = {a, b};
    MeshValue *intersection = NULL;
    const MeshRequest intersect = {.operation_id = "bounds.intersect"}, dot = {.operation_id = "bounds.dot"};
    assert(mesh_call_specialist(ctx, "S43.box.intersect.v1", &intersect, args, 2, NULL, &intersection) == MESH_OK);
    check_bound_scalar(ctx, endpoint(ctx, intersection, 0, false, NULL, true), MESH_DOMAIN_Q, 1, 3);
    check_bound_scalar(ctx, endpoint(ctx, intersection, 0, true, NULL, true), MESH_DOMAIN_Q, 2, 1);
    MeshValue *unchanged = intersection;
    const size_t live = mesh_context_usage(ctx).live_bytes;
    assert(mesh_call_specialist(ctx, "S43.box.dot.v1", &dot, args, 2, NULL, &unchanged) == MESH_BUDGET);
    assert(unchanged == intersection && mesh_context_usage(ctx).live_bytes == live);
    mesh_value_release(intersection);
    mesh_value_release(b);
    mesh_value_release(a);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    printf("registration_oracle S43.box.intersect.v1 inputs=4,4 domain=4 case=non-dyadic-coefficient-cap-intersection checks=2\n");
    printf("registration_oracle S43.box.endpoint.v1 inputs=4 domain=4 case=non-dyadic-coefficient-cap-endpoints checks=2\n");
}

int main(void)
{
    check_bounds_domains(MESH_DOMAIN_Q);
    check_bounds_domains(MESH_DOMAIN_INTERVAL);
    check_exact_intersection_width();
    uint32_t one = 1, two = 2, three = 3, four = 4, five = 5;
    MeshNumberInput neg1 = {.numerator = {-1, 1, &one}}, zero = {0}, pos1 = {.numerator = {1, 1, &one}},
                    pos2 = {.numerator = {1, 1, &two}}, pos3 = {.numerator = {1, 1, &three}},
                    pos4 = {.numerator = {1, 1, &four}}, pos5 = {.numerator = {1, 1, &five}};
    MeshNumberInput lower[] = {neg1, zero}, upper[] = {pos2, pos3};
    MeshBoxInput spec = {MESH_DOMAIN_Q, 2, lower, upper};
    MeshContext *ctx = NULL;
    MeshValue *box = NULL, *map = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "bounds.box@1", &spec, sizeof spec, &box) == MESH_OK);
    MeshNumberInput coeff[] = {pos2, neg1}, bias[] = {pos1};
    MeshAffineBoundsInput ms = {MESH_DOMAIN_Q, 1, 2, coeff, bias, 2, 1};
    assert(mesh_value_import(ctx, "bounds.affine_map@1", &ms, sizeof ms, &map) == MESH_OK);
    MeshValue *range = apply(ctx, "bounds.affine", map, box, NULL);
    assert(integer(ctx, endpoint(ctx, range, 0, false, NULL, false)) == -4 &&
           integer(ctx, endpoint(ctx, range, 0, true, NULL, false)) == 5);
    MeshValue *dot = apply(ctx, "bounds.dot", box, box, NULL);
    /* Independent vectors from the same box: x0*y0 in [-2,4], x1*y1 in [0,9]. */
    assert(integer(ctx, endpoint(ctx, dot, 0, false, NULL, false)) == -2 &&
           integer(ctx, endpoint(ctx, dot, 0, true, NULL, false)) == 13);
    MeshNumberInput lower2[] = {pos4, zero}, upper2[] = {pos5, pos3};
    MeshBoxInput disjoint = {MESH_DOMAIN_Q, 2, lower2, upper2};
    MeshValue *other = NULL;
    assert(mesh_value_import(ctx, "bounds.box@1", &disjoint, sizeof disjoint, &other) == MESH_OK);
    MeshValue *intersection = apply(ctx, "bounds.intersect", box, other, NULL),
              *empty = apply(ctx, "bounds.is_empty", intersection, NULL, NULL);
    assert(integer(ctx, empty) == 1);
    MeshAttr attrs[] = {{.key = "axis", .kind = MESH_ATTR_U64, .as.u64 = 0},
                        {.key = "upper", .kind = MESH_ATTR_BOOL, .as.boolean = false}};
    MeshRequest ep = {"bounds.endpoint", attrs, 2};
    const MeshValue *args[] = {intersection};
    MeshValue *sentinel = box;
    assert(mesh_call(ctx, &ep, args, 1, NULL, &sentinel) != MESH_OK && sentinel == box);
    MeshNumberInput il[] = {{.interval = {-1, -1}}, {.interval = {0, 0}}},
                    iu[] = {{.interval = {2, 2}}, {.interval = {3, 3}}};
    MeshBoxInput ib = {MESH_DOMAIN_INTERVAL, 2, il, iu};
    MeshValue *ibox = NULL, *imap = NULL;
    assert(mesh_value_import(ctx, "bounds.box@1", &ib, sizeof ib, &ibox) == MESH_OK);
    MeshNumberInput ic[] = {{.interval = {2, 2}}, {.interval = {-1, -1}}}, onei[] = {{.interval = {1, 1}}};
    MeshAffineBoundsInput im = {MESH_DOMAIN_INTERVAL, 1, 2, ic, onei, 2, 1};
    assert(mesh_value_import(ctx, "bounds.affine_map@1", &im, sizeof im, &imap) == MESH_OK);
    MeshPolicy p = mesh_policy_default();
    p.precision = MESH_PRECISION_ENCLOSED;
    MeshValue *ir = apply(ctx, "bounds.affine", imap, ibox, &p);
    MeshValue *e = endpoint(ctx, ir, 0, false, &p, false);
    MeshInterval x;
    assert(mesh_value_get_interval(ctx, e, &x) == MESH_OK && x.lower <= -4);
    mesh_value_release(e);
    e = endpoint(ctx, ir, 0, true, &p, false);
    assert(mesh_value_get_interval(ctx, e, &x) == MESH_OK && x.upper >= 5);
    mesh_value_release(e);
    mesh_value_release(ir);
    mesh_value_release(imap);
    mesh_value_release(ibox);
    mesh_value_release(intersection);
    mesh_value_release(other);
    mesh_value_release(dot);
    mesh_value_release(range);
    mesh_value_release(map);
    mesh_value_release(box);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    puts("g3 bounds tests passed");
    return 0;
}
