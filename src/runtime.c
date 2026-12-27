#define _POSIX_C_SOURCE 200809L
#include "kvm.h"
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
static struct kvm_caps caps;
static int ready,running;
static kvm_hid hid;
struct kvm_caps runtime_caps(void) { return caps; }
const struct raw_input *kvm_input_driver(void) { return ready?platform.raw:NULL; }
const struct encoder_backend *kvm_encoders(void) { return ready?platform.encoders:NULL; }

int kvm_register_input(struct kvm_platform *p,struct kvm_input input)
{
    if (!p || p->count>=KVM_INPUTS || !input.input.ops ||
        (input.role!=SOURCE_HDMI && input.role!=SOURCE_UVC)) return EINVAL;
    size_t i=p->count++;
    while (i && p->inputs[i-1].priority<input.priority) {
        p->inputs[i]=p->inputs[i-1];
        i--;
    }
    p->inputs[i]=input;
    return 0;
}
int kvm_init(const struct kvm_platform *p)
{
    if (running) return EBUSY;
    ready=0;
    if (!p || p->count>KVM_INPUTS ||
        (p->usb && (!p->usb->open || !p->usb->close)) ||
        (p->http && !p->http->run)) return EINVAL;
    if (p->raw && (!p->raw->open || !p->raw->read || !p->raw->close)) return EINVAL;
    caps=(struct kvm_caps){.usb=p->usb!=NULL,.edid=p->set_refresh!=NULL,
                           .accelerated=p->encoders && p->encoders->jpeg,
                           .h264=WITH_H264 && p->encoders && p->encoders->avc};
    for (size_t i=0;i<p->count;i++) {
        const struct kvm_input *in=&p->inputs[i];
        if (!in->input.ops || !in->input.ops->name || !in->input.ops->open ||
            !in->input.ops->read || !in->input.ops->close) return EINVAL;
        if (in->role==SOURCE_HDMI) caps.hdmi=1;
        else if (in->role==SOURCE_UVC) caps.uvc=1;
        else return EINVAL;
    }
    if (!caps.hdmi) caps.edid=caps.h264=caps.accelerated=0;
    platform=*p;
    ready=1;
    return 0;
}
int kvm_usb_connected(void)
{
    return platform.usb && platform.usb->connected && platform.usb->connected();
}
const char *kvm_active_source(void)
{
    const struct video_source *active=capture_active();
    for (size_t i=0;i<platform.count;i++)
        if (platform.inputs[i].input.ops==active) return config_source(platform.inputs[i].role);
    return "none";
}
struct kvm_config runtime_config(void)
{
    pthread_mutex_lock(&changes);
    struct kvm_config copy=current;
    pthread_mutex_unlock(&changes);
    return copy;
}
static int present(enum input_mode role)
{
    for (size_t i=0;i<platform.count;i++) {
        const struct kvm_input *in=&platform.inputs[i];
        if (in->role==role && (!in->present || in->present(in->input.path))) return 1;
    }
    return 0;
}
int runtime_has_hdmi(void) { return present(SOURCE_HDMI); }
int runtime_has_uvc(void) { return present(SOURCE_UVC); }
static int refresh(unsigned hz)
{
    if (caps.edid && hz && platform.set_refresh)
        return platform.set_refresh(hz);
    return 0;
}
static int launch(const struct kvm_config *cfg)
{
    struct video_input inputs[KVM_INPUTS];
    size_t n=0;
    config_set_encoder(cfg);
    for (size_t i=0;i<platform.count;i++) {
        const struct kvm_input *in=&platform.inputs[i];
        if (cfg->source==SOURCE_AUTO || cfg->source==in->role) inputs[n++]=in->input;
    }
    return n?capture_start(inputs,n):platform.count?EINVAL:0;
}
int kvm_start(void)
{
    if (!ready || running) return running?EBUSY:EINVAL;
    int rc=startup_config(&current,caps,platform.settings_path,platform.legacy_uvc);
    if (rc) return rc;
    if (platform.usb && (rc=platform.usb->open(&hid))) return rc;
    console_init(platform.usb?&hid:NULL);
    capture_on_demand(1);
    if (current.source!=SOURCE_UVC && runtime_has_hdmi() && refresh(current.refresh))
        fprintf(stderr,"Could not select HDMI refresh, keeping existing timings\n");
    console_devices(current.keyboard,current.mouse);
    rc=launch(&current);
    if (rc) {
        console_init(NULL);
        if (platform.usb) platform.usb->close();
        return rc;
    }
    running=1;
    return 0;
}
int kvm_run(volatile sig_atomic_t *finish)
{
    if (!running || !finish) return EINVAL;
    return platform.http?platform.http->run(finish):ENOSYS;
}
void kvm_stop(void)
{
    if (!running) { ready=0; return; }
    capture_stop();
    console_tick();
    console_devices(0,0);
    console_init(NULL);
    if (platform.usb) platform.usb->close();
    capture_on_demand(0);
    running=ready=0;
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
    if (platform.settings_path && config_save(platform.settings_path,next)) {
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
    if (running && !config_patch(&next,json) && config_valid(&next,caps)) rc=apply(&next);
    *result=current;
    pthread_mutex_unlock(&changes);
    return rc;
}
