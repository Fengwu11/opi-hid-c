#define _POSIX_C_SOURCE 200809L
#include "kvm.h"
#include "hal/http.h"
#include "hal/video_frame.h"
#include <assert.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <stdlib.h>

extern unsigned acquired,released,packets,returned;
struct sink { int avc,announced; atomic_uint frames; };
static int send_data(void *arg,int binary,const void *buf,size_t n)
{
    struct sink *s=arg;
    if (!binary) {
        assert(n>10 && !memcmp(buf,"source:rw:",10));
        assert((strstr(buf,":avc:4:4:60")!=NULL)==s->avc);
        s->announced=1;
    } else {
        assert(s->announced && n==(s->avc?12:4));
        s->frames++;
    }
    return (int)n;
}
static int reply(void *ctx,int status,const char *body)
{
    (void)ctx;
    if (status==200) assert(strstr(body,"{\"configured\":true"));
    return status;
}
static int run(volatile sig_atomic_t *finish)
{
    assert(!*finish);
    struct kvm_request request={.method="GET",.path="/api/usb/status",.reply=reply};
    assert(kvm_api_dispatch(&request)==200);
    request.method="POST";
    request.path="/api/config";
    assert(kvm_api_dispatch(&request)==403);
    struct sink jpg={0},avc={.avc=1};
    struct kvm_socket *v=kvm_ws_open("/video",&jpg,send_data);
    struct kvm_socket *a=kvm_ws_open("/h264",&avc,send_data);
    assert(v && a);
    int64_t deadline=clock_ms()+2000;
    while ((jpg.frames<3 || avc.frames<3) && clock_ms()<deadline)
        nanosleep(&(struct timespec){0,5000000},NULL);
    assert(jpg.frames==3 && avc.frames==3);
    assert(kvm_ws_message(a,0x81,"A",1));
    assert(kvm_ws_message(v,0x81,"H",1));
    kvm_ws_close(a);
    kvm_ws_close(v);
    return 0;
}
int main(void)
{
    unsigned char data[24];
    struct video_frame f={.layout={4,4,KVM_NV12,60,1,{4}},.plane={{data,24,-1,0}}};
    assert(frame_valid(&f,&f.layout));
    f.plane[0].size--;
    assert(!frame_valid(&f,&f.layout));
    f.layout.planes=2; f.layout.stride[1]=4;
    f.plane[1]=(struct frame_plane){data+16,7,-1,0};
    assert(!frame_valid(&f,&f.layout));
    f.plane[1].size=8;
    assert(frame_valid(&f,&f.layout));
    static const struct kvm_http_ops service={run};
    struct kvm_platform p;
    assert(!setenv("KVM_CONFIG","build/mock-unused.json",1));
    assert(!platform_init(&p,NULL));
    p.settings_path=NULL;
    p.http=&service;
    assert(!p.encoders->jpeg && p.encoders->avc);
    struct kvm_platform order={0};
    struct kvm_input lo=p.inputs[0],hi=p.inputs[0];
    lo.priority=1; hi.priority=10;
    assert(!kvm_register_input(&order,lo) && !kvm_register_input(&order,hi));
    assert(order.count==2 && order.inputs[0].priority==10 && order.inputs[1].priority==1);
    assert(!kvm_init(&p) && !kvm_start() && kvm_usb_connected());
    volatile sig_atomic_t finish=0;
    assert(!kvm_run(&finish));
    kvm_stop();
    assert(!kvm_usb_connected() && acquired && acquired==released && packets>=3 && packets==returned);
    printf("HAL OK: %u input leases, %u AVC leases returned, two planes, USB and services\n",acquired,packets);
}
