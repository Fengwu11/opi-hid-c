#include "hal/http.h"
#include "kvm.h"
#include "metrics.h"
#include <string.h>
#include <errno.h>
#include <stdio.h>

static const char *boolean(int value) { return value?"true":"false"; }
static int reply(const struct kvm_request *request,int status,const char *json)
{
    return request->reply(request->ctx,status,json);
}
static int update(const struct kvm_request *c,struct kvm_config *cfg)
{
    const char *type=c->content_type;
    if (!c->session_allowed) return reply(c,403,"{\"error\":\"origin_or_session\"}");
    if (!c->read || !type || strcmp(type,"application/json") || c->content_length<=0 ||
        c->content_length>CONFIG_MAX || c->transfer_encoded)
        return reply(c,400,"{\"error\":\"expected_json\"}");
    char body[CONFIG_MAX+1];
    size_t got=0,n=(size_t)c->content_length;
    while (got<n) {
        int count=c->read(c->ctx,body+got,n-got);
        if (count<=0 || (size_t)count>n-got) return reply(c,400,"{\"error\":\"short_body\"}");
        got+=(size_t)count;
    }
    body[n]=0;
    int rc=memchr(body,0,n)?EINVAL:runtime_patch(body,cfg);
    if (rc==EINVAL) return reply(c,400,"{\"error\":\"invalid_config\"}");
    if (rc) return reply(c,500,"{\"error\":\"apply_failed\"}");
    return 0;
}
int kvm_api_dispatch(const struct kvm_request *c)
{
    if (!c || !c->path || !c->method || !c->reply) return 400;
    if (strcmp(c->method,"POST") && strcmp(c->method,"GET")) return reply(c,404,"{}");
    const char *path=c->path;
    int post=!strcmp(c->method,"POST");
    char buf[CONFIG_MAX];
    int n;
    struct kvm_caps caps=runtime_caps();
    if (post && strcmp(path,"/api/config")) return reply(c,404,"{}");
    if (!strcmp(path,"/api/config") || !strcmp(path,"/api/defaults")) {
        struct kvm_config cfg;
        if (post) {
            int rc=update(c,&cfg);
            if (rc) return rc;
        } else cfg=!strcmp(path,"/api/defaults")?config_defaults(caps):runtime_config();
        n=config_json(&cfg,buf,sizeof buf);
    } else if (!strcmp(path,"/api/stats")) {
        n=metrics_json(buf,sizeof buf);
    } else if (!strcmp(path,"/api/info")) {
        n=snprintf(buf,sizeof buf,"{\"name\":\"KVM\",\"http\":{\"listen\":\"%s\",\"auth\":%s},"
                   "\"civetweb\":\"%s\"}",c->listen?c->listen:"",boolean(c->auth),c->server_version?c->server_version:"");
    } else if (!strcmp(path,"/api/capabilities")) {
        n=snprintf(buf,sizeof buf,"{\"hdmi\":%s,\"uvc\":%s,\"mpp\":%s,\"h264\":%s,\"usb\":%s,"
                   "\"edid\":%s,\"hdmi_present\":%s,\"uvc_present\":%s}",
                   boolean(caps.hdmi),boolean(caps.uvc),boolean(caps.accelerated),boolean(caps.h264),
                   boolean(caps.usb),boolean(caps.edid),boolean(runtime_has_hdmi()),boolean(runtime_has_uvc()));
    } else if (!strcmp(path,"/api/video/status")) {
        struct kvm_config cfg=runtime_config();
        n=snprintf(buf,sizeof buf,"{\"source\":\"%s\",\"active\":\"%s\",\"codec\":\"%s\"}",
                   config_source(cfg.source),kvm_active_source(),
                   config_codec(cfg.codec));
    } else if (!strcmp(path,"/api/usb/status")) {
        struct kvm_config cfg=runtime_config();
        n=snprintf(buf,sizeof buf,"{\"configured\":%s,\"keyboard\":%s,\"mouse\":%s}",
                   boolean(caps.usb && kvm_usb_connected()),boolean(cfg.keyboard),boolean(cfg.mouse));
    } else return reply(c,404,"{}");
    if (n<0 || (size_t)n>=sizeof buf) return reply(c,500,"{}");
    return reply(c,200,buf);
}
