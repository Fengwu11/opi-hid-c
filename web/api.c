#include "api.h"
#include "access.h"
#include "hal/http.h"
#include <civetweb.h>
#include <string.h>

static int read_body(void *ctx,char *buf,size_t size) { return mg_read(ctx,buf,size); }
static int reply(void *c,int status,const char *data)
{
    const char *reason=status==200?"OK":status==403?"Forbidden":status==404?"Not Found":
                       status==500?"Internal Server Error":"Bad Request";
    mg_printf(c,"HTTP/1.1 %d %s\r\nContent-Type: application/json\r\n"
                "Cache-Control: no-store\r\nContent-Length: %zu\r\n\r\n",status,reason,strlen(data));
    mg_write(c,data,strlen(data));
    return status;
}
int api_request(struct mg_connection *c)
{
    const struct mg_request_info *r=mg_get_request_info(c);
    struct kvm_request request={
        .ctx=c,.method=r->request_method,.path=r->local_uri,
        .content_type=mg_get_header(c,"Content-Type"),.content_length=r->content_length,
        .transfer_encoded=mg_get_header(c,"Transfer-Encoding")!=NULL,
        .session_allowed=!strcmp(r->request_method,"POST") && kvm_session_allowed(c),
        .listen=kvm_listen(),.auth=kvm_auth_enabled(),.server_version=mg_version(),
        .read=read_body,.reply=reply
    };
    return kvm_api_dispatch(&request);
}
