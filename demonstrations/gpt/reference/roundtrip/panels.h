#ifndef GPT_PANELS_H
#define GPT_PANELS_H
#include "roundtrip.h"

/* Each independent matrix is a sum of four selector products. B's
 * inner index varies fastest. A is fixed, so it has no optimizer slot. */
enum { PANEL=D*F/4 };
static inline int panel_index(int in, int out, int row, int col)
{
    int b=in/2, e=out/2;
    return (2*(row/e)+col/b)*PANEL+(row%e)*b+col%b;
}

int coordinate(const Layout *, int logical);
int experiment(int argc, char **argv, const Maps *, int packed);
#endif
