#ifndef KVM_AVC_STREAM_H
#define KVM_AVC_STREAM_H
#include <stdint.h>
#include <stddef.h>
struct avc_cursor {
    uint64_t sequence,epoch,generation;
    unsigned width,height,fps;
};
void avc_subscribe(int delta);
int avc_wanted(void);
void avc_reset(void);
int avc_publish(const void *data,size_t n,unsigned w,unsigned h,unsigned fps,uint64_t generation);
/* Ordered Annex B access units. Caller frees each copy. On overrun,
 * resume only on an IDR with parameter sets. */
size_t avc_wait(struct avc_cursor *cursor,void **out);
#endif
