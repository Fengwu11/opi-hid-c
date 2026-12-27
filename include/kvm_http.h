#ifndef KVM_HTTP_H
#define KVM_HTTP_H
#include <signal.h>
#include <stddef.h>

struct kvm_http_ops {
    int (*run)(volatile sig_atomic_t *finish);
};
extern const struct kvm_http_ops kvm_http;
int http_run(volatile sig_atomic_t *finish);
#endif
