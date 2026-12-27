#ifndef KVM_V4L_INPUT_H
#define KVM_V4L_INPUT_H
#include "hal/video_input.h"
void *v4l_input_open(const char *path,struct frame_format *layout,
                     int (*disconnected)(int fd),int export_dma);
int v4l_input_read(void *ctx,struct video_frame *out);
void v4l_input_close(void *ctx);
#endif
