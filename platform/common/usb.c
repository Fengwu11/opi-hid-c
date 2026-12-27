#define _POSIX_C_SOURCE 200809L
#include "hal/usb_hid.h"
#include <glob.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "kvm_linux.h"
static kvm_linux io;
static const char *node(const char *key,const char *fallback)
{
    const char *s=getenv(key);
    return s && *s ? s : fallback;
}
static int usb_open(kvm_hid *sink)
{
    int err=kvm_linux_open(&io,node("KVM_KBD","/dev/hidg0"),node("KVM_MOUSE","/dev/hidg2"),250);
    if (err) return -err;
    *sink=io.hid;
    return 0;
}
static void usb_close(void) { kvm_linux_close(&io); }
static int usb_connected(void)
{
    glob_t paths={0};
    int online=0;
    if (!glob("/sys/class/udc/*/state",0,NULL,&paths)) {
        for (size_t i=0;i<paths.gl_pathc && !online;i++) {
            FILE *f=fopen(paths.gl_pathv[i],"r");
            if (f) {
                char state[32];
                online=fscanf(f,"%31s",state)==1 && !strcmp(state,"configured");
                fclose(f);
            }
        }
    }
    globfree(&paths);
    return online;
}
const struct kvm_usb_ops kvm_usb={usb_open,usb_connected,usb_close};
