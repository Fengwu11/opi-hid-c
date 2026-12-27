#ifndef KVM_VIDEO_CONVERT_H
#define KVM_VIDEO_CONVERT_H
#include "video_frame.h"

/* Conversion may use DMA or a platform handle. A successful output lease
 * lasts until frame_release and must be returned before the next call. */
struct video_converter {
    void *(*open)(const struct frame_format *input,unsigned target_format);
    int (*convert)(void *ctx,const struct video_frame *input,struct video_frame *out);
    void (*close)(void *ctx);
};
#endif
