#ifndef KVM_PLATFORM_H
#define KVM_PLATFORM_H
#include "capture.h"
#include "kvm_config.h"

/* Resolve platform-specific paths and drivers once before serving.
 * Input names, paths and ops must remain valid until capture_stop(). */
struct kvm_platform {
    struct kvm_caps caps;
    struct video_input hdmi,uvc;
    int (*hdmi_present)(void);
    int (*uvc_present)(const char *path);
    int (*set_refresh)(unsigned hz);
    const char *settings_path;
};
int platform_init(struct kvm_platform *out,const char *legacy_uvc);
int platform_input_open(void);
void platform_input_close(void);
#endif
