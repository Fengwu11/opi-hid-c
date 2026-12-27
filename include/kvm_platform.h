#ifndef KVM_PLATFORM_H
#define KVM_PLATFORM_H
#include "capture.h"
#include "hal/video_input.h"
#include "kvm_encoder.h"
#include "kvm_config.h"
#include "hal/usb_hid.h"
#include "kvm_http.h"

#define KVM_INPUTS 8
struct kvm_input {
    struct video_input input;
    enum input_mode role;
    int priority;
    int (*present)(const char *path);
};
struct kvm_platform {
    struct kvm_input inputs[KVM_INPUTS];
    size_t count;
    const struct kvm_usb_ops *usb;
    const struct kvm_http_ops *http;
    int (*set_refresh)(unsigned hz);
    const char *settings_path; /* NULL: in-memory settings */
    const struct raw_input *raw;
    const struct encoder_backend *encoders;
    int legacy_uvc;
};
/* NULL for stand-alone capture users that use link-time port defaults. */
const struct raw_input *kvm_input_driver(void);
const struct encoder_backend *kvm_encoders(void);
int platform_init(struct kvm_platform *out,const char *legacy_uvc);
/* Descending priority, stable order for ties. */
int kvm_register_input(struct kvm_platform *p,struct kvm_input input);
#endif
