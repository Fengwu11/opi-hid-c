#include "hal/video_convert.h"
#include "capture.h"
#include "kvm_stats.h"
#include <rga/im2d.h>
#include <mpp_buffer.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { \
    int rc=(x); \
    if (rc) { fprintf(stderr,#x " failed: %d\n",rc); goto fail; } \
} while (0)

struct rga {
    MppBuffer nv12,staging;
    unsigned w,h,stride;
    int format;
};
static void destroy(void *ctx)
{
    struct rga *e=ctx;
    if (e->nv12) mpp_buffer_put(e->nv12);
    if (e->staging) mpp_buffer_put(e->staging);
    free(e);
}
static void *create(const struct frame_format *p,unsigned target)
{
    if (target!=KVM_NV12 || p->planes!=1 ||
        (p->format!=KVM_BGR24 && p->format!=KVM_RGB24)) return NULL;
    if (p->stride[0]%3 || p->width>p->stride[0]/3 || p->width%16 || p->height%2) return NULL;
    struct rga *e=calloc(1,sizeof *e);
    if (!e) return NULL;
    e->w=p->width;
    e->h=p->height;
    e->stride=p->stride[0];
    e->format=p->format==KVM_BGR24?RK_FORMAT_BGR_888:RK_FORMAT_RGB_888;
    size_t aligned_h=(e->h+15u)&~15u;
    if (mpp_buffer_get(NULL,&e->nv12,e->w*aligned_h*3/2)) {
        destroy(e);
        return NULL;
    }
    return e;
}
static int convert(struct rga *e,int fd)
{
    rga_buffer_t x=wrapbuffer_fd_t(fd,e->w,e->h,e->stride/3,e->h,e->format);
    rga_buffer_t y=wrapbuffer_fd_t(mpp_buffer_get_fd(e->nv12),e->w,e->h,e->w,e->h,RK_FORMAT_YCbCr_420_SP);
    return imcvtcolor_t(x,y,x.format,y.format,IM_RGB_TO_YUV_BT601_FULL,1)==IM_STATUS_SUCCESS?0:-1;
}
static int prepare(struct rga *e,const void *src,int dma_fd,int64_t *duration)
{
    int64_t begin=kvm_us();
    if (e->staging || dma_fd<0 || convert(e,dma_fd)<0) {
        if (!src) return -1;
        size_t n=(size_t)e->stride*e->h;
        if (!e->staging) {
            fprintf(stderr,"RGA: using staging buffer\n");
            CHECK(mpp_buffer_get(NULL,&e->staging,n));
        }
        unsigned char *p=mpp_buffer_get_ptr(e->staging);
        if (!p) return -1;
        CHECK(mpp_buffer_sync_begin(e->staging));
        memcpy(p,src,n);
        CHECK(mpp_buffer_sync_end(e->staging));
        if (convert(e,mpp_buffer_get_fd(e->staging))<0) return -1;
    }
    *duration=kvm_us()-begin;
    stats_record(RGA_FRAME,0,*duration,0);
    return 0;
fail:
    return -1;
}

static int to_nv12(void *ctx,const struct video_frame *in,struct video_frame *out)
{
    struct rga *e=ctx;
    int64_t elapsed;
    const struct frame_plane *p=&in->plane[0];
    if (prepare(e,p->data,p->offset?-1:p->dma_fd,&elapsed)) return -1;
    *out=(struct video_frame){
        .layout={e->w,e->h,KVM_NV12,in->layout.fps,1,{e->w}},
        .plane={{NULL,(size_t)e->w*e->h*3/2,mpp_buffer_get_fd(e->nv12),0}},
        .timestamp_us=in->timestamp_us,.opaque=e->nv12
    };
    return 0;
}
const struct video_converter rk_converter={create,to_nv12,destroy};
