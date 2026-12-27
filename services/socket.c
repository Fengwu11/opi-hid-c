#include "hal/http.h"
#include "kvm.h"
#include "console.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

struct kvm_socket {
    void *ctx;
    kvm_send_fn send;
    struct viewer viewer;
    struct kvm_stream *stream;
    int legacy;
};
static int reply(struct kvm_socket *c,const char *s)
{
    return c->send(c->ctx,0,s,strlen(s))>0;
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
    struct kvm_socket *c=ctx;
    return c->send(c->ctx,1,data,size)==(int)size;
}

struct kvm_socket *kvm_ws_open(const char *path,void *ctx,kvm_send_fn send)
{
    if (!path || !send) return NULL;
    struct kvm_socket *c=calloc(1,sizeof *c);
    if (!c) return NULL;
    c->ctx=ctx;
    c->send=send;
    c->legacy=!strcmp(path,"/console");
    if (c->legacy || !strcmp(path,"/control")) return c;
    enum codec_mode codec;
    if (!strcmp(path,"/video")) codec=CODEC_MJPEG;
    else if (!strcmp(path,"/h264") && runtime_caps().h264) codec=CODEC_H264;
    else { free(c); return NULL; }
    c->stream=stream_open(codec,(struct stream_sink){c,video_source,video_frame});
    if (!c->stream) { free(c); return NULL; }
    return c;
}
void kvm_ws_close(struct kvm_socket *c)
{
    if (!c) return;
    if (c->stream) stream_close(c->stream);
    else console_disconnect(&c->viewer);
    free(c);
}
static int feedback(struct kvm_stream *s,int bits,const char *p,size_t n)
{
    if (bits!=0x81 || n!=1) return 0;
    switch (*p) {
    case 'A': return stream_ack(s);
    case 'H': return stream_visible(s,0);
    case 'S': return stream_visible(s,1);
    default: return 0;
    }
}
int kvm_ws_message(struct kvm_socket *c,int bits,const char *data,size_t n)
{
    if (!c || !data || !n) return 0;
    if (c->stream) return feedback(c->stream,bits,data,n);
    struct viewer *v=&c->viewer;
    int op=bits&15;
    int legacy=c->legacy;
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
        (op!=1 && op!=2)) return 0;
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
        int rc=c->send(c->ctx,1,frame,len);
        free(frame);
        return rc>0;
    }
    const char *msg=console_input(v,op==2,(const uint8_t *)data,n);
    return msg ? reply(c,msg) : 1;
}
