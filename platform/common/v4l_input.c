#define _POSIX_C_SOURCE 200809L
#include "v4l.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "v4l_input.h"
_Static_assert(KVM_BGR24==V4L2_PIX_FMT_BGR24 && KVM_RGB24==V4L2_PIX_FMT_RGB24 &&
               KVM_NV12==V4L2_PIX_FMT_NV12 && KVM_NV16==V4L2_PIX_FMT_NV16 &&
               KVM_NV24==V4L2_PIX_FMT_NV24,"unexpected V4L2 pixel format");
#include "kvm_stats.h"
#include <fcntl.h>
#include <unistd.h>

struct rx {
    struct camera cam;
    int (*disconnected)(int fd);
    unsigned w,h,stride,fourcc,source_fps;
    int64_t next_check;
    int dma[4];
};

static int locked(struct rx *r)
{
    struct v4l2_dv_timings t={0};
    if (r->disconnected && r->disconnected(r->cam.fd)) return 0;
    if (cam_ctl(r->cam.fd,VIDIOC_QUERY_DV_TIMINGS,&t)<0 ||
        t.type!=V4L2_DV_BT_656_1120 || t.bt.interlaced ||
        t.bt.width!=r->w || t.bt.height!=r->h) return 0;
    uint64_t pixels=(uint64_t)V4L2_DV_BT_FRAME_WIDTH(&t.bt)*V4L2_DV_BT_FRAME_HEIGHT(&t.bt);
    if (!pixels || !t.bt.pixelclock) return 0;
    unsigned hz=(unsigned)((t.bt.pixelclock+pixels/2)/pixels);
    if (hz>120) hz=120;
    if (!hz || (r->source_fps && hz!=r->source_fps)) return 0;
    r->source_fps=hz;
    return 1;
}
void v4l_input_close(void *ctx)
{
    struct rx *r=ctx;
    for (unsigned i=0;i<4;i++) if (r->dma[i]>=0) close(r->dma[i]);
    cam_close(&r->cam);
    free(r);
}
void *v4l_input_open(const char *path,struct frame_format *layout,
                     int (*disconnected)(int fd),int export_dma)
{
    struct rx *r=calloc(1,sizeof *r);
    if (!r) return NULL;
    r->disconnected=disconnected;
    for (unsigned i=0;i<4;i++) r->dma[i]=-1;
    if (cam_open(&r->cam,path,V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE)<0) goto fail;
    struct v4l2_format f={.type=r->cam.type};
    struct v4l2_pix_format_mplane *p=&f.fmt.pix_mp;
    if (cam_ctl(r->cam.fd,VIDIOC_G_FMT,&f)<0 || p->num_planes!=1) goto fail;
    r->w=p->width;
    r->h=p->height;
    r->stride=p->plane_fmt[0].bytesperline;
    r->fourcc=p->pixelformat;
    if (!r->w || !r->h || r->w>4096 || r->h>2160 || !locked(r)) goto fail;
    switch (r->fourcc) {
    case V4L2_PIX_FMT_BGR24:
    case V4L2_PIX_FMT_RGB24:
        if (r->stride<r->w*3) goto fail;
        break;
    case V4L2_PIX_FMT_NV12:
    case V4L2_PIX_FMT_NV16:
    case V4L2_PIX_FMT_NV24:
        if (r->stride<r->w || (r->w|r->h)&1) goto fail;
        break;
    default:
        fprintf(stderr,"HDMI IN: unsupported fourcc %#x\n",r->fourcc);
        goto fail;
    }
    struct v4l2_event_subscription sub={.type=V4L2_EVENT_SOURCE_CHANGE};
    cam_ctl(r->cam.fd,VIDIOC_SUBSCRIBE_EVENT,&sub);
    if (cam_start(&r->cam)<0) goto fail;
    if (export_dma) {
        for (unsigned i=0;i<r->cam.count;i++) {
            struct v4l2_exportbuffer b={.type=r->cam.type,.index=i,.flags=O_CLOEXEC|O_RDWR};
            if (cam_ctl(r->cam.fd,VIDIOC_EXPBUF,&b)==0) r->dma[i]=b.fd;
        }
    }
    *layout=(struct frame_format){r->w,r->h,r->fourcc,r->source_fps,1,{r->stride}};
    fprintf(stderr,"HDMI IN %ux%u %.4s on %s dma=%d\n",
            r->w,r->h,(const char *)&r->fourcc,path,r->dma[0]>=0);
    return r;
fail:
    v4l_input_close(r);
    return NULL;
}
static void release_buffer(void *ctx)
{
    struct rx *r=ctx;
    cam_release(&r->cam);
}
int v4l_input_read(void *ctx,struct video_frame *out)
{
    struct rx *r=ctx;
    int64_t now=clock_ms();
    if (now>=r->next_check) {
        if (!locked(r)) return -1;
        r->next_check=now+1000;
    }
    const void *src;
    size_t bytes;
    int rc=cam_read(&r->cam,&src,&bytes);
    if (rc<=0) return rc;
    unsigned i=(unsigned)r->cam.held;
    *out=(struct video_frame){
        .layout={r->w,r->h,r->fourcc,r->source_fps,1,{r->stride}},
        .plane={{src,bytes,r->dma[i],(const unsigned char *)src-(const unsigned char *)r->cam.map[i].addr}},
        .timestamp_us=kvm_us(),.opaque=r,.release=release_buffer
    };
    return 1;
}
