#ifndef KVM_PIPELINE_H
#define KVM_PIPELINE_H
#include "kvm_encoder.h"
#include "capture.h"
struct encode_lane {
    const struct video_encoder *ops;
    void *ctx;
    unsigned fps,unpaced;
    int64_t next,retry;
};
struct encode_pipeline {
    const struct video_source *source;
    struct encoder_params input;
    struct encode_lane jpeg,avc;
    int software,forced;
};
void pipeline_init(struct encode_pipeline *p,struct encoder_params input,unsigned source_fps,const char *mode);
int pipeline_process(struct encode_pipeline *p,const void *src,int fd,
                     const void **jpeg,size_t *size);
void pipeline_stop(struct encode_pipeline *p);
#endif
