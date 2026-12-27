#ifndef KVM_ENCODER_H
#define KVM_ENCODER_H
#include "hal/video_frame.h"
#include "hal/video_convert.h"
struct encoded_packet { const void *data; size_t size; };
struct kvm_packet {
    struct encoded_packet bytes;
    int64_t timestamp_us;
    unsigned flags;
    void *opaque;
    void (*release)(void *opaque);
};
static inline void packet_release(struct kvm_packet *p)
{
    if (p->release) p->release(p->opaque);
    *p=(struct kvm_packet){0};
}
struct encoder_params { unsigned width,height,stride,format,quality,fps; };
struct video_encoder {
    const char *name;
    void *(*start)(const struct encoder_params *params);
    /* Input has already passed stride/length checks. dma_fd is optional
     * and borrowed. Output remains valid until the next call or stop. */
    int (*encode)(void *ctx,const void *src,int dma_fd,const void **packet,size_t *size);
    void (*stop)(void *ctx);
    /* Preferred callback. The legacy encode callback above accepts only
     * contiguous CPU-visible frames. Output is borrowed until next call. */
    int (*encode_frame)(void *ctx,const struct video_frame *frame,struct encoded_packet *out);
    /* Alternatively provide both functions. submit returns 0 on success.
     * receive: 1 packet, 0 buffered, <0 failure. The port retains/copies
     * all input it still needs after submit. stop drains its references. */
    int (*submit)(void *ctx,const struct video_frame *frame);
    int (*receive)(void *ctx,struct kvm_packet *packet,unsigned timeout_ms);
    void *(*open)(const struct encoder_params *params,const struct frame_format *layout,
                  unsigned bitrate);
};

/* The optional pair callback is valid only for the two matching hardware
 * encoders. Both packets follow the single-encoder borrowing convention. */
struct encoder_backend {
    const struct video_encoder *software,*jpeg,*avc;
    void (*pair)(void *jpeg,void *avc,const void *src,int fd,
                 struct encoded_packet *jpg,struct encoded_packet *video);
    void (*pair_frame)(void *jpeg,void *avc,const struct video_frame *frame,
                       struct encoded_packet *jpg,struct encoded_packet *video);
    const struct video_converter *converter;
    const char *name;
    const char *force_mode;
};
extern const struct encoder_backend video_backend;
#endif
