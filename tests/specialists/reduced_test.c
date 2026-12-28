#include <mesh/formats/matrix.h>
#include <mesh/formats/vector.h>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>
#include <string.h>

static MeshValue *csr(MeshContext *ctx, size_t r, const size_t *rows, const size_t *cols,
                      const MeshNumberInput *values)
{
    const MeshCsrInput a = {MESH_DOMAIN_Q, 2, r, rows[2], rows, cols, 3, rows[2], values, rows[2]};
    MeshValue *v = NULL;
    assert(mesh_value_import(ctx, "linear.csr@1", &a, sizeof a, &v) == MESH_OK);
    return v;
}

static MeshValue *vector(MeshContext *ctx, size_t n, const MeshNumberInput *values, const uint64_t *ids)
{
    const MeshNumericVectorInput x = {MESH_DOMAIN_Q, n, ids, values};
    MeshValue *v = NULL;
    assert(mesh_value_import(ctx, "vector.number@1", &x, sizeof x, &v) == MESH_OK);
    return v;
}

static MeshValue *call(MeshContext *ctx, const char *pin, const char *op, MeshValue *a,
                       MeshValue *b, MeshValue *c, uint64_t steps, MeshApiStatus expected)
{
    const MeshValue *args[] = {a, b, c};
    const MeshAttr attr = {"steps", MESH_ATTR_U64, {.u64 = steps}};
    bool build = !strcmp(op, "reduced.build");
    const MeshRequest req = {op, build ? NULL : &attr, build ? 0 : 1};
    size_t live = mesh_context_usage(ctx).live_bytes;
    MeshValue *result = a;
    assert(mesh_call_specialist(ctx, pin, &req, args, 3, NULL, &result) == expected);
    if (expected == MESH_OK)
        return result;
    assert(result == a && mesh_context_usage(ctx).live_bytes == live);
    return NULL;
}

static void number(MeshContext *ctx, MeshValue *x, const char *expected)
{
    MeshBlob text = {0};
    assert(mesh_value_export(ctx, x, "text/canonical", NULL, 0, &text) == MESH_OK);
    assert(!strcmp(text.data, expected));
    mesh_blob_release(ctx, &text);
    mesh_value_release(x);
}

static void entry(MeshContext *ctx, MeshValue *v, size_t index, const char *expected)
{
    const MeshValue *args[] = {v};
    const MeshAttr attr = {"index", MESH_ATTR_U64, {.u64 = index}};
    const MeshRequest req = {"vector.entry", &attr, 1};
    MeshValue *x = NULL;
    assert(mesh_call(ctx, &req, args, 1, NULL, &x) == MESH_OK);
    number(ctx, x, expected);
}

#define BUILD "S85.reduced.build.v1", "reduced.build"
#define STATE "S85.reduced.state.v1", "reduced.state"
#define LIFT "S85.reduced.lift.v1", "reduced.lift"
#define ERROR_BOUND "S85.reduced.error.v1", "reduced.error"

int main(void)
{
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    const uint32_t u = 1, t = 2;
    const MeshNumberInput one = {.numerator = {1, 1, &u}}, two = {.numerator = {1, 1, &t}};
    const MeshNumberInput half = {.numerator = {1, 1, &u}, .denominator = {1, 1, &t}};
    const MeshNumberInput minus = {.numerator = {-1, 1, &u}};
    const size_t rows[] = {0, 1, 2}, cols[] = {0, 0, 1};
    MeshValue *a = csr(ctx, 2, (size_t[]){0, 1, 3}, cols, (MeshNumberInput[]){one, minus, one});
    MeshValue *v = csr(ctx, 1, (size_t[]){0, 1, 1}, cols, &one);
    MeshValue *w = csr(ctx, 1, rows, cols, (MeshNumberInput[]){one, half});
    MeshValue *x = vector(ctx, 2, (MeshNumberInput[]){two, one}, NULL);
    MeshValue *z = vector(ctx, 1, &two, NULL);
    call(ctx, BUILD, w, v, w, 0, MESH_INVALID);
    call(ctx, BUILD, a, w, w, 0, MESH_INVALID);
    MeshValue *model = call(ctx, BUILD, a, v, w, 0, MESH_OK);
    mesh_value_release(v);
    mesh_value_release(w);
    /* Oblique projection. Ar=1/2, D=(1/2,-1), kappa=2 and E0=1.
     * The exact full state is (2,1-2t). */
    const char *bounds[] = {"1", "4", "9", "37/2"};
    const char *states[] = {"2", "1", "1/2", "1/4"};
    for (size_t i = 0; i < 4; ++i) {
        number(ctx, call(ctx, ERROR_BOUND, model, x, z, i, MESH_OK), bounds[i]);
        MeshValue *state = call(ctx, STATE, model, x, z, i, MESH_OK);
        entry(ctx, state, 0, states[i]);
        mesh_value_release(state);
        MeshValue *lift = call(ctx, LIFT, model, x, z, i, MESH_OK);
        entry(ctx, lift, 0, states[i]);
        entry(ctx, lift, 1, "0");
        mesh_value_release(lift);
    }
    call(ctx, ERROR_BOUND, model, x, z, UINT64_MAX, MESH_RANGE);
    call(ctx, STATE, model, z, x, 1, MESH_INVALID);
    MeshValue *bad = vector(ctx, 1, &one, (uint64_t[]){4});
    call(ctx, LIFT, model, x, bad, 1, MESH_INVALID);
    mesh_value_release(bad);
    mesh_value_release(z);
    mesh_value_release(model);

    /* Full permutation basis, zero residual, nontrivial off-diagonal evolution. */
    v = csr(ctx, 2, rows, (size_t[]){1, 0}, (MeshNumberInput[]){one, one});
    call(ctx, BUILD, a, v, a, 0, MESH_INVALID);
    model = call(ctx, BUILD, a, v, v, 0, MESH_OK);
    z = vector(ctx, 2, (MeshNumberInput[]){one, two}, NULL);
    mesh_value_release(a);
    mesh_value_release(v);
    number(ctx, call(ctx, ERROR_BOUND, model, x, z, 3, MESH_OK), "0");
    MeshValue *lift = call(ctx, LIFT, model, x, z, 3, MESH_OK);
    entry(ctx, lift, 0, "2");
    entry(ctx, lift, 1, "-5");
    mesh_value_release(lift);
    mesh_value_release(z);
    mesh_value_release(x);
    mesh_value_release(model);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    puts("registration_oracle S85.reduced.build.v1 inputs=4,4,4 domain=4 case=biorthogonal-bases checks=2");
    puts("registration_oracle S85.reduced.state.v1 inputs=4,4,4 domain=4 case=oblique-decay checks=4");
    puts("registration_oracle S85.reduced.lift.v1 inputs=4,4,4 domain=4 case=lifted-coordinates checks=10");
    puts("registration_oracle S85.reduced.error.v1 inputs=4,4,4 domain=4 case=infinity-recurrence checks=5");
    return 0;
}
