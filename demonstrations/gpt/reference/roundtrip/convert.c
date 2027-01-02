/* There is no fitting step. Unpacking uses the inverse loop nest, and
 * the test driver also compares the entire restored file byte for byte. */
#include "panels.h"

static void convert(Model *m, int pack)
{
    double *temp=malloc(D*F*sizeof *temp);
    CHECK(temp);
    Block first=m->shape.block[0];
    for (int down=0; down<2; ++down) {
        int in=down ? F:D, out=down ? D:F;
        double *w=m->w+(down ? first.down:first.up);
        if (pack) {
            for (int r=0; r<out; ++r)
                for (int c=0; c<in; ++c)
                    temp[panel_index(in,out,r,c)]=w[r*in+c];
        } else {
            int k=0;
            for (int i=0; i<2; ++i)
                for (int j=0; j<2; ++j)
                    for (int r=0; r<out/2; ++r)
                        for (int c=0; c<in/2; ++c)
                            temp[(i*out/2+r)*in+j*in/2+c]=w[k++];
            CHECK(k==D*F);
        }
        memcpy(w,temp,D*F*sizeof *w);
    }
    free(temp);
}

int main(int argc, char **argv)
{
    profile();
    CHECK(argc==4 && (!strcmp(argv[1],"pack") || !strcmp(argv[1],"unpack")));
    int pack=!strcmp(argv[1],"pack");
    separate_files(argv+2,argc-2);
    Model *m=read_model(argv[2],!pack);
    convert(m,pack);
    write_model(argv[3],m,pack);
    free(m);
    printf("%s weights=%d reordered=%d ",argv[1],WEIGHTS,2*D*F);
    report_usage();
    return 0;
}
