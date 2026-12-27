#define _POSIX_C_SOURCE 200809L
#include "kvm_platform.h"
#include "kvm_encoder.h"
#include "hal/video_input.h"
#include <errno.h>
#include <pwd.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#if WITH_EDID
int board_edid(unsigned hz);
#endif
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
#if WITH_USB
        .usb=&kvm_usb,
#endif
#if WITH_EDID
        .set_refresh=board_edid,
#endif
    };
    out->legacy_uvc=legacy!=NULL;
#if WITH_HDMI
    if (kvm_register_input(out,(struct kvm_input){
        {&video_hdmi,getenv("KVM_HDMI")},SOURCE_HDMI,100,kvm_raw_input.present})) return EINVAL;
    out->raw=&kvm_raw_input;
    out->encoders=&video_backend;
#endif
#if WITH_UVC
    if (kvm_register_input(out,(struct kvm_input){
        {&video_uvc,legacy?legacy:getenv("KVM_UVC")},SOURCE_UVC,50,uvc_present})) return EINVAL;
#endif
    const char *pref=getenv("KVM_REFRESH");
    if (getenv("KVM_HDMI") || (pref && !strcmp(pref,"keep"))) out->set_refresh=NULL;
    return 0;
}
