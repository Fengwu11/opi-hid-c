#ifndef KVM_STATS_H
#define KVM_STATS_H
#include <stdint.h>
#include <stddef.h>
enum kvm_metric { INPUT_HDMI, INPUT_UVC, PUBLISHED, SW_JPEG, HW_JPEG, HW_AVC, VIDEO_TX, RGA_FRAME, METRIC_COUNT };
struct metric_rate { double fps,mbps,mean_ms,convert_ms; };
struct kvm_stats {
    struct metric_rate rate[METRIC_COUNT];
    unsigned viewers,avc_viewers;
    uint64_t switches;
};
int64_t kvm_us(void);
void stats_record(enum kvm_metric metric,size_t bytes,int64_t us,int64_t convert_us);
void stats_viewer(int avc,int diff);
void stats_switch(void);
void stats_snapshot(struct kvm_stats *out);
#endif
