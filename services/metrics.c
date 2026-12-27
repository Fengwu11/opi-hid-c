#include "metrics.h"
#include "kvm_stats.h"
#include <stdio.h>
#include <inttypes.h>
int metrics_json(char *buf,size_t capacity)
{
    static const char *keys[METRIC_COUNT]={"hdmi","uvc","published","sw","jpeg","avc","tx","rga"};
    struct kvm_stats s;
    stats_snapshot(&s);
    int pos=snprintf(buf,capacity,
        "{\"h264\":%s,\"viewers\":%u,\"avcViewers\":%u,\"sourceChanges\":%" PRIu64,
        WITH_H264?"true":"false",s.viewers,s.avc_viewers,s.switches);
    for (unsigned i=0;i<METRIC_COUNT;i++) {
        if (pos<0 || (size_t)pos>=capacity) return -1;
        struct metric_rate *r=&s.rate[i];
        int n=snprintf(buf+pos,capacity-(size_t)pos,
            ",\"%s\":{\"fps\":%.0f,\"mbps\":%.3f,\"ms\":%.3f,\"convertMs\":%.3f}",
            keys[i],r->fps,r->mbps,r->mean_ms,r->convert_ms);
        if (n<0 || (size_t)n>=capacity-(size_t)pos) return -1;
        pos+=n;
    }
    if ((size_t)pos+2>capacity) return -1;
    buf[pos++]='}';
    buf[pos]=0;
    return pos;
}
