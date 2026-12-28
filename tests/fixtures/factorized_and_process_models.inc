static const uint64_t factorized_ids[] = {2, 3}, factorized_arities[] = {2, 2};

static void check_cp_contract(MeshContext *ctx)
{
    const uint32_t two = 2, three = 3, five = 5, seven = 7;
    const MeshNumberInput left_values[] = {NUMBER(two), NUMBER(three)};
    const MeshNumberInput right_values[] = {NUMBER(five), NUMBER(seven)};
    const MeshCpInput left = {MESH_DOMAIN_Z, factorized_ids, factorized_arities, 1, 1, left_values, 2};
    const MeshCpInput right = {MESH_DOMAIN_Z, factorized_ids, factorized_arities, 1, 1, right_values, 2};
    MeshValue *result = NULL;
    assert(example_cp_contract(ctx, &left, &right, NULL, &result) == MESH_OK);
    expect_integer(ctx, result, 2 * 5 + 3 * 7);
    mesh_value_release(result);
}

static void check_grouped_sum(MeshContext *ctx)
{
    const uint32_t one = 1, two = 2;
    const MeshAxisGroup group = {.id_base = 4, .count = 2, .arity = 2};
    const MeshNumberInput factor[] = {NUMBER(one), NUMBER(two)};
    const MeshGroupedProductInput grouped = {MESH_DOMAIN_Z, &group, 1, factor, 2};
    MeshValue *result = NULL;
    assert(example_grouped_sum(ctx, &grouped, NULL, &result) == MESH_OK);
    expect_integer(ctx, result, 1 + 2 + 2 + 4);
    mesh_value_release(result);
}

static void check_kronecker_apply(MeshContext *ctx)
{
    const uint32_t one = 1, two = 2, three = 3, four = 4, five = 5, seven = 7;
    const MeshNumberInput right_values[] = {NUMBER(five), NUMBER(seven)};
    const MeshCpInput right = {MESH_DOMAIN_Z, factorized_ids, factorized_arities, 1, 1, right_values, 2};
    const MeshNumberInput matrix[] = {NUMBER(one), NUMBER(two), NUMBER(three), NUMBER(four)};
    const MeshKroneckerInput kronecker = {MESH_DOMAIN_Z, factorized_ids, factorized_ids,
                                         factorized_arities, factorized_arities, 1, 1, matrix, 4};
    MeshValue *result = NULL;
    assert(example_kronecker_apply(ctx, &kronecker, &right, NULL, &result) == MESH_OK);
    expect_function_point(ctx, result, 0, 5 + 2 * 7);
    expect_function_point(ctx, result, 1, 3 * 5 + 4 * 7);
    mesh_value_release(result);
}

static void check_tensor_train_contract(MeshContext *ctx)
{
    const uint32_t one = 1, two = 2, three = 3, four = 4, five = 5;
    const MeshNumberInput zero = {0};
    const MeshNumberInput train[] = {NUMBER(one), zero, zero, NUMBER(one), NUMBER(two), NUMBER(three), NUMBER(four), NUMBER(five)};
    const MeshNumberInput terms[] = {NUMBER(one), NUMBER(two), NUMBER(one), NUMBER(one)};
    const uint64_t rank_two[] = {1, 2, 1}, rank_one[] = {1, 1, 1};
    const MeshTtInput full = {MESH_DOMAIN_Z, factorized_ids, factorized_arities, rank_two, 2, train, 8};
    const MeshTtInput separated = {MESH_DOMAIN_Z, factorized_ids, factorized_arities, rank_one, 2, terms, 4};
    MeshValue *result = NULL;
    assert(example_tensor_train_contract(ctx, &full, &separated, NULL, &result) == MESH_OK);
    expect_integer(ctx, result, 2 + 3 + 2 * 4 + 2 * 5);
    mesh_value_release(result);
}

static void check_mpo_apply(MeshContext *ctx)
{
    const uint32_t one = 1, two = 2, three = 3, four = 4, five = 5, seven = 7;
    const MeshNumberInput right_values[] = {NUMBER(five), NUMBER(seven)};
    const MeshNumberInput matrix[] = {NUMBER(one), NUMBER(two), NUMBER(three), NUMBER(four)};
    const uint64_t rank_one[] = {1, 1};
    const MeshMpoInput mpo = {MESH_DOMAIN_Z, factorized_ids, factorized_ids,
                              factorized_arities, factorized_arities, rank_one, 1, matrix, 4};
    const MeshTtInput single_train = {MESH_DOMAIN_Z, factorized_ids, factorized_arities, rank_one, 1, right_values, 2};
    MeshValue *result = NULL;
    assert(example_mpo_apply(ctx, &mpo, &single_train, NULL, &result) == MESH_OK);
    expect_function_point(ctx, result, 0, 5 + 2 * 7);
    expect_function_point(ctx, result, 1, 3 * 5 + 4 * 7);
    mesh_value_release(result);
}

