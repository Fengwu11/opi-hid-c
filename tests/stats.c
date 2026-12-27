#define _POSIX_C_SOURCE 200809L
#include "kvm_stats.h"
#include "../services/metrics.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

int main(void)
{
    struct kvm_stats s;
    stats_switch();
    stats_viewer(0,1);
    stats_viewer(1,1);
    stats_record(HW_AVC,125000,2000,750);
    stats_record(HW_AVC,125000,4000,1250);
    stats_record(VIDEO_TX,125000,1000,0);
    nanosleep(&(struct timespec){0,150000000},NULL);
    stats_snapshot(&s);
    assert(s.viewers==2 && s.avc_viewers==1 && s.switches==1);
    assert(s.rate[HW_AVC].fps==2 && s.rate[HW_AVC].mbps==2);
    assert(s.rate[HW_AVC].mean_ms==3 && s.rate[HW_AVC].convert_ms==1);
    assert(s.rate[VIDEO_TX].fps==1 && s.rate[VIDEO_TX].mbps==1);
    char json[2048];
    assert(metrics_json(json,8)<0);
    int len=metrics_json(json,sizeof json);
    assert(len>0 && (size_t)len==strlen(json) && json[len-1]=='}');
    assert(strstr(json,"\"avc\":{\"fps\":2,") && strstr(json,"\"viewers\":2"));
    stats_viewer(0,-1);
    stats_viewer(1,-1);
    nanosleep(&(struct timespec){1,100000000},NULL);
    stats_snapshot(&s);
    assert(!s.viewers && !s.avc_viewers && !s.rate[HW_AVC].fps);
    puts("Stats window, averages, viewer counts, JSON bounds and expiry OK");
}
