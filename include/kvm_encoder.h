#ifndef KVM_ENCODER_H
#define KVM_ENCODER_H
#include <stddef.h>

/* FourCC values shared with V4L2, without a Linux header dependency. */
#define KVM_FOURCC(a,b,c,d) ((unsigned)(a) | ((unsigned)(b)<<8) | \
                             ((unsigned)(c)<<16) | ((unsigned)(d)<<24))
enum kvm_format {
    KVM_BGR24=KVM_FOURCC('B','G','R','3'),
    KVM_RGB24=KVM_FOURCC('R','G','B','3'),
    KVM_NV12=KVM_FOURCC('N','V','1','2'),
    KVM_NV16=KVM_FOURCC('N','V','1','6'),
    KVM_NV24=KVM_FOURCC('N','V','2','4')
};
struct encoder_params { unsigned width,height,stride,format,quality,fps; };
struct video_encoder {
    const char *name;
    void *(*start)(const struct encoder_params *params);
    /* Input has already passed stride/length checks. dma_fd is optional
     * and borrowed. Output remains valid until the next call or stop. */
    int (*encode)(void *ctx,const void *src,int dma_fd,const void **packet,size_t *size);
    void (*stop)(void *ctx);
};
struct encoded_packet { const void *data; size_t size; };

/* The optional pair callback is valid only for the two matching hardware
 * encoders. Both packets follow the single-encoder borrowing convention. */
struct encoder_backend {
    const struct video_encoder *software,*jpeg,*avc;
    void (*pair)(void *jpeg,void *avc,const void *src,int fd,
                 struct encoded_packet *jpg,struct encoded_packet *video);
};
extern const struct encoder_backend video_backend;
#endif
