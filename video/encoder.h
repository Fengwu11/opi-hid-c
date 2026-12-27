#ifndef KVM_VIDEO_ENCODER_H
#define KVM_VIDEO_ENCODER_H
#include "v4l.h"
#include "kvm_encoder.h"
void mpp_encode_pair(void *jpeg,void *avc,const void *src,int fd,
                     struct encoded_packet *jpg,struct encoded_packet *video);
extern const struct video_encoder jpeg_software,jpeg_rockchip,avc_rockchip;
#endif
