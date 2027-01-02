#define _POSIX_C_SOURCE 200809L
/* Fixed-profile, little-endian weights only. The two image tags specify
 * different coordinate orders. The digest covers both the tag and payload. */
#include "roundtrip.h"
#include <errno.h>
#include <fenv.h>
#include <float.h>
#include <openssl/sha.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <time.h>

enum { HEADER=8, BODY=HEADER+4*WEIGHTS, IMAGE=BODY+SHA256_DIGEST_LENGTH };
static const char *const tag[]={"GPTDEN01","GPTKRO01"};
static const char expected[]="86c4e6aa9db7c042ec79f339dcb96d42b0075e16b8fc2e86bf0ca57e2dc565ed";

/* Fixed local experiments may be rerun, but neither an input nor a
 * second output may alias a destination, including through hard links. */
void separate_files(char **paths, int n)
{
    for (int i=0; i<n; ++i) {
        struct stat a;
        if (stat(paths[i],&a)!=0) {
            CHECK(errno==ENOENT);
            continue;
        }
        for (int j=0; j<i; ++j) {
            struct stat b;
            if (stat(paths[j],&b)==0)
                CHECK(a.st_dev!=b.st_dev || a.st_ino!=b.st_ino);
            else
                CHECK(errno==ENOENT);
        }
    }
}

static Byte *read_exact(const char *path, size_t n)
{
    FILE *fp=fopen(path,"rb");
    Byte *data=malloc(n);
    CHECK(data && fp && fread(data,1,n,fp)==n && fgetc(fp)==EOF && !ferror(fp));
    CHECK(fclose(fp)==0);
    return data;
}

Byte *corpus(const char *path)
{
    Byte *text=read_exact(path,SIZE), id[SHA256_DIGEST_LENGTH];
    CHECK(SHA256(text,SIZE,id)==id);
    char hex[2*SHA256_DIGEST_LENGTH+1];
    for (size_t j=0; j<sizeof id; ++j)
        snprintf(hex+2*j,3,"%02x",(unsigned)id[j]);
    CHECK(!strcmp(hex,expected));
    return text;
}

void write_model(const char *path, const Model *m, int packed)
{
    Byte *bytes=malloc(IMAGE);
    CHECK(bytes && m->shape.count==WEIGHTS);
    memcpy(bytes,tag[packed],HEADER);
    for (int i=0; i<WEIGHTS; ++i) {
        CHECK(isfinite(m->w[i]) && fabs(m->w[i])<=FLT_MAX);
        float x=(float)m->w[i];
        uint32_t bits;
        CHECK(isfinite(x) && x==m->w[i]);
        memcpy(&bits,&x,4);
        for (int k=0; k<4; ++k)
            bytes[HEADER+4*i+k]=(Byte)(bits>>(8*k));
    }
    CHECK(SHA256(bytes,BODY,bytes+BODY)==bytes+BODY);
    FILE *fp=fopen(path,"wb");
    CHECK(fp && fwrite(bytes,1,IMAGE,fp)==IMAGE && fclose(fp)==0);
    free(bytes);
}

Model *read_model(const char *path, int packed)
{
    Byte *bytes=read_exact(path,IMAGE), id[SHA256_DIGEST_LENGTH];
    CHECK(!memcmp(bytes,tag[packed],HEADER));
    CHECK(SHA256(bytes,BODY,id)==id && !memcmp(bytes+BODY,id,sizeof id));
    Model *m=calloc(1,sizeof *m);
    CHECK(m);
    m->shape=layout_for(NULL,STANDARD,16,2,SEED);
    CHECK(m->shape.count==WEIGHTS);
    for (int i=0; i<WEIGHTS; ++i) {
        uint32_t bits=0;
        for (int k=3; k>=0; --k)
            bits=bits*256+bytes[HEADER+4*i+k];
        float x;
        memcpy(&x,&bits,4);
        CHECK(isfinite(x));
        m->w[i]=x;
    }
    free(bytes);
    return m;
}

static struct timespec start;

void report_usage(void)
{
    struct rusage u;
    CHECK(getrusage(RUSAGE_SELF,&u)==0);
    struct timespec end;
    CHECK(clock_gettime(CLOCK_MONOTONIC,&end)==0);
    double seconds=end.tv_sec-start.tv_sec+1e-9*(end.tv_nsec-start.tv_nsec);
    printf("cpu_s=%.4f wall_s=%.4f peak_kib=%ld\n",
           (double)clock()/CLOCKS_PER_SEC,seconds,u.ru_maxrss);
}

void profile(void)
{
    _Static_assert(sizeof(float)==4 && sizeof(double)==8 && FLT_RADIX==2 &&
                   FLT_MANT_DIG==24 && DBL_MANT_DIG==53,"binary32/64 required");
    CHECK(clock_gettime(CLOCK_MONOTONIC,&start)==0);
    CHECK(fegetround()==FE_TONEAREST);
    setvbuf(stdout,NULL,_IOLBF,0);
}
