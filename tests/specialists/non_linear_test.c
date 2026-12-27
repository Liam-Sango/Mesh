#include <mesh/families/non_linear.h>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>

static unsigned quotient(unsigned x)
{
    unsigned control = 0;
    while (x != 0) {
        control ^= x & 15u;
        x >>= 4;
    }
    return control;
}

static unsigned eval(const MeshNonlinearMap *map, unsigned x)
{
    return x ^ map->mask[quotient(x)];
}
static uint32_t random_value(uint32_t *state)
{
    *state = *state * 1664525u + 1013904223u;
    return *state;
}
int main(void)
{
    MeshExecution *e = NULL;
    assert(mesh_execution_create((MeshLimits){SIZE_MAX, 4096}, 1024, &e) == MESH_STATUS_OK);
    uint32_t state = 17;
    for (unsigned trial = 0; trial < 128; ++trial) {
        MeshNonlinearMap a, b;
        for (unsigned i = 0; i < 16; ++i) {
            a.mask[i] = (uint8_t)(random_value(&state) >> 28);
            b.mask[i] = (uint8_t)(random_value(&state) >> 28);
        }
        MeshCode *ca = NULL, *cb = NULL, *composed = NULL, *profile = NULL;
        assert(mesh_encode(e, &mesh_nonlinear_map_encoder, &a, &ca) == MESH_STATUS_OK);
        assert(mesh_encode(e, &mesh_nonlinear_map_encoder, &b, &cb) == MESH_STATUS_OK);
        const MeshCode *inputs[] = {ca, cb};
        assert(mesh_apply(e, &mesh_nonlinear_compose, inputs, 2, &composed) == MESH_STATUS_OK);
        const uint8_t *table = mesh_code_data(composed);
        for (unsigned x = 0; x < 256; ++x)
            assert((x ^ table[quotient(x)]) == eval(&a, eval(&b, x)));
        assert(mesh_apply(e, &mesh_nonlinear_compare, inputs, 2, &profile) == MESH_STATUS_OK);
        for (uint64_t width = 4; width <= 8; ++width) {
            unsigned count = 0, witness = 256;
            for (unsigned x = 0; x < (1u << width); ++x) {
                if (eval(&a, x) == eval(&b, x)) ++count;
                else if (witness == 256) witness = x;
            }
            MeshNonlinearAgreement answer;
            assert(mesh_decode(e, &mesh_nonlinear_agreement, profile, &width, &answer) == MESH_STATUS_OK);
            assert(((unsigned)answer.matching_controls << answer.free_bits) == count);
            assert(answer.has_counterexample == (witness != 256));
            if (answer.has_counterexample) {
                assert(answer.counterexample == witness);
            }
        }
        uint64_t huge = UINT64_MAX;
        MeshNonlinearAgreement answer;
        assert(mesh_decode(e, &mesh_nonlinear_agreement, profile, &huge, &answer) == MESH_STATUS_OK);
        assert(answer.free_bits == UINT64_MAX - 4);
        uint64_t invalid = 3;
        assert(mesh_decode(e, &mesh_nonlinear_agreement, profile, &invalid, &answer) == MESH_STATUS_INVALID_ARGUMENT);
        mesh_code_destroy(e, profile);
        mesh_code_destroy(e, composed);
        mesh_code_destroy(e, cb);
        mesh_code_destroy(e, ca);
    }
    MeshNonlinearMap bad = {{0}};
    bad.mask[0] = 16;
    MeshCode *code = NULL;
    assert(mesh_encode(e, &mesh_nonlinear_map_encoder, &bad, &code) == MESH_STATUS_INVALID_ARGUMENT);
    assert(code == NULL);
    assert(mesh_execution_destroy(e) == MESH_STATUS_OK);
    puts("Nonlinear tests passed (composition, exhaustive small domains, witnesses and large widths).");
    return 0;
}
