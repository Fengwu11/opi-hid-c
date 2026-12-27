#include "kvm_startup.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned override(const char *key,unsigned fallback,unsigned max)
{
    const char *value=getenv(key);
    if (!value || !*value) return fallback;
    char *end;
    unsigned long x=strtoul(value,&end,10);
    return !*end && x && x<=max?(unsigned)x:fallback;
}

/* Priority: built-in defaults, persisted settings, then CLI/environment. */
int startup_config(struct kvm_config *out,struct kvm_caps caps,
                   const char *file,int legacy)
{
    struct kvm_config defaults=config_defaults(caps);
    struct kvm_config current=defaults;
    int rc=file?config_load(file,&current):0;
    if (!caps.edid) current.refresh=0;
    if (!caps.usb) current.keyboard=current.mouse=0;
    if (!caps.h264) current.codec=CODEC_MJPEG;
    if (rc<0 || !config_valid(&current,caps)) {
        fprintf(stderr,"Invalid saved configuration, using defaults\n");
        current=defaults;
    }
    const char *source=legacy?"uvc":getenv("KVM_SOURCE");
    if (source && *source) {
        unsigned i=0;
        while (i<=SOURCE_UVC && strcmp(config_source(i),source)) i++;
        current.source=i;
        if (i==SOURCE_UVC) current.codec=CODEC_MJPEG;
    }
    current.fps=override("KVM_FPS",current.fps,120);
    current.quality=override("KVM_JPEG_QUALITY",current.quality,95);
    current.h264_fps=override("KVM_H264_FPS",current.h264_fps,120);
    current.bitrate=override("KVM_H264_MBPS",current.bitrate/1000000,80)*1000000;
    if (caps.edid) current.refresh=override("KVM_REFRESH",current.refresh,120);
    if (!config_valid(&current,caps)) return EINVAL;
    *out=current;
    return 0;
}
