#include <mesh/formats/discrete.h>
#include <mesh/formats/legacy.h>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static MeshValue *call_id(MeshContext *ctx, const char *id, const char *op, MeshValue *const *inputs,
                          size_t n, const MeshAttr *attr)
{
    MeshRequest req = {op, attr, attr ? 1 : 0};
    MeshValue *out = NULL;
    assert(mesh_call_specialist(ctx, id, &req, (const MeshValue *const *)inputs, n, NULL, &out) == MESH_OK);
    return out;
}
static MeshValue *call(MeshContext *ctx, const char *op, MeshValue *const *inputs, size_t n,
                       const MeshAttr *attr)
{
    return call_id(ctx, "S09", op, inputs, n, attr);
}

#include "discrete/affine_bridge.inc"
#include "discrete/registration.inc"
#include "discrete/packed_counts.inc"
#include "discrete/refusals_and_faults.inc"
#include "discrete/products.inc"

int main(void)
{
    check_product_count_bounds();
    default_budget_rectangular_eval();
    default_budget_packed_counts();
    unary_registration_oracles();
    affine_rectangular_oracles();
    rectangular_constraint_oracles();
    packed_constraint_oracle();
    wide_packed_projection_oracle();
    wide_packed_affine_compose();
    wide_control_oracles();
    mixed_product_oracles();
    control_output_caps();
    product_output_caps();
    discrete_malformed_and_foreign();
    discrete_registration_resources();
    discrete_export_limits();
    check_general_product_indicator();
    check_mixed_product_indicator();
    test_unary_affine_bridge();
    test_packed_unary_affine();
    test_legacy_control_bridge_limits();
    MeshConfig config = mesh_config_default();
    config.budget.work_units = 1000000000;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    uint64_t ids[] = {0, 1, 2};
    uint8_t tables[] = {2, 3, 1};
    MeshUnaryInput unary_input = {3, ids, tables};
    MeshValue *unary = NULL;
    assert(mesh_value_import(ctx, "bool.unary_product@1", &unary_input, sizeof unary_input, &unary) == MESH_OK);
    MeshValue *count = call(ctx, "map.image_count", &unary, 1, NULL);
    int64_t x = -1;
    assert(mesh_value_get_i64(ctx, count, &x) == MESH_OK && x == 4);
    mesh_value_release(count);
    uint64_t target[] = {0, 1, 1};
    MeshAttr a = {.key = "target", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {target, 3}};
    count = call(ctx, "map.preimage_count", &unary, 1, &a);
    assert(mesh_value_get_i64(ctx, count, &x) == MESH_OK && x == 2);
    mesh_value_release(count);
    target[1] = 0;
    count = call(ctx, "map.preimage_count", &unary, 1, &a);
    assert(mesh_value_get_i64(ctx, count, &x) == MESH_OK && x == 0);
    mesh_value_release(count);
    MeshValue *args[] = {unary, unary};
    MeshValue *composed = call(ctx, "map.compose", args, 2, NULL);
    count = call(ctx, "map.image_count", &composed, 1, NULL);
    assert(mesh_value_get_i64(ctx, count, &x) == MESH_OK && x == 4);
    mesh_value_release(count);
    mesh_value_release(composed);
    mesh_value_release(unary);
    uint8_t bad[] = {2, 4, 1};
    unary_input.tables = bad;
    unary = NULL;
    assert(mesh_value_import(ctx, "bool.unary_product@1", &unary_input, sizeof unary_input, &unary) == MESH_INVALID &&
           unary == NULL);
    uint64_t inids[] = {10, 11, 12}, outids[] = {20, 21}, matrix[] = {3, 4}, bias[] = {2};
    MeshAffineGF2Input affine = {2, 3, inids, outids, matrix, bias};
    MeshValue *av = NULL;
    assert(mesh_value_import(ctx, "bool.affine@1", &affine, sizeof affine, &av) == MESH_OK);
    count = call_id(ctx, "S10", "map.image_count", &av, 1, NULL);
    assert(mesh_value_get_i64(ctx, count, &x) == MESH_OK && x == 4);
    mesh_value_release(count);
    uint64_t y[] = {1, 0};
    MeshAttr at = {.key = "target", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {y, 2}};
    count = call_id(ctx, "S10", "map.preimage_count", &av, 1, &at);
    assert(mesh_value_get_i64(ctx, count, &x) == MESH_OK && x == 2);
    mesh_value_release(count);
    for (unsigned input = 0; input < 8; input++) {
        uint64_t coords[] = {input & 1, (input >> 1) & 1, (input >> 2) & 1};
        MeshAttr ia = {.key = "input", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {coords, 3}};
        MeshValue *ev = call_id(ctx, "S10", "map.evaluate", &av, 1, &ia);
        MeshBlob blob = {0};
        assert(mesh_value_export(ctx, ev, "array/row-major-u64", NULL, 0, &blob) == MESH_OK);
        const uint64_t *answer = blob.data;
        assert(answer[0] == (coords[0] ^ coords[1]) && answer[1] == (coords[2] ^ 1));
        mesh_blob_release(ctx, &blob);
        mesh_value_release(ev);
    }
    uint64_t innerrows[] = {1, 2, 3}, innerbias[] = {0};
    MeshAffineGF2Input ai = {3, 2, outids, inids, innerrows, innerbias};
    MeshValue *iv = NULL;
    assert(mesh_value_import(ctx, "bool.affine@1", &ai, sizeof ai, &iv) == MESH_OK);
    MeshValue *maps[] = {av, iv};
    MeshValue *composed_affine = call_id(ctx, "S10", "map.compose", maps, 2, NULL);
    for (unsigned input = 0; input < 4; input++) {
        uint64_t coords[] = {input & 1, (input >> 1) & 1};
        MeshAttr ia = {.key = "input", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {coords, 2}};
        MeshValue *ev = call_id(ctx, "S10", "map.evaluate", &composed_affine, 1, &ia);
        MeshBlob blob = {0};
        assert(mesh_value_export(ctx, ev, "array/row-major-u64", NULL, 0, &blob) == MESH_OK);
        const uint64_t *answer = blob.data;
        assert(answer[0] == (coords[0] ^ coords[1]) && answer[1] == (coords[0] ^ coords[1] ^ 1));
        mesh_blob_release(ctx, &blob);
        mesh_value_release(ev);
    }
    mesh_value_release(composed_affine);
    mesh_value_release(iv);
    mesh_value_release(av);
    /* Enumerate all 2x3 binary matrices and count distinct outputs directly. */
    for (unsigned packed = 0; packed < 64; packed++) {
        uint64_t rows[] = {packed & 7, (packed >> 3) & 7};
        affine.matrix = rows;
        affine.bias = bias;
        assert(mesh_value_import(ctx, "bool.affine@1", &affine, sizeof affine, &av) == MESH_OK);
        unsigned seen = 0;
        for (unsigned point = 0; point < 8; point++) {
            unsigned result = 2;
            for (unsigned i = 0; i < 2; i++) {
                unsigned parity = 0;
                for (unsigned j = 0; j < 3; j++)
                    parity ^= ((rows[i] >> j) & 1) & ((point >> j) & 1);
                result ^= parity << i;
            }
            seen |= 1u << result;
        }
        unsigned expected = 0;
        for (unsigned i = 0; i < 4; i++)
            expected += (seen >> i) & 1;
        count = call_id(ctx, "S10", "map.image_count", &av, 1, NULL);
        assert(mesh_value_get_i64(ctx, count, &x) == MESH_OK && x == (int64_t)expected);
        mesh_value_release(count);
        mesh_value_release(av);
    }
    uint64_t badpadding[] = {UINT64_C(8), 0};
    affine.matrix = badpadding;
    av = NULL;
    assert(mesh_value_import(ctx, "bool.affine@1", &affine, sizeof affine, &av) == MESH_INVALID &&
           av == NULL);
    uint64_t vars[] = {0, 1, 2, 3}, equations[] = {4, 5}, cmatrix[] = {3, 4}, rhs[] = {1};
    MeshConstraintsInput c = {2, 4, vars, equations, cmatrix, rhs};
    MeshValue *cv = NULL;
    assert(mesh_value_import(ctx, "bool.constraints@1", &c, sizeof c, &cv) == MESH_OK);
    count = call_id(ctx, "S11", "constraints.count", &cv, 1, NULL);
    assert(mesh_value_get_i64(ctx, count, &x) == MESH_OK && x == 4);
    mesh_value_release(count);
    MeshValue *witness_value = call_id(ctx, "S11", "constraints.witness", &cv, 1, NULL);
    MeshBlob witness_bits = {0};
    assert(mesh_value_export(ctx, witness_value, "array/row-major-u64", NULL, 0, &witness_bits) == MESH_OK);
    const uint64_t *wvals = witness_bits.data;
    assert((wvals[0] ^ wvals[1]) == 1 && wvals[2] == 0);
    mesh_blob_release(ctx, &witness_bits);
    mesh_value_release(witness_value);
    uint64_t retained[] = {0, 2};
    MeshAttr keep = {.key = "retain", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {retained, 2}};
    MeshValue *projected = call_id(ctx, "S11", "constraints.project", &cv, 1, &keep);
    count = call_id(ctx, "S11", "constraints.count", &projected, 1, NULL);
    assert(mesh_value_get_i64(ctx, count, &x) == MESH_OK && x == 2);
    mesh_value_release(count);
    mesh_value_release(projected);
    /* Check projections by enumerating assignments and distinct retained pairs. */
    for (unsigned mat = 0; mat < 64; mat++)
        for (unsigned bits = 0; bits < 4; bits++) {
            uint64_t smallrows[] = {mat & 7, (mat >> 3) & 7}, smallrhs[] = {bits}, smallvars[] = {0, 1, 2},
                     eqids[] = {0, 1};
            MeshConstraintsInput small = {2, 3, smallvars, eqids, smallrows, smallrhs};
            MeshValue *set = NULL;
            assert(mesh_value_import(ctx, "bool.constraints@1", &small, sizeof small, &set) == MESH_OK);
            uint64_t selected[] = {0, 2};
            MeshAttr attr = {.key = "retain", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {selected, 2}};
            MeshValue *p = call_id(ctx, "S11", "constraints.project", &set, 1, &attr);
            unsigned solutions = 0, projected_solutions = 0, solution_count = 0;
            for (unsigned point = 0; point < 8; point++) {
                bool good = true;
                for (unsigned i = 0; i < 2; i++) {
                    unsigned parity = 0;
                    for (unsigned j = 0; j < 3; j++)
                        parity ^= ((smallrows[i] >> j) & 1) & ((point >> j) & 1);
                    if (parity != ((bits >> i) & 1))
                        good = false;
                }
                if (good) {
                    solutions |= 1u << point;
                    projected_solutions |= 1u << ((point & 1) | ((point >> 1) & 2));
                    ++solution_count;
                }
            }
            count = call_id(ctx, "S11", "constraints.count", &set, 1, NULL);
            assert(mesh_value_get_i64(ctx, count, &x) == MESH_OK && x == (int64_t)solution_count);
            mesh_value_release(count);

            const MeshRequest witness_request = {.operation_id = "constraints.witness"};
            const MeshValue *witness_input[] = {set};
            MeshValue *chosen = NULL;
            const MeshApiStatus status = mesh_call(ctx, &witness_request, witness_input, 1, NULL, &chosen);
            if (solution_count) {
                assert(status == MESH_OK);
                MeshBlob blob = {0};
                assert(mesh_value_export(ctx, chosen, "array/row-major-u64", NULL, 0, &blob) == MESH_OK);
                assert(blob.size == 3 * sizeof(uint64_t));
                const uint64_t *assignment = blob.data;
                assert(assignment[0] < 2 && assignment[1] < 2 && assignment[2] < 2);
                const unsigned point = (unsigned)(assignment[0] | (assignment[1] << 1) | (assignment[2] << 2));
                assert(solutions & (1u << point));
                mesh_blob_release(ctx, &blob);
                mesh_value_release(chosen);
            } else {
                assert(status == MESH_RANGE && !chosen);
            }

            const uint64_t point_rows[] = {1, 2}, point_equations[] = {2, 3};
            for (uint64_t point = 0; point < 4; ++point) {
                MeshConstraintsInput singleton = {2, 2, selected, point_equations, point_rows, &point};
                MeshValue *fixed = NULL;
                assert(mesh_value_import(ctx, "bool.constraints@1", &singleton, sizeof singleton, &fixed) == MESH_OK);
                MeshValue *intersection_inputs[] = {p, fixed};
                MeshValue *fixed_projection = call_id(ctx, "S11", "constraints.intersect", intersection_inputs, 2, NULL);
                count = call_id(ctx, "S11", "constraints.count", &fixed_projection, 1, NULL);
                assert(mesh_value_get_i64(ctx, count, &x) == MESH_OK && x == ((projected_solutions >> point) & 1u));
                mesh_value_release(count);
                mesh_value_release(fixed_projection);
                mesh_value_release(fixed);
            }
            mesh_value_release(p);
            mesh_value_release(set);
        }
    uint64_t one[] = {1};
    uint64_t eq[] = {8};
    uint64_t row[] = {4};
    MeshConstraintsInput contradiction = {1, 4, vars, eq, row, one};
    MeshValue *cv2 = NULL;
    assert(mesh_value_import(ctx, "bool.constraints@1", &contradiction, sizeof contradiction, &cv2) ==
           MESH_OK);
    MeshValue *both[] = {cv, cv2};
    MeshValue *intersection = call_id(ctx, "S11", "constraints.intersect", both, 2, NULL);
    count = call_id(ctx, "S11", "constraints.count", &intersection, 1, NULL);
    assert(mesh_value_get_i64(ctx, count, &x) == MESH_OK && x == 0);
    mesh_value_release(count);
    mesh_value_release(intersection);
    mesh_value_release(cv2);
    mesh_value_release(cv);
    uint64_t cids[] = {0, 1, 2, 3, 4}, control[] = {1, 2}, masks[] = {0, 0, 0, 4};
    MeshControlXorInput cx = {5, 2, cids, control, masks};
    MeshValue *controlmap = NULL;
    assert(mesh_value_import(ctx, "bool.control_xor@1", &cx, sizeof cx, &controlmap) == MESH_OK);
    MeshValue *cc[] = {controlmap, controlmap};
    MeshValue *twice = call_id(ctx, "S12", "map.compose", cc, 2, NULL);
    for (unsigned v = 0; v < 32; v++) {
        uint64_t bits[5];
        for (unsigned j = 0; j < 5; j++)
            bits[j] = (v >> j) & 1;
        MeshAttr inputbits = {.key = "input", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {bits, 5}};
        MeshValue *z = call_id(ctx, "S12", "map.evaluate", &controlmap, 1, &inputbits);
        MeshBlob blob = {0};
        assert(mesh_value_export(ctx, z, "array/row-major-u64", NULL, 0, &blob) == MESH_OK &&
               blob.size == sizeof bits);
        const uint64_t *got = blob.data;
        for (unsigned j = 0; j < 5; j++)
            assert(got[j] == (bits[j] ^ ((j == 2 && (v & 3) == 3) ? 1u : 0u)));
        mesh_blob_release(ctx, &blob);
        mesh_value_release(z);
        z = call_id(ctx, "S12", "map.evaluate", &twice, 1, &inputbits);
        assert(mesh_value_export(ctx, z, "array/row-major-u64", NULL, 0, &blob) == MESH_OK);
        got = blob.data;
        for (unsigned j = 0; j < 5; j++)
            assert(got[j] == bits[j]);
        mesh_blob_release(ctx, &blob);
        mesh_value_release(z);
    }
    MeshValue *comparison_inputs[] = {controlmap, twice};
    MeshValue *cmp = call_id(ctx, "S12", "map.compare", comparison_inputs, 2, NULL), *child = NULL;
    assert(mesh_tuple_get(ctx, cmp, 0, &child) == MESH_OK);
    assert(mesh_value_get_i64(ctx, child, &x) == MESH_OK && x == 24);
    mesh_value_release(child);
    assert(mesh_tuple_get(ctx, cmp, 1, &child) == MESH_OK);
    assert(mesh_value_get_i64(ctx, child, &x) == MESH_OK && x == 8);
    mesh_value_release(child);
    assert(mesh_tuple_get(ctx, cmp, 2, &child) == MESH_OK);
    MeshBlob witness = {0};
    assert(mesh_value_export(ctx, child, "array/row-major-u64", NULL, 0, &witness) == MESH_OK);
    const uint64_t *wb = witness.data;
    assert(wb[0] == 1 && wb[1] == 1);
    mesh_blob_release(ctx, &witness);
    mesh_value_release(child);
    mesh_value_release(cmp);
    MeshValue *fused_inputs[] = {controlmap, controlmap, controlmap};
    MeshValue *fused = call_id(ctx, "S12", "map.compare_composed", fused_inputs, 3, NULL);
    assert(mesh_tuple_get(ctx, fused, 1, &child) == MESH_OK);
    assert(mesh_value_get_i64(ctx, child, &x) == MESH_OK && x == 8);
    mesh_value_release(child);
    mesh_value_release(fused);
    uint64_t rid[] = {0}, row2[] = {4}, onebit[] = {1};
    MeshConstraintsInput all = {0, 5, cids, NULL, NULL, NULL}, output = {1, 5, cids, rid, row2, onebit};
    MeshValue *inset = NULL, *outset = NULL;
    assert(mesh_value_import(ctx, "bool.constraints@1", &all, sizeof all, &inset) == MESH_OK);
    assert(mesh_value_import(ctx, "bool.constraints@1", &output, sizeof output, &outset) == MESH_OK);
    MeshValue *triple[] = {controlmap, inset, outset};
    count = call_id(ctx, "S12", "map.count_constraints", triple, 3, NULL);
    assert(mesh_value_get_i64(ctx, count, &x) == MESH_OK && x == 16);
    mesh_value_release(count);
    mesh_value_release(inset);
    mesh_value_release(outset);
    mesh_value_release(twice);
    mesh_value_release(controlmap);
    MeshNonlinearMap legacy = {{0}};
    legacy.mask[3] = 4;
    MeshValue *oldmap = NULL;
    assert(mesh_value_import(ctx, "legacy.nonlinear_map@1", &legacy, sizeof legacy, &oldmap) == MESH_OK);
    MeshAttr width = {.key = "bits", .kind = MESH_ATTR_U64, .as.u64 = 5};
    MeshValue *bridged = call_id(ctx, "S12", "convert.control_xor", &oldmap, 1, &width);
    for (unsigned v = 0; v < 32; v++) {
        uint64_t bits[5];
        for (unsigned j = 0; j < 5; j++)
            bits[j] = (v >> j) & 1;
        MeshAttr inputbits = {.key = "input", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {bits, 5}};
        MeshValue *z = call_id(ctx, "S12", "map.evaluate", &bridged, 1, &inputbits);
        MeshBlob blob = {0};
        assert(mesh_value_export(ctx, z, "array/row-major-u64", NULL, 0, &blob) == MESH_OK);
        const uint64_t *got = blob.data;
        unsigned context = ((v & 1) ^ ((v >> 4) & 1)) | (v & 14);
        for (unsigned j = 0; j < 5; j++)
            assert(got[j] == (bits[j] ^ ((context == 3 && j == 2) ? 1u : 0u)));
        mesh_blob_release(ctx, &blob);
        mesh_value_release(z);
    }
    mesh_value_release(bridged);
    mesh_value_release(oldmap);
    uint64_t aids[] = {0, 1, 2}, arity[] = {2, 2, 2}, vals[] = {0, 1, 1, 0, 1};
    size_t offsets[] = {0, 2, 3, 5};
    MeshProductSetInput product = {3, aids, arity, offsets, vals};
    MeshValue *sv = NULL;
    assert(mesh_value_import(ctx, "set.product@1", &product, sizeof product, &sv) == MESH_OK);
    count = call_id(ctx, "S13", "set.count", &sv, 1, NULL);
    assert(mesh_value_get_i64(ctx, count, &x) == MESH_OK && x == 4);
    mesh_value_release(count);
    uint64_t point[] = {1, 1, 0};
    MeshAttr pa = {.key = "point", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {point, 3}};
    count = call_id(ctx, "S13", "set.contains", &sv, 1, &pa);
    assert(mesh_value_get_i64(ctx, count, &x) == MESH_OK && x == 1);
    mesh_value_release(count);
    MeshValue *indicator = call_id(ctx, "S13", "convert.indicator", &sv, 1, NULL);
    for (unsigned v = 0; v < 8; v++) {
        uint64_t coordinates[] = {v & 1, (v >> 1) & 1, (v >> 2) & 1};
        MeshAttr indices = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {coordinates, 3}};
        MeshValue *answer = call_id(ctx, "S15", "function.evaluate", &indicator, 1, &indices);
        assert(mesh_value_get_i64(ctx, answer, &x) == MESH_OK && x == (int64_t)coordinates[1]);
        mesh_value_release(answer);
    }
    mesh_value_release(indicator);
    uint64_t images[] = {1, 1, 1, 0, 0};
    MeshAttr mapping = {.key = "images", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {images, 5}};
    MeshValue *mapped = call_id(ctx, "S13", "set.map_coordinatewise", &sv, 1, &mapping);
    count = call_id(ctx, "S13", "set.count", &mapped, 1, NULL);
    assert(mesh_value_get_i64(ctx, count, &x) == MESH_OK && x == 1);
    mesh_value_release(count);
    mesh_value_release(mapped);
    uint64_t vals2[] = {0, 1, 1};
    size_t off2[] = {0, 1, 2, 3};
    MeshProductSetInput product2 = {3, aids, arity, off2, vals2};
    MeshValue *sv2 = NULL;
    assert(mesh_value_import(ctx, "set.product@1", &product2, sizeof product2, &sv2) == MESH_OK);
    MeshValue *sets[] = {sv, sv2};
    MeshValue *si = call_id(ctx, "S13", "set.intersect", sets, 2, NULL);
    count = call_id(ctx, "S13", "set.count", &si, 1, NULL);
    assert(mesh_value_get_i64(ctx, count, &x) == MESH_OK && x == 1);
    mesh_value_release(count);
    mesh_value_release(si);
    mesh_value_release(sv2);
    mesh_value_release(sv);
    uint32_t one_limb = 1;
    MeshNumberInput entries[4] = {0};
    for (unsigned i = 0; i < 4; i++)
        entries[i].numerator = (MeshIntegerInput){1, 1, &one_limb};
    uint64_t stateids[] = {0, 1};
    MeshRelationInput rel = {MESH_DOMAIN_NAT, 2, 2, stateids, stateids, entries};
    MeshValue *rv = NULL;
    assert(mesh_value_import(ctx, "relation.chain@1", &rel, sizeof rel, &rv) == MESH_OK);
    MeshValue *relation_pair[] = {rv, rv};
    MeshValue *composed_relation = call_id(ctx, "S14", "relation.compose", relation_pair, 2, NULL);
    mesh_value_release(composed_relation);
    MeshAttr power = {.key = "power", .kind = MESH_ATTR_U64, .as.u64 = 2};
    MeshValue *square = call_id(ctx, "S14", "relation.power", &rv, 1, &power);
    MeshValue *full = call_id(ctx, "S14", "relation.endpoint", &square, 1, NULL);
    MeshValueInfo full_info;
    assert(mesh_value_describe(full, &full_info) == MESH_OK &&
           strcmp(full_info.format_id, "relation.chain@1") == 0);
    mesh_value_release(full);
    MeshAttr pos[] = {{.key = "row", .kind = MESH_ATTR_U64, .as.u64 = 0},
                      {.key = "col", .kind = MESH_ATTR_U64, .as.u64 = 1}};
    MeshRequest endpoint = {"relation.endpoint", pos, 2};
    MeshValue *entry = NULL;
    assert(mesh_call_specialist(ctx, "S14", &endpoint, (const MeshValue *const *)&square, 1, NULL,
                                &entry) == MESH_OK);
    assert(mesh_value_get_i64(ctx, entry, &x) == MESH_OK && x == 2);
    mesh_value_release(entry);
    mesh_value_release(square);
    mesh_value_release(rv);
    rel.domain = MESH_DOMAIN_BOOL;
    assert(mesh_value_import(ctx, "relation.chain@1", &rel, sizeof rel, &rv) == MESH_OK);
    square = call_id(ctx, "S14", "relation.power", &rv, 1, &power);
    assert(mesh_call_specialist(ctx, "S14", &endpoint, (const MeshValue *const *)&square, 1, NULL,
                                &entry) == MESH_OK);
    assert(mesh_value_get_i64(ctx, entry, &x) == MESH_OK && x == 1);
    mesh_value_release(entry);
    mesh_value_release(square);
    mesh_value_release(rv);
    rel.domain = MESH_DOMAIN_NAT;
    assert(mesh_value_import(ctx, "relation.chain@1", &rel, sizeof rel, &rv) == MESH_OK);
    power.as.u64 = 0;
    square = call_id(ctx, "S14", "relation.power", &rv, 1, &power);
    assert(mesh_call_specialist(ctx, "S14", &endpoint, (const MeshValue *const *)&square, 1, NULL,
                                &entry) == MESH_OK);
    assert(mesh_value_get_i64(ctx, entry, &x) == MESH_OK && x == 0);
    mesh_value_release(entry);
    mesh_value_release(square);
    mesh_value_release(rv);
    uint32_t two_limb = 2;
    for (unsigned i = 0; i < 4; i++)
        entries[i].denominator = (MeshIntegerInput){1, 1, &two_limb};
    rel.domain = MESH_DOMAIN_Q;
    assert(mesh_value_import(ctx, "relation.chain@1", &rel, sizeof rel, &rv) == MESH_OK);
    power.as.u64 = 2;
    square = call_id(ctx, "S14", "relation.power", &rv, 1, &power);
    assert(mesh_call_specialist(ctx, "S14", &endpoint, (const MeshValue *const *)&square, 1, NULL,
                                &entry) == MESH_OK);
    MeshBlob fraction = {0};
    assert(mesh_value_export(ctx, entry, "text/canonical", NULL, 0, &fraction) == MESH_OK &&
           fraction.size == 3 && memcmp(fraction.data, "1/2", 3) == 0);
    mesh_blob_release(ctx, &fraction);
    mesh_value_release(entry);
    mesh_value_release(square);
    mesh_value_release(rv);
    MeshNumberInput costs[4] = {0};
    uint32_t three_limb = 3;
    costs[1].numerator = (MeshIntegerInput){1, 1, &three_limb};
    costs[2].positive_infinity = true;
    rel.entries = costs;
    rel.domain = MESH_DOMAIN_MINPLUS;
    assert(mesh_value_import(ctx, "relation.chain@1", &rel, sizeof rel, &rv) == MESH_OK);
    square = call_id(ctx, "S14", "relation.power", &rv, 1, &power);
    assert(mesh_call_specialist(ctx, "S14", &endpoint, (const MeshValue *const *)&square, 1, NULL,
                                &entry) == MESH_OK);
    assert(mesh_value_get_i64(ctx, entry, &x) == MESH_OK && x == 3);
    mesh_value_release(entry);
    mesh_value_release(square);
    mesh_value_release(rv);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    config = mesh_config_default();
    config.budget.max_context_bits = 1;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    controlmap = NULL;
    assert(mesh_value_import(ctx, "bool.control_xor@1", &cx, sizeof cx, &controlmap) == MESH_BUDGET &&
           controlmap == NULL);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    puts("g2 discrete: ok");
    return 0;
}
