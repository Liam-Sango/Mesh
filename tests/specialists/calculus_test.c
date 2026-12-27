#include <mesh/families/calculus.h>

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <float.h>
#include <math.h>
#include <stdio.h>

static MeshStatus evaluate(MeshExecution *e, const MeshCalculusModel *m, MeshFpInterval *out)
{
    MeshCode *encoded = NULL;
    MeshCode *result = NULL;
    MeshStatus s = mesh_encode(e, &mesh_calculus_model_encoder, m, &encoded);
    if (s == MESH_STATUS_OK) {
        const MeshCode *inputs[] = { encoded };
        s = mesh_apply(e, &mesh_calculus_log_derivative, inputs, 1, &result);
    }
    if (s == MESH_STATUS_OK) {
        s = mesh_decode(e, &mesh_calculus_decode_derivative, result, NULL, out);
    }
    mesh_code_destroy(e, result);
    mesh_code_destroy(e, encoded);
    return s;
}

int main(void)
{
    MeshExecution *e = NULL;
    assert(mesh_execution_create((MeshLimits){ SIZE_MAX, SIZE_MAX }, 0, &e) == MESH_STATUS_OK);
    /* Independently expand the product and its first-order coefficient using
       integer polynomial multiplication, then compare the exact ratio. */
    for (int a = 1; a <= 4; ++a) {
        for (int b = 1; b <= 4; ++b) {
            for (int x = -3; x <= 3; ++x) {
                for (int y = -3; y <= 3; ++y) {
                    MeshCalculusGroup g[] = { { 2, a, x }, { 3, b, y } };
                    MeshCalculusModel m = { g, 2 };
                    int64_t p = 1;
                    int64_t d = 0;
                    for (size_t i = 0; i < 2; ++i) {
                        for (uint64_t j = 0; j < g[i].count; ++j) {
                            d = d * (int64_t)g[i].base + p * (int64_t)g[i].slope;
                            p *= (int64_t)g[i].base;
                        }
                    }
                    MeshFpInterval out;
                    assert(evaluate(e, &m, &out) == MESH_STATUS_OK);
                    assert((long double)out.lower * p <= d && (long double)out.upper * p >= d);
                }
            }
        }
    }

    MeshFpInterval out;
    MeshCalculusModel empty = { NULL, 0 };
    assert(evaluate(e, &empty, &out) == MESH_STATUS_OK && out.lower == 0 && out.upper == 0);
    MeshCalculusGroup g[] = { {UINT64_MAX, 1, 1} };
    MeshCalculusModel m = { g, 1 };
    assert(evaluate(e, &m, &out) == MESH_STATUS_OK);
    assert((long double)out.lower <= (long double)UINT64_MAX &&
           (long double)out.upper >= (long double)UINT64_MAX);
    g[0] = (MeshCalculusGroup){ 1, 0, 1 };
    assert(evaluate(e, &m, &out) == MESH_STATUS_INVALID_ARGUMENT);
    g[0] = (MeshCalculusGroup){ 1, DBL_MIN, DBL_MAX };
    assert(evaluate(e, &m, &out) == MESH_STATUS_ARITHMETIC_OVERFLOW);
    g[0] = (MeshCalculusGroup){ 0, 0, 1 };
    assert(evaluate(e, &m, &out) == MESH_STATUS_OK && out.lower == 0 && out.upper == 0);
    assert(mesh_execution_destroy(e) == MESH_STATUS_OK);
    puts("calculus tests passed");
    return 0;
}
