#ifndef KVM_CONSOLE_H
#define KVM_CONSOLE_H
#include "capture.h"
#include "kvm_hid.h"
#include "kvm_http.h" /* Preserve the original combined header for callers. */
struct viewer { struct video_cursor video; int64_t frame; };
void console_init(kvm_hid *device);
int console_readonly(void);
void console_tick(void);
void console_devices(int keyboard,int mouse);
void console_disconnect(struct viewer *v);
const char *console_input(struct viewer *v,int binary,const uint8_t *data,size_t n);
#endif
