#ifndef KVM_STARTUP_H
#define KVM_STARTUP_H
#include "kvm_config.h"
int startup_config(struct kvm_config *out,struct kvm_caps caps,
                   const char *path,int legacy_uvc);
#endif
