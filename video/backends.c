#include "pipeline.h"
#include "kvm_platform.h"
#include "kvm_config.h"
#include <stdlib.h>
#include <string.h>

void pipeline_init(struct encode_pipeline *p,struct encoder_params input,unsigned source_fps,const char *mode)
{
    *p=(struct encode_pipeline){.source=&video_hdmi,.input=input};
    p->backend=kvm_encoders();
    if (!p->backend) p->backend=&video_backend;
    p->avc.is_avc=1;
    p->layout=(struct frame_format){input.width,input.height,input.format,
                                    source_fps,1,{input.stride}};
    p->forced=mode && (!strcmp(mode,"hw") ||
                   (p->backend->force_mode && !strcmp(mode,p->backend->force_mode)));
    p->bitrate=config_encoder()?config_encoder()->bitrate:16000000;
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
