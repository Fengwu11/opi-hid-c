#ifndef KVM_RUNTIME_H
#define KVM_RUNTIME_H
#include "kvm_config.h"
int runtime_start(const char *legacy_uvc);
struct kvm_config runtime_config(void);
struct kvm_caps runtime_caps(void);
int runtime_patch(const char *json,struct kvm_config *result);
int runtime_has_hdmi(void);
int runtime_has_uvc(void);
#endif
