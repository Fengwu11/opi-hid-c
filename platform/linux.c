#define _POSIX_C_SOURCE 200809L
#include "kvm_platform.h"
#include "console.h"
#include <errno.h>
#include <pwd.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#if WITH_EDID
int board_edid(unsigned hz);
#endif
#if WITH_USB
#include "kvm_linux.h"
static kvm_linux io;
static const char *node(const char *key,const char *fallback)
{
    const char *s=getenv(key);
    return s && *s ? s : fallback;
}
#endif

int platform_input_open(void)
{
#if WITH_USB
    int err=kvm_linux_open(&io,node("KVM_KBD","/dev/hidg0"),node("KVM_MOUSE","/dev/hidg2"),250);
    if (err) return -err;
    console_init(&io.hid);
#else
    console_init(NULL);
#endif
    return 0;
}
void platform_input_close(void)
{
#if WITH_USB
    kvm_linux_close(&io);
#endif
}

static char file[4096];
static int setup_path(void)
{
    const char *custom=getenv("KVM_CONFIG");
    if (custom && *custom) {
        if (strlen(custom)>=sizeof file) return -1;
        strcpy(file,custom);
        return 0;
    }
    struct passwd *owner=getpwuid(geteuid());
    if (!owner || strlen(owner->pw_dir)+40>=sizeof file) return -1;
    strcpy(file,owner->pw_dir);
    strcat(file,"/.config");
    if (mkdir(file,0700) && errno!=EEXIST) return -1;
    strcat(file,"/opi-kvm");
    if (mkdir(file,0700) && errno!=EEXIST) return -1;
    strcat(file,"/settings.json");
    return 0;
}

int platform_init(struct kvm_platform *out,const char *legacy)
{
    if (setup_path()) return EIO;
    *out=(struct kvm_platform){
        .settings_path=file,
        .caps={.hdmi=WITH_HDMI,.uvc=WITH_UVC,.mpp=WITH_MPP,
               .h264=WITH_H264,.usb=WITH_USB,.edid=WITH_EDID},
#if WITH_HDMI
        .hdmi={&video_hdmi,getenv("KVM_HDMI")},
        .hdmi_present=hdmi_present,
#endif
#if WITH_UVC
        .uvc={&video_uvc,legacy?legacy:getenv("KVM_UVC")},
        .uvc_present=uvc_present,
#endif
#if WITH_EDID
        .set_refresh=board_edid,
#endif
    };
    (void)legacy;
    const char *pref=getenv("KVM_REFRESH");
    if (getenv("KVM_HDMI") || (pref && !strcmp(pref,"keep"))) out->caps.edid=0;
    return 0;
}
