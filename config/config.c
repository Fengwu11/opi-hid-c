#include "kvm_config.h"

static struct kvm_config options;
static int configured;

void config_set_encoder(const struct kvm_config *c)
{
    options=*c;
    configured=1;
}
const struct kvm_config *config_encoder(void) { return configured?&options:NULL; }

struct kvm_config config_defaults(struct kvm_caps caps)
{
    return (struct kvm_config){
        .fps=caps.accelerated?120:45,.quality=82,.h264_fps=60,.bitrate=16000000,
        .refresh=caps.edid?120:0,.keyboard=caps.usb,.mouse=caps.usb};
}
int config_valid(const struct kvm_config *c,struct kvm_caps caps)
{
    return c->source<=SOURCE_UVC && c->codec<=CODEC_H264 &&
        (c->source!=SOURCE_HDMI || caps.hdmi) &&
        (c->source!=SOURCE_UVC || caps.uvc) &&
        (!c->codec || (caps.h264 && c->source!=SOURCE_UVC)) &&
        c->fps>=1 && c->fps<=120 && c->quality>=30 && c->quality<=95 &&
        c->h264_fps>=1 && c->h264_fps<=120 &&
        c->bitrate>=1000000 && c->bitrate<=80000000 && !(c->bitrate%1000000) &&
        (caps.edid?(c->refresh==60 || c->refresh==120):!c->refresh) &&
        c->keyboard<=(unsigned)caps.usb && c->mouse<=(unsigned)caps.usb;
}
