#ifndef KVM_STREAM_H
#define KVM_STREAM_H
#include <stddef.h>
#include "kvm_config.h"

struct viewer;
struct kvm_stream;
struct stream_info {
    const char *handle,*name;
    int readonly;
    enum codec_mode codec;
    unsigned width,height,fps;
};
/* Callbacks run on the producer thread. Return nonzero on success. Data
 * is borrowed for one call. The context must live until close returns. */
struct stream_sink {
    void *ctx;
    int (*source)(void *ctx,const struct stream_info *info);
    int (*frame)(void *ctx,const void *data,size_t size);
};
/* One owner serializes feedback and close. Do not close from callbacks. */
struct kvm_stream *stream_open(enum codec_mode codec,struct stream_sink sink);
int stream_ack(struct kvm_stream *s);
int stream_visible(struct kvm_stream *s,int visible);
void stream_close(struct kvm_stream *s);
/* The 16-byte display handle links control to a source generation. */
void stream_displayed(struct viewer *v,const char handle[16]);
#endif
