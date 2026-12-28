static void check_qr(MeshContext *ctx)
{
    const uint32_t one = 1, two = 2, three = 3;
    const size_t rows[] = {0, 2, 3, 4}, col[] = {0, 1, 0, 1};
    const MeshNumberInput a[] = {NUMBER(one), NUMBER(one), NUMBER(one), NUMBER(one)};
    const MeshCsrInput matrix = {MESH_DOMAIN_Q, 3, 2, 4, rows, col, 4, 4, a, 4};
    const size_t order[] = {0, 1}, offsets[] = {0, 2, 5}, front[] = {0, 1, 0, 1, 2};
    const size_t prior[] = {0, 0, 1};
    const MeshQrScheduleInput plan = {3, 2, order, offsets, front, prior, order, 5, 1};
    const MeshNumberInput b[] = {NUMBER(three), NUMBER(one), NUMBER(two)};
    const MeshNumericVectorInput load = {MESH_DOMAIN_Q, 3, NULL, b};
    MeshValue *factor = NULL, *rhs = NULL, *x = NULL;
    assert(example_qr_factor(ctx, &matrix, &plan, NULL, &factor) == MESH_OK);
    assert(mesh_value_import(ctx, "vector.number@1", &load, sizeof load, &rhs) == MESH_OK);
    const MeshRequest solve = {.operation_id = "linear.qr_solve"};
    const MeshValue *args[] = {factor, rhs};
    assert(mesh_call(ctx, &solve, args, 2, NULL, &x) == MESH_OK);
    expect_vector_pair(ctx, x, 1, 2);
    mesh_value_release(x);
    mesh_value_release(rhs);
    mesh_value_release(factor);
}

/* A = [2 1; 0 2] and M = I/2 give a contraction of 1/2. */
static MeshInverseInput inverse_pair(MeshNumberInput *matrix, MeshNumberInput *inverse)
{
    static const uint32_t one = 1, two = 2;
    static const size_t rows[] = {0, 2, 3}, cols[] = {0, 1, 1}, diag[] = {0, 1, 2};
    matrix[0] = NUMBER(two);
    matrix[1] = NUMBER(one);
    matrix[2] = NUMBER(two);
    inverse[0] = inverse[1] = NUMBER(one);
    inverse[0].denominator = inverse[1].denominator = NUMBER(two).numerator;
    return (MeshInverseInput){{MESH_DOMAIN_Q, 2, 2, 3, rows, cols, 3, 3, matrix, 3},
                             {MESH_DOMAIN_Q, 2, 2, 2, diag, cols, 3, 2, inverse, 2}};
}

/* The proposal (0,1) misses (1,1) by one and has error bound two. */
static void check_inverse_certification(MeshContext *ctx)
{
    MeshNumberInput matrix[3], inverse[2];
    const MeshInverseInput pair = inverse_pair(matrix, inverse);
    const uint32_t one = 1, two = 2, three = 3;
    const MeshNumberInput b[] = {NUMBER(three), NUMBER(two)};
    MeshNumberInput x[2] = {0};
    x[1] = NUMBER(one);
    const MeshNumericVectorInput rhs = {MESH_DOMAIN_Q, 2, NULL, b}, proposal = {MESH_DOMAIN_Q, 2, NULL, x};
    MeshValue *report = NULL;
    assert(example_certify_inverse(ctx, &pair, &rhs, &proposal, NULL, &report) == MESH_OK);
    expect_vector_pair(ctx, report, 0, 1);
    for (size_t i = 2; i < 5; ++i) {
        MeshValue *v = read_vector_entry(ctx, report, i);
        expect_fraction(ctx, v, i == 3 ? 1 : 2, i == 3 ? 2 : 1);
        mesh_value_release(v);
    }
    mesh_value_release(report);
}

static void check_gmres_solve(MeshContext *ctx)
{
    MeshNumberInput matrix[3], inverse[2];
    const MeshInverseInput pair = inverse_pair(matrix, inverse);
    const uint32_t two = 2, three = 3;
    const MeshNumberInput b[] = {NUMBER(three), NUMBER(two)};
    const MeshNumericVectorInput rhs = {MESH_DOMAIN_Q, 2, NULL, b};
    MeshValue *report = NULL;
    assert(example_gmres(ctx, &pair, &rhs, 2, 1, 1, NULL, &report) == MESH_OK);
    expect_vector_pair(ctx, report, 1, 1);
    MeshValue *error = read_vector_entry(ctx, report, 4);
    expect_integer(ctx, error, 0);
    mesh_value_release(error);
    mesh_value_release(report);
}

static void check_krylov(MeshContext *ctx)
{
    const uint32_t one = 1, three = 3, four = 4, five = 5;
    const size_t rows[] = {0, 2, 4}, cols[] = {0, 1, 0, 1};
    const MeshNumberInput a[] = {NUMBER(four), NUMBER(one), NUMBER(one), NUMBER(three)};
    const MeshCsrInput matrix = {MESH_DOMAIN_Q, 2, 2, 4, rows, cols, 3, 4, a, 4};
    const MeshNumberInput b[] = {NUMBER(five), NUMBER(four)};
    const MeshNumericVectorInput rhs = {MESH_DOMAIN_Q, 2, NULL, b};
    MeshValue *report = NULL;
    assert(example_cg(ctx, &matrix, &rhs, 2, 1, NULL, &report) == MESH_OK);
    expect_vector_pair(ctx, report, 1, 1);
    MeshValue *error = read_vector_entry(ctx, report, 4);
    expect_integer(ctx, error, 0);
    mesh_value_release(error);
    mesh_value_release(report);
}

static void check_laplacian(MeshContext *ctx)
{
    const uint32_t one = 1;
    const size_t path[] = {0, 1, 2};
    const MeshNumberInput conductance[] = {NUMBER(one), NUMBER(one)};
    const MeshLaplacianInput graph = {3, 2, 1, path, path + 1, conductance};
    MeshNumberInput entries[3] = {0};
    entries[0] = entries[2] = NUMBER(one);
    entries[2].numerator.sign = -1;
    const MeshNumericVectorInput injection = {MESH_DOMAIN_Q, 3, NULL, entries};
    MeshValue *energy = NULL;
    assert(example_network_energy(ctx, &graph, &injection, NULL, &energy) == MESH_OK);
    expect_integer(ctx, energy, 2);
    mesh_value_release(energy);
}
