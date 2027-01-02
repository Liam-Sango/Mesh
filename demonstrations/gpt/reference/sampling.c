#include "numeric.h"

/* Descending logit, lower byte first. Negative result means invalid.
 * ticket/2^32 is in [0,1). Intervals are half-open even at a CDF seam. */
int sample(const double *x, int size, int k, double temp, uint32_t ticket)
{
    int order[V];
    if (k < 1 || k > size || size > V || temp < 0 || !isfinite(temp))
        return -1;
    for (int j = 0; j < size; ++j) {
        if (!isfinite(x[j]))
            return -1;
        int i = j;
        while (i && x[order[i-1]] < x[j]) {
            order[i] = order[i-1];
            --i;
        }
        order[i] = j;
    }
    if (temp == 0)
        return order[0];
    double weight[V], total = 0, seen = 0;
    for (int j = 0; j < k; ++j) {
        double shifted=(x[order[j]]-x[order[0]])/temp;
        if (!isfinite(shifted) || !((weight[j]=exp(shifted))>0))
            return -1;
        total += weight[j];
    }
    for (int j = 0; j < k; ++j) {
        seen += weight[j];
        if (ticket*0x1p-32*total < seen)
            return order[j];
    }
    return -1;
}

int choose(const double *x, int size, int k, double temp, uint32_t *stream)
{
    uint32_t next=*stream;
    int result=sample(x,size,k,temp,temp ? draw(&next) : 0);
    if (result>=0)
        *stream=next;
    return result;
}
