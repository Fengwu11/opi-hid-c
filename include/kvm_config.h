#ifndef KVM_CONFIG_H
#define KVM_CONFIG_H
#include <stddef.h>
enum input_mode { SOURCE_AUTO, SOURCE_HDMI, SOURCE_UVC };
enum codec_mode { CODEC_MJPEG, CODEC_H264 };
struct kvm_config {
    unsigned source,codec,fps,quality,h264_fps,bitrate,refresh,keyboard,mouse;
};
struct kvm_caps { int hdmi,uvc,accelerated,h264,usb,edid; };
#define CONFIG_MAX 2048
const char *config_source(unsigned id);
const char *config_codec(unsigned id);
struct kvm_config config_defaults(struct kvm_caps caps);
int config_valid(const struct kvm_config *c,struct kvm_caps caps);
/* Parse a strict partial JSON update into a copy. Commit only on success. */
int config_patch(struct kvm_config *c,const char *json);
int config_json(const struct kvm_config *c,char *buf,size_t n);
int config_load(const char *path,struct kvm_config *c);
int config_save(const char *path,const struct kvm_config *c);
/* Change encoder options only while the capture workers are stopped. */
void config_set_encoder(const struct kvm_config *c);
const struct kvm_config *config_encoder(void);
#endif
