#ifndef MESH_TEST_PLAN_WORK_H
#define MESH_TEST_PLAN_WORK_H

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

/* Read the unsigned work limit from a plan explanation. Reject overflow
 * instead of letting an oversized value wrap the next trial's budget. */
static inline bool mesh_test_read_work_upper(const char *field, size_t *out)
{
    static const char prefix[] = "work_upper=";
    if (!field || strncmp(field, prefix, sizeof prefix - 1) != 0)
        return false;
    field += sizeof prefix - 1;
    if (*field < '0' || *field > '9')
        return false;
    size_t work = 0;
    do {
        const unsigned digit = (unsigned)(*field++ - '0');
        if (work > (SIZE_MAX - digit) / 10)
            return false;
        work = work * 10 + digit;
    } while (*field >= '0' && *field <= '9');
    *out = work;
    return true;
}

#endif
