#include "../common/example.h"
#include <mesh/formats/vector.h>

int main(void)
{
    /* Stack a 2x1 dense column beside a 2x2 rank-one leaf. Add a
     * dense bottom row to form [[1,2,6],[3,-1,-3],[2,0,1]]. */
    const uint32_t one = 1, two = 2, three = 3;
    const MeshNumberInput zero = {0}, minus_one = {.numerator = {-1, 1, &one}};
    const MeshNumberInput column[] = {EX_NUMBER(one), EX_NUMBER(three)};
    const MeshNumberInput left_factor[] = {EX_NUMBER(two), minus_one};
    const MeshNumberInput right_factor[] = {EX_NUMBER(one), EX_NUMBER(three)};
    const MeshNumberInput row[] = {EX_NUMBER(two), zero, EX_NUMBER(one)};
    const MeshNumberInput source[] = {EX_NUMBER(one), EX_NUMBER(two), minus_one};
    /* Columns e1 and e3 in row-major order. */
    const MeshNumberInput basis[] = {EX_NUMBER(one), zero, zero, zero, zero, EX_NUMBER(one)};
    const MeshNumericVectorInput column_input = {MESH_DOMAIN_Q, 2, NULL, column};
    const MeshNumericVectorInput left_input = {MESH_DOMAIN_Q, 2, NULL, left_factor};
    const MeshNumericVectorInput right_input = {MESH_DOMAIN_Q, 2, NULL, right_factor};
    const MeshNumericVectorInput row_input = {MESH_DOMAIN_Q, 3, NULL, row};
    const MeshNumericVectorInput source_input = {MESH_DOMAIN_Q, 3, NULL, source};
    const MeshNumericVectorInput basis_input = {MESH_DOMAIN_Q, 6, NULL, basis};
    const MeshAttr single_column = {"cols", MESH_ATTR_U64, {.u64 = 1}};
    const MeshAttr three_columns = {"cols", MESH_ATTR_U64, {.u64 = 3}};
    const MeshAttr rank = {"rank", MESH_ATTR_U64, {.u64 = 1}};
    const MeshAttr rows = {"rows", MESH_ATTR_U64, {.u64 = 3}};
    MeshContext *ctx = NULL;
    MeshValue *col = NULL, *u = NULL, *v = NULL, *row_vector = NULL, *x = NULL, *q = NULL;
    MeshValue *left = NULL, *right = NULL, *top = NULL, *bottom = NULL, *matrix = NULL;
    MeshValue *product = NULL, *projected = NULL, *residual = NULL;
    MeshApiStatus status;

    EX_TRY(mesh_context_create(NULL, &ctx));
    EX_TRY(mesh_value_import(ctx, "vector.number@1", &column_input, sizeof column_input, &col));
    EX_TRY(mesh_value_import(ctx, "vector.number@1", &left_input, sizeof left_input, &u));
    EX_TRY(mesh_value_import(ctx, "vector.number@1", &right_input, sizeof right_input, &v));
    EX_TRY(mesh_value_import(ctx, "vector.number@1", &row_input, sizeof row_input, &row_vector));
    EX_TRY(mesh_value_import(ctx, "vector.number@1", &source_input, sizeof source_input, &x));
    EX_TRY(mesh_value_import(ctx, "vector.number@1", &basis_input, sizeof basis_input, &q));
    EX_TRY(example_call(ctx, "hmatrix.dense", &single_column, 1, (const MeshValue *[]){col}, 1, &left));
    EX_TRY(example_call(ctx, "hmatrix.factor", &rank, 1, (const MeshValue *[]){u, v}, 2, &right));
    EX_TRY(example_call(ctx, "hmatrix.hstack", NULL, 0, (const MeshValue *[]){left, right}, 2, &top));
    EX_TRY(example_call(ctx, "hmatrix.dense", &three_columns, 1, (const MeshValue *[]){row_vector}, 1, &bottom));
    EX_TRY(example_call(ctx, "hmatrix.vstack", NULL, 0, (const MeshValue *[]){top, bottom}, 2, &matrix));
    EX_TRY(example_call(ctx, "hmatrix.matvec", NULL, 0, (const MeshValue *[]){matrix, x}, 2, &product));

    /* Treat the result as a one-column matrix for the projection. */
    EX_TRY(example_call(ctx, "projection.apply", &rows, 1, (const MeshValue *[]){q, product}, 2, &projected));
    EX_TRY(example_call(ctx, "projection.residual", &rows, 1, (const MeshValue *[]){q, product}, 2, &residual));

    const char *full[] = {"-1", "4", "1"};
    const char *retained[] = {"-1", "0", "1"};
    for (size_t i = 0; i < sizeof full / sizeof full[0]; ++i) {
        EX_TRY(example_expect_entry(ctx, product, i, full[i]));
        EX_TRY(example_expect_entry(ctx, projected, i, retained[i]));
    }
    EX_TRY(example_expect_text(ctx, residual, "16"));
    puts("The block product is (-1,4,1). Dropping coordinate 2 leaves squared residual 16.");

cleanup:
    mesh_value_release(residual);
    mesh_value_release(projected);
    mesh_value_release(product);
    mesh_value_release(matrix);
    mesh_value_release(bottom);
    mesh_value_release(top);
    mesh_value_release(right);
    mesh_value_release(left);
    mesh_value_release(q);
    mesh_value_release(x);
    mesh_value_release(row_vector);
    mesh_value_release(v);
    mesh_value_release(u);
    mesh_value_release(col);
    return example_finish(ctx, status);
}
