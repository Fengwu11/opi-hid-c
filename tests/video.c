#define _POSIX_C_SOURCE 200809L
#include "console.h"
#include <assert.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static atomic_int link;
static int reports;
static void pause_ms(void) { nanosleep(&(struct timespec){0,10000000},NULL); }
static void *start(const char *path) { return (void *)path; }
static void stop(void *ctx) { (void)ctx; }
static int next(void *ctx,const void **data,size_t *n)
{
    static const unsigned char jpeg[]={255,216,255,217};
    pause_ms();
    if (!strcmp(ctx,"alive")) return CAPTURE_ALIVE;
    if (!strcmp(ctx,"primary")) {
        if (link==0) return 0;
        if (link<0) return -1;
    }
    *data=jpeg; *n=sizeof jpeg;
    return 1;
}
static int send_report(void *ctx,enum kvm_device dev,const uint8_t *buf,size_t n)
{
    (void)ctx;
    assert(dev==KVM_KEYBOARD && n==8);
    assert(buf[2]==(reports==0?4:0));
    reports++;
    return 0;
}
static void expect(struct viewer *v,const char *name)
{
    int64_t end=clock_ms()+4000;
    while (clock_ms()<end) {
        void *buf;
        if (capture_wait(&buf,&v->video,30)) {
            free(buf);
            if (!strcmp(v->video.name,name)) { v->frame=clock_ms(); return; }
        }
        pause_ms();
    }
    fprintf(stderr,"never received %s\n",name);
    abort();
}
int main(void)
{
    struct video_source a={"HDMI",start,next,stop}, b={"UVC",start,next,stop};
    struct video_input sources[]={{&a,"primary"},{&b,"backup"}};
    struct viewer v={0};
    kvm_hid hid={send_report,NULL};
    console_init(&hid);
    assert(!capture_start(sources,2));
    void *empty=NULL;
    assert(capture_wait(&empty,&v.video,5)==0 && !empty);
    expect(&v,"UVC");
    uint8_t key[8]={0,0,4};
    console_devices(0,1);
    assert(!strcmp(console_input(&v,1,key,8),"disabled"));
    assert(!strcmp(console_input(&v,0,(const uint8_t *)"E",1),"disabled"));
    console_devices(1,0);
    assert(!strcmp(console_input(&v,1,key,6),"disabled"));
    console_devices(1,1);
    assert(!console_input(&v,1,key,8));
    struct viewer old=v;
    link=1;
    expect(&v,"HDMI");
    console_tick();
    assert(reports==2 && old.video.generation!=v.video.generation);
    assert(!strcmp(console_input(&old,1,key,8),"stale"));
    link=0; /* stalled stream */
    expect(&v,"UVC");
    link=1;
    expect(&v,"HDMI");
    link=-1; /* explicit device failure */
    expect(&v,"UVC");
    capture_stop();
    assert(!capture_generation());
    assert(!capture_start(&sources[1],1));
    expect(&v,"UVC");
    console_init(NULL);
    assert(!strcmp(console_input(&v,1,key,8),"readonly"));
    capture_stop();
    capture_on_demand(1);
    assert(!capture_jpeg_wanted());
    capture_jpeg_subscribe(1);
    assert(capture_jpeg_wanted());
    capture_jpeg_subscribe(-1);
    struct video_input quiet[]={{&a,"alive"},{&b,"backup"}};
    assert(!capture_start(quiet,2));
    for (unsigned i=0;i<145;i++) pause_ms();
    assert(capture_generation_for(&a) && !capture_generation_for(&b));
    assert(!capture_jpeg_wanted() && !capture_copy(&empty,&v.video));
    capture_stop();
    puts("video priority, stall, reconnect, release, stale input and read-only OK");
}
