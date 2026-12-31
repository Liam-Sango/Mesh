#include "../properties/property_cases.h"
#include <mesh/formats/process.h>
#include <mesh/formats/separated.h>
#include <mesh/formats/structured_fields.h>
#include <mesh/formats/tensor.h>

/* The selector alone does not identify the descriptor that was imported.
 * Keep the typed argument, byte count and receipt name coupled. */
#define CHECK_LAYOUT(selector, domain, type, ...)                                                    \
    do {                                                                                             \
        const type descriptor = {__VA_ARGS__};                                                       \
        check_layout(&test, ctx, selector, selector, domain, #type, &descriptor, sizeof descriptor); \
    } while (0)

static void check_layout(PropertyCase *test, MeshContext *ctx, const char *selector,
                         const char *format, MeshDomain domain, const char *type,
                         const void *descriptor, size_t size)
{
    const size_t before = mesh_context_usage(ctx).live_bytes;
    MeshValue *value = property_import(test, ctx, selector, descriptor, size);
    property_expect_metadata(test, value, format, domain, MESH_PRECISION_EXACT);
    mesh_value_release(value);
    property_expect_live(test, ctx, before);
    if (!strcmp(selector, format))
        printf("mesh_layout %s %s\n", selector, type);
    else
        printf("mesh_layout_alias %s %s %s\n", format, type, selector);
    ++test->index;
}

int main(void)
{
    PropertyCase test = {.name = "typed import alternatives"};
    MeshContext *ctx = property_context(&test, SIZE_MAX);
    const size_t initial = mesh_context_usage(ctx).live_bytes;
    const uint64_t in = 5, out = 7, arity = 2, ranks[] = {1, 1};
    const MeshAxisGroup group = {5, 3, 2};
    const int64_t integers[] = {1, -2, 3, 4};
    const uint32_t limbs[] = {1, 2, 3, 4};
    const MeshNumberInput numbers[] = {
        {.numerator = {1, 1, limbs}},
        {.numerator = {-1, 1, limbs + 1}},
        {.numerator = {1, 1, limbs + 2}},
        {.numerator = {1, 1, limbs + 3}},
    };

    CHECK_LAYOUT("function.cp@1", MESH_DOMAIN_Z, MeshCpI64Input, &in, &arity, 1, 1, integers, 2);
    CHECK_LAYOUT("function.cp@1", MESH_DOMAIN_Q, MeshCpInput, MESH_DOMAIN_Q, &in, &arity, 1, 1, numbers, 2);
    CHECK_LAYOUT("function.cp_tropical@1", MESH_DOMAIN_MINPLUS, MeshTropicalI64Input,
                 {&in, &arity, 1, 1, integers, 2}, NULL, 0);
    CHECK_LAYOUT("function.cp_tropical@1", MESH_DOMAIN_MINPLUS, MeshCpInput,
                 MESH_DOMAIN_MINPLUS, &in, &arity, 1, 1, numbers, 2);
    CHECK_LAYOUT("function.grouped_product@1", MESH_DOMAIN_Z, MeshGroupedProductI64Input,
                 &group, 1, integers, 2);
    CHECK_LAYOUT("function.grouped_product@1", MESH_DOMAIN_Q, MeshGroupedProductInput,
                 MESH_DOMAIN_Q, &group, 1, numbers, 2);
    CHECK_LAYOUT("function.tt@1", MESH_DOMAIN_Z, MeshTtI64Input, &in, &arity, ranks, 1, integers, 2);
    CHECK_LAYOUT("function.tt@1", MESH_DOMAIN_Q, MeshTtInput, MESH_DOMAIN_Q, &in, &arity, ranks, 1, numbers, 2);
    CHECK_LAYOUT("linear.kronecker_sum@1", MESH_DOMAIN_Z, MeshKroneckerI64Input,
                 &out, &in, &arity, &arity, 1, 1, integers, 4);
    CHECK_LAYOUT("linear.kronecker_sum@1", MESH_DOMAIN_Q, MeshKroneckerInput,
                 MESH_DOMAIN_Q, &out, &in, &arity, &arity, 1, 1, numbers, 4);
    CHECK_LAYOUT("linear.mpo@1", MESH_DOMAIN_Z, MeshMpoI64Input,
                 &out, &in, &arity, &arity, ranks, 1, integers, 4);
    CHECK_LAYOUT("linear.mpo@1", MESH_DOMAIN_Q, MeshMpoInput,
                 MESH_DOMAIN_Q, &out, &in, &arity, &arity, ranks, 1, numbers, 4);
    CHECK_LAYOUT("sequence.linear_recurrence@1", MESH_DOMAIN_Z, MeshRecurrenceI64Input,
                 2, integers, integers + 2);
    CHECK_LAYOUT("sequence.linear_recurrence@1", MESH_DOMAIN_Q, MeshRecurrenceInput,
                 MESH_DOMAIN_Q, 2, numbers, numbers + 2);

    const MeshCpI64Input factor = {&in, &arity, 1, 1, integers, 2};
    MeshValue *cp = property_import(&test, ctx, "function.cp@1/i64-input", &factor, sizeof factor);
    CHECK_LAYOUT("field.cp_or_tt@1", MESH_DOMAIN_Z, MeshStructuredFieldInput, 8, cp);
    const uint64_t labels[] = {8, 9};
    const MeshValue *components[] = {cp, cp};
    const MeshStructuredVectorFieldInput vector = {2, labels, components};
    /* On ABIs with identical sizes the plain selector denotes a scalar field.
     * Record the explicit vector selector separately on these builds. */
    const char *selector = sizeof vector == sizeof(MeshStructuredFieldInput)
                               ? "field.cp_or_tt@1/vector-input" : "field.cp_or_tt@1";
    check_layout(&test, ctx, selector, "field.cp_or_tt@1", MESH_DOMAIN_Z,
                 "MeshStructuredVectorFieldInput", &vector, sizeof vector);
    mesh_value_release(cp);
    property_expect_live(&test, ctx, initial);
    property_destroy(&test, ctx);
    return 0;
}
