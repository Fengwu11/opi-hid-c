#ifndef KVM_USB_HID_H
#define KVM_USB_HID_H
#include "kvm_hid.h"

/* open fills the existing HID report sink. Return positive errno on failure. */
struct kvm_usb_ops {
    int (*open)(kvm_hid *sink);
    int (*connected)(void);
    void (*close)(void);
};
extern const struct kvm_usb_ops kvm_usb;
#endif
