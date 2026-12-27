#define _POSIX_C_SOURCE 200809L
#include "capture.h"
#include "console.h"
#include <civetweb.h>
#include "access.h"
#include "kvm_stream.h"
#include "runtime.h"
#include "transport.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int match(const char *v,const char *s) { return v && !strcmp(v,s); }

static int accept_ws(const struct mg_connection *conn,void *unused)
{
    struct mg_connection *c=(struct mg_connection *)conn;
    return !kvm_session_allowed(c) ||
           !match(mg_get_request_info(c)->local_uri,(const char *)unused);
}
static void ready_ws(struct mg_connection *c,void *unused)
{
    (void)unused;
    mg_set_user_connection_data(c,calloc(1,sizeof(struct viewer)));
}
static int reply(struct mg_connection *c,const char *s)
{
    return mg_websocket_write(c,MG_WEBSOCKET_OPCODE_TEXT,s,strlen(s))>0;
}

static int video_source(void *ctx,const struct stream_info *info)
{
    char message[128];
    snprintf(message,sizeof message,"source:%s:%s:%s",
             info->readonly?"ro":"rw",info->handle,info->name);
    if (info->codec==CODEC_H264) {
        size_t len=strlen(message);
        snprintf(message+len,sizeof message-len,":avc:%u:%u:%u",
                 info->width,info->height,info->fps);
    }
    return reply(ctx,message);
}
static int video_frame(void *ctx,const void *data,size_t size)
{
    return mg_websocket_write(ctx,MG_WEBSOCKET_OPCODE_BINARY,data,size)==(int)size;
}
static void ready_video(struct mg_connection *c,void *arg)
{
    enum codec_mode codec=match(arg,"/h264")?CODEC_H264:CODEC_MJPEG;
    struct stream_sink sink={c,video_source,video_frame};
    mg_set_user_connection_data(c,stream_open(codec,sink));
}
static int data_video(struct mg_connection *c,int bits,char *p,size_t n,void *arg)
{
    (void)arg;
    struct kvm_stream *s=mg_get_user_connection_data(c);
    if (bits!=0x81 || n!=1) return 0;
    switch (*p) {
    case 'A': return stream_ack(s);
    case 'H': return stream_visible(s,0);
    case 'S': return stream_visible(s,1);
    default: return 0;
    }
}
static void close_video(const struct mg_connection *conn,void *arg)
{
    (void)arg;
    struct mg_connection *c=(struct mg_connection *)conn;
    stream_close(mg_get_user_connection_data(c));
    mg_set_user_connection_data(c,NULL);
}
static void close_ws(const struct mg_connection *conn,void *unused)
{
    (void)unused;
    struct mg_connection *c=(struct mg_connection *)conn;
    struct viewer *v=mg_get_user_connection_data(c);
    console_disconnect(v);
    mg_set_user_connection_data(c,NULL);
    free(v);
}

static int data_ws(struct mg_connection *c,int bits,char *data,size_t n,void *unused)
{
    struct viewer *v=mg_get_user_connection_data(c);
    int op=bits&15;
    int legacy=match(unused,"/console");
    if (!legacy && bits==0x81 && n==1 && *data=='D') {
        struct kvm_config cfg=runtime_config();
        char flags[]={'D',(char)('0'+cfg.keyboard),(char)('0'+cfg.mouse),0};
        return reply(c,flags);
    }
    if (!legacy && bits==0x81 && n==1 && *data=='T') return reply(c,"T");
    if (!legacy && v && bits==0x81 && n==17 && *data=='F') {
        stream_displayed(v,data+1);
        return 1;
    }
    if (!v || !(bits&128) || !n || n>8 ||
        (op!=MG_WEBSOCKET_OPCODE_TEXT && op!=MG_WEBSOCKET_OPCODE_BINARY)) return 0;
    if (legacy && op==1 && n==1 && *data=='V') {
        void *frame;
        uint64_t before=v->video.generation;
        /* Bound time spent waiting on the shared keyboard/video socket. */
        size_t len=capture_wait(&frame,&v->video,16);
        if (!len) return reply(c,"wait");
        if (before!=v->video.generation) {
            console_disconnect(v);
            char info[128];
            snprintf(info,sizeof info,"source:%s:%s",console_readonly()?"ro":"rw",v->video.name);
            if (!reply(c,info)) { free(frame); return 0; }
        }
        v->frame=clock_ms();
        int rc=mg_websocket_write(c,MG_WEBSOCKET_OPCODE_BINARY,frame,len);
        free(frame);
        return rc>0;
    }
    const char *msg=console_input(v,op==MG_WEBSOCKET_OPCODE_BINARY,(uint8_t *)data,n);
    return msg ? reply(c,msg) : 1;
}
void transport_register(struct mg_context *ctx)
{
    mg_set_websocket_handler(ctx,"/video",accept_ws,ready_video,data_video,close_video,"/video");
    mg_set_websocket_handler(ctx,"/control",accept_ws,ready_ws,data_ws,close_ws,"/control");
    mg_set_websocket_handler(ctx,"/console",accept_ws,ready_ws,data_ws,close_ws,"/console");
#if WITH_H264
    mg_set_websocket_handler(ctx,"/h264",accept_ws,ready_video,data_video,close_video,"/h264");
#endif
}
