#define _POSIX_C_SOURCE 200809L
#include "capture.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

int main(void)
{
    const struct video_input inputs[]={
#if WITH_HDMI
        {&video_hdmi,getenv("KVM_HDMI")},
#endif
#if WITH_UVC
        {&video_uvc,getenv("KVM_UVC")},
#endif
        {NULL,NULL}
    };
    if (capture_start(inputs,sizeof inputs/sizeof *inputs-1)) return 1;
    struct video_cursor cursor={0};
    int64_t start=clock_ms(),first=0,last=0;
    clock_t cpu=clock();
    int64_t end=start+5000;
    unsigned count=0;
    while (clock_ms()<end) {
        void *jpeg;
        size_t n=capture_wait(&jpeg,&cursor,100);
        if (n) {
            last=clock_ms();
            if (!count) first=last;
            if (count++%60==0) printf("%s: %zu bytes\n",cursor.name,n);
            free(jpeg);
        }
    }
    capture_stop();
    double elapsed=(clock_ms()-start)/1000.;
    printf("%u frames in %.2fs, %.2f FPS from first frame, CPU %.1f%% of one core\n",
           count,elapsed,last>first?(count-1)*1000./(last-first):0.,
           100.*(clock()-cpu)/CLOCKS_PER_SEC/elapsed);
    return count?0:1;
}
