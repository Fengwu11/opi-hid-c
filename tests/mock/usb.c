#include "hal/usb_hid.h"
#include <assert.h>
static int online;
static int write_report(void *ctx,enum kvm_device dev,const uint8_t *data,size_t n)
{
    (void)ctx; (void)dev; (void)data;
    assert(online && n);
    return 0;
}
static int start(kvm_hid *sink)
{
    *sink=(kvm_hid){write_report,NULL};
    online=1;
    return 0;
}
static void stop(void) { online=0; }
static int connected(void) { return online; }
const struct kvm_usb_ops kvm_usb={start,connected,stop};
