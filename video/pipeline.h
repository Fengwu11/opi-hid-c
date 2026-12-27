#ifndef KVM_PIPELINE_H
#define KVM_PIPELINE_H
#include "kvm_encoder.h"
#include "capture.h"
struct encode_lane {
    const struct video_encoder *ops;
    void *ctx;
    struct kvm_packet packet;
    unsigned fps,unpaced,is_avc;
    int64_t next,retry;
};
struct encode_pipeline {
    const struct video_source *source;
    const struct encoder_backend *backend;
    struct encoder_params input;
    struct frame_format layout;
    unsigned bitrate;
    struct encode_lane jpeg,avc;
    int software,forced;
};
void pipeline_init(struct encode_pipeline *p,struct encoder_params input,unsigned source_fps,const char *mode);
int pipeline_process_frame(struct encode_pipeline *p,const struct video_frame *frame,
                           const void **jpeg,size_t *size);
int pipeline_process(struct encode_pipeline *p,const void *src,int fd,
                     const void **jpeg,size_t *size);
void pipeline_stop(struct encode_pipeline *p);
#endif
