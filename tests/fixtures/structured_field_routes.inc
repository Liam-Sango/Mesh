static void check_structured_field_routes(MeshContext *ctx)
{
    const uint64_t ids[] = {10, 11, 12}, arities[] = {2, 2, 2};
    const uint32_t one = 1, two = 2, three = 3, four = 4, five = 5, six = 6;
    const MeshNumberInput negone = {.numerator = {-1, 1, &one}};
    const MeshNumberInput factors[] = {NUMBER(one), NUMBER(two), NUMBER(three), NUMBER(four), NUMBER(five), NUMBER(six)};
    const MeshCpInput planef = {MESH_DOMAIN_Q, ids, arities, 2, 1, factors, 4};
    const int64_t stencil_steps[] = {-1, 0, 1}, convolution_steps[] = {0, 1};
    const MeshNumberInput stencil_values[] = {negone, NUMBER(two), negone};
    const MeshNumberInput convolution_values[] = {NUMBER(one), NUMBER(one)};
    const MeshGridKernelAxis stencil_axes[] = {
        {ids[0], 2, 3, stencil_steps, stencil_values, NUMBER(one)},
        {ids[1], 2, 3, stencil_steps, stencil_values, NUMBER(one)}
    };
    const MeshGridKernelAxis convolution_axes[] = {
        {ids[0], 2, 2, convolution_steps, convolution_values, NUMBER(one)},
        {ids[1], 2, 2, convolution_steps, convolution_values, NUMBER(one)}
    };
    const MeshGridKernelInput stencil = {MESH_DOMAIN_Q, MESH_BOUNDARY_ZERO, 2, stencil_axes};
    const MeshGridKernelInput convolution = {MESH_DOMAIN_Q, MESH_BOUNDARY_ZERO, 2, convolution_axes};
    MeshValue *acted = NULL, *convolved = NULL, *wrapped = NULL;
    assert(example_grid_apply_cp(ctx, &stencil, &planef, NULL, &acted) == MESH_OK);
    assert(example_separable_filter(ctx, &convolution, &planef, NULL, &convolved) == MESH_OK);
    const int64_t u[] = {1, 2}, v[] = {3, 4}, w[] = {5, 6};
    for (uint64_t i = 0; i < 2; i++) {
        for (uint64_t j = 0; j < 2; j++) {
            const int64_t s = 4 * u[i] * v[j] - u[1 - i] * v[j] - u[i] * v[1 - j];
            assert(evaluate_plane(ctx, acted, "S15", i, j) == s);
            int64_t f = 0;
            for (size_t m = 0; m <= i; m++) {
                for (size_t n = 0; n <= j; n++)
                    f += u[m] * v[n];
            }
            assert(evaluate_plane(ctx, convolved, "S48", i, j) == f);
        }
    }
    mesh_value_release(acted);
    mesh_value_release(convolved);

    const MeshCpInput volume = {MESH_DOMAIN_Q, ids, arities, 3, 1, factors, 6};
    assert(example_wrap_cp_field(ctx, &volume, 7, NULL, &wrapped) == MESH_OK);
    const MeshAttr attr[] = {
        {.key = "component", .kind = MESH_ATTR_U64, .as.u64 = 7},
        {.key = "axes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {&ids[2], 1}}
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
