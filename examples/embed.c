/* Minimal headless consumer. Only receives JPEG, no HTTP or HID. */
#define _POSIX_C_SOURCE 200809L
#include "kvm.h"
#include <stdatomic.h>
#include <stdio.h>
#include <time.h>

static atomic_int received;
static int source(void *ctx,const struct stream_info *s)
{
    (void)ctx;
    printf("Input: %s\n",s->name);
    return 1;
}
static int frame(void *ctx,const void *data,size_t n)
{
    (void)ctx;
    (void)data; /* Borrowed here only. Copy if retained by the application. */
    if (n) atomic_fetch_add(&received,1);
    return 1;
}
int main(int argc,char **argv)
{
    struct kvm_platform platform;
    if (platform_init(&platform,argc==2?argv[1]:NULL)) return 1;
    platform.usb=NULL;
    platform.set_refresh=NULL;
    platform.settings_path=NULL;
    if (kvm_init(&platform) || kvm_start()) return 1;
    struct stream_sink sink={NULL,source,frame};
    struct kvm_stream *s=stream_open(CODEC_MJPEG,sink);
    int acked=0;
    int64_t deadline=clock_ms()+3000;
    while (s && acked<10 && clock_ms()<deadline) {
        if (acked<atomic_load(&received)) {
            if (!stream_ack(s)) break;
            acked++;
        } else nanosleep(&(struct timespec){0,2000000},NULL);
    }
    stream_close(s);
    kvm_stop();
    printf("Received and acknowledged %d frames\n",acked);
    return acked==10?0:1;
}
