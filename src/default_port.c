#include "kvm.h"

int runtime_start(const char *legacy)
{
    struct kvm_platform p;
    int rc=platform_init(&p,legacy);
    if (rc || (rc=kvm_init(&p))) return rc;
    return kvm_start();
}
