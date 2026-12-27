#ifndef KVM_H
#define KVM_H
#include "kvm_platform.h"
#include "kvm_stats.h"
#include "kvm_stream.h"
#include "runtime.h"

/* One process-wide instance. Serialize lifecycle calls. The application
 * owns all registered drivers and strings until kvm_stop returns. */
int kvm_init(const struct kvm_platform *platform);
int kvm_start(void);
int kvm_run(volatile sig_atomic_t *finish);
void kvm_stop(void);
int kvm_usb_connected(void);
const char *kvm_active_source(void);
#endif
