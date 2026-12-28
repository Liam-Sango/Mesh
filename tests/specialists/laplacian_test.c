#include <mesh/formats/laplacian.h>
#include <mesh/formats/vector.h>

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define POTENTIAL "S75.network.potential.v1"
#define ENERGY "S75.network.energy.v1"
#define RESISTANCE "S75.network.resistance.v1"

static MeshNumberInput integer(int sign, const uint32_t *limb)
{
    return (MeshNumberInput){.numerator = {sign, 1, limb}};
}

static void observe(MeshContext *ctx, MeshValue *net, MeshValue *b, const char *pin,
                    size_t u, size_t v, MeshApiStatus expected, const char *answer)
{
    MeshAttr attrs[] = {{b ? "vertex" : "source", MESH_ATTR_U64, {.u64 = u}},
                        {"sink", MESH_ATTR_U64, {.u64 = v}}};
    const MeshRequest req = !b ? (MeshRequest){"network.resistance", attrs, 2}
                            : !strcmp(pin, ENERGY) ? (MeshRequest){"network.energy", NULL, 0}
                            : (MeshRequest){"network.potential", attrs, 1};
    const MeshValue *args[] = {net, b};
    MeshValue *out = net;
    size_t live = mesh_context_usage(ctx).live_bytes;
    assert(mesh_call_specialist(ctx, pin, &req, args, b ? 2 : 1, NULL, &out) == expected);
    if (expected == MESH_OK) {
        MeshBlob text = {0};
        assert(mesh_value_export(ctx, out, "text/canonical", NULL, 0, &text) == MESH_OK);
        assert(!strcmp(text.data, answer));
        mesh_blob_release(ctx, &text);
        mesh_value_release(out);
    } else {
        assert(out == net);
    }
    assert(mesh_context_usage(ctx).live_bytes == live);
}

int main(void)
{
    MeshContext *ctx = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    const uint32_t one = 1, two = 2;
    size_t from[] = {1, 2, 0}, to[] = {0, 1, 1};
    MeshNumberInput weights[] = {integer(1, &one), integer(1, &one), integer(1, &one)};
    MeshLaplacianInput graph = {3, 3, 0, from, to, weights};
    MeshNumberInput entries[3] = {0};
    entries[0] = integer(1, &two);
    entries[2] = integer(-1, &two);
    MeshNumericVectorInput load = {MESH_DOMAIN_Q, 3, NULL, entries};
    MeshValue *b = NULL, *bad = NULL;
    assert(mesh_value_import(ctx, "vector.number@1", &load, sizeof load, &b) == MESH_OK);
    entries[2] = integer(-1, &one);
    assert(mesh_value_import(ctx, "vector.number@1", &load, sizeof load, &bad) == MESH_OK);

    /* Conductances 1+1 and 1 in series give drops 1 and 2 at current 2.
     * Grounding a different vertex shifts all potentials equally. */
    const char *potentials[][3] = {{"0", "-1", "-3"}, {"1", "0", "-2"}, {"3", "2", "0"}};
    MeshValue *net = NULL;
    for (size_t i = 0; i < 3; ++i) {
        graph.anchor = i;
        assert(mesh_value_import(ctx, "linear.laplacian@1", &graph, sizeof graph, &net) == MESH_OK);
        for (size_t j = 0; j < 3; ++j)
            observe(ctx, net, b, POTENTIAL, j, 0, MESH_OK, potentials[i][j]);
        observe(ctx, net, b, ENERGY, 0, 0, MESH_OK, "6");
        observe(ctx, net, NULL, RESISTANCE, 2, 0, MESH_OK, "3/2");
        observe(ctx, net, NULL, RESISTANCE, 1, 1, MESH_OK, "0");
        observe(ctx, net, NULL, RESISTANCE, 0, 3, MESH_RANGE, NULL);
        observe(ctx, net, bad, ENERGY, 0, 0, MESH_INVALID, NULL);
        mesh_value_release(net);
        net = NULL;
    }
    /* A triangle with half-unit conductance on one side gives two
     * parallel paths of resistance 2 between its endpoints. */
    to[2] = 2;
    weights[2].denominator = (MeshIntegerInput){1, 1, &two};
    assert(mesh_value_import(ctx, "linear.laplacian@1", &graph, sizeof graph, &net) == MESH_OK);
    observe(ctx, net, NULL, RESISTANCE, 0, 2, MESH_OK, "1");
    mesh_value_release(net);
    net = NULL;
    weights[2].numerator.sign = -1;
    assert(mesh_value_import(ctx, "linear.laplacian@1", &graph, sizeof graph, &net) == MESH_INVALID);
    graph.edges = 1;
    assert(mesh_value_import(ctx, "linear.laplacian@1", &graph, sizeof graph, &net) == MESH_GUARANTEE);
    graph.anchor = 3;
    assert(mesh_value_import(ctx, "linear.laplacian@1", &graph, sizeof graph, &net) == MESH_INVALID);
    assert(!net);
    mesh_value_release(b);
    mesh_value_release(bad);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    puts("registration_oracle " POTENTIAL " inputs=4,4 domain=4 case=reference-shift checks=9");
    puts("registration_oracle " ENERGY " inputs=4,4 domain=4 case=power-balance checks=3");
    puts("registration_oracle " RESISTANCE " inputs=4 domain=4 case=series-and-parallel checks=7");
    return 0;
}
