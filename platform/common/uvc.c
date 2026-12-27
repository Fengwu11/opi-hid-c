#include "v4l.h"
#include "kvm_stats.h"
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
static const char *default_uvc="/dev/v4l/by-id/usb-MACROSILICON_2109-video-index0";
int uvc_present(const char *path) { return access(path?path:default_uvc,F_OK)==0; }

static void stop(void *ctx)
{
    cam_close(ctx);
    free(ctx);
}
static void *start(const char *path)
{
    if (!path) path=default_uvc;
    struct camera *c=calloc(1,sizeof *c);
    if (!c) return NULL;
    if (cam_open(c,path,V4L2_BUF_TYPE_VIDEO_CAPTURE)<0) goto fail;
    struct v4l2_format f={.type=c->type};
    f.fmt.pix=(struct v4l2_pix_format){.width=1920,.height=1080,
        .pixelformat=V4L2_PIX_FMT_MJPEG,.field=V4L2_FIELD_ANY};
    if (cam_ctl(c->fd,VIDIOC_S_FMT,&f)<0 || f.fmt.pix.pixelformat!=V4L2_PIX_FMT_MJPEG)
        goto fail;
    struct v4l2_streamparm parm={.type=c->type};
    parm.parm.capture.timeperframe=(struct v4l2_fract){1,20};
    cam_ctl(c->fd,VIDIOC_S_PARM,&parm);
    if (cam_start(c)<0) goto fail;
    fprintf(stderr,"UVC MJPEG %ux%u on %s\n",f.fmt.pix.width,f.fmt.pix.height,path);
    return c;
fail:
    stop(c);
    return NULL;
}
static int read_frame(void *ctx,const void **jpeg,size_t *size)
{
    int rc=cam_read(ctx,jpeg,size);
    if (rc>0) stats_record(INPUT_UVC,*size,0,0);
    return rc;
}
const struct video_source video_uvc={"UVC",start,read_frame,stop};
