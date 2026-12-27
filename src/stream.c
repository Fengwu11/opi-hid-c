#define _POSIX_C_SOURCE 200809L
#include "kvm_stream.h"
#include "capture.h"
#include "console.h"
#include <inttypes.h>
#include <stdatomic.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "kvm_stats.h"
#include "avc_stream.h"
static void wait_ms(long ms) { nanosleep(&(struct timespec){0,ms*1000000},NULL); }

/* The registry lock never spans a sink callback. */
#define WINDOW 3
struct kvm_stream {
    struct stream_sink sink;
    struct kvm_stream *next;
    pthread_t thread;
    atomic_bool closing,hidden;
    atomic_uint pending;
    int avc;
    /* Protected by registry. A new handle invalidates the old source. */
    char handle[17];
    uint64_t generation;
    int64_t frame;
};
static pthread_mutex_t registry=PTHREAD_MUTEX_INITIALIZER;
static struct kvm_stream *streams;
static uint64_t serial;

static void subscribe(struct kvm_stream *s,int delta)
{
#if WITH_H264
    if (s->avc) { avc_subscribe(delta); return; }
#else
    (void)s;
#endif
    capture_jpeg_subscribe(delta);
}
struct reader {
    struct video_cursor video;
    struct avc_cursor avc;
};

/* Waiting and packet ownership are the same for both channels. A changed
 * generation or discontinuous AVC sequence requires a new source handle. */
static size_t read_packet(struct kvm_stream *s,struct reader *r,void **packet,int *sync)
{
    uint64_t before=r->video.generation;
    *sync=0;
#if WITH_H264
    if (s->avc) {
        struct avc_cursor old=r->avc;
        size_t n=avc_wait(&r->avc,packet);
        if (!n) return 0;
        const char *name=capture_source_name();
        if (!name || r->avc.generation!=capture_generation()) {
            free(*packet);
            r->avc=(struct avc_cursor){0};
            return 0;
        }
        r->video=(struct video_cursor){r->avc.sequence,r->avc.generation,name};
        *sync=before!=r->video.generation || r->avc.epoch!=old.epoch ||
              r->avc.sequence!=old.sequence+1;
        return n;
    }
#else
    (void)s;
#endif
    size_t n=capture_wait(packet,&r->video,100);
    *sync=before!=r->video.generation;
    return n;
}

static int announce(struct kvm_stream *s,const struct reader *r)
{
    pthread_mutex_lock(&registry);
    snprintf(s->handle,sizeof s->handle,"%016" PRIx64,++serial);
    s->generation=r->video.generation;
    s->frame=0;
    pthread_mutex_unlock(&registry);
    struct stream_info info={
        .handle=s->handle,.name=r->video.name,.readonly=console_readonly(),
        .codec=s->avc?CODEC_H264:CODEC_MJPEG,
        .width=r->avc.width,.height=r->avc.height,.fps=r->avc.fps
    };
    return s->sink.source(s->sink.ctx,&info);
}

static void *push_video(void *arg)
{
    struct kvm_stream *s=arg;
    struct reader reader={0};
    int watching=0;
    while (!s->closing) {
        int visible=!atomic_load(&s->hidden);
        if (watching!=visible) {
            subscribe(s,visible?1:-1);
            watching=visible;
            if (!visible) {
                pthread_mutex_lock(&registry);
                s->frame=0;
                pthread_mutex_unlock(&registry);
                reader=(struct reader){0};
            }
        }
        if (!watching || atomic_load(&s->pending)>=WINDOW) {
            wait_ms(watching?2:25);
            continue;
        }
        void *packet;
        int sync;
        size_t n=read_packet(s,&reader,&packet,&sync);
        if (!n) continue;
        if (s->hidden) { free(packet); continue; }
        int ok=!sync || announce(s,&reader);
        if (ok && !s->closing) {
            atomic_fetch_add(&s->pending,1);
            pthread_mutex_lock(&registry);
            s->frame=clock_ms();
            pthread_mutex_unlock(&registry);
            int64_t t=kvm_us();
            ok=s->sink.frame(s->sink.ctx,packet,n);
            if (ok) stats_record(VIDEO_TX,n,kvm_us()-t,0);
        }
        free(packet);
        if (!ok) break;
    }
    if (watching) subscribe(s,-1);
    s->closing=1;
    return NULL;
}

static void unregister_stream(struct kvm_stream *s)
{
    pthread_mutex_lock(&registry);
    struct kvm_stream **it=&streams;
    while (*it && *it!=s) it=&(*it)->next;
    if (*it) *it=s->next;
    pthread_mutex_unlock(&registry);
}

struct kvm_stream *stream_open(enum codec_mode codec,struct stream_sink sink)
{
    if (!sink.source || !sink.frame) return NULL;
    if (codec!=CODEC_MJPEG && !(WITH_H264 && codec==CODEC_H264)) return NULL;
    struct kvm_stream *s=calloc(1,sizeof *s);
    if (!s) return NULL;
    atomic_init(&s->closing,0);
    atomic_init(&s->hidden,0);
    atomic_init(&s->pending,0);
    s->sink=sink;
    s->avc=codec==CODEC_H264;
    pthread_mutex_lock(&registry);
    s->next=streams;
    streams=s;
    pthread_mutex_unlock(&registry);
    if (pthread_create(&s->thread,NULL,push_video,s)) {
        unregister_stream(s);
        free(s);
        return NULL;
    }
    stats_viewer(s->avc,1);
    return s;
}
int stream_ack(struct kvm_stream *s)
{
    if (!s || s->closing || !atomic_load(&s->pending)) return 0;
    atomic_fetch_sub(&s->pending,1);
    return 1;
}
int stream_visible(struct kvm_stream *s,int visible)
{
    if (!s || s->closing) return 0;
    s->hidden=!visible;
    return 1;
}
void stream_close(struct kvm_stream *s)
{
    if (!s) return;
    s->closing=1;
    unregister_stream(s);
    pthread_join(s->thread,NULL);
    stats_viewer(s->avc,-1);
    free(s);
}
/* A control client identifies the stream it has actually drawn. This handle
 * correlates the two channels, not an authentication credential. */
void stream_displayed(struct viewer *v,const char handle[16])
{
    uint64_t gen=0;
    int64_t frame=0;
    pthread_mutex_lock(&registry);
    for (struct kvm_stream *s=streams;s;s=s->next) {
        if (!s->closing && s->frame && !memcmp(s->handle,handle,16)) {
            gen=s->generation;
            frame=s->frame;
            break;
        }
    }
    pthread_mutex_unlock(&registry);
    if (gen!=v->video.generation) console_disconnect(v);
    v->video.generation=gen;
    v->frame=frame;
}
