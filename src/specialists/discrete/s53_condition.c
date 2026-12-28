/* Only the reduction needs to survive the next cutset assignment. Reuse
 * the upward buffer and omit the complementary messages entirely. */
#include "specialists/discrete/inference.h"

MeshApiStatus inf_condition(MeshContext *c, const Inference *m, MeshNum *work, MeshValue **out)
{
    MeshNum *up = work + inf_workspace(m);
    size_t *x = (size_t *)(void *)(up + m->edges * m->stride);
    MeshNum total = {.positive_infinity = m->domain == MESH_DOMAIN_MINPLUS};
    MeshApiStatus s = MESH_OK;
    for (size_t i = 0; i < m->cases && s == MESH_OK; ++i) {
        inf_decode(m, m->cuts, m->cut, i, x);
        s = inf_pass(c, m, x, up, NULL, work);
        if (s == MESH_OK) {
            MeshNum next = {0};
            s = mesh_num_add(c, m->domain, &total, up, &next);
            mesh_num_clear(c, &total);
            total = next;
        }
    }
    if (s == MESH_OK)
        s = mesh_native_number(c, m->domain, &total, out);
    mesh_num_clear(c, &total);
    return s;
}