static void check_csr_apply(MeshContext *ctx)
{
    const uint32_t one = 1, two = 2, four = 4, five = 5, six = 6;
    const MeshNumberInput negative_one = {.numerator = {-1, 1, &one}};
    const size_t offsets[] = {0, 2, 3}, columns[] = {0, 2, 1};
    const MeshNumberInput nonzeros[] = {NUMBER(one), NUMBER(two), negative_one};
    const MeshCsrInput csr = {MESH_DOMAIN_Z, 2, 3, 3, offsets, columns, 3, 3, nonzeros, 3};
    const MeshNumberInput dense[] = {NUMBER(four), NUMBER(five), NUMBER(six)};
    const MeshNumericVectorInput vector = {MESH_DOMAIN_Z, 3, NULL, dense};
    MeshValue *result = NULL;
    assert(example_csr_apply(ctx, &csr, &vector, NULL, &result) == MESH_OK);
    expect_vector_pair(ctx, result, 4 + 2 * 6, -5);
    mesh_value_release(result);
}

static void check_tridiagonal_solve(MeshContext *ctx)
{
    const uint32_t one = 1, two = 2;
    const MeshNumberInput zero = {0};
    const MeshNumberInput negative_one = {.numerator = {-1, 1, &one}};
    const MeshNumberInput bands[] = {zero, NUMBER(two), negative_one, negative_one, NUMBER(two), zero};
    const MeshNumberInput ones[] = {NUMBER(one), NUMBER(one)};
    const MeshBandedInput banded = {MESH_DOMAIN_Q, 2, 1, 1, bands, 6};
    const MeshNumericVectorInput rhs = {MESH_DOMAIN_Q, 2, NULL, ones};
    MeshValue *result = NULL;
    assert(example_tridiagonal_solve(ctx, &banded, &rhs, NULL, &result) == MESH_OK);
    expect_vector_pair(ctx, result, 1, 1);
    mesh_value_release(result);
}

static void check_recurrence_term(MeshContext *ctx)
{
    const int64_t coefficients[] = {1, 1}, initial[] = {0, 1};
    const MeshRecurrenceI64Input fibonacci = {2, coefficients, initial};
    MeshValue *result = NULL;
    assert(example_recurrence_term(ctx, &fibonacci, 10, NULL, &result) == MESH_OK);
    int64_t f0 = initial[0], f1 = initial[1];
    for (unsigned i = 0; i < 10; ++i) {
        int64_t next = f0 + f1;
        f0 = f1;
        f1 = next;
    }
    expect_integer(ctx, result, f0);
    mesh_value_release(result);
}

static void check_automaton_total(MeshContext *ctx)
{
    const size_t transitions[] = {0, 1, 1, 0};
    const uint8_t accepts[] = {1, 0};
    const MeshDeterministicAutomatonInput parity = {2, 2, 0, transitions, accepts};
    MeshValue *result = NULL;
    assert(example_automaton_total(ctx, &parity, 5, NULL, &result) == MESH_OK);
    int64_t total = 0;
    for (uint64_t word = 0; word < 32; ++word) {
        unsigned p = 0;
        for (uint64_t bits = word; bits; bits >>= 1)
            p ^= bits & 1;
        total += p == 0;
    }
    expect_integer(ctx, result, total);
    mesh_value_release(result);
}

static void check_factor_graph_sum(MeshContext *ctx)
{
    const uint32_t one = 1, two = 2, three = 3, four = 4;
    const MeshNumberInput joint[] = {NUMBER(one), NUMBER(two), NUMBER(three), NUMBER(four)};
    const MeshNumberInput marginal[] = {NUMBER(two), NUMBER(one)};
    const MeshFactorInput factors[] = {{3, 4, joint}, {2, 2, marginal}};
    const size_t shapes[] = {2, 2}, order[] = {1, 0};
    const MeshFactorGraphInput graph = {MESH_DOMAIN_NAT, 2, 2, 2, factorized_ids, shapes, order, factors};
    MeshValue *result = NULL;
    assert(example_factor_graph_sum(ctx, &graph, NULL, &result) == MESH_OK);
    expect_integer(ctx, result, 1 * 2 + 2 * 1 + 3 * 2 + 4 * 1);
    mesh_value_release(result);
}
