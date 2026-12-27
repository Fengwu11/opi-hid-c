#define _POSIX_C_SOURCE 200809L
#include "runtime.h"
#include "console.h"
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include "kvm_platform.h"
#include "kvm_startup.h"

/* Serialize changes independently of HTTP. Capture workers read encoder
 * options only between capture_start() and capture_stop(). */
static pthread_mutex_t changes=PTHREAD_MUTEX_INITIALIZER;
static struct kvm_config current;
static struct kvm_platform platform;
struct kvm_caps runtime_caps(void) { return platform.caps; }
struct kvm_config runtime_config(void)
{
    pthread_mutex_lock(&changes);
    struct kvm_config copy=current;
    pthread_mutex_unlock(&changes);
    return copy;
}
int runtime_has_hdmi(void)
{
    return platform.hdmi_present && platform.hdmi_present();
}
int runtime_has_uvc(void)
{
    return platform.uvc_present && platform.uvc_present(platform.uvc.path);
}
static int refresh(unsigned hz)
{
    if (platform.caps.edid && hz && platform.set_refresh)
        return platform.set_refresh(hz);
    return 0;
}
static int launch(const struct kvm_config *cfg)
{
    struct video_input inputs[2];
    size_t n=0;
    config_set_encoder(cfg);
    if (platform.hdmi.ops && cfg->source!=SOURCE_UVC) inputs[n++]=platform.hdmi;
    if (platform.uvc.ops && cfg->source!=SOURCE_HDMI) inputs[n++]=platform.uvc;
    return n?capture_start(inputs,n):EINVAL;
}
int runtime_start(const char *legacy)
{
    int rc=platform_init(&platform,legacy);
    if (rc) return rc;
    rc=startup_config(&current,platform.caps,platform.settings_path,legacy!=NULL);
    if (rc) return rc;
    if (current.source!=SOURCE_UVC && runtime_has_hdmi() && refresh(current.refresh))
        fprintf(stderr,"Could not select HDMI refresh, keeping existing timings\n");
    console_devices(current.keyboard,current.mouse);
    return launch(&current);
}
static int apply(struct kvm_config *next)
{
    int edid=next->refresh!=current.refresh ||
        (current.source==SOURCE_UVC && next->source!=SOURCE_UVC && runtime_has_hdmi());
    int restart=edid || next->source!=current.source || next->fps!=current.fps ||
        next->quality!=current.quality || next->h264_fps!=current.h264_fps ||
        next->bitrate!=current.bitrate;
    if (restart) {
        capture_stop();
        console_tick();
        if ((edid && refresh(next->refresh)) || launch(next)) goto rollback;
    }
    if (config_save(platform.settings_path,next)) {
        if (!restart) return EIO;
        capture_stop();
        goto rollback;
    }
    console_devices(next->keyboard,next->mouse);
    current=*next;
    fprintf(stderr,"Settings applied: source=%s codec=%s fps=%u quality=%u H264=%u/%u\n",
            config_source(next->source),config_codec(next->codec),next->fps,next->quality,
            next->h264_fps,next->bitrate);
    return 0;
rollback:
    if (edid) refresh(current.refresh);
    if (launch(&current)) fprintf(stderr,"Failed to resume previous capture\n");
    return EIO;
}
int runtime_patch(const char *json,struct kvm_config *result)
{
    pthread_mutex_lock(&changes);
    struct kvm_config next=current;
    int rc=EINVAL;
    if (!config_patch(&next,json) && config_valid(&next,platform.caps)) rc=apply(&next);
    *result=current;
    pthread_mutex_unlock(&changes);
    return rc;
}
