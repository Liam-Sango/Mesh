static int64_t evaluate_plane(MeshContext *ctx, const MeshValue *model, const char *specialist, uint64_t i, uint64_t j)
{
    const uint64_t coordinate[] = {i, j};
    const MeshAttr attr = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {coordinate, 2}};
    MeshValue *number = run_pinned(ctx, specialist, "function.evaluate", model, &attr, 1);
    int64_t result;
    assert(mesh_value_get_i64(ctx, number, &result) == MESH_OK);
    mesh_value_release(number);
    return result;
}

static const uint64_t field_ids[] = {10, 11, 12}, field_arities[] = {2, 2, 2};

static void check_grid_apply_cp(MeshContext *ctx)
{
    const uint32_t one = 1, two = 2, three = 3, four = 4;
    const MeshNumberInput factors[] = {NUMBER(one), NUMBER(two), NUMBER(three), NUMBER(four)};
    const MeshCpInput planef = {MESH_DOMAIN_Q, field_ids, field_arities, 2, 1, factors, 4};
    const int64_t stencil_steps[] = {-1, 0, 1};
    const MeshNumberInput negone = {.numerator = {-1, 1, &one}};
    const MeshNumberInput stencil_values[] = {negone, NUMBER(two), negone};
    const MeshGridKernelAxis stencil_axes[] = {
        {field_ids[0], 2, 3, stencil_steps, stencil_values, NUMBER(one)},
        {field_ids[1], 2, 3, stencil_steps, stencil_values, NUMBER(one)}
    };
    const MeshGridKernelInput stencil = {MESH_DOMAIN_Q, MESH_BOUNDARY_ZERO, 2, stencil_axes};
    MeshValue *acted = NULL;
    assert(example_grid_apply_cp(ctx, &stencil, &planef, NULL, &acted) == MESH_OK);
    const int64_t u[] = {1, 2}, v[] = {3, 4};
    for (uint64_t i = 0; i < 2; i++) {
        for (uint64_t j = 0; j < 2; j++) {
            const int64_t s = 4 * u[i] * v[j] - u[1 - i] * v[j] - u[i] * v[1 - j];
            assert(evaluate_plane(ctx, acted, "S15", i, j) == s);
        }
    }
    mesh_value_release(acted);
}

static void check_separable_filter(MeshContext *ctx)
{
    const uint32_t one = 1, two = 2, three = 3, four = 4;
    const MeshNumberInput factors[] = {NUMBER(one), NUMBER(two), NUMBER(three), NUMBER(four)};
    const MeshCpInput planef = {MESH_DOMAIN_Q, field_ids, field_arities, 2, 1, factors, 4};
    const int64_t convolution_steps[] = {0, 1};
    const MeshNumberInput convolution_values[] = {NUMBER(one), NUMBER(one)};
    const MeshGridKernelAxis convolution_axes[] = {
        {field_ids[0], 2, 2, convolution_steps, convolution_values, NUMBER(one)},
        {field_ids[1], 2, 2, convolution_steps, convolution_values, NUMBER(one)}
    };
    const MeshGridKernelInput convolution = {MESH_DOMAIN_Q, MESH_BOUNDARY_ZERO, 2, convolution_axes};
    MeshValue *convolved = NULL;
    assert(example_separable_filter(ctx, &convolution, &planef, NULL, &convolved) == MESH_OK);
    const int64_t u[] = {1, 2}, v[] = {3, 4};
    for (uint64_t i = 0; i < 2; i++) {
        for (uint64_t j = 0; j < 2; j++) {
            int64_t f = 0;
            for (size_t m = 0; m <= i; m++) {
                for (size_t n = 0; n <= j; n++)
                    f += u[m] * v[n];
            }
            assert(evaluate_plane(ctx, convolved, "S48", i, j) == f);
        }
    }
    mesh_value_release(convolved);
}

static void check_wrap_cp_field(MeshContext *ctx)
{
    const uint32_t one = 1, two = 2, three = 3, four = 4, five = 5, six = 6;
    const MeshNumberInput factors[] = {NUMBER(one), NUMBER(two), NUMBER(three), NUMBER(four), NUMBER(five), NUMBER(six)};
    const int64_t u[] = {1, 2}, v[] = {3, 4}, w[] = {5, 6};
    MeshValue *wrapped = NULL;
    const MeshCpInput volume = {MESH_DOMAIN_Q, field_ids, field_arities, 3, 1, factors, 6};
    assert(example_wrap_cp_field(ctx, &volume, 7, NULL, &wrapped) == MESH_OK);
    const MeshAttr attr[] = {
        {.key = "component", .kind = MESH_ATTR_U64, .as.u64 = 7},
        {.key = "axes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {&field_ids[2], 1}}
    };
    MeshValue *projected = run_pinned(ctx, "S49", "field.project", wrapped, attr, 2);
    for (uint64_t i = 0; i < 2; i++) {
        for (uint64_t j = 0; j < 2; j++) {
            const int64_t sum = u[i] * v[j] * w[0] + u[i] * v[j] * w[1];
            assert(evaluate_plane(ctx, projected, "S15", i, j) == sum);
        }
    }
    mesh_value_release(projected);
    mesh_value_release(wrapped);
}
