#define _POSIX_C_SOURCE 200809L
#include "hal/video_input.h"
#include "kvm_stats.h"
#include <assert.h>
#include <time.h>

static unsigned char y[16],uv[8];
static const struct frame_format layout={4,4,KVM_NV12,60,2,{4,4}};
unsigned acquired,released;
static int present(const char *path) { (void)path; return 1; }
static void *start(const char *path,struct frame_format *fmt)
{
    (void)path;
    *fmt=layout;
    return y;
}
static void release(void *ctx)
{
    assert(ctx==y && released<acquired);
    released++;
}
static int next(void *ctx,struct video_frame *out)
{
    nanosleep(&(struct timespec){0,10000000},NULL);
    assert(acquired==released);
    acquired++;
    *out=(struct video_frame){
        .layout=layout,.plane={{y,sizeof y,-1,0},{uv,sizeof uv,-1,0}},
        .timestamp_us=kvm_us(),.opaque=ctx,.release=release
    };
    return 1;
}
static void stop(void *ctx) { assert(ctx==y && acquired==released); }
const struct raw_input kvm_raw_input={present,start,next,stop};
