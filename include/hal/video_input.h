#ifndef KVM_VIDEO_INPUT_H
#define KVM_VIDEO_INPUT_H
#include "video_frame.h"

/* One reader per open. Return 1 with a frame, 0 on bounded timeout,
 * negative on signal loss or format change. The caller releases each
 * successful lease before the next read or close. */
struct raw_input {
    int (*present)(const char *path);
    void *(*open)(const char *path,struct frame_format *layout);
    int (*read)(void *input,struct video_frame *out);
    void (*close)(void *input);
};
extern const struct raw_input kvm_raw_input;
#endif
