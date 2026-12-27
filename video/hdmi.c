/* Bind a raw video port to the existing capture API. No SDK or ioctl here. */
#include "hal/video_input.h"
#include "pipeline.h"
#include "kvm_config.h"
#include "kvm_platform.h"
#include "kvm_stats.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct receiver {
    const struct raw_input *driver;
    void *input;
    struct frame_format layout;
    struct encode_pipeline pipeline;
};

int hdmi_present(void)
{
    const struct raw_input *ops=kvm_input_driver();
    if (!ops) ops=&kvm_raw_input;
    return !ops->present || ops->present(getenv("KVM_HDMI"));
}
static void stop(void *ctx)
{
    struct receiver *r=ctx;
    pipeline_stop(&r->pipeline);
    if (r->input) r->driver->close(r->input);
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
    struct receiver *r=calloc(1,sizeof *r);
    if (!r) return NULL;
    struct frame_format *l=&r->layout;
    r->driver=kvm_input_driver();
    if (!r->driver) r->driver=&kvm_raw_input;
    r->input=r->driver->open(path,l);
    if (!r->input || !l->width || !l->height || !l->stride[0] || !l->format ||
        !l->planes || l->planes>KVM_MAX_PLANES || !l->fps) {
        stop(r);
        return NULL;
    }
    const struct kvm_config *cfg=config_encoder();
    const char *mode=getenv("KVM_ENCODER");
    const struct encoder_backend *backend=kvm_encoders();
    if (!backend) backend=&video_backend;
    unsigned def=backend->jpeg && (!mode || strcmp(mode,"sw"))?l->fps:45;
    unsigned fps=cfg?cfg->fps:setting("KVM_FPS",def,1,120);
    unsigned quality=cfg?cfg->quality:setting("KVM_JPEG_QUALITY",82,30,95);
    if (fps>l->fps) fps=l->fps;
    struct encoder_params params={l->width,l->height,l->stride[0],l->format,quality,fps};
    pipeline_init(&r->pipeline,params,l->fps,mode);
    r->pipeline.layout=*l;
    return r;
}
static int read_frame(void *ctx,const void **jpeg,size_t *size)
{
    struct receiver *r=ctx;
    struct video_frame frame={0};
    int rc=r->driver->read(r->input,&frame);
    if (rc>0) {
        rc=-1;
        if (frame_valid(&frame,&r->layout)) {
            size_t bytes=0;
            for (unsigned i=0;i<frame.layout.planes;i++) bytes+=frame.plane[i].size;
            stats_record(INPUT_HDMI,bytes,0,0);
            rc=pipeline_process_frame(&r->pipeline,&frame,jpeg,size);
        }
    }
    frame_release(&frame);
    return rc;
}
const struct video_source video_hdmi={"HDMI IN",start,read_frame,stop};
