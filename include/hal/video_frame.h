#ifndef KVM_VIDEO_FRAME_H
#define KVM_VIDEO_FRAME_H
#include <stdint.h>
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

#define KVM_MAX_PLANES 4
struct frame_format {
    unsigned width,height,format,fps;
    unsigned planes,stride[KVM_MAX_PLANES];
};
struct frame_plane {
    const void *data; /* First byte of payload, NULL for device-only memory. */
    size_t size;
    int dma_fd;       /* Borrowed, -1 when unavailable. */
    size_t offset;    /* Byte offset within dma_fd, not an offset into data. */
};
struct video_frame {
    struct frame_format layout;
    struct frame_plane plane[KVM_MAX_PLANES];
    int64_t timestamp_us;
    void *opaque;     /* Optional SDK handle, never interpreted by the core. */
    void (*release)(void *opaque);
};
/* A lease has one owner. Do not copy an owning frame. Consumers borrow it
 * synchronously. An asynchronous driver must retain its own SDK reference. */
static inline void frame_release(struct video_frame *f)
{
    void (*release)(void *)=f->release;
    void *opaque=f->opaque;
    *f=(struct video_frame){0};
    if (release) release(opaque);
}
int frame_valid(const struct video_frame *f,const struct frame_format *expected);
#endif
