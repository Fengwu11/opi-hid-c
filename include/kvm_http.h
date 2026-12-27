#ifndef KVM_HTTP_H
#define KVM_HTTP_H
#include <signal.h>
int http_run(volatile sig_atomic_t *finish);
#endif
