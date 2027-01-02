/* Standalone inference and dense adaptation. Match the declared M07
 * accumulation order on the two maps when comparing derivatives. */
#include "panels.h"

static void ordered_pull(int down, const double *w, const double *x, const double *dy,
                  double *dx, double *dw, int n)
{
    int in=down ? F:D, out=down ? D:F;
    memset(dx,0,(size_t)n*in*sizeof *dx);
    for (int t=0; t<n; ++t)
        linear_back(w,x+t*in,dy+t*out,dx+t*in,dw,in,out);
}

int main(int argc, char **argv)
{
    profile();
    Maps maps={dense.apply,ordered_pull};
    int status=experiment(argc,argv,&maps,0);
    report_usage();
    return status;
}
