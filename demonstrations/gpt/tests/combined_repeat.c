/* Link this only into the adverse fixture. Repeat one real public
 * contraction and discard its result. All numerical stores still match. */
#include "../reference/tiles.h"

MeshBlob __real_tile_planned(MeshPlan **, Operation, int, const MeshValue *, const Cell *);
MeshBlob __wrap_tile_planned(MeshPlan **slot, Operation operation, int extent,
                             const MeshValue *w, const Cell *input)
{
    static int repeated;
    if (!repeated) {
        repeated=1;
        MeshBlob extra=__real_tile_planned(slot,operation,extent,w,input);
        mesh_blob_release(meter.ctx,&extra);
    }
    return __real_tile_planned(slot,operation,extent,w,input);
}
