/* Both formats carry the same Combined coordinates in the same order. */
#include "images.h"

int main(int argc, char **argv)
{
    profile();
    CHECK(argc == 4 && (!strcmp(argv[1], "pack") || !strcmp(argv[1], "unpack")));
    int pack = !strcmp(argv[1], "pack");
    separate_files(argv + 2, argc - 2);
    Model *m = read_model(argv[2], !pack);
    write_model(argv[3], m, pack);
    free(m);
    printf("%s weights=%d ", argv[1], ROUNDTRIP_WEIGHTS);
    report_usage();
    return 0;
}
