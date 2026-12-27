#ifndef KVM_LINUX_H
#define KVM_LINUX_H
#include "kvm_hid.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
    kvm_hid hid;
    int fd[2];
    int timeout_ms;
} kvm_linux;
/* Keep the object at a stable address until close. One writer per device pair.
 * The caller owns the session and must release held inputs on disconnect. */
int kvm_linux_open(kvm_linux *io, const char *kbd, const char *mouse, int timeout_ms);
void kvm_linux_close(kvm_linux *io);
#ifdef __cplusplus
}
#endif
#endif
