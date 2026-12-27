#include "hal/http.h"
#include "transport.h"
#include "access.h"
#include "runtime.h"
#include <civetweb.h>
#include <string.h>

static int match(const char *v,const char *s) { return v && !strcmp(v,s); }

static int accept_ws(const struct mg_connection *conn,void *unused)
{
    struct mg_connection *c=(struct mg_connection *)conn;
    return !kvm_session_allowed(c) ||
           !match(mg_get_request_info(c)->local_uri,(const char *)unused);
}
static int send_message(void *ctx,int binary,const void *data,size_t size)
{
    int op=binary?MG_WEBSOCKET_OPCODE_BINARY:MG_WEBSOCKET_OPCODE_TEXT;
    return mg_websocket_write(ctx,op,data,size);
}
static void ready_ws(struct mg_connection *c,void *path)
{
    mg_set_user_connection_data(c,kvm_ws_open(path,c,send_message));
}
static int data_ws(struct mg_connection *c,int bits,char *data,size_t n,void *unused)
{
    (void)unused;
    return kvm_ws_message(mg_get_user_connection_data(c),bits,data,n);
}
static void close_ws(const struct mg_connection *conn,void *unused)
{
    (void)unused;
    struct mg_connection *c=(struct mg_connection *)conn;
    kvm_ws_close(mg_get_user_connection_data(c));
    mg_set_user_connection_data(c,NULL);
}
void transport_register(struct mg_context *ctx)
{
    const char *paths[]={"/video","/control","/console","/h264"};
    size_t count=runtime_caps().h264?4:3;
    for (size_t i=0;i<count;i++)
        mg_set_websocket_handler(ctx,paths[i],accept_ws,ready_ws,data_ws,close_ws,(void *)paths[i]);
}
