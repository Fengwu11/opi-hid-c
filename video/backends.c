/* Select concrete encoders here. No platform SDK headers in the scheduler. */
#include "encoder.h"
#include "pipeline.h"
#include "kvm_config.h"
#include <stdlib.h>
#include <string.h>

const struct encoder_backend video_backend={
    .software=&jpeg_software,
#if WITH_MPP
    .jpeg=&jpeg_rockchip,
#if WITH_H264
    .avc=&avc_rockchip,
    .pair=mpp_encode_pair,
#endif
#endif
};

void pipeline_init(struct encode_pipeline *p,struct encoder_params input,unsigned source_fps,const char *mode)
{
    *p=(struct encode_pipeline){.source=&video_hdmi,.input=input};
    p->forced=mode && !strcmp(mode,"mpp");
    p->software=mode && !strcmp(mode,"sw");
    p->jpeg.fps=input.fps;
    p->jpeg.unpaced=input.fps>=source_fps;
#if WITH_H264
    const char *s=getenv("KVM_H264_FPS");
    char *end=NULL;
    long limit=s?strtol(s,&end,10):60;
    if (limit<1 || limit>120 || (end && *end)) limit=60;
    if (config_encoder()) limit=config_encoder()->h264_fps;
    p->avc.fps=source_fps<(unsigned)limit?source_fps:(unsigned)limit;
    p->avc.unpaced=p->avc.fps>=source_fps;
#endif
}
