#include "harness/capacity.h"
#include "harness/runner.h"
#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static size_t positive_limit(const char *text)
{
    char *end;
    errno = 0;
    uintmax_t n = strtoumax(text, &end, 10);
    if (*text < '0' || *text > '9' || *end || errno || !n || n > SIZE_MAX) {
        fprintf(stderr, "Invalid budget %s\n", text);
        exit(1);
    }
    return (size_t)n;
}

int main(int argc, char **argv)
{
    if (argc == 1) return mesh_run_specialists(false, true, NULL);
    if (argc == 2 && !strcmp(argv[1], "--validated-scale")) return mesh_validated_scale();
    if (argc == 2 && !strcmp(argv[1], "--stress")) return mesh_stress();
    if (argc == 2 && !strcmp(argv[1], "--workflows")) return mesh_workflows();
    if ((argc == 4 || argc == 5) && !strcmp(argv[1], "--capacity")) {
        bench_capacity_configure(positive_limit(argv[2]), positive_limit(argv[3]));
        return mesh_run_specialists(false, false, argc == 5 ? argv[4] : NULL);
    }
    if ((argc == 2 || argc == 3) && (!strcmp(argv[1], "--quick") || !strcmp(argv[1], "--full")))
        return mesh_run_specialists(!strcmp(argv[1], "--quick"), false, argc == 3 ? argv[2] : NULL);
    fprintf(stderr, "usage: mesh_benchmark [--quick|--full [ID]|--capacity WORK BYTES [ID]"
                    "|--validated-scale|--stress|--workflows]\n");
    return 1;
}
