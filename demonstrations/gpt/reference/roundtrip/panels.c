#include "panels.h"

/* All scalar reductions and evidence are visited in dense logical order,
 * even when the live tensors and their moments are in panel order. */
int coordinate(const Layout *p, int logical)
{
    Block u=p->block[0];
    if (logical<u.up || logical>=u.down+D*F)
        return logical;
    int down=logical>=u.down, base=down ? u.down:u.up, k=logical-base;
    int in=down ? F:D;
    return base+panel_index(in,down ? D:F,k/in,k%in);
}
