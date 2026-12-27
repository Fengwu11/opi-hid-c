#define _POSIX_C_SOURCE 200809L
#include "kvm_stream.h"
#include "kvm_stats.h"
#include "console.h"
#include <assert.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

/* A synthetic capture source and a memory sink. No HTTP, USB or V4L2. */
static unsigned char picture[]={255,216,255,217};
static void pause_ms(long ms) { nanosleep(&(struct timespec){0,ms*1000000},NULL); }
static void *open_source(const char *path) { (void)path; return picture; }
static int read_source(void *ctx,const void **out,size_t *size)
{
    pause_ms(5);
    *out=ctx;
    *size=sizeof picture;
    return 1;
}
static void close_source(void *ctx) { (void)ctx; }

struct probe {
    atomic_uint frames;
    unsigned sources;
    char handle[17];
};
static int on_source(void *ctx,const struct stream_info *info)
{
    struct probe *p=ctx;
    assert(info->codec==CODEC_MJPEG && info->readonly);
    assert(!strcmp(info->name,"test") && strlen(info->handle)==16);
    memcpy(p->handle,info->handle,sizeof p->handle);
    p->sources++;
    return 1;
}
static int on_frame(void *ctx,const void *data,size_t size)
{
    struct probe *p=ctx;
    assert(p->sources && size==sizeof picture && !memcmp(data,picture,size));
    atomic_fetch_add(&p->frames,1);
    return 1;
}
static void expect_frames(struct probe *p,unsigned count)
{
    int64_t end=clock_ms()+2000;
    while (p->frames<count && clock_ms()<end) pause_ms(5);
    assert(p->frames==count);
}
int main(void)
{
    const struct video_source source={"test",open_source,read_source,close_source};
    struct video_input input={&source,NULL};
    struct probe p={0};
    struct stream_sink sink={&p,on_source,on_frame};
    struct viewer viewer={0};
    struct kvm_stats stats;
    console_init(NULL);
    capture_on_demand(1);
    assert(!capture_start(&input,1));
    struct kvm_stream *s=stream_open(CODEC_MJPEG,sink);
    assert(s);
    expect_frames(&p,3);
    pause_ms(50);
    assert(p.frames==3 && p.sources==1 && capture_jpeg_wanted());
    stats_snapshot(&stats);
    assert(stats.viewers==1 && !stats.avc_viewers);
    char old[17];
    memcpy(old,p.handle,sizeof old);
    stream_displayed(&viewer,old);
    assert(viewer.video.generation==capture_generation() && viewer.frame);
    assert(stream_ack(s));
    expect_frames(&p,4);
    assert(stream_visible(s,0));
    int64_t until=clock_ms()+2000;
    while (capture_jpeg_wanted() && clock_ms()<until) pause_ms(5);
    assert(!capture_jpeg_wanted());
    for (unsigned i=0;i<3;i++) assert(stream_ack(s));
    assert(!stream_ack(s) && p.frames==4);
    assert(stream_visible(s,1));
    expect_frames(&p,7);
    assert(p.sources==2 && strcmp(old,p.handle));
    stream_displayed(&viewer,old);
    assert(!viewer.frame && !viewer.video.generation);
    stream_close(s);
    stream_displayed(&viewer,p.handle);
    stats_snapshot(&stats);
    assert(!viewer.frame && !stats.viewers && !capture_jpeg_wanted());
    capture_stop();
    puts("OK: memory sink, ACK window, hide/resume, stale handle and cleanup");
}
