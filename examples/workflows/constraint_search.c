#include <mesh/adapters/int.h>
#include <mesh/formats/structured_discrete.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int matches_output(const uint64_t point[4])
{
    return (point[0] ^ point[1]) == 1 && point[2] == 0;
}

/* The free variables must be bits too. Copy out of the byte buffer
 * without assuming native integer alignment. */
static int valid_witness(const MeshBlob *bits, size_t count)
{
    uint64_t point[128];
    if ((count != 4 && count != 128) || bits->size != count * sizeof *point)
        return 0;
    memcpy(point, bits->data, bits->size);
    for (size_t i = 0; i < count; ++i)
        if (point[i] > 1)
            return 0;
    return count == 4 ? matches_output(point) : point[0] == 1;
}

static int bdd_search(MeshContext *ctx, const uint64_t axes[4], unsigned expected)
{
    /* The output is (x0 XOR x1, x2). The search target is (1, 0), so we
     * intersect the decision diagrams for the two output conditions. */
    const MeshBddNode parity_nodes[] = {{1, 0, 1}, {1, 1, 0}, {0, 2, 3}};
    const MeshBddNode zero_node = {2, 1, 0};
    const MeshBddInput parity = {4, 3, 4, axes, parity_nodes}, zero = {4, 1, 2, axes, &zero_node};
    MeshValue *first = NULL, *second = NULL, *accepted = NULL, *count = NULL, *witness = NULL;
    MeshBlob bits = {0};
    MeshApiStatus status = mesh_value_import(ctx, "bool.robdd@1", &parity, sizeof parity, &first);
    if (status == MESH_OK)
        status = mesh_value_import(ctx, "bool.robdd@1", &zero, sizeof zero, &second);
    if (status == MESH_OK) {
        const MeshRequest intersect = {.operation_id = "predicate.and"};
        const MeshValue *predicates[] = {first, second};
        status = mesh_call(ctx, &intersect, predicates, 2, NULL, &accepted);
    }
    int valid = 1;
    for (unsigned x = 0; x < 16 && status == MESH_OK; ++x) {
        const uint64_t point[] = {x & 1u, (x >> 1) & 1u, (x >> 2) & 1u, (x >> 3) & 1u};
        const MeshAttr input = {.key = "input", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {point, 4}};
        const MeshRequest evaluate = {"function.evaluate", &input, 1};
        const MeshValue *args[] = {accepted};
        MeshValue *entry = NULL;
        int64_t result = 0;
        status = mesh_call(ctx, &evaluate, args, 1, NULL, &entry);
        if (status == MESH_OK)
            status = mesh_value_get_i64(ctx, entry, &result);
        if (status == MESH_OK && result != matches_output(point))
            valid = 0;
        mesh_value_release(entry);
    }
    int64_t total = 0;
    if (status == MESH_OK)
        status = mesh_int_count(ctx, accepted, NULL, &count);
    if (status == MESH_OK)
        status = mesh_value_get_i64(ctx, count, &total);
    if (status == MESH_OK)
        status = mesh_int_witness(ctx, accepted, NULL, &witness);
    if (status == MESH_OK)
        status = mesh_value_export(ctx, witness, "array/row-major-u64", NULL, 0, &bits);
    const int ok = status == MESH_OK && valid && total == expected && valid_witness(&bits, 4);
    if (ok)
        printf("BDD search: %lld solutions and valid witness (16 assignments checked)\n", (long long)total);
    else
        fprintf(stderr, "BDD search failed: %s\n", status == MESH_OK ? "dense oracle mismatch" : mesh_status_string(status));
    mesh_blob_release(ctx, &bits);
    mesh_value_release(witness);
    mesh_value_release(count);
    mesh_value_release(accepted);
    mesh_value_release(second);
    mesh_value_release(first);
    return ok;
}

static int large_search(void);
int main(void)
{
    const uint64_t vars[] = {0, 1, 2, 3}, equations[] = {4, 5}, matrix[] = {3, 4}, rhs[] = {1};
    const MeshConstraintsInput model = {2, 4, vars, equations, matrix, rhs};
    MeshContext *c = NULL;
    MeshValue *v = NULL, *count = NULL, *witness = NULL;
    MeshBlob bits = {0};
    int64_t n = 0;
    unsigned brute = 0;
    MeshApiStatus s = mesh_context_create(NULL, &c);
    if (s == MESH_OK)
        s = mesh_int_constraints(c, &model, &v);
    if (s == MESH_OK)
        s = mesh_int_count(c, v, NULL, &count);
    if (s == MESH_OK)
        s = mesh_value_get_i64(c, count, &n);
    if (s == MESH_OK)
        s = mesh_int_witness(c, v, NULL, &witness);
    if (s == MESH_OK)
        s = mesh_value_export(c, witness, "array/row-major-u64", NULL, 0, &bits);
    for (unsigned i = 0; i < 16; ++i)
        if ((((i >> 0) ^ (i >> 1)) & 1) && !((i >> 2) & 1))
            ++brute;
    int ok = s == MESH_OK && n == brute && valid_witness(&bits, 4);
    if (ok)
        printf("solutions = %lld (checked by enumeration)\n", (long long)n);
    else
        fprintf(stderr, "search failed: %s\n", s == MESH_OK ? "reference mismatch" : mesh_status_string(s));
    mesh_blob_release(c, &bits);
    mesh_value_release(witness);
    mesh_value_release(count);
    mesh_value_release(v);
    if (ok)
        ok = bdd_search(c, vars, brute);
    if (c && mesh_context_destroy(c) != MESH_OK)
        ok = 0;
    return ok && large_search() ? EXIT_SUCCESS : EXIT_FAILURE;
}

static int large_search(void)
{
    uint64_t variables[128], matrix[2] = {1, 0}, equation = 128, rhs = 1;
    for (size_t i = 0; i < 128; i++)
        variables[i] = i;
    const MeshConstraintsInput model = {1, 128, variables, &equation, matrix, &rhs};
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = 600000000;
    MeshContext *c = NULL;
    MeshValue *v = NULL, *count = NULL, *witness = NULL;
    MeshBlob text = {0}, bits = {0};
    MeshApiStatus s = mesh_context_create(&cfg, &c);
    if (s == MESH_OK)
        s = mesh_int_constraints(c, &model, &v);
    if (s == MESH_OK)
        s = mesh_int_count(c, v, NULL, &count);
    if (s == MESH_OK)
        s = mesh_value_export(c, count, "text/canonical", NULL, 0, &text);
    if (s == MESH_OK)
        s = mesh_int_witness(c, v, NULL, &witness);
    if (s == MESH_OK)
        s = mesh_value_export(c, witness, "array/row-major-u64", NULL, 0, &bits);
    /* Exactly half of all 128-bit assignments have bit zero set. */
    const char expected[] = "1*2^127";
    int ok = s == MESH_OK && text.size == sizeof expected - 1 &&
             !memcmp(text.data, expected, text.size) && valid_witness(&bits, 128);
    if (!ok)
        fprintf(stderr, "large search: %s\n", s == MESH_OK ? "reference mismatch" : mesh_status_string(s));
    if (ok)
        puts("128-bit search: 2^127 solutions and valid witness");
    mesh_blob_release(c, &bits);
    mesh_blob_release(c, &text);
    mesh_value_release(witness);
    mesh_value_release(count);
    mesh_value_release(v);
    if (c && mesh_context_destroy(c) != MESH_OK)
        ok = 0;
    return ok;
}
