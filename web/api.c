#define _POSIX_C_SOURCE 200809L
#include "api.h"
#include "access.h"
#include "metrics.h"
#include "runtime.h"
#include "capture.h"
#include <civetweb.h>
#include <errno.h>
#include <glob.h>
#include <stdio.h>
#include <string.h>

static const char *boolean(int value) { return value?"true":"false"; }
static int reply(struct mg_connection *c,int status,const char *data)
{
    const char *reason=status==200?"OK":status==403?"Forbidden":status==404?"Not Found":
                       status==500?"Internal Server Error":"Bad Request";
    mg_printf(c,"HTTP/1.1 %d %s\r\nContent-Type: application/json\r\n"
                "Cache-Control: no-store\r\nContent-Length: %zu\r\n\r\n",status,reason,strlen(data));
    mg_write(c,data,strlen(data));
    return status;
}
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
static int update(struct mg_connection *c,struct kvm_config *cfg)
{
    const struct mg_request_info *r=mg_get_request_info(c);
    const char *type=mg_get_header(c,"Content-Type");
    if (!kvm_session_allowed(c)) return reply(c,403,"{\"error\":\"origin_or_session\"}");
    if (!type || strcmp(type,"application/json") || r->content_length<=0 ||
        r->content_length>CONFIG_MAX || mg_get_header(c,"Transfer-Encoding"))
        return reply(c,400,"{\"error\":\"expected_json\"}");
    char body[CONFIG_MAX+1];
    size_t got=0,n=(size_t)r->content_length;
    while (got<n) {
        int count=mg_read(c,body+got,n-got);
        if (count<=0) return reply(c,400,"{\"error\":\"short_body\"}");
        got+=(size_t)count;
    }
    body[n]=0;
    int rc=memchr(body,0,n)?EINVAL:runtime_patch(body,cfg);
    if (rc==EINVAL) return reply(c,400,"{\"error\":\"invalid_config\"}");
    if (rc) return reply(c,500,"{\"error\":\"apply_failed\"}");
    return 0;
}
int api_request(struct mg_connection *c)
{
    const struct mg_request_info *r=mg_get_request_info(c);
    const char *path=r->local_uri;
    int post=!strcmp(r->request_method,"POST");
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
                   "\"civetweb\":\"%s\"}",kvm_listen(),boolean(kvm_auth_enabled()),mg_version());
    } else if (!strcmp(path,"/api/capabilities")) {
        n=snprintf(buf,sizeof buf,"{\"hdmi\":%s,\"uvc\":%s,\"mpp\":%s,\"h264\":%s,\"usb\":%s,"
                   "\"edid\":%s,\"hdmi_present\":%s,\"uvc_present\":%s}",
                   boolean(caps.hdmi),boolean(caps.uvc),boolean(caps.mpp),boolean(caps.h264),
                   boolean(caps.usb),boolean(caps.edid),boolean(runtime_has_hdmi()),boolean(runtime_has_uvc()));
    } else if (!strcmp(path,"/api/video/status")) {
        struct kvm_config cfg=runtime_config();
        const char *name=capture_source_name();
        n=snprintf(buf,sizeof buf,"{\"source\":\"%s\",\"active\":\"%s\",\"codec\":\"%s\"}",
                   config_source(cfg.source),!name?"none":!strcmp(name,"HDMI IN")?"hdmi":"uvc",
                   config_codec(cfg.codec));
    } else if (!strcmp(path,"/api/usb/status")) {
        struct kvm_config cfg=runtime_config();
        n=snprintf(buf,sizeof buf,"{\"configured\":%s,\"keyboard\":%s,\"mouse\":%s}",
                   boolean(caps.usb && usb_connected()),boolean(cfg.keyboard),boolean(cfg.mouse));
    } else return reply(c,404,"{}");
    if (n<0 || (size_t)n>=sizeof buf) return reply(c,500,"{}");
    return reply(c,200,buf);
}
