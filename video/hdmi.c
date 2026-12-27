#define _POSIX_C_SOURCE 200809L
#include "v4l.h"
#include <glob.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pipeline.h"
_Static_assert(KVM_BGR24==V4L2_PIX_FMT_BGR24 && KVM_RGB24==V4L2_PIX_FMT_RGB24 &&
               KVM_NV12==V4L2_PIX_FMT_NV12 && KVM_NV16==V4L2_PIX_FMT_NV16 &&
               KVM_NV24==V4L2_PIX_FMT_NV24,"unexpected V4L2 pixel format");
#include "kvm_stats.h"
#include "kvm_config.h"
#include <fcntl.h>
#include <unistd.h>

struct rx {
    struct camera cam;
    struct encode_pipeline pipeline;
    unsigned w,h,stride,fourcc,fps,quality,source_fps;
    int64_t next_check;
    int dma[4];
};

/* Discover by receiver identity before opening anything. Never probe
 * unrelated cameras by starting video on an arbitrary /dev/videoN. */
static int discover(char path[64])
{
    glob_t g={0};
    int found=0;
    if (!glob("/sys/class/video4linux/video[0-9]*/name",0,NULL,&g)) {
        for (size_t i=0;i<g.gl_pathc && !found;i++) {
            FILE *f=fopen(g.gl_pathv[i],"r");
            if (!f) continue;
            char name[128];
            unsigned n;
            if (fgets(name,sizeof name,f) && strstr(name,"hdmirx") &&
                sscanf(g.gl_pathv[i],"/sys/class/video4linux/video%u/name",&n)==1) {
                snprintf(path,64,"/dev/video%u",n);
                found=1;
            }
            fclose(f);
        }
    }
    globfree(&g);
    return found;
}
/* Optional Linux extcon hint. On RK3588 the power control can remain 1
 * after unplug and QUERY_DV_TIMINGS logs an error for every failed poll. */
int hdmi_present(void)
{
    const char *path=getenv("KVM_HDMI");
    char name[64];
    return path?access(path,F_OK)==0:discover(name);
}
static int disconnected(int fd)
{
    struct stat st;
    if (fstat(fd,&st)<0) return 0;
    char pattern[128];
    snprintf(pattern,sizeof pattern,"/sys/dev/char/%u:%u/device/extcon/extcon*/state",
             major(st.st_rdev),minor(st.st_rdev));
    glob_t g={0};
    int absent=0;
    if (!glob(pattern,0,NULL,&g)) {
        for (size_t i=0;i<g.gl_pathc;i++) {
            FILE *f=fopen(g.gl_pathv[i],"r");
            if (!f) continue;
            char line[64];
            while (fgets(line,sizeof line,f))
                if (!strcmp(line,"VIDEO-IN=0\n")) absent=1;
            fclose(f);
        }
    }
    globfree(&g);
    return absent;
}
static int locked(struct rx *r)
{
    struct v4l2_dv_timings t={0};
    if (disconnected(r->cam.fd)) return 0;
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
static void stop(void *ctx)
{
    struct rx *r=ctx;
    pipeline_stop(&r->pipeline);
    for (unsigned i=0;i<4;i++) if (r->dma[i]>=0) close(r->dma[i]);
    cam_close(&r->cam);
    free(r);
}
static unsigned setting(const char *name,unsigned def,unsigned min,unsigned max)
{
    const char *s=getenv(name);
    if (!s || !*s) return def;
    char *end;
    unsigned long value=strtoul(s,&end,10);
    if (!*end && value>=min && value<=max) return (unsigned)value;
    fprintf(stderr,"Invalid %s, using %u\n",name,def);
    return def;
}
static void *start(const char *path)
{
    char dev[64];
    if (!path) {
        if (!discover(dev)) return NULL;
        path=dev;
    }
    struct rx *r=calloc(1,sizeof *r);
    if (!r) return NULL;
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
    r->quality=config_encoder()?config_encoder()->quality:setting("KVM_JPEG_QUALITY",82,30,95);
    const char *mode=getenv("KVM_ENCODER");
    unsigned def=WITH_MPP && (!mode || strcmp(mode,"sw"))?r->source_fps:45;
    r->fps=config_encoder()?config_encoder()->fps:setting("KVM_FPS",def,1,120);
    if (r->fps>r->source_fps) r->fps=r->source_fps;
    struct encoder_params params={r->w,r->h,r->stride,r->fourcc,r->quality,r->fps};
    pipeline_init(&r->pipeline,params,r->source_fps,mode);
    if (cam_start(&r->cam)<0) goto fail;
#if WITH_MPP
    {
        for (unsigned i=0;i<r->cam.count;i++) {
            struct v4l2_exportbuffer b={.type=r->cam.type,.index=i,.flags=O_CLOEXEC|O_RDWR};
            if (cam_ctl(r->cam.fd,VIDIOC_EXPBUF,&b)==0) r->dma[i]=b.fd;
        }
    }
#endif
    fprintf(stderr,"HDMI IN %ux%u %.4s on %s on-demand dma=%d jpeg_limit=%u quality=%u\n",
            r->w,r->h,(const char *)&r->fourcc,path,r->dma[0]>=0,r->fps,r->quality);
    return r;
fail:
    stop(r);
    return NULL;
}
static int read_frame(void *ctx,const void **jpeg,size_t *size)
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
    stats_record(INPUT_HDMI,bytes,0,0);
    size_t need=(size_t)r->stride*r->h;
    if (r->fourcc==V4L2_PIX_FMT_NV12) need+=need/2;
    if (r->fourcc==V4L2_PIX_FMT_NV16) need*=2;
    if (r->fourcc==V4L2_PIX_FMT_NV24) need*=3;
    if (bytes<need) return -1;
    int fd=src==r->cam.map[r->cam.held].addr?r->dma[r->cam.held]:-1;
    return pipeline_process(&r->pipeline,src,fd,jpeg,size);
}
const struct video_source video_hdmi={"HDMI IN",start,read_frame,stop};
